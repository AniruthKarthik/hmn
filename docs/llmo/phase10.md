# Phase 10 — Revision Guide, Interview Prep & Coverage Audit

> **How to Use This Guide:** This capstone document brings together Phases 1–9 into a single revision and interview-preparation pack. Every claim is grounded in the actual repository at commit `2013642` (branch `feat/providers-connection-editor`). Notice the honest distinction throughout: explanations describe **what the project implements**, never pretending the reader personally authored undocumented design choices. No source code snippets, syntax, or framework boilerplate are required to follow any section.

---

## Section 1 — Three Project Explanations (By Audience Depth)

### 1.1 The 30-Second Explanation (Problem, Purpose & Solution)
LLM Orchestrator is a self-hosted platform for running multi-step artificial intelligence workflows reliably in production. Simple scripts calling language models break midway, double-bill completed steps on retry, leak secrets across teams, or accidentally repeat irreversible actions like sending emails. This platform lets teams define workflows as directed dependency graphs (or high-level goals), executes independent steps in parallel, persists checkpoints and outputs so interrupted work can resume without redoing finished calls, pauses for human approval before risky external actions, enforces privacy and spending budgets across multiple model providers, and exposes live progress in a web dashboard, command-line tool, or simplified end-user apps.

### 1.2 The 5-Minute Explanation (Architecture, Subsystems & Primary Flows)
Architecturally, it is a **modular monolith** written in Go with a React/TypeScript web interface and optional PostgreSQL storage. In production, a single server process runs alongside PostgreSQL—no microservice cluster or external message broker required. In shared-hosting mode, that single process can serve up to 100 completely isolated customer workspaces by mapping each domain name to its own runtime bundle and dedicated PostgreSQL schema.

Inside each workspace runtime, work enters through a unified security edge (handling operator sessions with CSRF protection, single sign-on via OIDC/PKCE, scoped CI trigger keys, external worker keys, published-app tokens, and signed webhooks). When someone starts a workflow, the server synchronously snapshots the workflow definition, agent configs, and skills into a durable `QUEUED` run, deduplicates by idempotency key, and returns `202 Accepted` immediately.

Asynchronously, the orchestration engine validates the graph for cycles, uses Kahn's algorithm to build deterministic parallel stages, and executes each stage against a frozen snapshot of earlier artifacts. Before calling a model, the agent layer fences untrusted text to reduce prompt injection, divides context-window space fairly across dependencies/memories/knowledge, reserves tokens against per-goal and workspace daily budgets, and routes through a policy pool that respects `local_only` privacy ceilings, capabilities, rate limits, and 30-second outage cooldowns. Sensitive external actions pause for human approval tied to a SHA-256 parameter digest, record pending entries in an idempotency ledger, and halt in an `UNCERTAIN` state rather than blindly retrying post-dispatch timeouts. Lifecycle events commit to PostgreSQL in strict advisory-lock order before fanning out over bounded non-blocking WebSocket buffers, with cursor-based polling catching up any slow or disconnected browser.

### 1.3 The Detailed Technical Explanation (Complete System View)
LLM Orchestrator separates *authoring* from *execution*, *policy* from *models*, and *logical subsystems* from *runtime processes*.

- **Core Execution & Graph Engine:** Workflows (up to 1,000 tasks) and decomposed multi-agent goals (up to 64 specialist tasks) are validated with depth-first cycle detection and scheduled as sorted parallel stages. Conditional branches use exact arbitrary-precision rational comparisons; `join: any` proceeds when optional branches are intentionally skipped while still blocking on failures; bounded `for_each` loops iterate sequentially over 1–100 items. Completed task outputs commit atomically with artifacts, and versioned `v2` checkpoints store a canonical definition hash so explicit resume inherits finished work safely without touching mutable drafts.
- **Persistence, Ownership & Dual Storage:** A single storage contract spans 21 domain sub-interfaces with both PostgreSQL (45 migrations) and volatile in-memory implementations. Instead of row-level security, each workspace owns a pinned PostgreSQL schema. On startup, the server acquires a session-level advisory lock and bumps a monotonic `owner_epoch` checked on fenced writes—preventing split-brain stale writers. External workers poll via `SKIP LOCKED` with monotonic `lease_epoch` deadlines. Schedules, triggers, published apps, and voice calls all admit runs atomically inside a single transaction verifying live member permissions and deduplication keys.
- **Security, Secrets & Interoperability:** Secrets sit in an encrypted AES-256-GCM vault whose associated data binds workspace and record identity to prevent ciphertext transplantation. Outbound connectors support Google Workspace, raw TLS IMAP/SMTP (with `UIDVALIDITY` cursor reset), Slack, Discord, WhatsApp, and a loopback-gateway social adapter. The platform acts as both server and client for the Model Context Protocol (HTTP, streamable HTTP, SSE, stdio) with sanitized tool schemas, supports Agent-to-Agent `v0.2.0`, runs a pluggable non-generative decision classifier, stores versioned files (default 8 MiB, up to 64 MiB), and provides ACL-filtered hybrid search (60% normalized BM25 + 40% cosine similarity computed in Go over paged chunks, falling back gracefully to BM25).
- **Honest Trade-Offs & Boundaries:** Simplicity comes with clear, documented limits: strictly one active executor per PostgreSQL schema, ephemeral per-process cookie signing keys (restarts log out browser users), Go-side linear vector scanning rather than native `pgvector` HNSW indexes, tool calling mapped only on OpenAI among the four native vendor adapters, and several concrete security/wiring gaps (detailed in Section 3 and Phase 8) that would be hardened first for untrusted multi-team production exposure.

---

## Section 2 — Project Knowledge Map

```mermaid
flowchart TB
    Core["Core Graph & Snapshots (DAG, DFS, Kahn, Branch/Join, v2 Checkpoints)"]
    Exec["Execution & Governance (Admission Queue, Shared Retry Budget, Approvals, Side-Effect Ledger)"]
    Data["Storage & Fencing (PG Schema-per-Tenant, 45 Migrations, Advisory Locks, owner_epoch, SKIP LOCKED)"]
    AI["Intelligence Layer (Fair-Cap Context, Untrusted Fencing, Model Pool, Decisions, Planner)"]
    RAG["Knowledge & Media (BM25 + Go Cosine, Provenance ACLs, Files 64MiB, OCR/PDF/Video/XLSX)"]
    Sec["Security Boundary (RBAC, CSRF, OIDC+PKCE, Signed Webhooks, AES-GCM AAD Vault)"]
    Proto["Protocols & Triggers (REST, WS + Cursor, MCP, A2A, DST Cron, Remote Workers, Apps)"]
    Obs["Observability (Commit-Ordered Events, Redaction, Audit, Alerts, Spans, Prometheus)"]

    Sec --> Proto --> Exec
    Core --> Exec
    Exec --> AI
    Exec --> RAG
    Exec --> Data
    AI --> Data
    RAG --> Data
    Exec --> Obs --> Data
    Proto --> Obs
```

Read this map clockwise: **Security** gates **Protocols/Triggers**, which admit runs into the **Execution Engine** governed by **Core Graph** rules. Execution delegates reasoning to the **Intelligence Layer** and files/docs/search to **Knowledge & Media**, commits truth durably to **Storage & Fencing**, and emits facts to **Observability**, which loops back out to live user interfaces.

---

## Section 3 — Technical Interview Questions (By Topic)

### 3.1 Project Fundamentals
1. **Q:** What problem does LLM Orchestrator solve that calling an LLM API directly from a script cannot?
   - **Concise Answer:** It solves partial-failure recovery without double-paying, safe parallel execution, human approval before irreversible side effects, strict privacy/cost budgets, and vendor portability.
   - **Deeper Explanation:** Direct scripts couple prompt logic, retries, state, and external actions together; a crash midway loses work or repeats emails/API bills. Separating declarative graphs from durable execution, checkpoints, and side-effect ledgers makes multi-step AI pipelines recoverable and auditable.
   - **Follow-up:** How is this different from a generic background job queue?

2. **Q:** Who are the main user roles, and why is "published app end user" modeled separately from operator roles?
   - **Concise Answer:** Four workspace roles (`reader`, `builder`, `operator`, `approver`) plus `owner`, separate from end users who hold narrow `app_*` tokens tied to one pinned app release.
   - **Deeper Explanation:** Operators manage workflows, prompts, and credentials; end users must only submit questions to one locked release and read allowlisted outputs—never accessing `/session`, operator routes, or unpinned edits.
   - **Follow-up:** What prevents an operator's later edit from breaking a published app?

### 3.2 Foundational Computer Science Concepts
3. **Q:** Why use depth-first search *and* Kahn's algorithm on workflow graphs?
   - **Concise Answer:** DFS detects circular dependencies with clear cycle validation; Kahn's algorithm computes deterministic parallel execution stages from zero-indegree frontiers.
   - **Deeper Explanation:** Sorting each stage's frontier alphabetically guarantees reproducible stage plans regardless of map iteration order, making checkpointing and debugging deterministic.
   - **Follow-up:** What is the time complexity, and what performance drawback do rigid stage barriers introduce?

4. **Q:** Explain the difference between *offset pagination* and *keyset cursor pagination* for active queues or event feeds.
   - **Concise Answer:** Offset slows down on deep pages and skips/duplicates rows under live inserts; keyset jumps via an index directly past the last seen sorted key.
   - **Deeper Explanation:** For event logs, combining keyset cursors with commit-order serialization prevents skipping out-of-order transactions.
   - **Follow-up:** Why does an auto-increment ID *alone* still risk skipping events under concurrent writes?

### 3.3 Architecture & Component Interactions
5. **Q:** Is this project a microservice architecture? Why or why not?
   - **Concise Answer:** No—it is a modular monolith running as one Go server process plus PostgreSQL (with optional external workers and short-lived media helper subprocesses).
   - **Deeper Explanation:** Putting the engine, scheduler, API, event bus, and vault in one binary enables local ACID transactions, zero internal RPC latency, and simple self-hosted deployment—at the cost of scaling everything together and sharing CPU with OCR/`ffmpeg`.
   - **Follow-up:** Which piece would you extract into a separate service *first* as load grows?

6. **Q:** How does shared-host multi-workspace isolation work inside a single process?
   - **Concise Answer:** Requests route by exact HTTP host header to completely separate workspace runtime bundles, each connected to its own dedicated PostgreSQL schema and owner lock.
   - **Deeper Explanation:** Global env provider keys and trigger keys are disabled in shared mode so tenants use strictly their own vault-scoped credentials.
   - **Follow-up:** What breaks if you try to host 10,000 tiny tenants this way?

### 3.4 End-to-End Execution Flows
7. **Q:** Walk through what happens between clicking "Execute" and receiving `202 Accepted` versus completing the run.
   - **Concise Answer:** Synchronously: auth/RBAC, validate graph, snapshot workflow/agents/skills, deduplicate idempotency key, persist `QUEUED` run, return `202`. Asynchronously: acquire overlap slot, check quota, run Kahn stages against frozen artifact views, commit task+artifact atomically, checkpoint each stage, finalize run, broadcast events.
   - **Deeper Explanation:** Returning `202` after persisting prevents lost triggers on client disconnects and keeps HTTP threads free during minute-long model calls.
   - **Follow-up:** What happens if the client retries the start request with the exact same `Idempotency-Key`?

8. **Q:** Why does resuming a failed run create a *new* child run instead of mutating the old run in place?
   - **Concise Answer:** Preserving the parent run immutably keeps an honest audit trail of every failure and attempt while letting the continuation inherit completed outputs safely.
   - **Deeper Explanation:** Even if today's workflow definition was edited or deleted, resume executes from the parent's saved definition snapshot validated against its checkpoint hash.
   - **Follow-up:** Which kinds of runs are *refused* resume? (Coordinated goals and unowned app runs.)

### 3.5 Internal Algorithms & Mechanisms
9. **Q:** How does fair-cap context budgeting prevent a huge dependency output from crowding out memory or knowledge citations?
   - **Concise Answer:** After subtracting fixed output, framing, and image reserves (2,048 tokens/image), it divides remaining bytes evenly across active context buckets with a 140-byte floor, donating unused bytes from smaller buckets forward.
   - **Deeper Explanation:** Conservative 1-byte-per-token estimation favors safety over squeezing every last English token, and escaped `<untrusted_data>` tags reduce prompt-injection risk.
   - **Follow-up:** Why is fencing alone not sufficient security against prompt injection?

10. **Q:** How does hybrid knowledge retrieval work here, and how does it behave without `pgvector`?
    - **Concise Answer:** It checks provenance/ACLs recursively, computes BM25 (`k1=1.2, b=0.75`) and cosine similarity in Go over paged chunks, blends `0.6 × normalized_BM25 + 0.4 × max(0, cosine)`, and falls back cleanly to BM25 whenever vectors are absent or mismatched.
    - **Deeper Explanation:** Using plain `real[]` arrays keeps deployments portable on vanilla `postgres:17-alpine`, trading away SQL-side HNSW indexing speed above tens of thousands of chunks.
    - **Follow-up:** What happens to knowledge auto-indexed from OCR/video tasks today? (Currently BM25-only—no embeddings generated.)

### 3.6 Data Architecture & State Management
11. **Q:** Why does the side-effect ledger keep `UNCERTAIN` separate from `FAILED`?
    - **Concise Answer:** `FAILED` means proven *not applied* (safe to retry); `UNCERTAIN` means bytes left the server and timeout obscured the outcome (must halt for reconciliation or human resolution to avoid duplicates).
    - **Deeper Explanation:** Deterministic `act-<sha256>` keys and canonical parameter digests ensure even across restarts/resumes, the system refuses to double-send ambiguous external writes.
    - **Follow-up:** Why must approval parameter digests be re-verified *after* waking up from approval wait?

12. **Q:** Why does the project use *schema-per-workspace* instead of PostgreSQL *Row-Level Security*?
    - **Concise Answer:** Separate schemas isolate namespaces physically and make single-tenant backup/drop simple, eliminating forgotten-`WHERE`-clause leaks—at the cost of running migrations and connection pools per workspace.
    - **Follow-up:** What connection-pool risk arises near 100 hosted workspaces?

### 3.7 Concurrency & Synchronization
13. **Q:** How do `owner_epoch` and `lease_epoch` protect against stale writers?
    - **Concise Answer:** Each takeover increments a monotonic counter; every fenced write or worker result submission must match the current counter, letting storage reject delayed writes atomically.
    - **Deeper Explanation:** Time-based checks alone fail when a paused process wakes up after another process took over. Advisory locks plus epochs handle servers; `SKIP LOCKED` plus lease epochs handle external workers.
    - **Follow-up:** Where is `owner_epoch` *not* currently enforced? (Several legacy/admin writes like members, credentials, MCP servers, and non-run updates.)

14. **Q:** What happens when a slow browser dashboard falls behind during an event burst?
    - **Concise Answer:** Its 256-slot WebSocket buffer fills, the server increments dropped deliveries and disconnects it without stalling execution, and the browser recovers all missed events via the commit-ordered cursor API.
    - **Follow-up:** Why serialize event sequence allocation with a transaction advisory lock?

### 3.8 Security & Reliability
15. **Q:** Why must incoming Slack/Discord/WhatsApp webhooks verify signatures and live RBAC *before* recording delivery deduplication?
    - **Concise Answer:** Otherwise an attacker who guesses a delivery ID could submit a forged request first and poison the dedupe table, blocking the legitimate message later.
    - **Follow-up:** What window prevents replaying an old valid signed payload? (±5 minutes.)

16. **Q:** Name three *real* security gaps currently present in this codebase that you would prioritize fixing.
    - **Concise Answer:** (1) `automation.invoke` skipping connector grant status/expiry/ownership/scope checks; (2) literal-IP-only SSRF validation lacking dial-time DNS resolution checks; (3) permissive redirects on credentialed Google/chat/CRM clients (plus unfenced goal prompts and missing global Go rate limiter/security headers).
    - **Follow-up:** Why isn't checking `net.ParseIP` before making an HTTP request enough to stop SSRF? (DNS names and DNS rebinding.)

### 3.9 Performance & Scalability
17. **Q:** What are the top three bottlenecks under heavy load in a single workspace?
    - **Concise Answer:** (1) Event commit advisory lock serialization; (2) exclusive lock on the single workspace budget row during reserve/settle; (3) Go-side linear vector scan and rigid stage barriers / sequential `for_each`.
    - **Follow-up:** Why does `writeBudgetTx` force *read committed* isolation after locking the budget row?

### 3.10 Architectural Decisions & Alternatives
18. **Q:** Why did the project choose explicit crash resume instead of automatic workflow replay?
    - **Concise Answer:** To prevent silent double-billing on paid AI calls and duplicate irreversible side effects—sacrificing hands-off auto-healing for safety and operator control.
    - **Follow-up:** When *would* automatic replay be preferable?

### 3.11 Failure Scenarios & Edge Cases
19. **Q:** How does cron scheduling handle spring-forward missing hours and fall-back repeated hours?
    - **Concise Answer:** Exact wall-clock validation skips nonexistent spring-forward minutes (e.g., `02:30`) and strictly-after progression fires repeated fall-back times (e.g., `01:30`) only once; downtime catch-up caps at 24 slots per sweep.

### 3.12 Known Limitations & Potential Improvements
20. **Q:** If you were handed this repo to harden for multi-team enterprise use, what are your first three upgrades?
    - **Concise Answer:** Tier 1: fix the connector/SSRF/redirect/MCP-approval/goal-approval/non-OpenAI-tools truth & security gaps and add explicit DB pool limits. Tier 2: native `pgvector` HNSW, persistent DB sessions, OTel/bounded metrics, and externalized media workers. Tier 3: per-run distributed leasing and shared pub/sub for multi-executor scaling.

---

## Section 4 — Scenario-Based Assessment

Attempt all five independently *before* reading the answers below.

1. **Duplicate Email Investigation:** An operator says, *"Our server crashed during `smtp.send`, we restarted, and then nobody checked the ledger—someone marked it `not_applied` just to make the run green, and now the customer got two emails."* Explain exactly where the safety guarantee stopped and why the system behaved as designed.
2. **Privacy Violation Check:** A regulated team configures `local_only` routing to an internal Ollama server. The server dies with `503`. OpenAI is healthy and configured as a fallback connection. Trace what happens and contrast it with what happens on a `429` from a cloud-allowed workflow.
3. **Rolling Deploy Surprise:** A team runs two backend containers pointed at the *exact same* PostgreSQL schema during a blue-green deploy. Container B starts before Container A exits. Describe step by step what happens to Container B, Container A's in-flight writes, browser users, and active runs.
4. **Malicious Document Upload:** An attacker uploads a 500 KB `.xlsx` that expands to 5 GB of XML, containing a cell `=IMPORTXML("http://169.254.169.254")`, and asks an agent to ingest and summarize it. Which protections stop damage?
5. **The Phantom MCP Write:** An operator registers an external MCP server with a destructive `delete_ticket` tool and binds it to an agent. Even though the operator expects an approval prompt, every attempt returns `ErrToolApprovalBlocked`. Why?

### Independent Check Answers
1. The system worked as designed by refusing automatic retry while `UNCERTAIN`. Safety depends on truthful human reconciliation: marking an actually-applied action `not_applied` explicitly authorizes re-dispatching it, overriding the ledger guard.
2. Under `local_only`, the privacy ceiling strips all cloud fallbacks regardless of Ollama health, so zero calls leave the building and the task fails cleanly. On a cloud-allowed workflow hitting `429`, it retries/falls back within the shared budget *without* triggering the 30s outage cooldown (reserved for non-429 transient failures).
3. Wait—subtle real answer! On startup, Container B tries to acquire the **non-blocking** session advisory lock (`pg_try_advisory_lock`). While Container A still holds the lock, **Container B fails startup immediately** instead of running concurrently! Only once A releases/dies does B acquire the lock, bump `owner_epoch` (fencing any lingering stale writes from A), mark old `RUNNING` runs `INTERRUPTED`, expire pending approvals, and log out browser users (ephemeral session signing key).
4. Reading `.xlsx` hits the zip-bomb caps (`64` entries, `8 MiB/entry`, `16 MiB` total) and aborts safely. Writing `.xlsx` emits `inlineStr` literal strings, preventing formula execution. Any summarized text is wrapped inside `<untrusted_data>` fences before reaching prompts.
5. As verified in the Phase 1/4 audit, the helper that authorizes write-capable MCP tools (`WithMCPWriteApproval`) is currently invoked only in tests, not in the default production binding path—so destructive MCP tools fail closed as blocked.

---

## Section 5 — Diagrams You Should Draw from Memory

Practice sketching these six core diagrams on a blank page (refer to [phase9.md](phase9.md) afterward to check accuracy):
1. **System Context (Diagram 1)** — people, automation, AI providers, tools/workers, PostgreSQL.
2. **Process & Multi-Workspace Architecture (Diagram 2)** — single modular monolith, host router, isolated schemas.
3. **Internal 10-Subsystem Architecture (Diagram 3)** — Edge → Engine → Graph/Agent/Capabilities + Vault → Persistence + Event/Observability → Adapters.
4. **Workflow Execution Sequence (Diagram 4)** — synchronous `202` split, Kahn stages, frozen views, atomic commits, checkpoints, WS push.
5. **Approval & Side-Effect Sequence (Diagram 5)** — digest preview, permit release, `PENDING → UNCERTAIN → RESOLVED`.
6. **Crash Recovery & Trust Zones (Diagrams 11 & 14)** — boot reconciliation outcomes + 5 security boundaries and their verified gaps.

---

## Section 6 — Final Mastery Checklist

- [ ] Can explain the project in 30 seconds, 5 minutes, and 15 minutes accurately without inventing features.
- [ ] Can clearly distinguish logical subsystems from actual OS processes (modular monolith, not microservices).
- [ ] Can trace workflow start, parallel stages, branching/joining, `for_each`, retry/fallback, cancellation, and explicit resume end-to-end.
- [ ] Can explain how approvals, parameter digests, `action_effects`, and `UNCERTAIN` prevent duplicate irreversible writes.
- [ ] Can trace Kahn's algorithm, fair-cap context budgeting, hybrid BM25/cosine scoring, and DST-safe cron on paper with concrete numbers.
- [ ] Can explain `owner_epoch`, `lease_epoch`, `SKIP LOCKED`, advisory-lock event ordering, and *read committed* budget locking.
- [ ] Can explain all 5 security boundaries (and honestly name the top current security gaps).
- [ ] Can explain schema-per-workspace isolation vs. RLS, dual PG/memory parity gaps, and `real[]` vs. native `pgvector`.
- [ ] Can defend major design trade-offs *and* lay out a realistic Tier 1 → Tier 2 → Tier 3 evolution roadmap.
- [ ] Can clearly separate what the repository implements from what you personally designed or built.

---

## Section 7 — Learning Coverage Audit & Corrections Applied

Cross-checking `learn/phase1.md` through `learn/phase9.md` against commit `2013642` found the following items:

| Audit Finding | Status | Action Taken |
|---|---|---|
| **IMAP `UIDVALIDITY` cursor reset, `.xlsx` zip-bomb & `inlineStr` formula-injection guards, OCR/video sandboxing limits (`8` pages / `8` frames / `-protocol_whitelist` / `-max_pixels`), and `orch.template/v1` SHA-256 bundle checks (`512 KiB`)** were briefly cited in Phases 1, 3, and 6, but lacked a dedicated mechanism walkthrough in Phase 5. | **Gap closed** | Added **Subsystem 14** to `learn/phase5.md` with full explanations and check questions. |
| **Event type count (`24` defined in `events/types.go`, `23` subscribed by `AuditLogger` and WebSocket hub, omitting `WorkflowInterrupted`)** | **Verified accurate** | Confirmed accurate in `learn/phase1.md` (line 272), `learn/phase3.md`, and `learn/phase4.md`. |
| **Non-OpenAI `SupportsTools: true` mismatch (`anthropic`, `gemini`, `groq`), unwired `WithMCPWriteApproval`, `coordinator.go` approval finalization as `COMPLETED`, and `real[]` vs. native `pgvector`** | **Verified accurate** | Consistently reflected across Phases 1, 2, 3, 4, 5, 6, 7, 8, 9, and 10. |
| **Pre-existing non-phase artifacts inside `learn/` (`README.md`, `01-core-architecture/`, `02-enterprise-platform/`)** | **Unmodified (historical)** | Explicitly flagged in Phase 1 as older `cf30ec2` artifacts and left untouched. |
| **Minor omissions intentionally kept out of scope (low architectural weight):** individual Google Workspace REST field mappings, exact CSS/UI layout tokens, legacy `cmd/testgroq` script details, and untracked `promo-video/` Remotion project. | **Intentional** | Excluded to keep study docs focused on architectural understanding rather than boilerplate. |
| **Verified un-executed claims:** Test suites, live external OAuth/LLM/IMAP/MCP services, native `pgvector/pgvector:pg17` indexing, and root pre-built binaries were not executed or live-tested during this read-only learning series. | **Explicitly disclosed** | Recorded in Phase 1 Section 15 and preserved throughout. |

