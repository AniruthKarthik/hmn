# Phase 4 — Complete Execution Flows Guide

> **How to Read This Guide:** This document traces every architecturally significant operation in LLM Orchestrator from the moment it starts to the moment its result lands—covering user-initiated actions, automated triggers, and background loops, along with failure, retry, timeout, cancellation, rejection, and recovery paths. Every flow uses meaningful conceptual component names (such as *Request Handler*, *Admission Controller*, *Stage Executor*, *Side-Effect Ledger*, and *Database*) and concrete scenarios rather than source code or filenames, so you can trace any feature verbally and draw its sequence from memory.

### Quick Orientation (Shared Components Referenced Below)

Almost every flow crosses a small set of recurring components inside the single orchestrator server process: the **Request Handler** (HTTP edge, authentication, role checks, body limits), the **Admission Controller** (workflow overlap control and durable run creation), the **Stage Executor** (parallel DAG runner), the **Agent Runner** (prompt assembly, context budgeting, fencing, tool loop), the **Model Router** (policy filtering, rate limiting, cooldowns), the **Approval Manager** (human-in-the-loop pause/resume), the **Side-Effect Ledger** (idempotency and uncertain-outcome guard), the **Vault** (scoped secret encryption/decryption), the **Database** (durable PostgreSQL store, or volatile memory store in development), the **Event Bus** (bounded asynchronous notification hub), the **Live Stream Hub** (WebSocket broadcaster), and two background loops: the **Scheduler** (`15s` tick) and the **Supervisor** (`30s` tick).

---

## Operation Inventory

| # | Operation | Category | Primary Trigger |
|---|---|---|---|
| 1 | Execute a Multi-Stage Workflow | User-initiated | Operator UI, REST API, or scoped CI key |
| 2 | Resume a Failed, Canceled, or Interrupted Run | User-initiated | Operator action |
| 3 | Human-in-the-Loop Approval & Uncertain Effect Resolution | User-initiated | Approver UI, API, Slack/Discord/WhatsApp, or CLI |
| 4 | Autonomous Goal Planning & Delegation | User-initiated / Voice | Operator UI, API, or verified voice call |
| 5 | Governed Tool & External MCP Server Invocation | Engine-initiated / User | Model tool call or MCP discovery request |
| 6 | Published End-User App Execution | End-user initiated | App form/chat submission |
| 7 | Recurring Scheduled Execution | Automated background | Scheduler `15s` clock tick or manual trigger |
| 8 | Inbound Event Triggers & Chat/Voice Webhooks | Automated external | Signed HTTP webhook delivery |
| 9 | External Leased Worker Execution | Distributed pull | Task targets remote action; worker polls |
| 10 | Knowledge Ingestion & Hybrid Search | User / Engine | Upload or workflow retrieval task |
| 11 | Decision Classification & Evaluation | User / Engine | Direct classify/evaluate API or workflow step |
| 12 | Model Connection Verification & Routing Preview | Admin / User | Providers page or routing simulator |
| 13 | Authentication, Browser Session & SSO Login | User-initiated | Login form, SSO button, or member revocation |
| 14 | Startup, Crash Recovery & Graceful Shutdown | Lifecycle | Process boot or OS termination signal |
| 15 | Supervisor Maintenance Sweep | Automated background | Supervisor `30s` clock tick |
| 16 | Live Event Streaming & Overflow Recovery | Continuous / Reactive | Browser WebSocket connect or lag disconnect |
| 17 | Headless Command-Line Execution & Replay | Developer / CI | `orch` CLI invocation |

---

## Flow 1 — Executing a Multi-Stage Workflow

**Concrete Scenario:** An operator launches workflow `weekly-briefing` containing four steps: `fetch-notes` (Stage 1), `draft-summary` and `extract-actions` in parallel (Stage 2, both depending on `fetch-notes`), and `compile-report` (Stage 3, depending on both Stage 2 tasks, with a conditional branch checking `{"draft-summary.needsReview": true}` and a bounded iteration over `extract-actions.items`). The operator sends an execution request with an idempotency key `ci-week-52`.

```mermaid
sequenceDiagram
    participant Client as Operator / CI Client
    participant Edge as Request Handler
    participant Admit as Admission Controller
    participant DB as Database
    participant Exec as Stage Executor
    participant Agent as Agent Runner & Model Router
    participant AI as AI Provider API
    participant Bus as Event Bus / Live Stream Hub

    Client->>Edge: Start request (weekly-briefing, Idempotency-Key: ci-week-52)
    Edge->>Edge: Verify auth, role (owner/operator/trigger), body limit
    Edge->>Admit: Request durable run preparation
    Admit->>DB: Check overlap/idempotency; save immutable snapshot (QUEUED)
    DB-->>Admit: Run record (run-abc)
    Admit-->>Edge: Admitted run ID
    Edge-->>Client: 202 Accepted (runId: run-abc, Location)
    Note over Edge,Exec: Execution continues asynchronously
    Admit->>Exec: Acquire workflow slot (reject or FIFO wait)
    Exec->>DB: Claim run (RUNNING) & verify concurrent run quota
    Exec->>Bus: Emit WORKFLOW_STARTED
    loop Stage 1, Stage 2 (parallel), Stage 3
        Exec->>Exec: Freeze prior-stage artifact view
        Exec->>Bus: Emit STAGE_STARTED
        Exec->>Exec: Check branch condition, join rule & iteration list
        Exec->>Agent: Assemble fenced prompt, reserve tokens & select model
        Agent->>AI: Send generation request (within shared retry/fallback budget)
        AI-->>Agent: JSON output + token usage
        Agent->>DB: Settle token & cost reservation
        Exec->>DB: Atomically commit task output & artifact
        Exec->>Bus: Emit TASK_COMPLETED & TASK_TOKEN_USAGE
        Exec->>DB: Save stage progress checkpoint (v2)
        Exec->>Bus: Emit STAGE_COMPLETED
    end
    Exec->>DB: Finalize run (COMPLETED)
    Exec->>Bus: Emit WORKFLOW_COMPLETED
    Bus-->>Client: Live WebSocket updates (or status polling)
```

### Stage-by-Stage Execution
1. **Trigger & Entry:** An operator clicks Execute in the dashboard, calls the execute endpoint, or sends a scoped CI trigger credential. Entering data consists of the workflow identifier, optional validated runtime inputs, and an optional idempotency key.
2. **Validation & Preparation:** The **Request Handler** checks authentication and role permissions (note: scoped CI keys *must* supply an idempotency key and may only start their assigned workflow). The **Admission Controller** fetches the current workflow, validates its graph, freezes an immutable snapshot of the workflow definition, task settings, explicit and routing agents, and pinned skill versions, and asks the **Database** to persist a new run in state `QUEUED`. If the same idempotency key was already admitted, the existing run ID is returned immediately without launching duplicate work.
3. **Immediate Handoff (Asynchronous Boundary):** The HTTP handler immediately returns `202 Accepted` with the `runId` and relative status location so the caller never holds an open HTTP connection while models run.
4. **Overlap Gate & Quota Claim:** Inside the server, the **Admission Controller** enforces the workflow's overlap policy: by default, a second concurrent execution is rejected; if configured for queueing, up to 8 runs wait in first-in, first-out order (up to 64 active plus waiting runs per workspace). Once admitted, the **Stage Executor** transitions the run to `RUNNING` after checking workspace concurrent-run quota.
5. **Sequential Stages, Parallel Tasks:** Stages execute strictly in topological order, while tasks *within* a single stage execute concurrently (up to 100 worker routines per stage). Before starting a stage, the executor takes a frozen read-only snapshot of earlier artifacts so concurrent siblings never see partial sibling outputs.
6. **Gating, Prompt Assembly & Provider Execution:** For each task, the executor checks its `join` rule (`all` vs `any`), `when` branch condition, and `for_each` source array (if present, iteration items run **sequentially** inside that task, capped at 1–100 items). Unmet conditions mark the task `SKIPPED`. Ready tasks build a token-budgeted prompt with untrusted data wrapped in escaped fences, reserve tokens against workspace budgets, choose an eligible connection via the **Model Router**, and dispatch to the external AI API.
7. **Atomic Commit & Checkpointing:** When output arrives, the **Agent Runner** settles token/cost reservations, validates the output schema, and the **Stage Executor** atomically persists both the updated task state and its artifact inside a single database transaction. After all tasks in a stage finish, a versioned progress checkpoint (containing a hash of the workflow definition) is written.
8. **Completion & Delivery:** When the final stage finishes, the run moves to `COMPLETED` (or `FAILED`/`CANCELED`), events broadcast over the **Event Bus** to connected WebSocket dashboards and the audit log, and callers polling the status or execution detail endpoints see final outputs and artifacts.

### Alternative & Failure Paths
- **Transient Error / Rate Limit (`429`, `408`, `5xx`):** The engine consumes one attempt from a shared call budget (`MaxRetries + 1 + 2 fallback calls`), waits with exponential backoff and 10% jitter (respecting `Retry-After` headers up to 60 seconds), and tries an eligible fallback model connection if the failure allows fallback.
- **Configuration Error (`4xx` other than `408`):** Stops retrying immediately, releases 0-token reservations, and marks the task `FAILED`.
- **Per-Task Timeout:** Cancels only that task's context; marks it `FAILED` (or `CANCELED` if parent canceled).
- **Partial Failure (`CONTINUE_ON_FAILURE`):** Independent sibling branches keep executing to completion; descendants depending on failed or skipped work are skipped. If the failed task *did not* explicitly opt into `CONTINUE_ON_FAILURE`, the stage still finishes its independent siblings and marks the overall run `FAILED` at stage end. Under default `FAIL_FAST`, any failure cancels remaining sibling tasks in the stage immediately.
- **Quota Rejection Before Start:** The run transitions directly from `QUEUED` to `FAILED` without dispatching any provider calls, and a budget-exhausted alert is recorded.
- **Uncertain Side Effect or Budget Settlement Failure:** Immediately cancels the stage without retrying so external state is never duplicated and budget accounting cannot drift silently.
- **Explicit Cancellation:** An operator cancels the run; the run's execution context cancels, active provider/tool calls abort, waiting approvals expire, unfinished tasks mark `CANCELED`, and the run finalizes as `CANCELED`.

---

## Flow 2 — Resuming a Failed, Canceled, or Interrupted Run

**Concrete Scenario:** Workflow `weekly-briefing` (`run-abc`) completed Stage 1 (`fetch-notes`) and `draft-summary` in Stage 2, then failed because the server restarted during `extract-actions`. The operator clicks **Resume**.

```mermaid
flowchart LR
    Req["Operator clicks Resume (run-abc)"] --> Auth["Verify owner/operator role & optional Idempotency-Key"]
    Auth --> Guards{"Eligible parent?"}
    Guards -->|"Coordinated goal / unowned app / still active"| Reject["409 Conflict (rejected)"]
    Guards -->|"FAILED / CANCELED / INTERRUPTED"| Load["Load immutable parent definition + latest checkpoint"]
    Load --> Check{"Checkpoint hash matches?"}
    Check -->|"Mismatch"| Err["Reject resume"]
    Check -->|"Valid"| Copy["Create NEW child run (run-def): inherit COMPLETED tasks & artifacts; reset unfinished tasks"]
    Copy --> CheckOut{"Legacy unreceipted outbound attempt?"}
    CheckOut -->|"Yes"| Block["Fail task closed (cannot verify receipt)"]
    CheckOut -->|"No"| Run["Execute only unfinished tasks via normal Stage Executor"]
```

### Key Mechanics & Edge Cases
- The parent run (`run-abc`) remains **immutable** forever for audit history; resume creates a brand-new continuation run linked to the parent.
- Even if the operator later edited or deleted the current `weekly-briefing` definition, resume runs from `run-abc`'s saved snapshot without overwriting today's definition.
- **What gets reused vs. rerun:** Tasks already `COMPLETED` are skipped immediately and their artifacts are seeded into the new run. An unfinished `for_each` iteration task reruns **as a whole**. Expired/unfinished human approvals must be approved again.
- **Safety blocks:** Coordinated goal runs and legacy app runs lacking verified ownership are explicitly refused with `409 Conflict`. Resuming unfinished tasks that already dispatched billable model calls may incur repeat charges, and unverified outbound `a2a.invoke` or `automation.invoke` attempts lacking receipts are blocked rather than blindly re-sent.

---

## Flow 3 — Human-in-the-Loop Approval & Uncertain Side-Effect Resolution

**Concrete Scenario:** A task named `post-update` prepares to send a Slack message to `#weekly-ops` announcing Friday's summary. Because posting to Slack is an external side effect requiring approval, execution pauses.

```mermaid
sequenceDiagram
    participant Exec as Stage Executor
    participant Ledger as Side-Effect Ledger
    participant Appr as Approval Manager
    participant DB as Database
    participant Bus as Event Bus / UI / Slack
    participant Human as Approver
    participant Ext as Slack API

    Exec->>Ledger: Build canonical parameter digest & redacted preview
    Exec->>Appr: Persist PENDING approval (destination: slack:#weekly-ops)
    Appr->>DB: Save approval record
    Appr->>Bus: Emit TASK_WAITING_FOR_APPROVAL
    Note over Exec: Releases concurrency permit while waiting
    Human->>Appr: Inspect preview & send APPROVE (with approvalId)
    Appr->>DB: Verify ID, expiry & exact parameter digest; record decision
    Appr-->>Exec: Unblock waiter channel
    Exec->>Ledger: Begin action effect (idempotency key: act-sha256...)
    Ledger->>DB: Insert PENDING effect row
    Exec->>Ext: Dispatch Slack POST message
    alt Clear success
        Ext-->>Exec: 200 OK (message receipt)
        Exec->>Ledger: Mark SUCCEEDED
    else Timeout / connection drop AFTER sending bytes
        Ext--xExec: Network timeout
        Exec->>Ledger: Mark UNCERTAIN (do NOT retry)
        Exec->>Bus: Emit ACTION_UNCERTAIN (halts stage)
        Human->>Ledger: Check Slack manually & POST resolve (applied / not_applied)
        Ledger->>DB: Record RESOLVED decision & emit ACTION_RESOLVED
    end
```

### Alternative Paths
- **Rejection:** Approver clicks Reject (or CLI receives anything other than `y` / EOF). The approval persists as rejected, Slack is called **0 times**, and the task fails cleanly without triggering retries.
- **Expiration:** If no decision arrives before the deadline timer expires, the approval expires and the task fails safely.
- **Parameter Tampering / Drift:** When waking up from wait, the engine recomputes the parameter digest; if anything changed since the approval was granted, execution aborts with an invalidated-approval error.
- **Clear "Not Applied" Failure:** If the external call failed *before* the remote service could execute it (e.g., DNS failure or connection refused), the ledger marks it `FAILED`, allowing a safe retry on the next attempt or resume.

---

## Flow 4 — Autonomous Goal Planning & Hierarchical Delegation

**Concrete Scenario:** An operator submits a high-level goal: *"Audit Q4 customer churn drivers from our knowledge corpus, summarize top 3 risks, and draft an executive memo"* with `usePlanner: true`, `maxTasks: 12`, `maxDepth: 3`, and `maxTokens: 20000`.

```mermaid
flowchart TD
    In["POST /goals (goal, failurePolicy, limits)"] --> Quota["Check run quota & daily token budget"]
    Quota --> Plan["Planner: LLM decomposes goal across published specialists (or capability match fallback)"]
    Plan --> Val["Validate plan: unique IDs, no self-delegation, published specialists, Kahn wave sort (cycle check, <= 64 tasks)"]
    Val -->|"Invalid / cycle / budget exceeded"| Fail["Reject / fail run"]
    Val -->|"Valid waves"| Persist["Persist parent goal run + GoalPlanSnapshot"]
    Persist --> Wave["For each wave sequentially: run steps in parallel goroutines"]
    Wave --> Handoff["Record handoff BEFORE dispatch; pass prior wave outputs to child step"]
    Handoff --> StepOut{"Step outcome?"}
    StepOut -->|"Success"| UpdateH["Update handoff COMPLETED; collect output"]
    StepOut -->|"Failure"| FailH["Update handoff FAILED; block downstream dependents"]
    StepOut -->|"RequiresApproval"| ApprH["Emit TASK_WAITING_FOR_APPROVAL; block downstream dependents (no auto-resume yet)"]
    UpdateH & FailH & ApprH --> Final["Merge results & finalize parent run + coordinator artifact"]
```

### Important Behavior & Known Caveats
- **Concurrency:** Waves run sequentially, while specialist steps *inside* a wave run in parallel, each drawing from one shared in-memory goal token budget (plus durable workspace reservations).
- **Failure & Cancellation:** Under `FAIL_FAST`, a failed child cancels remaining work and marks the parent `FAILED`. Under `CONTINUE_ON_FAILURE`, unrelated specialists finish while dependents of failed steps are blocked. Canceling the goal cancels all active specialist contexts and marks unfinished handoffs canceled.
- **Current Architectural Caveat:** If a planned step carries `RequiresApproval`, the coordinator emits an approval event and blocks downstream steps, **but has no continuation loop to resume after approval**—and if no specialist succeeded and no hard error occurred (`pendingApprovals > 0 && successCount == 0 && firstErr == nil`), the parent run currently finalizes as `COMPLETED` with pending approvals recorded in its artifact.
- **Resuming Goals:** Goal runs cannot be resumed through the ordinary workflow resume endpoint.

---

## Flow 5 — Governed Tool & External MCP Server Invocation

There are **two related flows**: registering/discovering tools on an external MCP server, and an agent invoking tools during execution.

### 5A. External MCP Server Discovery (Admin/Operator)
1. Workspace **owner** registers an external MCP server (`PUT /api/v1/mcp/servers/{id}`) specifying transport (`http`, `streamable_http`, `sse`, or `stdio`), endpoint or allowlisted command, environment allowlist, optional credential ID, and read-only tool overrides.
2. Owner or operator triggers discovery (`POST /api/v1/mcp/servers/{id}/tools`).
3. The server opens a short-lived MCP client connection, negotiates protocol version, fetches `tools/list`, validates tool names (max 128 tools), sanitizes JSON schemas (max depth 8, 64 properties, strips dangerous keys like `__proto__`), classifies each tool as read-only or side-effecting (from annotations, allowlist, or default), and returns the sanitized catalog.

### 5B. Model-Directed Tool-Calling Loop During a Task
1. The **Agent Runner** sends the conversation plus allowed tool definitions to the model provider (currently fully mapped only for OpenAI among the four native adapters).
2. If the model replies with tool call requests instead of final text, the loop runs up to **5 rounds**, re-checking credential validity on every round.
3. For **declarative HTTP tools**, the invoker checks the default-deny tool policy, agent allowlist, input schema, path escaping, host allowlist, and origin+revision-bound credential. If the call is model-directed *and* mutating/side-effecting, it pauses for human approval tied to the tool's action revision (releasing concurrency permits while waiting) and re-checks the revision immediately before sending the HTTP request.
4. For **MCP tools bound in production**, note a current gap: the helper that marks a context as write-approved is only invoked in tests today, so side-effecting MCP tools fail closed with an approval-blocked error unless explicitly authorized externally.
5. Tool results are serialized (truncated safely at 16 KiB—note raw byte slicing can split multibyte JSON), appended back into the message list, and the loop continues until the model produces final text or hits the 5-round limit.

---

## Flow 6 — Published End-User App Execution

**Concrete Scenario:** A builder publishes an internal HR Q&A workflow as app slug `hr-helper` (mode: `chat`, `allowArtifacts: true`, `allowFiles: false`) and hands an end user the URL `/apps/hr-helper` plus a one-time access token `app_...`.

```mermaid
sequenceDiagram
    participant EU as End User Browser
    participant Edge as Request Handler
    participant DB as Database
    participant Exec as Stage Executor

    EU->>Edge: GET /api/v1/apps/hr-helper (Bearer app_...)
    Edge->>DB: Constant-time match token digest; load active release metadata
    Edge-->>EU: App UI schema (form/chat/report) — no prompts or credentials
    EU->>Edge: POST /api/v1/apps/hr-helper/runs (user question)
    Edge->>DB: Atomically verify token digest, active release & pinned connection bindings; create run from PINNED template snapshot
    Edge-->>EU: 202 Accepted (runId)
    Exec->>Exec: Run workflow from pinned snapshot (immune to later PUT /workflows edits)
    loop Every 1.5s while active
        EU->>Edge: GET /api/v1/apps/hr-helper/runs/{runId} (Bearer app_...)
        Edge-->>EU: Status + allowlisted/redacted output only
    end
    EU->>Edge: Download allowed artifact
    Edge->>DB: Verify run belongs to slug, allowArtifacts=true & output allowlist
    Edge-->>EU: Sandboxed download (nosniff + CSP sandbox)
```

### Alternative Paths
- **Workflow Edited Later:** Modifying the underlying operator workflow has **zero effect** on `hr-helper` because execution uses the pinned template release snapshot.
- **Token Used on Operator Routes:** Any attempt to pass an `app_*` token to `/api/v1/session` or operator APIs returns `403 Forbidden`.
- **Revocation or Rotation:** Revoking the app or rotating its token immediately invalidates further calls (`401`/`403`).
- **Disallowed Files:** With `allowFiles: false`, any file download attempt returns `403`.

---

## Flow 7 — Recurring Scheduled Execution

**Concrete Scenario:** An operator creates a schedule running `daily-inbox-digest` every weekday at `08:30 America/New_York` with catch-up policy `latest-only` (or `catch-up-all`).

```mermaid
flowchart LR
    Tick["Scheduler 15s Clock Tick"] --> Load["Fetch due active schedules"]
    Load --> Guard["Acquire per-schedule lock + workflow serialization (max 4 concurrent scheduled workflows, fair rotation)"]
    Guard --> DST["Compute due slots (DST-safe: skip spring-forward gaps, emit fall-back hour once, cap 24 catch-up slots)"]
    DST --> Dedup["Generate deterministic run ID: sched-sha256(scheduleId, createdAt, slot)"]
    Dedup --> Admit["Atomic CreateRun: re-verify schedule updated_at & enrolled actor live RBAC + insert ScheduleDelivery"]
    Admit -->|"Already delivered"| Skip["Skip duplicate silently"]
    Admit -->|"New run"| Exec["Dispatch to Stage Executor; update IMAP poll cursor on commit if applicable"]
```

### Alternative Paths
- **Server Downtime:** When the server restarts after being down for 3 hours, `computeDueSlots` computes missed slots (capped at 24 per pass) and either runs all missed slots, skips slots older than the 1-minute grace window, or runs only the latest missed slot according to policy.
- **Enrolled Actor Revoked:** If the member who owns the schedule was deleted or downgraded below `operator`, atomic admission rejects the run before execution begins.
- **Manual Trigger:** Clicking "Trigger Now" runs the same admission path immediately outside the cron window.

---

## Flow 8 — Inbound Event Triggers & Chat/Voice Webhooks

**Concrete Scenario:** A Slack user clicks an **Approve** button on a notification, or an external webhook posts an event to `/api/v1/triggers/{id}/events`, or a telephony bridge posts a `call.turn` event to `/api/v1/channels/voice/webhook`.

```mermaid
sequenceDiagram
    participant Ext as Slack / Discord / WhatsApp / Voice / Webhook Sender
    participant Edge as Request Handler
    participant Vault as Cryptographic Vault
    participant DB as Database
    participant Core as Approval / Executor / Goal Coordinator

    Ext->>Edge: Signed HTTP POST (body capped at 256 KiB)
    Edge->>Vault: Fetch scoped signing secret / public key
    Edge->>Edge: Verify HMAC-SHA256 / Ed25519 signature + timestamp skew (±5 min)
    Edge->>DB: Resolve channel identity / trigger enrollment & verify live RBAC BEFORE dedupe
    alt Invalid signature, unmapped user, wrong role, or outside allowlist
        Edge-->>Ext: 401 / 403 (delivery NOT recorded)
    else Authorized
        Edge->>DB: Atomically claim delivery deduplication key + create run (or execute action)
        Edge->>Core: Route command (status / approve / reject / trigger run / voice goal)
        Core-->>Edge: Accepted / response payload
        Edge-->>Ext: Fast ack (200 / 202 / ephemeral interaction response)
    end
```

### Notable Variations
- **Slack / Discord / WhatsApp Commands:** Verify platform signature (`v0:` HMAC for Slack/Voice, Ed25519 for Discord, `X-Hub-Signature-256` for WhatsApp), verify allowlists (channels, guilds, phone numbers), check live RBAC *before* recording delivery dedupe (so an unauthorized replay never blocks a later legitimate retry), then handle `status`, `approve`, or `reject`.
- **Voice Call Lifecycle:** `call.start` checks caller consent (entering `consent_required` if missing); `call.turn` detects escalation phrases (handing off to a human immediately) or launches a deterministic `voice-<sha256>` goal run, re-checking session/consent/role *after* registering cancellation handles to close a race with concurrent hangup; empty transcripts or goal failures escalate automatically to handoff.
- **Dry-Run Trigger Test:** Operators can test trigger rules via a safe `test` endpoint (64 KiB cap) that runs 5 validation checks (secret presence, redaction preview, event filter match, subscription expiry, enrollment) without launching a run.

---

## Flow 9 — External Leased Worker Execution

**Concrete Scenario:** A workflow runs a `sandbox.run` task targeting an external sandbox worker registered by the workspace owner with key `wrk-...`.

1. **Enqueue:** The engine strips sensitive keys (`dep_outputs`, `vault`, `credential`, `secret`, `token`, `password`, `cookie`, `private_key`) and redacts strings from the task input, then writes a durable `QUEUED` assignment into the **Database** (with deterministic ID where supported for reconciliation).
2. **Claim:** The external worker machine polls `POST /api/v1/worker/claim` using its worker-only key. Inside a transaction, the **Database** locks the worker row, expires overdue items, picks one matching unlocked assignment using `skip locked`, increments the assignment's **lease epoch**, sets a deadline, and returns the payload (`204 No Content` if idle).
3. **Wait & Execute:** Meanwhile, the orchestrator polls the assignment status every `25ms` while waiting up to the task/worker minimum timeout.
4. **Submit Result:** The worker posts its bounded output to `POST /api/v1/worker/assignments/{id}/result`. The store accepts it **only if** the worker ID matches, the lease epoch matches, the worker is not revoked, the deadline has not passed, and the output fits within size limits (`413` if too large).
5. **Cancellation / Timeout Race:** If the orchestrator times out or cancels, it marks the assignment canceled *while checking whether the worker just finished concurrently*—ensuring a completed result isn't erroneously discarded or double-run. Late submissions carrying an old lease epoch are rejected.

---

## Flow 10 — Knowledge Ingestion & ACL-Filtered Hybrid Search

**Concrete Scenario:** A builder uploads an internal policy document restricted to `allowedRoles: ["operator"]`, and later an agent queries *"How do I revoke an API key?"*

- **Ingestion Path:** Text/rows/files are split into chunks (900 chars for text, 20 rows per batch for tables), secrets are scrubbed, and `narrowKnowledgePolicy` guarantees derived chunks never widen `allowedMembers`, `allowedRoles`, or change parent `connectorId`. If an embedding provider is configured, privacy ceilings are checked (`local_only` blocks cloud endpoints), sensitive text/PII is redacted for non-local providers, and vectors are requested. *(Note: if embedding fails or returns mismatched length, ingestion silently degrades to BM25-only without raising an error; auto-indexed document/OCR/video outputs currently skip embeddings altogether.)*
- **Search Path:** The caller's live role is resolved from the **Database**. Inside a `RepeatableRead` snapshot, the store verifies each candidate document's **provenance chain** recursively (up to depth 32—rejecting legacy unverified rows, revoked connectors, or deleted parent files), filters strictly to authorized chunks, and streams them in pages of 128. The query is scored via BM25 (`k1=1.2, b=0.75`); if the embedding provider returned a query vector matching stored chunk vector dimensions, scores blend as `0.6 × normalized_BM25 + 0.4 × max(0, cosine)`. Otherwise, pure BM25 rankings return. If zero authorized hits match, the API explicitly returns `evidence: false`.
- **Prompt Injection Boundary:** Retrieved passages are wrapped inside `<untrusted_data>` fences with source citations before reaching the model.

---

## Flow 11 — Decision Classification & Fixture Evaluation

- **Direct Classify (`decision.classify` / `POST /api/v1/decisions/classify`):** Input payload and allowed closed-set choices (`bool` or `enum`) enter the engine. If an external non-generative **HTTP Decision Backend** is configured, the engine validates its URL/host allowlist, enforces `local_only` privacy ceilings, strips internal keys, redacts PII for non-local backends, and sends the request with no redirects when credentialed. Invalid responses follow configured policy (`abstain`, `review`, or fail); optional LLM fallback is blocked on privacy violations. When multi-reviewer consensus is configured, disagreement follows `OnDisagree` (`abstain`/`review`/fail), preserving the primary privacy ceiling.
- **Fixture Evaluation (`decision.evaluate`):** Runs up to 200 labeled test items through the same classifier pipeline and records overall accuracy and decided accuracy (excluding abstentions) as a `DECISION_RECORDED` event.

---

## Flow 12 — Model Connection Verification & Routing Preview

- **Verification (`POST /api/v1/models/connections/{id}/verify`):** Owner triggers a live probe calling the provider's model-list endpoint using vault-resolved credentials. Unsupported account types fail denied; HTTP `401`/`403` update the connection's entitlement status to denied and redact error messages before returning `403`.
- **Routing Preview (`POST /api/v1/models/route`):** Simulates the **Model Pool** filter stack without calling a model: drops disabled connections, denied entitlements, connections violating `local_only` privacy ceilings, missing capabilities (auto-adding `vision` if images are present), exceeded latency/cost caps, and connections in their 30-second outage cooldown, then sorts survivors by preference (`cost`, `latency`, or `privacy`) and checks token-bucket availability.

---

## Flow 13 — Authentication, Browser Sessions, SSO & Member Revocation

- **API Key → Browser Session:** Browser submits API key to `POST /api/v1/session` (must pass same-origin check; app keys rejected with `403`). Server hashes key, verifies via constant-time compare, requires member kind `user`, and sets an `HttpOnly`, `SameSite=Strict`, 12-hour HMAC-signed session cookie paired with a CSRF token. Future state-changing cookie requests must pass both same-origin check *and* matching `X-CSRF-Token`. Sign-out clears the browser cookie (no server-side revocation list; server restarts rotate the ephemeral signing key and invalidate all cookies).
- **OIDC SSO Login:** Clicking SSO hits `/api/v1/sso/start` → server generates PKCE verifier/challenge (S256), HMAC nonce, and signed 5-minute cookie (max 1,024 pending attempts → `429`) → redirects to HTTPS identity provider → `/api/v1/sso/callback` exchanges code, verifies RS256/JWKS ID token (audience, issuer, expiry, nonce), computes `sha256(issuer + "\x00" + subject)`, looks up pre-enrolled member (never matches by email; unmapped subjects get `403`), and issues the session cookie.
- **Member Deletion / Revocation:** Owner calls `DELETE /api/v1/members/{id}` → deletes record from the **Database** and immediately closes all open WebSocket connections belonging to that member. *(Role downgrades without deletion do not drop already-open sockets.)*

---

## Flow 14 — Server Startup, Crash Recovery & Graceful Shutdown

```mermaid
flowchart LR
    Boot["Boot"] --> Cfg["Load & validate config + manifest"]
    Cfg --> Port["Bind TCP listener"]
    Port --> Open["Open DB, migrate (<= 45), bind schema ID"]
    Open --> Lock["Acquire advisory lock & bump owner_epoch"]
    Lock --> Rec["Prune expired files/voice + InterruptRuns"]
    Rec --> Wire["Wire bus, engine, vault, SSO, API, scheduler & supervisor"]
    Wire --> Prep["Phase 1: PrepareQueued across ALL workspaces"]
    Prep --> Start["Phase 2: Launch ordinary QUEUED runs, schedulers & supervisors"]
    Start --> Live["Accept traffic (/api/v1/ready -> 200)"]
    Live -.->|"SIGINT / SIGTERM"| Stop["Cancel s.ctx (503 + close WS), stop loops, drain HTTP (30s) & event bus, release lock, close DB"]
```

**Crash Recovery Outcomes at Startup:**
- Previously `RUNNING` run → marked `INTERRUPTED`, pending approvals expire, `PENDING` side effects become `UNCERTAIN`, non-retained budget holds release, leased worker assignments cancel (PostgreSQL). Completed task outputs stay intact for explicit resume.
- Previously `QUEUED` ordinary workflow → automatically prepared and resumed from its immutable snapshot after two-phase activation.
- Previously `QUEUED` coordinated goal or unowned app run → marked `INTERRUPTED` (and delegated handoffs canceled) rather than resuming blindly.

---

## Flow 15 — Background Supervisor Maintenance Sweep

Every `30` seconds, the **Supervisor** runs three lightweight housekeeping checks inside the server process:
1. Deletes expired versioned binary files whose retention window elapsed.
2. Prunes expired voice session records and transcripts.
3. Queries for workflows/runs overdue beyond their expected deadline (with a 5-second grace margin), records a `stuck_run` operational alert, and cancels them cleanly so hung jobs cannot occupy workflow admission slots forever.

---

## Flow 16 — Live Event Streaming & Overflow Recovery

1. Browser opens `GET /api/v1/ws` (authenticated via same-origin session cookie; worker/trigger/app keys blocked). Origin is checked, member identity is re-verified immediately after registration (closing a revocation race), and a `256`-event buffered channel subscribes to 23 lifecycle event types (omitting `WorkflowInterrupted`).
2. Heartbeat pings run every `25s` (re-checking cookie expiry on cookie auth, `60s` read deadline, `5s` write deadline).
3. **Slow Consumer Overflow:** If a burst fills the 256-slot buffer, the hub does **not** block workflow execution—it increments the dropped-delivery counter and **disconnects** that slow client.
4. **Cursor Recovery:** On reconnect (or on its 5-second fallback poll), the UI calls `GET /api/v1/events?cursor=<last-seen>` (or `cursor=latest` initially). The **Database** returns commit-ordered events serialized by an advisory lock inside a `RepeatableRead` snapshot. If the cursor predates a store reset, the response flags `reset: true` so the client replaces its local list cleanly.

---

## Flow 17 — Headless Command-Line Operations

- **`orch [-auto-approve] <workflow.yaml|json>`:** Strictly parses YAML/JSON (1 MiB cap, unknown fields rejected), validates DAG, runs locally in volatile memory with an in-process supervisor and interactive terminal approval prompts (or auto-approve flag), prints task outputs and estimated token cost on exit.
- **`orch lint [-json]` / `orch scaffold`:** Fully offline validation, stage plan dump, and template file generation.
- **`orch trace` / `orch replay <run-id>`:** Paginates the remote server's trace endpoint with a strict no-redirect HTTP client; `replay` requires a terminal run status (`COMPLETED`/`FAILED`/`CANCELED`/`INTERRUPTED`) and exports the stored definition, results, analytics, and events as JSON **without calling any AI provider**.
- **`orch template validate|export|import|instantiate`:** Validates local template bundles offline or calls template APIs with API-key Bearer auth.

---

## Flow-Reconstruction Exercises

Test your mastery by tracing these four fresh scenarios verbally or on paper *without* consulting the earlier sections:

1. **The Mid-Flight Network Timeout on an Email Step:** A scheduled workflow pulls a daily report from Google Sheets, asks an LLM to summarize it, and invokes `smtp.send` after human approval. The TCP connection drops 3 seconds after sending the email body. Trace every state change across the **Scheduler**, **Approval Manager**, **Side-Effect Ledger**, **Stage Executor**, **Event Bus**, and **Approver**. Why does the system *not* automatically retry, and what happens when the operator later resolves it?
2. **The Double-Click CI Pipeline During a Server Restart:** A CI job fires `POST /workflows/deploy-check/execute` with `Idempotency-Key: build-884`, times out before reading the `202` response, and retries 2 seconds later—while the orchestrator crashes and restarts right after admitting the run. Trace what happens on retry, what happens to the `QUEUED` run on boot, and how the outcome differs if the run had already transitioned to `RUNNING` before the crash.
3. **The Unauthorized Slack Button Replay:** An attacker captures a valid signed Slack approval payload from 10 minutes ago and replays it; separately, a valid fresh signed Slack click arrives from a team member whose role is `reader`. Trace the exact order of checks at the **Request Handler**, **Vault**, and **Database**, explaining why neither request succeeds and why delivery deduplication must *not* run before authorization.
4. **The Overwhelmed Dashboard During a 1,200-Event Burst:** An operator has two browser tabs open on a slow laptop while a 100-task workflow emits 1,200 events in 2 seconds. Trace what happens to the **Stage Executor**, the **Event Bus**, the **Live Stream Hub**, the slow browser tab, and how the dashboard recovers the exact missing events without losing a single record.
