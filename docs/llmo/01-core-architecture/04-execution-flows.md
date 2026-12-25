# Phase 4: End-to-End Execution Flows of the Large Language Model Orchestrator

> **Core Architecture** (4/10) · [Home](../README.md) · ← [System Architecture](03-system-architecture.md) · [Algorithms & Mechanisms](05-algorithms-and-mechanisms.md) →

## Current implementation reference

Use the current call traces for OAuth consent, accepted webhook runs, worker claims, knowledge search and app downloads. The original flow diagrams explain the DAG and browser event path. [Checkpoint and reading order](../README.md).


## Real files and current foundation reference

F05 adds versioned binary files, workspace-bound handles, upload/download APIs, immutable revisions, expiry and revocation. The compiled file.create, file.read and file.write workers pass handles between tasks and runs. See [01-foundations-phase-f.md](../02-enterprise-platform/01-foundations-phase-f.md) for the full current contracts, call traces, limits and verification evidence. Earlier descriptions of JSON task outputs still apply to those existing artifacts.


 
## Durable execution admission and recovery

F04 preserves QUEUED admissions across a process crash. After the listener binds and all workspaces initialize, the owning runtime loads their immutable definitions and inherited artifacts and starts them once. Previously RUNNING work becomes INTERRUPTED. Committed task results remain available, and incomplete or uncertain work requires explicit continuation subject to the F06 effect ledger and reconciliation rules. Migration 18 stores owner_epoch. Database execution writes compare the active generation while holding a shared row lock, so results from an old runtime cannot commit after ownership transfer.

Overlap defaults to reject. WORKFLOW_OVERLAP_JSON in a self-hosted deployment or workflowOverlap in a shared workspace manifest can select queue for individual workflow IDs. Queued executions wait FIFO. Admission is capped at 64 reservations per workspace and eight waiting runs per workflow. Definition edits retain exclusive admission. Waiting runs can be canceled before they start. Graceful shutdown cancels admitted work. Forced process loss leaves unclaimed work available for startup recovery. Each tenant has an independent task limiter. F08 adds remote worker claims and result leases.



## Persistent identity and vault records

Migrations 15, 16 and 17 add workspace binding, workspace_members and credentials. Member records store hashed built-in keys and, for SSO, a digest of issuer and subject. SSO sessions resolve the current membership record on every request. Credential records contain encrypted grant data with authenticated workspace and credential ID binding. Their encryption key is external to PostgreSQL and must survive restart. Workflow/run definitions contain credential references and initiating member IDs, without decrypted keys. Same logical workflow IDs may exist in distinct workspace schemas.


## Workspace access (F02)

Settings calls /api/v1/members using the signed session and CSRF header. Creation returns a one-time key. PUT updates a role and DELETE revokes the member and closes live sockets. The next request with a revoked cookie or key fails authentication.

## Workspace ownership (F01)

At startup, config.Load resolves WORKSPACE_ID. OpenWorkspace resolves the active PostgreSQL schema, applies migrations, and verifies workspace_binding. An owner mismatch aborts startup before executor ownership or reconciliation. NewMemoryWorkspace gives a development instance a separate set of maps.

This guide traces **how the Large Language Model (LLM) Orchestrator executes every significant operation at runtime**. Assuming only general programming literacy and basic familiarity with the structural overview in [03-system-architecture.md](03-system-architecture.md), every flow here is described strictly through **component responsibilities, handoffs, data transformations, concurrency models, state transitions, and failure paths**—without referencing source files, internal function signatures, class names, or database column code.

---

## Quick Orientation: Execution Timing & Roles

Twelve collaborating architectural components drive all runtime behavior:

- **Caller Clients:** Web Browser **Single-Page Application (SPA)**—an interactive **User Interface (UI)** running inside the operator's browser—terminal **Command-Line Interface (CLI)** runner/inspector, and external automated scripts or **Continuous Integration (CI)** pipelines.
- **Request Gateway:** Network **Application Programming Interface (API)** boundary enforcing **Hypertext Transfer Protocol (HTTP)** / **HTTP Secure (HTTPS)** payload limits, access control, browser session safety, and **Representational State Transfer (REST)** routing.
- **Text Compiler & Graph Validator:** Parses **YAML Ain't Markup Language (YAML)** and **JavaScript Object Notation (JSON)** definitions, checks dependency integrity and loop-freeness, and plans parallel waves via **Topological Sorting**.
- **Admission Controller:** Coordinates exclusive per-workflow execution locks, creates frozen definition snapshots, and prepares child runs during recovery.
- **Execution Engine:** Drives stage waves sequentially while scheduling wave tasks concurrently, evaluating branch/join rules, sequential loops, retry budgets, fallback routing, and capacity limits.
- **Approval Coordinator:** Manages human-in-the-loop pause state, persistent approval records, and wake-up notifications without consuming scarce model execution capacity.
- **Prompt Assembler & Result Processor:** Measures conservative prompt byte budgets, injects upstream outputs into prompt placeholders, emits token telemetry, and extracts structured results.
- **Provider Gateway & Catalog Cache:** Translates vendor-neutral prompts into native HTTPS requests for OpenAI, Anthropic, Google Gemini, and Groq, classifies provider errors, and caches available model catalogs.
- **Storage Engine:** Provides transactional **Atomicity, Consistency, Isolation, Durability (ACID)** relational persistence (via PostgreSQL) or volatile mutex-guarded **Random-Access Memory (RAM)** snapshots.
- **Async Event Bus, Audit Logger & WebSocket Streamer:** Decouples durable storage commits from best-effort live notifications, structured console logs, and run analytics.
- **Watchdog Supervisor:** Periodically cancels overdue runs exceeding workflow deadlines.

Three overarching principles govern timing across every flow:
1. **Validation & Admission Are Synchronous:** Incoming writes validate structure and persist queued snapshots before acknowledging the caller.
2. **Graph Execution Is Asynchronous:** Long-running multi-stage workflows execute in background lightweight worker units (**goroutines**) after immediate acceptance.
3. **Observability Commits Before Broadcasting:** Storage saves state transitions and ordered audit logs atomically *first*, and only afterward publishes copies onto an asynchronous broadcast hub.

---

## Part I: User-Initiated Operations

### Operation 1: Authenticating a Browser Operator Session

#### Trigger, Incoming Data & Initial Receiver
Triggered automatically when an operator opens the web browser studio (initial status probe) or submits the login form while server authentication is active. Incoming inputs include an optional existing signed browser cookie, an exact **Origin** header naming the browser's protocol scheme and host, and (during login) a JSON body holding the administrator access key. The **Request Gateway** receives the request directly on unauthenticated session-bootstrap routes.

#### Realistic Concrete Scenario
An operations engineer opens the browser studio at `https://orch.example.com` after an overnight server upgrade restarted the backend process (wiping the previous random signing secret).
- **Initial Session Check Output (`200 OK`, non-cacheable):** `{ "authenticated": false, "csrfToken": "" }`, causing the browser to present the sign-in screen.
- **Sign-In Input (`POST`):** `{ "apiKey": "admin-prod-key-841..." }` accompanied by `Origin: https://orch.example.com`.
- **Sign-In Output (`200 OK`):** `Set-Cookie` header issuing an `HttpOnly`, `SameSite=Strict`, `Secure` session cookie valid for 12 hours, alongside JSON `{ "authenticated": true, "csrfToken": "k9P3m..." }`.

```mermaid
sequenceDiagram
    autonumber
    actor Operator as Web Operator
    participant UI as Browser SPA
    participant GW as Request Gateway
    participant Auth as Security Verifier

    Operator->>UI: Open Browser Studio
    UI->>GW: Check Current Session (auto-sends existing cookie if present)
    GW->>Auth: Check HMAC signature & expiration against current process secret
    Auth-->>GW: Missing, expired, or invalid signature
    GW-->>UI: 200 OK (authenticated: false, no-store caching)
    UI-->>Operator: Display Access Key Prompt

    Operator->>UI: Submit Access Key
    UI->>GW: Submit Login Payload + Origin Header
    GW->>Auth: Enforce Same-Origin Match (respecting proxy TLS scheme header)
    GW->>Auth: Hash submitted & configured keys (SHA-256) and compare in constant time
    Auth-->>GW: Valid Administrator Key
    GW->>Auth: Generate random anti-forgery token + stamp (token, expiry) with HMAC
    GW-->>UI: 200 OK + Set HttpOnly SameSite=Strict Cookie + Anti-Forgery Token
    UI->>UI: Keep anti-forgery token strictly in JS memory; discard raw API key input
```

#### Step-by-Step Responsibilities, Exchanges, Decisions & State Changes
1. **Validation & Preparation:** During login, the Request Gateway caps the body at 1 **mebibyte** (1,048,576 bytes) and rejects unknown JSON fields. If the server runs with authentication disabled (no administrator key configured), both status probe and login immediately return authenticated without issuing cookies.
2. **Origin Enforcement:** The Security Verifier parses the browser's `Origin` header (scheme and host, honoring forwarded **Transport Layer Security (TLS)** scheme metadata behind reverse proxies) and requires an exact host/scheme match with zero extra path or query string.
3. **Cryptographic Verification & Stateless Cookie Minting:** The verifier hashes both keys with **Secure Hash Algorithm 256-bit (SHA-256)** and compares digests in constant **Central Processing Unit (CPU)** time so timing differences cannot reveal secret bytes. Upon matching, it generates a random **Cross-Site Request Forgery (CSRF)** token, appends a 12-hour expiration timestamp, and signs the payload with a **Hash-based Message Authentication Code (HMAC)** using the server's ephemeral random secret.
4. **Concurrency & Storage State:** The entire exchange executes synchronously in one HTTP cycle. No database writes or background tasks occur; session validity lives inside the signed browser cookie plus the browser's in-memory CSRF header.

#### Completion, Result Delivery & Failure / Alternative Paths
- **Delivery:** The browser SPA attaches the CSRF token as a custom header on future write requests while the browser attaches the `HttpOnly` cookie automatically (hidden from JavaScript scripts).
- **Foreign Origin (`403 Forbidden`):** Cross-site login attempts fail before verifying credentials.
- **Bad Access Key (`401 Unauthorized`):** Hash mismatch fails cleanly without setting any cookie.
- **Mid-Session Expiry or Server Restart:** After 12 hours—or immediately after a server reboot regenerates the ephemeral HMAC key—the next protected API request fails with `401 Unauthorized`, signaling the SPA to clear its in-memory token and re-prompt cleanly.

---

### Operation 2: Authoring, Updating, Deleting & Previewing Workflows

#### Trigger, Incoming Data & Initial Receiver
Triggered when a user creates, replaces, deletes, or previews the parallel stage plan of a workflow blueprint in the visual studio, submits REST JSON mutations, or runs local workflow linting in the terminal CLI. Inputs include a workflow identifier, name, description, optional workflow failure policy, optional workflow deadline (up to 24 hours), and an ordered/linked array of task definitions (prompts, optional system instructions, provider/model selectors, dependencies, conditional branch predicates, merge join rules, bounded iteration configs, up to 2 inline images, retry counts, and task deadlines). Server requests arrive at the **Request Gateway**; local linting enters the **Text Compiler & Graph Validator**.

#### Realistic Concrete Scenario
An engineer creates a 4-task *Customer Incident Triage* blueprint:
- **Sample Input Workflow Payload:**
  ```json
  {
    "id": "wf-incident-triage",
    "name": "Incident Triage",
    "failurePolicy": "continue-on-failure",
    "tasks": [
      { "id": "classify", "name": "Classify Severity", "provider": "groq", "model": "llama-3.3-70b-versatile", "input": { "prompt": "Return JSON with field severity." } },
      { "id": "apology", "name": "Draft Apology", "provider": "openai", "model": "gpt-4o", "dependencies": ["classify"], "condition": { "sourceTask": "classify", "field": "severity", "equals": "critical" } },
      { "id": "review", "name": "Manager Review", "provider": "openai", "model": "gpt-4o", "dependencies": ["classify"], "requiresApproval": true },
      { "id": "brief", "name": "Final Summary", "provider": "anthropic", "model": "claude-sonnet-4-20250514", "dependencies": ["apology", "review"], "join": "any" }
    ]
  }
  ```
- **Create Output (`201 Created`):** Stored workflow record (`status: "pending"`, `taskCount: 4`).
- **Stage Plan Preview Output (`200 OK`):** Ordered waves `[Wave 0: classify], [Wave 1: apology, review], [Wave 2: brief]` plus graph node/edge coordinates.

```mermaid
flowchart LR
    Caller["Operator / Script / CLI"] -->|"Create, Replace, Delete, or Preview Request"| GW["Request Gateway (1 MiB Limit + Strict Decode)"]
    GW -->|"Build Graph & Synthesize Agents"| Val["Graph Validator (Bounds, Refs, Image Checks & 3-State DFS Cycle Check)"]
    Val -->|"Invalid Structure or Cycle"| Rej400["Return 400 Bad Request"]
    Val -->|"Valid DAG"| Action{"Operation Kind?"}
    Action -->|"Preview Plan Only"| Planner["Topological Stage Planner (Kahn Waves)"]
    Planner --> OutPlan["Return 200 OK Stage Waves (No DB Write)"]
    Action -->|"Create New"| DBCreate["Storage Engine: Atomic Create Workflow + Agents + Tasks"]
    DBCreate -->|"Duplicate ID"| Rej409["Return 409 Conflict"]
    DBCreate -->|"Committed"| Out201["Return 201 Created"]
    Action -->|"Replace or Delete Existing"| AdmLock["Admission Controller: Acquire Exclusive Workflow Reservation"]
    AdmLock -->|"Held by Active Run / Other Writer"| Rej409B["Return 409 Conflict"]
    AdmLock -->|"Acquired"| DBMutate["Storage Engine: Atomic Replace or Delete Projection + Clear Legacy Artifacts"]
    DBMutate -->|"Committed"| Rel["Release Reservation"]
    Rel --> Out200["Return 200 OK"]
```

#### Step-by-Step Responsibilities, Exchanges, Decisions & State Changes
1. **Decoding & Normalization:** The Request Gateway enforces the 1-mebibyte payload limit, rejects unexpected fields, generates missing workflow or task identifiers, and synthesizes a deterministic task-agent record (hashed from `(workflow identifier, task identifier)`) whenever a task specifies both provider and model.
2. **Graph & Constraint Validation:** The **Graph Validator** verifies structural ceilings (at most 1,000 tasks, max 20 retries per task, max 24-hour workflow/task timeouts, protected runtime input keys blocked from templates), checks branch/join/loop rules (up to 100 items per looping task and 2,000 aggregate workflow work units), decodes and measures up to 2 inline **Portable Network Graphics (PNG)** or **Joint Photographic Experts Group (JPEG)** images per task (at most 256 **kibibytes**—units of 1,024 bytes—and 1–1,024 pixels per side), ensures every dependency exists with zero self-links, and proves loop-freeness via linear-time three-state **Depth-First Search (DFS)** forming a valid **Directed Acyclic Graph (DAG)**. *(Draft authoring intentionally tolerates missing provider/model pairs so incomplete graphs can be saved mid-edit.)*
3. **Exclusive Locking on Edits & Deletions:** On update or deletion, the Gateway requests an exclusive **workflow reservation** from the **Admission Controller**, preventing edits from colliding with an actively running workflow or another simultaneous update.
4. **Sequential Persistence & State Changes:** All blueprint mutations happen synchronously. The **Storage Engine** updates editable blueprint projection tables atomically inside a single database transaction (clearing legacy temporary artifacts on blueprint replacement), leaving immutable historical execution runs completely untouched. Plan preview executes topological sorting in memory without touching storage.

#### Completion, Result Delivery & Failure / Alternative Paths
- **Delivery:** Returns HTTP `201 Created`, `200 OK` updated metadata, deleted acknowledgment, or deterministic stage plan JSON.
- **Active Run Conflict (`409 Conflict`):** Trying to overwrite or delete a workflow whose reservation is currently held by an active run aborts cleanly without mutating anything.
- **Duplicate Create (`409 Conflict`) / Unknown Target (`404 Not Found`):** Creating an already-used identifier or replacing/deleting a missing workflow translates storage errors into precise HTTP status responses.
- **Validation Rejection (`400 Bad Request`):** Cyclic dependencies, dangling task prerequisites, oversized images, or unknown JSON keys fail upfront before touching storage.

---

### Operation 3: Triggering a Workflow Run (Manual Launch, Scoped CI Trigger & Idempotency)

#### Trigger, Incoming Data & Initial Receiver
Triggered when a human clicks **Run**, an admin script submits execution, or a **Continuous Integration (CI)** job posts an execution trigger carrying a scoped credential and a mandatory `Idempotency-Key` header (1–128 non-whitespace characters). Handled synchronously through admission by the **Request Gateway**, **Admission Controller**, and **Storage Engine**, then handed off asynchronously to the **Execution Engine**.

#### Realistic Concrete Scenario
A CI runner invokes `wf-incident-triage` using workflow-scoped token `ci-triage-key...` and `Idempotency-Key: build-901`. Five seconds later, an upstream gateway times out waiting for the HTTP reply and retries the exact same request.
- **Response to Both Attempts (`202 Accepted` + `Location` header):**
  `{ "status": "executing", "workflowId": "wf-incident-triage", "runId": "run-3b8a1c...", "runStatus": "QUEUED" }`. Only a single run is persisted and executed.

```mermaid
sequenceDiagram
    autonumber
    actor Caller as Admin / UI / Scoped CI Runner
    participant GW as Request Gateway
    participant Scope as Scope & Idempotency Guard
    participant Adm as Admission Controller
    participant Val as Execution Validator
    participant Store as Storage Engine
    participant Engine as Background Execution Engine

    Caller->>GW: POST Start Execution (+ Auth + Optional Idempotency Header)
    GW->>Scope: Validate scoped CI route/workflow alignment + mandatory key if CI token
    Scope->>Scope: Derive deterministic run ID from SHA-256 of (operation, workflow, key)
    GW->>Store: Replay Lookup for existing run under derived identifier
    alt Matching Run Already Exists
        Store-->>GW: Existing Run Summary
        GW-->>Caller: 202 Accepted (returns existing run ID; skips execution!)
    else First Submission
        GW->>Adm: Request Exclusive Workflow Reservation (cap: 64 active server-wide)
        GW->>Store: Load blueprint tasks & clear legacy state for fresh execution
        GW->>Val: Verify >=1 task AND any set provider+model pair is valid/registered
        Val-->>GW: Executable
        GW->>Adm: Freeze Immutable Definition Snapshot (workflow, tasks, routing/task agents)
        Adm->>Store: Atomic Transaction: Insert Queued Run + Run Tasks + Snapshot
        Store-->>Adm: Committed Durably
        Adm->>Engine: Spawn Background Worker Holding Reservation Lease
        GW-->>Caller: 202 Accepted + Status Location Header
    end
```

#### Step-by-Step Responsibilities, Exchanges, Decisions & State Changes
1. **Trigger Scoping & Deterministic Replay Check:** Middleware blocks workflow-scoped CI credentials from calling any endpoint outside that single workflow's execute and status endpoints (`403 Forbidden`). Inside launch handling, the Gateway hashes `(operation domain, workflow identifier, caller idempotency key)` into a fixed run identifier (note scoping: an admin trigger vs. a scoped CI trigger use separate operation domains so keys cannot collide across trust boundaries). It immediately checks storage for an existing run summary; if present, it replays `202 Accepted` right away without acquiring concurrency slots!
2. **Exclusive Reservation & Execution-Readiness Check:** The Gateway borrows an exclusive **workflow reservation** (capped at 64 concurrent runs server-wide and rejected if server shutdown has begun). It reads stored blueprint records, resets baseline task fields to pending, and verifies execution readiness: at least one task present, no structural errors, and whenever a task configures either a provider or a model, both fields are paired and the provider is actively registered (tasks leaving both blank fall back to programmatic workers or configured agent routing during execution).
3. **Immutable Snapshotting & Pre-Acknowledge Commit:** The **Admission Controller** packages a frozen snapshot of the workflow definition, cleaned tasks, routing agents, and task-bound agents, committing a brand-new **queued** execution run alongside individual queued task records inside one atomic storage transaction—*strictly before* acknowledging the caller!
4. **Sequential -> Asynchronous Transition:** Admission validation and snapshot commit are synchronous; once committed, a background goroutine assumes ownership of the reservation and launches multi-stage DAG execution while `202 Accepted` returns immediately with a `Location` header (admin callers point to full run details; scoped CI keys point only to lightweight status polling).

#### Completion, Result Delivery & Failure / Alternative Paths
- **Delivery:** Caller receives immediate confirmation (`202 Accepted`) plus the generated run identifier and status address, then monitors asynchronously via live WebSocket pushes or status polling.
- **Scoped Cross-Workflow Probe Masked (`404 Not Found`):** If a scoped CI credential polls the status endpoint for a run belonging to a *different* workflow, the Gateway deliberately returns `404 Not Found` rather than `403 Forbidden` so callers cannot enumerate foreign run identifiers.
- **Incomplete Draft (`400 Bad Request`):** Missing model or unregistered provider aborts cleanly, releasing the workflow reservation before creating any run.
- **Server Busy / Shutting Down (`503`) or Non-Idempotent Collision (`409`):** If 64 workflows are already running or shutdown started, returns `503 Service Unavailable`. If a concurrent *non-idempotent* call hits an active reservation, returns `409 Conflict` (whereas an *idempotent race* re-checks storage replay after conflict and still succeeds cleanly with `202 Accepted`!).

---

### Operation 4: Deciding a Human Approval Gate

#### Trigger, Incoming Data & Initial Receiver
Begins when the Stage Execution Engine encounters a task flagged as requiring human approval, and concludes when an operator submits an Approve or Reject command (`POST` containing `{ "approvalId": "..." }`) through the web UI/API—or responds interactively on **standard terminal input (`y` / reject)** during a standalone CLI run. Server requests enter through the **Request Gateway** into the **Approval Coordinator**.

#### Realistic Concrete Scenario
Stage 1 task `review` enters `waiting for approval` holding approval token `appr-5519`. Meanwhile, unrelated workflows keep executing without stalling. Two hours later, an engineer views pending approvals and clicks **Approve**.
- **Request Input:** `{ "approvalId": "appr-5519" }`.
- **Response Output (`200 OK`):** `{ "status": "approved" }`, immediately unblocking task `review` to send its prompt to the LLM provider.

```mermaid
sequenceDiagram
    autonumber
    participant Worker as Stage Task Worker
    participant Co as Approval Coordinator
    participant Store as Storage Engine
    participant Bus as Async Event Bus & WS
    actor Human as Reviewer (Browser / CLI)

    Worker->>Co: Task Requires Approval (Zero Global Semaphore Permits Held!)
    Co->>Store: Atomic Commit: Task -> Waiting for Approval + Approval Record -> Pending
    Co->>Co: Store Buffered Decision Channel in Process Approval Map
    Co->>Bus: Broadcast Task Waiting Event
    Bus-->>Human: Browser Monitor Shows Pending Approval

    Human->>Co: Submit Approve / Reject with Approval Identifier
    Co->>Store: Conditional Update (Require Approval=Pending AND Run=Running)
    alt Run Already Canceled, Timed Out, or Already Decided
        Store-->>Co: Conflict (No Pending Match)
        Co-->>Human: Reject 409 Conflict
    else Valid First Decision
        Store-->>Co: Updated Approval Status (Approved / Rejected)
        Co->>Co: Remove Map Entry & Send Boolean Decision on Channel
        Co-->>Human: Return 200 OK ({ status: "approved" | "rejected" })
        Co-->>Worker: Unblock Waiting Task Goroutine
        alt Approved
            Worker->>Store: Transition Task -> Running & Continue to Prompt Execution
        else Rejected
            Worker->>Worker: Fail Task (Approval Rejected) & Trigger Failure Policy
        end
    end
```

#### Step-by-Step Responsibilities, Exchanges, Decisions & State Changes
1. **Permit-Free Suspension:** Before preparing dependency prompts or acquiring any permit from the global 100-permit attempt pool, the task worker transitions state to `waiting for approval`. The **Approval Coordinator** writes a unique `Pending` approval record plus the waiting task state atomically to storage, registers a buffered channel keyed by the approval identifier in process memory, emits the pending approval notification, and waits between that decision channel and run cancellation.
2. **Decision Submission & Conditional Persistence:** On submission, the Gateway validates JSON syntax and passes `(workflow identifier, task identifier, approval identifier, decision)` to the Coordinator, which first checks active in-memory waiters (canceling persistence if the run aborts mid-decision) and executes a conditional storage update demanding *both* a pending approval state *and* a running parent run state.
3. **Resumption vs. Teardown:** Only after durable storage commits the decision does the Coordinator signal the channel. Upon receiving `true`, the worker sets the task back to `running`, resolves upstream inputs, and enters attempt execution (`Operation 8`).

#### Completion, Result Delivery & Failure / Alternative Paths
- **Rejection (`approved = false`):** The woken worker returns an approval-rejection error immediately (never retrying!), commits task `failed`, and applies stage failure policy (`fail-fast` cancels siblings; `continue-on-failure` lets siblings finish).
- **Double-Click / Stale Decision (`409 Conflict`):** Simultaneous Approve/Reject clicks serialize cleanly on the conditional database update; the second caller immediately sees `409 Conflict`.
- **Timeout, Manual Cancel, or Server Restart While Waiting:** Task context cancellation unblocks the wait channel immediately; deferred cleanup runs under an uncanceled 5-second storage write timeout and transitions undecided approvals to `expired`. On abrupt server crashes, reboot reconciliation likewise sweeps undecided `pending` approvals to `expired`.

---

### Operation 5: Canceling an Active Run & Resuming a Terminal Run

#### Trigger, Incoming Data & Initial Receiver
- **Cancellation:** Triggered by clicking Cancel in the monitor (`POST` cancel on a run identifier) or automatically by deadline expiration.
- **Resumption:** Triggered by clicking Resume (`POST` resume on a stopped parent run identifier, optionally carrying an `Idempotency-Key` header) or by internal workflow resume commands. Enters the **Request Gateway**, delegating to the **Admission Controller** and **Storage Engine**.

#### Realistic Concrete Scenario
Suppose `run-101` fails halfway at Stage 2 because Anthropic credentials expired. An engineer fixes the server's API key, edits the workflow template cleanly to add a new future task `archive`, and then clicks **Resume** on `run-101` with `Idempotency-Key: recover-101`.
- **Resume Response (`202 Accepted`):** `{ "status": "executing", "workflowId": "...", "runId": "run-209", "runStatus": "QUEUED" }`. Child run `run-209` runs strictly on `run-101`'s **frozen pre-edit blueprint** (without `archive`), skips already-completed Stage 0–1 tasks cleanly while inheriting their saved outputs, and executes from Stage 2 onward!

```mermaid
sequenceDiagram
    autonumber
    actor Operator as Operator
    participant GW as Request Gateway
    participant Adm as Admission Controller
    participant Val as Checkpoint & State Guard
    participant Store as Storage Engine
    participant Engine as Background Execution Engine

    Operator->>GW: POST Resume Parent Run (+ Optional Idempotency Header)
    GW->>GW: Derive deterministic Child Run Identifier & Replay Check
    GW->>Store: Read Full Parent Snapshot (Repeatable-Read Consistency)
    GW->>Adm: Acquire Exclusive Workflow Reservation
    Adm->>Val: Verify Parent Terminal State (Failed / Interrupted / Canceled) & Valid Checkpoint
    Val-->>Adm: Valid; Rebuild Graph Strictly from Parent Run's Frozen Definition
    Adm->>Adm: Retain Completed Tasks & Clone Parent Artifacts; Reset Unfinished Tasks -> Pending
    Adm->>Store: Check Whether Workflow Blueprint Still Points to Parent Run (Sets Projection Flag)
    Adm->>Store: Atomic Transaction: Persist Child Queued Run + Tasks + Cloned Artifacts
    Store-->>Adm: Committed
    Adm->>Engine: Launch Child Run Asynchronously Pre-Loaded with Inherited Artifacts
    GW-->>Operator: 202 Accepted (New Child Run Identifier)
```

#### Step-by-Step Responsibilities, Exchanges, Decisions & State Changes
1. **Cancellation Path:** Gateway loads the run, checks that status is `queued` or `running` (`409` otherwise), and asks the Admission Controller to fire the in-memory cancellation hook bound to that active reservation. In-flight HTTP requests, approval waits, and retry sleeps wake promptly; workers mark any unfinished tasks `canceled` and commit run terminal `canceled` via 5-second uncanceled storage timeouts before releasing the reservation.
2. **Resume Validation & Snapshot Fidelity:** Gateway checks idempotent child replay first (hashing the resume operation, parent run identifier, and caller duplicate-prevention key using SHA-256), reads parent run details under repeatable-read transaction isolation, and locks the parent workflow via Admission Reservation. Admission verifies parent state is strictly `failed`, `interrupted`, or `canceled` (never `completed` or currently active) and validates any persisted progress checkpoint (tolerating missing checkpoints if failure happened inside Stage 0).
3. **Selective Artifact Inheritance & Projection Guard:** Admission reconstructs the graph strictly from the parent run's **frozen definition** (even if the current workflow template was radically altered or even deleted!), preserves all `completed` tasks, clones their saved artifacts under fresh artifact identifiers linked to the child run, resets all non-completed tasks to `pending`, enables live workflow projection updates *only* if the current workflow blueprint still points to this exact parent run, and commits the new child `queued` run atomically before returning `202 Accepted`.

#### Completion, Result Delivery & Failure / Alternative Paths
- **Delivery:** Child run starts in the background pre-populated with inherited artifacts; Stage workers inspect each task status and skip past already-`completed` tasks without re-calling providers.
- **Invalid State (`409 Conflict`):** Attempting to resume a `completed`, `queued`, or `running` run—or cancel a finished run—fails cleanly with `409 Conflict`.
- **Deleted Template Recovery:** Resuming a failed run after deleting its parent workflow template succeeds cleanly with projection updates disabled, leaving historical auditability intact without recreating deleted blueprint listings.

---

### Operation 6: Inspecting Execution Traces, Usage Analytics & Local CLI Execution

#### Trigger, Incoming Data & Initial Receiver
Triggered when an engineer runs `trace` or `replay` from the terminal CLI pointing at a server URL, submits a YAML/JSON workflow directly to the CLI for local execution, or opens trace/metrics views in the browser. Enters either the **Request Gateway** (remote trace & metrics) or the **CLI Local Runtime**.

#### Realistic Concrete Scenario
An engineer inspects completed run `run-209` containing 240 audit events via CLI `trace`:
- **Page 1 Response (`200 OK`):** Full `execution` snapshot detail, computed `analytics` summarizing `{ "provider": "openai", "model": "gpt-4o", "calls": 3, "inputTokens": 920, "outputTokens": 240, "avgLatencyMs": 540, "p50LatencyMs": 510, "p95LatencyMs": 720, "estimatedUsd": 0.0047 }`, first 100 audit events, and cursor token `next` pointing to event 100.
- **Subsequent Requests (`?after=...`):** Return remaining event pages cleanly without re-sending heavy snapshot/analytics blocks until `next` is empty.

```mermaid
flowchart LR
    CLI["Terminal Inspector (Trace / Replay)"] -->|"Request Trace Page (Optional Cursor)"| GW["Request Gateway"]
    GW -->|"First Page (No Cursor)"| ReadSnap["Storage: Consistent Run Snapshot + Token Usage Events"]
    ReadSnap --> Calc["Analytics Processor: Sum Tokens, Median/Tail Latency, Optional USD Rates"]
    GW -->|"Fetch Up to 101 Forward Trace Events After Cursor"| PageQ["Storage: Keyset Cursor Trace Read"]
    PageQ -->|"Count > 100?"| Trim["Slice First 100 + Emit Next Cursor Token"]
    Calc --> Bundle["Build Trace Page Response JSON"]
    Trim --> Bundle
    Bundle -->|"Client Loops Until Cursor Empty"| CLI
```

#### Step-by-Step Responsibilities, Exchanges, Decisions & State Changes
1. **Remote Paged Trace & Analytics:** Only on page 1 (when no cursor is supplied) does the Gateway load the full run detail snapshot and all token-usage audit records to compute per-model call counts, token totals, average/median (50th percentile)/tail (95th percentile) latencies, and **United States Dollar (USD)** pricing estimates from administrator pricing tables. Each trace query fetches one extra event beyond the 100-item page size (`101`) to detect whether additional pages exist in logarithmic index seek time without mutating anything.
2. **Standalone Local CLI Execution Path:** When invoked directly with a local workflow file (`YAML` or `JSON`, max 1 mebibyte), the CLI parses and compiles sequential tasks strictly in memory, initializes a private In-Memory Store, 10-worker Event Bus, Execution Engine, 30-second Watchdog Supervisor, Audit Logger, and a 100-millisecond background standard-input approval scanner (or automatic approval flag), executes real HTTPS calls directly against registered providers, drains queued bus events up to 5 seconds on completion, prints per-task JSON outputs, and prints identical local model token/latency/cost analytics right before exiting.

#### Completion, Result Delivery & Failure / Alternative Paths
- **Offline Zero-Side-Effect Inspection:** Trace and replay strictly read persisted history—never re-triggering LLM endpoints.
- **Missing Cost Config:** Unconfigured or partial pricing rates leave estimated USD figures omitted (counting unpriced calls cleanly) instead of failing analytics responses.

---

## Part II: Automated Execution & Adaptation Flows

### Operation 7: Multi-Stage DAG Execution, Conditional Branching, Joins & Bounded Loops

#### Trigger, Incoming Data & Initial Component
Triggered automatically inside Operation 3 (or Operation 5) once the background execution goroutine receives its reserved workflow graph, frozen definition snapshot, and inherited resume artifacts. Orchestrated sequentially wave by wave by the **Execution Engine**.

#### Realistic Concrete Scenario
An *Invoice Processing* pipeline runs with workflow policy `continue-on-failure`:
- **Stage 0 (`parse`):** Extracts `{ "amount": 1200, "items": ["Setup", "Support"] }` -> **Completed**.
- **Stage 1 (Concurrent Pool):**
  - `micro_receipt`: condition `amount == 0` -> evaluates false -> **Skipped (Condition)**.
  - `audit_items`: bounded sequential loop over the extracted array of items from `parse` (limit 50) -> calls provider sequentially for `"Setup"` and `"Support"` -> commits `{ "items": [out0, out1] }` -> **Completed**.
  - `optional_enrichment`: fails all retries while carrying **task-level** override `continue-on-failure` -> **Failed** (does *not* abort `audit_items` and does *not* fail overall workflow!).
- **Stage 2 (`summary`, dependencies `["micro_receipt", "audit_items"]`, join `"any"`):** Sees one completed branch and one condition-skipped branch, zero failures -> **Runs and Completes!** Workflow commits terminal **Completed**.

```mermaid
flowchart TB
    Init["Build Topological Execution Plan + Load Snapshotted Agents & Inherited Artifacts"] --> StartDB["Transition Run Queued -> Running (Atomic) + Broadcast Workflow Started"]
    StartDB --> NextWave{"Next Stage Exists?"}
    NextWave -->|"Yes"| Freeze["Freeze Prior Stage Artifacts (Read-Only View) + Emit Stage Started"]
    Freeze --> Pool["Spawn <= 100 Stage Workers Pulling Stage Tasks Atomically"]

    Pool --> AlreadyDone{"Completed Already (Resume)?"}
    AlreadyDone -->|"Yes"| DoneWorker["Return Immediately (Keep Output)"]
    AlreadyDone -->|"No"| Gate["Evaluate Task Gating: Dependencies -> Join Rule -> Branch Condition -> Loop Source"]

    Gate -->|"Broken Prereq OR Condition Mismatch / Unmet Join"| SkipTask["Persist Skipped (Dependency or Condition) + Broadcast"]
    Gate -->|"Eligible"| ApprovalCheck{"Requires Approval?"}
    ApprovalCheck -->|"Yes"| PauseAppr["Operation 4: Wait Approval (Zero Permits Held)"]
    PauseAppr -->|"Approved"| ExecBody["Execute Body (Single Run OR Sequential Bounded Per-Item Loop)"]
    ApprovalCheck -->|"No"| ExecBody

    ExecBody -->|"Success"| SaveDone["Atomic Commit: Task Completed + Artifact + Update Stage Context"]
    ExecBody -->|"Failure / Cancel"| FailTask["Persist Failed or Canceled; Check Policy"]
    FailTask -->|"Fail-Fast (Default)"| AbortSiblings["Trigger Shared Run Cancel Immediately Across Wave"]
    FailTask -->|"Continue-On-Failure"| CheckReq{"Has Task Override?"}

    SaveDone --> SyncWave
    SkipTask --> SyncWave
    AbortSiblings --> SyncWave
    CheckReq --> SyncWave["Await All Wave Workers; Emit Stage Completed or Failed"]

    SyncWave -->|"No Required Failure & Active"| WriteCkpt["Save Stage Progress Checkpoint"]
    WriteCkpt --> NextWave
    SyncWave -->|"Required Failure OR Canceled"| Terminal["Finish Run: Cancel Remaining Tasks + Commit Terminal Run State + Broadcast"]
    NextWave -->|"No Waves Left"| Terminal
```

#### Step-by-Step Responsibilities, Exchanges, Decisions & State Changes
1. **Plan Creation, Initial State & Stage Isolation:** The **Stage Planner** partitions the DAG deterministically (`Stage 0, 1, ...`). The Engine loads snapshotted agents and inherited artifacts into a run-scoped execution context, commits `running` status atomically, and emits workflow start. At the top of *each* stage, it takes a frozen read-only snapshot of artifacts from *strictly prior* stages—guaranteeing parallel tasks in the same stage cannot read unpredictable sibling timing differences!
2. **Concurrent Worker Pool & Adaptive Gating:** Up to 100 stage workers (or fewer if the stage contains fewer tasks) pull queued stage tasks atomically. Each non-completed task runs deterministic gating:
   - Any direct dependency that ended `failed`, `canceled`, or `skipped (dependency)` forces this task to skip cleanly as `skipped (dependency)`.
   - Any direct dependency that ended `skipped (condition)`: under default `"all"` join—or if `"any"` join finds zero `completed` dependencies—skips cleanly as `skipped (condition)`. Under `"any"` join with >= 1 `completed` prerequisite and zero broken dependencies, execution proceeds!
   - Optional scalar branch conditions verify the source task `completed`, traverse JSON paths, and evaluate equality, inequality, existence, or non-existence using normalized exact rational numeric comparisons (so `100` matches `100.0`).
3. **Sequential Bounded Loops:** When per-item iteration is set, the task loops sequentially from index `0` up to the lesser of list length or the configured item cap (at most 100 items), temporarily injecting the current loop item and loop index into isolated attempt inputs, collecting deep-copied outputs, and committing `{ "items": [...] }` on finishing all items. Any unrecovered item failure stops the loop and fails the whole task!
4. **Two-Level Failure Policy Separation:** When a task errors, two distinct decisions happen:
   - *Sibling Cancellation:* Sibling tasks only continue if the failing task explicitly specifies `continue-on-failure` or inherits workflow-level `continue-on-failure`; otherwise the worker cancels the shared run context immediately to save cost.
   - *Overall Run Verdict:* Excused from failing the overall workflow run *only* when **that individual task itself** specifies `continue-on-failure`. Thus, workflow-level `continue-on-failure` lets parallel independent branches complete while still marking the overall run `failed` if a critical un-overridden task failed!
5. **Checkpointing & Terminal Cleanup:** After each clean stage, a lightweight progress checkpoint persists (recording the completed stage level and definition integrity hash). At teardown, remaining unfinished tasks mark `canceled` under uncanceled 5-second database timeouts before committing `completed`, `failed`, or `canceled`.

---

### Operation 8: Prompt Assembly, Byte Budgeting, Provider Inference, Retries & Fallbacks

#### Trigger, Incoming Data & Initial Components
Triggered per task invocation (or per loop item inside bounded loops) by the **Stage Execution Engine**, passing isolated prerequisite output maps, frozen artifact snapshots, retry policy, and shared item call budget through the **Middleware Wrapper**, **Prompt Assembler**, **Agent Processor**, and **Provider Gateway**.

#### Realistic Concrete Scenario
Task `apology` runs with primary OpenAI `gpt-4o`, configured retry limit `2`, exponential delay starting at `2s` (doubling each retry), and a fallback candidate in routing context:
- **Attempt 1:** Assembler clips long artifact context cleanly on UTF-8 boundaries inside its 128 KiB ceiling and posts to OpenAI. OpenAI returns HTTP `429 Too Many Requests` (rate limited, suggesting a 5-second retry delay). The **global counting semaphore permit releases immediately**, attempt 1 failure persists, a retry event emits, and the worker sleeps 5 seconds (outside the semaphore).
- **Attempt 2:** Worker re-borrows a semaphore permit, OpenAI responds cleanly in 680ms with JSON (512 prompt tokens, 88 completion tokens). Token telemetry commits *immediately*, semaphore releases, JSON strips markdown code fences and passes schema checks, returning cleanly.

```mermaid
flowchart TB
    Budget["Init Shared Per-Item Budget = MaxRetries + 1 + 2 Fallbacks"] --> Loop{"Attempt <= MaxRetries + 1?"}
    Loop -->|"Yes"| StartAtt["Increment Attempt Counter & Persist Running Task"]
    StartAtt --> MW["Outer Panic-Recovery -> Inner Output-Schema Wrapper"]
    MW --> Acquire["Borrow 1 Permit from Global Counting Semaphore (Default 100)"]
    Acquire --> FB{"Try Primary Agent -> Up to 2 Fallbacks (Budget > 0)"}

    FB --> Prep["Prompt Assembler: Check 1-Byte/Token Budget (<=128 KiB), Inject Placeholders & <=2 Images"]
    Prep -->|"Prompt Exceeds Budget / Unsupported Vision"| FailCfg["Configuration Error (No Retry/Fallback)"]
    Prep --> Call["Send Native HTTPS Request to Provider Adapter"]
    Call -->|"Reply Returned"| LogTok["Commit & Broadcast Token Usage Telemetry + Millisecond Latency IMMEDIATELY"]
    LogTok --> Unwrap["Strip Optional Code Fences, Parse JSON or Coerce String Output"]

    Call -->|"Error"| Kind["Classify Fault (Throttled / Transient vs Config / Canceled / Empty Reply)"]
    Kind -->|"Throttled or Transient AND Budget > 0"| FB
    Kind -->|"Terminal Fault OR Exhausted Fallbacks"| Release["Release Global Semaphore Permit IMMEDIATELY"]
    Unwrap --> Release

    Release -->|"Output-Schema Check Evaluates Here"| SaveErr["On Failure or Iteration Loop: Record Execution Attempt"]
    SaveErr -->|"No Error"| ReturnOK["Return Parsed Task Output Map"]
    SaveErr -->|"Error"| CanRetry{"Attempt <= MaxRetries AND Budget > 0 AND Retryable?"}
    CanRetry -->|"No (400/401/403/Canceled/Bad Config)"| FailFinal["Stop & Return Last Error"]
    CanRetry -->|"Yes"| Wait["Delay = Max(Clamped Backoff + 10% Jitter, Clamped Retry-After <= 60s); Emit Retry Event; Sleep"]
    Wait --> Loop
```

#### Step-by-Step Responsibilities, Exchanges, Decisions & State Changes
1. **Middleware & Tight Semaphore Scope:** Each attempt enters outer panic-recovery and inner output-validation middleware, then borrows 1 permit from the **global counting semaphore** (default 100 active permits across the entire server) *strictly around active attempt execution*, freeing the permit *before* saving failure attempts, validating schemas, or sleeping on retry backoff.
2. **Conservative Prompt Budgeting & Interpolation Order:** Counting 1 **Unicode Transformation Format – 8-bit (UTF-8)** byte per token (a safe upper ceiling since English averages 3–4 bytes/token), the **Prompt Assembler** reserves output tokens, 32 framing tokens, and 2,048 tokens per attached PNG/JPEG **Base64** (text-encoded binary) image, capping total prompt context at the lesser of 128 kibibytes or available window capacity (default window 128,000 for GPT-4o/4.1 families, 8,192 otherwise unless overridden). Template placeholders (pointing to current loop item, loop index, upstream task field references, or unambiguous task aliases) substitute into the user prompt (guaranteed at least half remaining budget when context exists), and remaining system context packs in strict priority order: (1) current loop item, (2) direct prerequisite outputs, (3) earlier-stage artifacts—trimming smoothly along valid UTF-8 boundaries.
3. **Provider Dialect Translation, Telemetry & Failure Rules:**
   - **Immediate Honest Accounting:** Token-usage audit telemetry commits and broadcasts *right after* receiving provider bytes—so even if output validation rejects malformed fields moments later, paid tokens are never erased from analytics!
   - **Retry & Fallback Classification:** `429` (`Throttled`) and `408`/`500`-range server or transport errors (`Transient`) trigger both **fallback switching** (within the shared budget of configured retries plus initial attempt and up to 2 fallback attempts) and **jittered backoff retries** (clamped to 1m, nudged up 0–10%, floored by clamped server retry delay hints up to 60s). Meanwhile, `400`/`401`/`403`, prompt budget overflows, unsupported vision (`Configuration`), empty replies (`Response`), and context cancellations skip fallbacks and abort immediately! Note: failed schema checks surface outside vendor classification, allowing in-provider retry formatting recovery without switching models.

---

## Part III: Background Processes & Operational Lifecycles

### Operation 9: Server Startup & Conservative Crash Reconciliation

#### Trigger, Incoming Data & Initial Component
Triggered when launching the orchestrator server process locally or inside a container. Reads host environment settings and optional local environment configuration files (database connection address, migration folder path, explicit memory-fallback toggle, bind host and port, master access key, workflow-scoped CI trigger key map, external provider API keys, and optional model pricing rates). Driven sequentially by the **Server Boot Coordinator**.

#### Realistic Concrete Scenario
A PostgreSQL-backed server suffers an abrupt operating-system termination while 2 runs (`run-12`, `run-14`) were active (`queued` and `running`) and `run-14` had 1 task paused waiting for approval (`appr-9`). Moments later, two server instances accidentally start against the same database schema simultaneously!
- **Instance 1:** Migrates database schema (up to revision 14), claims exclusive session advisory lock, reconciles `run-12` and `run-14` to `interrupted` while expiring `appr-9`, registers providers, starts engine/watchdog/gateway, and serves `200 OK` on health and readiness probes!
- **Instance 2:** Reaches schema advisory lock check, detects schema is already owned, and **aborts startup immediately** with a conflict failure—preventing database integrity corruption cleanly!

```mermaid
flowchart TB
    Start["Load Config & Validate Trigger Keys Against Master API Key"] -->|"Bad Trigger JSON or Missing Admin Key"| Abort["Fail Boot Before Listening"]
    Start --> Log["Configure JSON Standard-Output Logger"]
    Log --> HasDB{"Database URL Configured?"}
    HasDB -->|"No"| Mem["Select Volatile In-Memory Store"]
    HasDB -->|"Yes"| Mig["Connect Pool + Execute SQL Migrations 1..36 + Ping (15s Timeout)"]
    Mig -->|"Connection Failed"| AllowFB{"Memory Fallback Allowed?"}
    AllowFB -->|"No"| Abort
    AllowFB -->|"Yes"| Mem
    Mig -->|"Success"| Lock["Claim Dedicated Session Advisory Lock on (Database, Schema) (5s)"]
    Lock -->|"Lock Busy (Another Replica Active)"| Abort
    Lock -->|"Lock Claimed"| Reconcile["Atomic Crash Reconciliation Transaction"]
    Mem --> Reconcile
    Reconcile --> Sweep["Recover Queued; Mark Leftover Running -> Interrupted; Cancel Tasks/Attempts; Expire Pending Approvals; Log Audit Events"]
    Sweep --> Wire["Register Provider Keys, Async Event Bus (1 Worker), Execution Engine + Middlewares, 30s Supervisor & Audit Logger"]
    Wire --> Bind["Generate Ephemeral Signing Key + Mount UI Assets (if present) + Bind HTTP Port -> Operational"]
```

#### Step-by-Step Decisions, Concurrency, State Changes & Failure Handling
1. **Sequential Gate Order:** Boot runs purely sequentially before accepting traffic so zero unready or un-locked state is ever exposed externally.
2. **Database Safety Guardrails:** Configured PostgreSQL failures **never** downgrade silently to volatile memory unless explicitly permitted via configuration. Schema ownership keeps one dedicated persistent connection locking `(database name, schema namespace)` until clean shutdown.
3. **Conservative Recovery:** Transitions leftover active runs to `interrupted` rather than auto-re-firing external AI bills, marking pending approvals `expired` cleanly so humans consciously choose Resume (`Operation 5`).

---

### Operation 10: Periodic Watchdog Enforcement (Overdue Execution Supervisor)

#### Trigger, Incoming Data & Initial Component
Triggered automatically every **30 seconds** by an internal background timer inside both server and standalone CLI processes. Reads current wall-clock time (`now - 5 seconds` grace window) against stored workflow deadline fields inside the **Watchdog Supervisor**.

#### Realistic Concrete Scenario
Workflow `wf-slow` started with a 60-second deadline (`60s`), and an unexpected handler hang prevents its in-memory timeout timer from unwinding cleanly at `t = 60s`.
- **At the next 30-second Watchdog sweep (`t = 65s`–`90s`):** Storage query returns `[wf-slow, run-88]`. Supervisor signals targeted cancellation on `run-88` (or workflow-wide cancellation on legacy un-run entries), waking stuck waits and marking the run cleanly `canceled`.

```mermaid
flowchart LR
    Tick["Every 30s Background Timer"] --> Query["Query Storage: Active Workflows with Deadline < (Now - 5s)"]
    Query -->|"Storage Transient Error"| LogErr["Log Warning & Continue to Next 30s Tick (Never Crash)"]
    Query -->|"List Returned"| Empty{"Any Overdue?"}
    Empty -->|"No"| Sleep["Wait Next 30s Tick"]
    Empty -->|"Yes"| Loop["For Each Overdue Workflow"]
    Loop --> HasRun{"Run Identifier Present?"}
    HasRun -->|"Yes"| CancelR["Cancel Specific Active Run Context"]
    HasRun -->|"No"| CancelW["Cancel Workflow Context (Legacy)"]
    CancelR --> Next["Continue Cleanup -> Wait Next Tick"]
    CancelW --> Next
```

#### Step-by-Step Responsibilities, Exchanges & State Changes
1. **Concurrent Non-Blocking Watchdog:** Runs asynchronously on its own lightweight loop goroutine independent of HTTP traffic; never acquires workflow reservations itself, instead invoking non-blocking in-memory context cancellation hooks held by the Admission Controller.
2. **Completion & Failure Resilience:** Normal task teardown persists terminal canceled states cleanly. Transient database errors during polling log cleanly without halting subsequent 30-second sweeps, and supervisor stop signals wait cleanly for loop exit during shutdown.

---

### Operation 11: Real-Time Observability, WebSockets, Cursor Sync & Model Catalog Refresh

#### Trigger, Inputs & Initial Receivers
Triggered asynchronously whenever workflows commit events or browsers/dashboards connect live WebSockets (HTTP connection upgrade), poll missed event cursors (cursor query parameter), or refresh provider model catalogs (provider listing query). Operates across **four cooperating concurrent background flows**.

#### Realistic Concrete Scenario
An operator watches a bursty run emitting 350 events while their laptop temporarily loses Wi-Fi for 40 seconds—overflowing that browser socket's 256-slot server queue—and an admin also restarts an in-memory server cleanly afterward:
- **Outcome 1 (Slow Tab Isolation):** On the 257th buffered message, the server increments its dropped-live-event counter and closes *only* that slow tab's socket immediately without blocking execution workers or other connected browsers.
- **Outcome 2 (Self-Healing Reconnect + Deduplication):** When Wi-Fi returns, the browser automatically reconnects its WebSocket within 3 seconds while its 5-second cursor poll requests updates past cursor `112`, downloads missing committed events `113..350`, and deduplicates overlap against incoming WebSocket frames by unique event identifier! If an in-memory server restarts (resetting sequence numbering below `112`), storage flags a cursor reset, replacing stale browser events seamlessly.

```mermaid
flowchart LR
    Txn["Atomic Storage Commit: State + Sequence (PG Transaction Lock) + Token Rollup"] -->|"Only AFTER Commit"| Bus["Bounded Async Event Bus (1,000-Slot Channel)"]
    Bus -->|"Unscoped Fallback Only (if Run ID Empty)"| Audit["Buffered Audit Logger (256-Slot Sink -> JSON Log + Unscoped Fallback)"]
    Bus -->|"Active Subscriptions"| WS["Per-Socket Handler (256-Slot Queue; Drop + Disconnect on Overflow)"]
    WS -->|"25s Ping + Credential Re-Check (60s Pong Timeout)"| Tab["Browser Execution Monitor"]
    Txn -->|"Queryable Cursor History"| Poll["5-Second Cursor Poller (Cursor Check; Detects Sequence Reset)"]
    Poll --> Tab
    Tab -->|"Deduplicate by Event Identifier"| Render["Consistent Ordered Event Timeline"]
```

#### Step-by-Step Responsibilities, Exchanges & Decisions
1. **Commit-Order Sequence & Token Rollup:** Inside storage transactions, durable audit table insertion acquires a short transaction-level PostgreSQL serialization lock so concurrent transactions cannot reveal event `#101` before `#100` commits (preventing cursor backfill skips). Simultaneously, token-usage records atomically increment cumulative model totals deduplicated on unique event identifier.
2. **Bounded Bus & Socket Hygiene:** Server mode runs 1 Event Bus dispatch worker (preserving deterministic order; CLI runs 10), wrapping every subscriber callback in panic recovery. Buffered audit logging (`256` queue) writes structured JSON console logs for every event and limits storage fallback strictly to unreserved events lacking a run identifier—since run transitions and reserved stage events already carry a run identifier and commit synchronously to storage ahead of Event Bus publication. Live WebSocket upgrades enforce strict origin checks (empty origin, exact same-origin, or explicitly allowed frontend origin excluding wildcards), track open connection counts for graceful shutdown, ping every 25s (requiring pong within 60s, writing within 5s), and re-verify session cookies/API keys on heartbeats—dropping expired sessions mid-connection.
3. **Single-Flight Provider Catalog Caching:** Independently, listing providers acquires per-provider locks and triggers at most *one* concurrent background HTTP model-catalog refresh per provider (3-second timeout, 1-minute **Time to Live (TTL)** on success, 5-second retry cooldown on failure) even under simultaneous multi-browser refreshes, while dashboard metrics read instant cached snapshots without network latency.

---

### Operation 12: Bounded Graceful Shutdown & Ordered Draining

#### Trigger, Incoming Data & Initial Component
Triggered when the host OS delivers an interrupt or termination signal—or when the HTTP listener stops with an unexpected error. Orchestrated deterministically inside the **Server Shutdown Coordinator** with a bounded **30-second total timeout**.

#### Realistic Concrete Scenario
A container deployment restarts while Stage 1 (`apology`) is calling OpenAI and two browser tabs hold live WebSocket connections.
- **Result within 30 Seconds:** Incoming new HTTP calls instantly receive `503 Service Unavailable`; `apology` receives cancellation and writes `canceled` cleanly via a 5-second uncanceled storage timeout; open WebSockets disconnect; remaining buffered audit events flush; and PostgreSQL's session advisory lock closes gracefully so the replacement container boots immediately without lock contention!

```mermaid
sequenceDiagram
    autonumber
    actor OS as Operating System Signal
    participant GW as Request Gateway
    participant Sup as Watchdog Supervisor
    participant Adm as Admission Controller & Engine
    participant Bus as Async Event Bus
    participant Store as Storage Engine & PG Lock

    OS->>GW: Interrupt / Terminate Signal Received
    GW->>Adm: Start Shutdown: Reject New Admissions & Cancel Active Reservations
    GW->>GW: Cancel Server Shutdown Context (Reject New HTTP 503 + Signal WebSockets)
    GW->>Sup: Stop 30s Watchdog Loop & Wait Exit
    GW->>GW: HTTP Server Shutdown (Drain In-Flight HTTP Calls, 30s Timeout)
    GW->>Adm: Wait Active Runs & Cancel Writes Finish (5s Uncanceled Write Window)
    GW->>GW: Wait Active WebSocket Handlers Unregister
    GW->>Bus: Close Event Bus & Drain Buffered Audit Subscribers (30s)
    Bus-->>GW: Drained
    GW->>Store: Deferred Cleanup: Release Schema Advisory Lock & Close DB Pool
    Store-->>OS: Exit Cleanly (Code 0)
```

#### Step-by-Step Decisions, Concurrency & Failure Fallback
- Notice teardown runs **strictly in reverse dependency order**: ingress blocks first (`503`), background timer stops second, HTTP socket stops third, active workers persist terminal records & WebSockets finish fourth, internal Event Bus flushes buffered subscribers fifth, and PostgreSQL lock + connection pool close last!
- Because execution teardown uses 5-second database persistence budgets detached from request cancellation, workers still commit accurate `canceled` state to PostgreSQL even after cancellation fired—unless the 30-second global shutdown ceiling expires, forcing HTTP sockets closed cleanly.

---

## Part IV: Flow-Reconstruction Exercises

Practice tracing complex interactions verbally and visually without looking back above. Sketch each flow step by step before revealing the verification answer.

### Exercise 1: Racing a Scoped CI Trigger, a Workflow Update, and a Network Retry
An automated pipeline sends an execution launch request to workflow `"audit-pr"` using a scoped CI token and duplicate-prevention key `"pr-502"`. At the exact same moment, a developer in the browser clicks **Save** (`PUT`) to modify `"audit-pr"`, and 300ms later the CI proxy drops the connection and automatically retries the identical `"pr-502"` start request.
- **Trace task:** Explain what happens at each step, which requests succeed or conflict, why the second CI launch does *not* conflict or double-bill, and what status codes each caller receives.

<details>
<summary>Verify Exercise 1 Flow Trace</summary>

1. CI Launch #1 passes scoped route validation (`execute` allowed, workflow matches, duplicate-prevention key present), derives a deterministic run identifier from `(ci-trigger operation, "audit-pr", "pr-502")`, finds zero prior run, borrows the exclusive **Workflow Reservation** from Admission Control, passes executable provider/model validation, persists the frozen snapshot + `queued` run atomically, spawns background execution, and replies `202 Accepted`.
2. While `"audit-pr"` is running (reservation locked!), the developer's browser update calls Admission Control for the same workflow reservation, hits an immediate conflict, and returns `409 Conflict` cleanly without overwriting the active definition.
3. CI Retry #2 arrives 300ms later, computes the exact same SHA-256 deterministic run identifier, hits the **pre-reservation replay lookup** in Storage, finds the already-created run, and replies `202 Accepted` with the identical run identifier without touching Admission Control or starting duplicate calls!

</details>

### Exercise 2: Global Semaphore Limit = 1 Across Pause, Conditional Skip, and Unrelated Workflow
Configure the global active-attempt counting semaphore to permit **`1`** concurrent call. Workflow `W1` runs `A -> {B, C} -> D`, where `B` requires a human approval (operator takes 20 minutes to click Approve), `C` has branch condition `flag == true` (when `A` outputs `flag: false`), and `D` uses an `any` merge rule. Simultaneously, Workflow `W2` triggers single-task workflow `X`.
- **Trace task:** Trace every permit borrow/release, stage state transition, and why `W2` does not freeze waiting for the human approving `W1`.

<details>
<summary>Verify Exercise 2 Flow Trace</summary>

1. **Stage 0 (`A`):** Borrows the 1 global semaphore permit, calls provider (`flag: false`), commits `completed` + artifact, **releases permit immediately**, saves Stage 0 checkpoint.
2. **Stage 1 (`B` & `C` concurrently):** Worker 1 moves `B` to `waiting for approval` and stores its pending approval + in-memory channel *without acquiring any semaphore permit*. Worker 2 runs gating on `C`, sees `flag == false` fail condition -> persists `skipped (condition)` immediately (zero permits needed!).
3. **Unrelated `W2` (`X`):** Enters Stage 0 under its own workflow reservation; since the 1 global semaphore permit is free while `B` waits for human approval, `X` borrows it, finishes its AI call, and completes in seconds!
4. **Human Approves `B`:** Operator submits Approve -> conditional storage update (`pending` + `running`) commits -> signals `B`'s channel -> `B` moves to `running`, borrows the global permit, completes its AI call, commits artifact, releases permit, writes Stage 1 checkpoint.
5. **Stage 2 (`D`):** Gating sees `B` `completed`, `C` `skipped (condition)`, zero broken prerequisites, and `any` join with >= 1 completed prerequisite -> `D` executes using `B`'s artifact!

</details>

### Exercise 3: Bad JSON Schema Output + Sudden Host Kill + Post-Reboot Resume
Task `parse` (configured with retry limit `1` and an output schema expecting integer field `"total"`) receives `{"total": "twelve"}` cleanly from Anthropic (costing 750 tokens), fails output schema checks, retries and succeeds on Attempt 2, and later while Stage 2 executes, power cuts abruptly. After server reboot against PostgreSQL, the operator submits Resume.
- **Trace task:** Trace token accounting on failed Attempt 1, database mutations on boot before HTTP opens, and how the resumed child run executes without re-running `parse`.

<details>
<summary>Verify Exercise 3 Flow Trace</summary>

1. Inside the Agent Processor, token telemetry commits atomically to storage and increments cumulative model token totals *immediately after receiving Anthropic's reply*—before output validation rejects `"twelve"`. Thus, Attempt 1 logs all 750 tokens and records a failed attempt; because schema mismatch surfaces outside vendor fault classification, the worker executes Retry Attempt 2 on the same provider (succeeding and persisting Stage 0 checkpoint).
2. Because power failed abruptly, the run remained active in storage. On reboot, Crash Reconciliation runs inside a single transaction *after* schema lock acquisition and *before* opening network ports: it marks the crashed run `interrupted`, cancels unfinished Stage 2 tasks/attempts, expires any pending approvals, and writes an interruption audit entry—zero automatic paid retries occur.
3. On Resume, Admission Control verifies `interrupted` state and Stage 0/1 checkpoints, rebuilds from the parent run's **frozen snapshot**, clones `parse`'s completed artifact onto a new `queued` child run, resets unfinished Stage 2 tasks to `pending`, and launches background execution skipping `parse`.

</details>

### Exercise 4: Slow Browser Tab During High Burst + Memory-Mode Restart
With PostgreSQL disabled (in-memory mode), a bursty run pushes 400 events in 2 seconds while an operator's browser tab stalls behind packet loss and later the admin restarts the server.
- **Trace task:** Explain what protects the server's Event Bus when the tab falls 260 events behind, how the browser recovers the dropped frames once connectivity returns, and how the UI handles cursor reset after the in-memory server restarts.

<details>
<summary>Verify Exercise 4 Flow Trace</summary>

1. Each WebSocket connection holds an isolated 256-slot channel fed non-blockingly by the Event Bus. Once 256 un-drained events queue up for the stalled tab, the 257th write triggers the overflow path—incrementing the server's dropped-live-event counter and canceling that single socket immediately while execution workers and healthy clients continue unblocked.
2. When packet loss clears before restart, the browser hook reconnects its WebSocket within 3 seconds while its 5-second cursor poll fetches committed events starting strictly after its last seen sequence number, deduplicating overlap against incoming WebSocket frames by unique event identifier.
3. After the in-memory server restarts, sequence numbering resets to zero. When the browser polls using its high stored sequence cursor, Storage sees the requested position exceeds the current stored maximum, signals a cursor reset, returns fresh post-restart history, and the browser clears stale display state cleanly.

</details>
