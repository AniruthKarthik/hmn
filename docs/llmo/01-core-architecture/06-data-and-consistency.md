# Phase 6: Conceptual Data Architecture, State Lifecycles & Consistency

> **Core Architecture** (6/10) · [Home](../README.md) · ← [Algorithms & Mechanisms](05-algorithms-and-mechanisms.md) · [Reliability & Failures](07-reliability-and-failures.md) →

## Current implementation reference

The current schema reaches migration 36. Later tables cover effects, budgets (plus `retain_on_failure` on `usage_reservations` in migration 35), isolated workers, catalogs, model connections, triggers, knowledge, templates, apps, and voice sessions (migration 36). The relational walkthrough below focuses on the earlier execution and projection schema. [Checkpoint and reading order](../README.md).


## Real files and current foundation reference

F05 adds versioned binary files, workspace-bound handles, upload/download APIs, immutable revisions, expiry and revocation. The compiled file.create, file.read and file.write workers pass handles between tasks and runs. See [01-foundations-phase-f.md](../02-enterprise-platform/01-foundations-phase-f.md) for the full current contracts, call traces, limits and verification evidence. Earlier descriptions of JSON task outputs still apply to those existing artifacts.


 
## Durable execution admission and recovery

F04 preserves QUEUED admissions across a process crash. After the listener binds and all workspaces initialize, the owning runtime loads their immutable definitions and inherited artifacts and starts them once. Previously RUNNING work becomes INTERRUPTED. Committed task results remain available, and incomplete or uncertain work requires explicit continuation subject to the F06 effect ledger and reconciliation rules. Migration 18 stores owner_epoch. Database execution writes compare the active generation while holding a shared row lock, so results from an old runtime cannot commit after ownership transfer.

Overlap defaults to reject. WORKFLOW_OVERLAP_JSON in a self-hosted deployment or workflowOverlap in a shared workspace manifest can select queue for individual workflow IDs. Queued executions wait FIFO. Admission is capped at 64 reservations per workspace and eight waiting runs per workflow. Definition edits retain exclusive admission. Waiting runs can be canceled before they start. Graceful shutdown cancels admitted work. Forced process loss leaves unclaimed work available for startup recovery. Each tenant has an independent task limiter. F08 adds remote worker claims and result leases.



## Member management and SSO browser behavior

Settings now exposes member management to the bootstrap owner through WorkspaceMembers. Owners issue user/service keys, change roles, revoke identities or add an SSO subject. Built-in credentials are shown once. When configured, SessionGate exposes Sign in with SSO. Login redirects to the identity provider, returns through a state-checked callback, and creates an HTTP-only secure session. An unassigned subject is denied. SSO never uses email-based account matching. Invalid or revoked sessions require a new sign-in.


## Workspace access (F02)

The member record contains the ID, kind, role and a unique digest. The owner key is supplied at deployment. Each submitted execution records requestedBy in its definition snapshot, including the current caller on resume.

## Workspace ownership (F01)

Migration 000015 reserves a populated pre-upgrade schema for default, including a schema whose workflow definitions have been removed but whose execution history survives. The upgrade preserves task IDs, checkpoint ownership, and parent links. New empty schemas bind to the configured workspace on first use.

This document examines the **data architecture, storage models, state lifecycles, consistency mechanisms, and crash-recovery behavior** of the **Large Language Model (LLM) Orchestrator** from first principles. It builds upon the architectural and operational map in [01-repository-overview.md](01-repository-overview.md) through [05-algorithms-and-mechanisms.md](05-algorithms-and-mechanisms.md) without assuming prior database administration knowledge or requiring inspection of database scripts or application source code.

---

## 1. Foundational Data & State Management Concepts

Before exploring how this system organizes and protects its data, it helps to establish the core database and state-management ideas it depends on. Each mechanism exists to solve a specific failure mode that arises when multiple users, parallel background workers, and external **Application Programming Interfaces (APIs)** read and write data simultaneously.

### Persistent vs. Volatile Storage
**Volatile storage** keeps information only inside an active program's **Random Access Memory (RAM)**; the moment the process restarts or loses power, every record disappears. **Persistent storage** writes records to durable media (such as disk files or a relational database engine) designed to survive process restarts and machine reboots. An orchestration system uses *both* intentionally: durable records for workflow history, results, and audit trails, and volatile memory for fast short-lived caches, network queues, and security keys that are safer to regenerate on restart.

### Entities, Relationships & Referential Integrity
A relational data model divides information into distinct **entities** (such as a Workflow, a Task, or an Artifact). Connections between entities are enforced with **foreign keys**: rules stating that a child record (like an Artifact) cannot point to a nonexistent parent record (like a Run or Task). When a parent is deleted, the database must decide between **cascading deletion** (automatically removing children so no orphans remain) and **restricted or decoupled retention** (blocking deletion or omitting a rigid parent link so historical audit records survive even when a user deletes a template).

### Indexing, Partial Indexes & Bytewise Collation
Scanning every row in a large table one by one slows down as history grows. An **index** is an auxiliary sorted lookup structure (typically a **Balanced Search Tree**, or **B-Tree**) that jumps directly to matching records in logarithmic time. A **partial index** indexes only a small subset of active rows (for example, pending or waiting tasks) rather than millions of finished tasks, keeping queues tiny and fast. **Collation** defines how text strings are ordered (`"a-1"` vs. `"a_1"` vs. `"A"`). Specifying **raw bytewise (C-locale) collation** guarantees that database sorting matches application memory sorting character for character, regardless of host operating-system language rules.

### Transactions, ACID Guarantees & Read Isolation
Updating one logical action often touches multiple tables at once—for example, saving an AI result *and* marking a task finished *and* recording an audit event. A **transaction** bundles those changes into a single all-or-nothing unit providing **ACID** properties:
- **Atomicity:** Either every change inside the unit commits together, or all partial changes roll back cleanly.
- **Consistency:** Every rule and constraint (valid references, non-negative counts) holds before and after the unit.
- **Isolation:** Concurrent workers do not read each other's half-finished edits ("read tearing"). Stronger **Repeatable-Read Snapshot Isolation** freezes all queries inside one multi-table read so every table reflects the exact same instant in time.
- **Durability:** Once a transaction commits, hardware or software crashes will not silently undo it.

### Locking & Serialization (Session, Row & Transaction Locks)
When two actors touch the same data concurrently, **locks** coordinate access:
- **Mutexes / Reader-Writer Locks (In-Memory):** Allow many simultaneous readers *or* one exclusive writer inside a single running process.
- **Row Share Locks:** Inside a database transaction, a worker marks a parent row as "currently being read/depended on" so a concurrent transaction cannot change its terminal status mid-operation.
- **Advisory Locks:** Cooperative application-level database locks not tied to a single table row. A **session-level advisory lock** stays active as long as one dedicated database connection stays open (ideal for preventing two server processes from managing the same database simultaneously). A **transaction-level advisory lock** stays active only until the current transaction commits, forcing short critical writes (like assigning sequential event numbers) to finish in strict order without overlapping.

### Mutable Projections vs. Immutable Snapshot History
Suppose an operator edits a workflow blueprint *tomorrow*, replacing step 2 with something new. If an execution run from *yesterday* stored only a pointer to the live mutable blueprint, inspecting yesterday's run—or resuming it—would mix yesterday's outputs with tomorrow's rewritten instructions! Separating a **mutable projection** (the latest editable view shown on main lists) from an **immutable execution history** (a frozen snapshot captured at run launch) solves this cleanly: live dashboards stay fast and tidy, while historical runs remain reproducible even after templates change or get deleted.

### Keyset Pagination vs. Offset Pagination
Skipping ahead with a fixed row count ("skip 1,000 rows, return 20") forces the database to count and discard all 1,000 preceding rows every time, and causes rows to shift or duplicate if a new record arrives before page 2 loads. **Keyset pagination** asks for "the next 20 rows greater than the last seen sort key," letting the B-Tree index jump straight to the boundary regardless of table size.

### Caching, Single-Flight Coalescing & Atomic Rollups
A **cache** saves the result of an expensive lookup temporarily with a **Time-to-Live (TTL)** expiration timestamp. If 50 users load a dashboard at the instant the cache expires, **single-flight coalescing** lets the first request fetch fresh data while the other 49 wait on that single in-flight operation instead of firing 50 duplicate network calls ("thundering herd"). Similarly, an **atomic counter rollup** updates pre-computed cumulative totals inside the exact same transaction as the underlying event log (ignoring duplicate event submissions) so analytics stay fast and immune to double-counting.

### Finite State Machines & Terminal States
A stateful entity progresses through a strictly defined set of **states** governed by allowed **transitions** and external **triggers** (user action, timer, dependency outcome, or crash recovery). A **terminal state** is an ending state from which the entity's own lifecycle cannot proceed further (though a terminal parent execution may *spawn* a separate child execution upon resume).

---

## 2. Major Types of Information & Ownership Boundaries

The orchestrator classifies all managed information into seven conceptual categories, separated by who owns them, where they live, and how long they survive.

| Information Category | Examples & Purpose | Controlling Owner | Storage Medium & Persistence | Typical Lifetime |
| :--- | :--- | :--- | :--- | :--- |
| **1. Blueprints & Agent Profiles** | Workflow definitions, task templates, dependencies, retry/timeout/branch/loop rules, agent personas & prompts | API Admission (writes); Engine & Planner (reads) | Relational database (durable) or In-Memory Store (volatile) | Until updated or deleted by user |
| **2. Live Operational Projections** | Latest displayed status of each saved workflow, projected task states, active queue items, projected artifacts & checkpoints | Storage Engine (synchronized during projected runs) | Relational database (durable) or In-Memory Store (volatile) | Overwritten when a new projected run starts or blueprint changes |
| **3. Immutable Run Histories** | Frozen run snapshots, parent-child resume lineage, run-scoped task states, retry attempts, artifacts, stage checkpoints, approvals | Storage Engine & Execution Engine | Relational database (durable) or In-Memory Store (volatile) | Permanent audit history (survives blueprint edits and deletions) |
| **4. Audit Logs & Cumulative Rollups** | Monotonically ordered execution events (`sequence` cursor) and per-model cumulative token totals | Audit Logger, Event Subscribers, Storage Engine | Relational database (durable) or In-Memory Store (volatile) | Durable historical record (unscoped blueprint events clear on workflow delete) |
| **5. Security & Infrastructure Files** | Master administrator key, scoped trigger credentials, provider keys, ephemeral Hash-Based Message Authentication Code (**HMAC**) signing key, Cross-Site Request Forgery (**CSRF**) session tokens, container Compose configuration file | Auth Middleware & API Server Host | External environment variables, Server RAM (signing key), Host disk file (Compose configuration) | Env/disk persistent; signing key regenerates per server restart; session cookies 12h |
| **6. Runtime Execution Working State** | Per-workflow admission reservations, cancellation contexts, global concurrency permits, frozen stage artifact views, pending approval channels, optional short-term agent memory registry | Execution Engine | Application RAM strictly | Single active workflow run (lost on cancel, finish, or crash) |
| **7. Caches & Streaming Delivery Buffers** | External model catalog entries (`1 min` TTL / `5s` failure cooldown), event bus ring (`1,000`), audit/socket buffers (`256`), User Interface (**UI**) browser event slice (`500` polled + `200` WebSocket), UI light/dark theme | Provider Registry, Event Bus, Browser UI | Server RAM & Browser RAM (browser local storage for UI theme only) | Seconds to current browser tab session (theme persists in browser storage) |

> [!IMPORTANT]
> **Storage Mode Parity vs. Volatility:** The entire backend operates against one unified storage contract backed by either **PostgreSQL** (for durable multi-restart persistence) or an **In-Memory Store** (used automatically in the standalone **Command-Line Interface (CLI)** tool, in test suites, or when explicitly started without a database). Notice an architectural boundary: in-memory mode reproduces the exact same data structures, isolation rules, and monotonic event cursors in RAM, **but retains zero data once the process exits**.

---

## 3. Conceptual Entity Model, Relationships & Example Records

### Why Two Storage Planes Exist (Projections vs. Execution Runs)
Earlier iterations of the system stored only mutable `Workflows`, `Tasks`, `Artifacts`, and `Checkpoints`. That design worked cleanly for single runs, **until** users needed to edit a workflow template, re-run a workflow without losing yesterday's outputs, inspect a past execution trace, or recover from an unexpected crash. Overwriting the same `Task` and `Artifact` rows every run erased history, and migrating existing systems risked leaving pre-upgrade artifacts orphaned without a run identifier.

To preserve full backward compatibility while guaranteeing audit immutability, the data model separates **live workflow projections** from **immutable execution runs**, plus a **legacy artifact archive** holding pre-migration artifacts that belonged only to a workflow without an execution run ID.

### Simplified Entity-Relationship Diagram

```mermaid
erDiagram
    WORKFLOW_BLUEPRINT ||--o{ PROJECTED_TASK : "contains via cascading delete"
    WORKFLOW_BLUEPRINT ||--o{ PROJECTED_CHECKPOINT : "tracks latest via cascade"
    WORKFLOW_BLUEPRINT ||--o{ PROJECTED_ARTIFACT : "displays active outputs"
    WORKFLOW_BLUEPRINT }o--o| EXECUTION_RUN : "points to projected run"

    AGENT_PROFILE ||--o{ WORKFLOW_BLUEPRINT : "referenced logically by tasks"

    EXECUTION_RUN ||--o| EXECUTION_RUN : "parent resume lineage"
    EXECUTION_RUN ||--|{ EXECUTION_TASK : "owns snapshot tasks"
    EXECUTION_RUN ||--o{ EXECUTION_CHECKPOINT : "records stage progress"
    EXECUTION_RUN ||--o{ EVENT_LOG : "records scoped audit trail"

    EXECUTION_TASK ||--o{ EXECUTION_ATTEMPT : "logs retries and loop items"
    EXECUTION_TASK ||--o{ EXECUTION_ARTIFACT : "produces outputs"
    EXECUTION_TASK ||--o{ EXECUTION_APPROVAL : "requests human decision"

    EVENT_LOG }o..|| MODEL_TOKEN_TOTALS : "atomically increments totals"
    WORKFLOW_BLUEPRINT ||--o{ LEGACY_ARTIFACT : "archived pre-run outputs"
```

### What Each Core Entity Represents & Why It Exists

1. **Workflow Blueprint (Live Projection):** Represents the user's editable workflow definition (name, description, global failure policy, timeout) plus a projection of its current/most recent status and active run pointer. Exists so dashboards and active task queues can query current workflows quickly without unpacking heavy execution snapshots.
2. **Projected Task:** Represents a task inside the live workflow projection (name, prompt inputs, dependencies, execution rules like conditional branching or loops, agent/provider hints, and projected status). Cascading deletion removes projected tasks when a blueprint is deleted.
3. **Agent Profile:** Reusable persona configuration (role, system prompt, model, provider, tool list, parameters). Crucially, generated task-specific agents created automatically from JavaScript Object Notation (**JSON**) workflow definitions are stored here cleanly alongside pre-registered agents, and snapshot definitions embed a frozen copy of needed agents when a run launches so later agent edits never corrupt active or past runs.
4. **Execution Run (Immutable Instance):** Represents a single historical launch or resume attempt (run identifier, workflow identifier, optional parent run identifier, frozen definition snapshot containing cleaned blueprint + tasks + agents, live projection flag, and lifecycle timestamps). **Crucially, `Execution Run` intentionally has NO foreign-key enforcement tying it to `Workflow Blueprint` deletion**: deleting a blueprint clears the forward link from the blueprint table, leaving the historical `Execution Run` and its entire execution tree intact for auditing or even historical resume!
5. **Execution Task:** The run-scoped snapshot of a task's progress inside a specific `Execution Run` (`(run, task)` composite identity, serialized task snapshot state). Exists independently of `Projected Task` so concurrently editing the blueprint or launching a newer run never overwrites past run results.
6. **Execution Attempt:** Records individual failed attempts and bounded-loop sub-item attempts (`(run, task, attempt)` identity). Exists so operators and trace views can diagnose transient provider errors or single-item loop failures without inflating `Execution Task` snapshots.
7. **Execution Artifact & Projected Artifact (plus Legacy Archive):** `Execution Artifact` permanently captures outputs produced by completed tasks inside a run (`(run, artifact)` identity), cloned safely under fresh identifiers if inherited during a resume. `Projected Artifact` mirrors the active projected run's outputs for workflow-level artifact queries, while `Legacy Execution Artifact` preserves artifacts written before durable runs existed.
8. **Execution Checkpoint & Projected Checkpoint:** `Execution Checkpoint` stores sequential **Version-2 stage completion markers** (workflow identifier, static blueprint Secure Hash Algorithm 256-bit (**SHA-256**) hash, completed stage level—around 200 bytes rather than duplicating outputs). Legacy Version 0 and Version 1 full-state checkpoints remain readable for backward recovery compatibility.
9. **Human Approval:** Tracks pause gates awaiting human confirmation (`PENDING`, `APPROVED`, `REJECTED`, `EXPIRED`) bound strictly to `(run, task)` inside immutable run history.
10. **Event Log & Model Token Totals:** `Event Log` is an append-only chronicle assigned a gapless, monotonically increasing integer `sequence` cursor for reliable pagination. `Model Token Totals` stores per-model cumulative prompt, completion, and total token counts updated atomically alongside token-usage events.

### Concrete Conceptual Walkthrough (Example Records)
Imagine an operator creates workflow **`wf-support`**, launches **`run-01`** (which fails on Task `t2` after 1 retry), deletes **`wf-support`** from live blueprints while cleaning up active views, and later triggers a historical resume of **`run-01`** into **`run-02`**:

**1. After `run-01` fails on Task `t2` (live projection enabled):**
- *Workflow Blueprint (`wf-support`):* status = `FAILED`, active run pointer = `run-01`
- *Execution Run (`run-01`):* workflow = `wf-support`, parent = none, status = `FAILED`, projection enabled = `true`, snapshot = `[t1, t2]`
- *Execution Tasks (`run-01`):* `t1` (`COMPLETED`, output `{"summary": "Billing question"}`), `t2` (`FAILED`, attempt `2`)
- *Execution Attempts (`run-01`):* `(t2, attempt 1)` (`FAILED`, Hypertext Transfer Protocol (**HTTP**) `503` error); `(t2, attempt 2)` (`FAILED`, timeout). *(Notice `t1` succeeded on attempt 1 in non-loop mode, so no extra Attempt row was needed!)*
- *Execution Artifacts (`run-01`):* `art-101` (owner `(run-01, t1)`, data `{"summary": "Billing question"}`)
- *Execution Checkpoints (`run-01`):* stage = `0`, definition hash = `a94f...`
- *Event Log & Model Token Totals:* monotonic events `1..5`; `"model-standard"` totals incremented atomically by `1,250` tokens from task token-usage event `4`.

**2. After Operator deletes Blueprint `wf-support`:**
- *Workflow Blueprint & Projected Tables:* `wf-support`, its projected tasks, projected artifacts (`art-101` projection copy), projected checkpoints, and *unscoped* legacy events (events without a run identifier) are **deleted**.
- *Preserved Durable History:* `run-01` (`Execution Run`), its `Execution Tasks`, `Execution Attempts`, `Execution Artifacts` (`art-101`), `Execution Checkpoints`, run-scoped `Event Log` rows (`1..5`), and `Model Token Totals` (`1,250`) **remain completely intact**.

**3. When Operator resumes `run-01` into `run-02`:**
- Because `wf-support` no longer exists in live blueprints (or if a newer run had replaced it), `run-02` initializes pointing to parent `run-01` **with live blueprint projection disabled**.
- Completed `t1` stays `COMPLETED`; `t1`'s artifact `art-101` is cloned with a fresh ID `art-202` for `run-02`; failed `t2` resets cleanly to `PENDING`; `run-02` finishes `t2` and marks `COMPLETED` cleanly **without recreating or modifying any deleted live projection tables**.

---

## 4. Information Flow, Lifecycle Operations (CRUD) & Protection

### Data-Flow Diagram (Ingestion, Persistence, Broadcast & Caching)

```mermaid
flowchart LR
    Client["Browser UI / API Client"] -->|1. Validated JSON / Idempotency Header| Gate["API Auth & Schema Guard"]
    Gate -->|2a. Save Blueprint| Store[(Storage Backend: Postgres or RAM)]
    Gate -->|2b. Launch / Resume Run| Exec["Execution Engine (Admitted Reservation)"]
    Exec -->|3. Deep-Copied Snapshot Boundary| Store
    Exec -->|4. Stage Wave Tasks| Agents["Prompt Assembler + Providers"]
    Agents -->|3s timeout, 1m TTL cache| Catalog[("Model Catalog Cache (RAM)")]
    Agents -->|Outputs & Token Events| Exec
    Exec -->|5. Atomic Commit-Before-Broadcast| Store
    Exec -->|6. Non-Blocking Emit (1,000-slot)| Bus["Event Bus"]
    Bus -->|7a. Unscoped Stage Events Only| Audit["Audit Subscriber (256-slot)"]
    Audit --> Store
    Bus -->|7b. Live Push (256-slot / socket)| WS["WebSocket Connections"]
    WS -->|Stream (200-cap)| Client
    Client -->|5s Cursor Poll (500-cap merge by ID)| Gate
```

### Data Crossing Boundaries (Domain-to-Storage Isolation)
Inside the Execution Engine, live workflow and task objects mutate concurrently as workers run stages and update timestamps or outputs. Passing live memory references directly into storage or JSON serializers would risk **data races** (reading a dictionary while another thread modifies it). Therefore, every crossing between the Execution Engine and the Storage layer passes through **deep-copy snapshot translation**:
- Reading from a live task acquires its short read-lock, clones its nested inputs, outputs, options, dependencies, and schemas (including cycle-safe memoization aware of sub-slice lengths), and hands the Storage layer an independent record.
- Reconstructing runtime tasks from stored records performs the reverse deep clone, guaranteeing storage caches (in In-Memory mode) and active execution threads never share mutable pointers.

### Create, Read, Update & Delete (CRUD) Rules Across Entities

| Operation | Entities Touched | Concurrency Guard & Atomicity | Key Edge Rules |
| :--- | :--- | :--- | :--- |
| **Create / Replace Workflow Blueprint** | `Workflow Blueprint`, `Projected Tasks`, `Agent Profiles` (if task embeds inline model config) | Exclusive in-memory reservation required on replace; single atomic database transaction | Replaces wipe prior projected artifacts/checkpoints and prune deleted task IDs; **cannot proceed (`409 Conflict`) if a run for that workflow is actively queued/running** |
| **Delete Workflow Blueprint** | Cleans `Projected Artifacts`, `Projected Checkpoints`, unscoped `Event Log`, cascades `Projected Tasks`, deletes `Workflow Blueprint` | Requires exclusive workflow reservation (blocked while active run holds reservation) | Historical `Execution Runs`, scoped `Execution Artifacts/Attempts/Approvals/Events`, `Model Token Totals`, `Agent Profiles`, and `Legacy Artifacts` are **preserved** |
| **Prepare / Start Execution Run** | Inserts queued `Execution Run`, transitions to `RUNNING`, creates initial `Execution Tasks` and cloned `Execution Artifacts`, emits run start event; if projected, updates `Workflow Blueprint` & refreshes projected tables | Exclusive admission reservation (max `64` active workflows); atomic transaction; `QUEUED`->`RUNNING` guarded conditionally | Optional caller idempotency header derives a deterministic `SHA-256` run ID for deduplicated HTTP `202 Accepted` replay even across concurrent launches |
| **Complete Task / Update Task** | Updates `Execution Task`, appends `Execution Attempt` (on failure or loop item), inserts `Execution Artifact`, records task status event, updates projected `Task`/`Artifact` only if run is projected | **Shared row lock** on active `RUNNING` `Execution Run` row inside atomic transaction | Rejects updates cleanly (`Conflict`) if run already timed out, canceled, or finished |
| **Record Approval / Decide Approval** | Inserts/updates `Human Approval`, transitions task (`WAITING_FOR_APPROVAL` <-> `RUNNING`), records approval event; updates in-memory waiting channel | Active run shared row lock on insert; conditional pending-status check paired with active run `RUNNING` check | Unblocks waiting worker thread *only* after durable decision commits (if run-scoped) |
| **Save Checkpoint / Save Event** | Appends Version-2 byte marker (`Execution Checkpoint` + projected if run is projected); inserts `Event Log` & updates `Model Token Totals` | Checkpoint validates run still `RUNNING`; audit event persistence acquires **transaction advisory lock** + **Common Table Expression (CTE)** deduplication | Duplicate event ID triggers silent conflict skip -> CTE emits 0 rows -> **0 extra tokens rolled up** |
| **Read List / Detail / Trace / Queue** | Blueprints, active queues, run summaries, full run detail view, paged events, metrics, token totals | Full run detail & paged event reads run inside **Repeatable-Read Read-Only** snapshot transactions | Keeps historical trace independent of edited `Workflow Blueprint`; when requested cursor exceeds maximum stored sequence, sets a **cursor reset flag** |
| **Update Server Compose File** | Local host Compose configuration file on disk (when explicit editing toggle + non-empty master key are both enabled) | Parses & requires a non-empty services block; writes temp file in target directory then atomically renames over destination | Blocked entirely if master admin key is blank, even if feature toggle is enabled |

### Data Validation & Security Protection Layers
1. **HTTP Admission & Schema Validation:** Decodes strict JSON rejecting unknown fields and oversized payloads; enforces URL-safe identifiers (`1–255` characters disallowing whitespace, `/`, `?`, `#`, `\`, control codes, `.`, `..`), graph caps (`<= 1,000` tasks, `<= 2,000` work-units budget across normal + bounded-loop tasks, `<= 20` retries, `<= 24h` timeout, `0` cycles), both provider+model required together when specified, and supported image limits (`<= 2` images, strict radix-64 binary encoding (**Base64**) without newlines, `<= 256` kibibytes (**KiB**), Portable Network Graphics (**PNG**) or Joint Photographic Experts Group (**JPEG**) header verification, `1..1024` pixels).
2. **Runtime Execution Validation:** Validates required output schema fields (string, finite integral number, boolean, key-value map) inside task middleware before artifact persistence; performs arbitrary-precision rational equality for numeric branch comparisons; validates every loop item array length up to the configured cap (`1..100`).
3. **Storage Encoding & Numeric Sanitation:** Explicitly encodes every JSON field *before* opening database modifications so invalid/unserializable values reject cleanly before partial writes occur; guards token rollup arithmetic with a regular expression (`^[0-9]{1,15}$`) rejecting negative, non-numeric, or overflow counts.
4. **Authentication, Origin, Anti-Forgery & Least Privilege:** Hashes all presented keys and passwords with `SHA-256` before 32-byte constant-time comparison; isolates browser UI sessions via ephemeral `HMAC`-signed script-inaccessible (`HttpOnly`), strictly same-site (`SameSite=Strict`) cookies plus RAM-held CSRF double-check headers; enforces strict scheme/host/zero-userinfo/zero-path same-origin parsing; restricts scoped Continuous Integration (**CI**) triggers to single-workflow execute (requiring an idempotency key) and status endpoints returning masked HTTP `404 Not Found` for foreign workflow run IDs.

---

## 5. Caching, Transactions, Locking & Consistency Mechanisms

### Multi-Layer Locking & Concurrency Strategy
1. **Single-Executor Schema Leadership Lock:** When connected to PostgreSQL, server startup opens one dedicated database session separate from the regular connection pool and takes a non-blocking **session-level advisory lock** keyed to `(hashed database name, hashed schema-executor namespace)`. If another server instance already holds that schema lock, startup immediately aborts with a conflict rather than permitting split-brain queue or projection corruption.
2. **Per-Workflow In-Memory Admission Lock (`64` slots):** Serializes live execution, replacement, and deletion operations per workflow identifier inside the process so two simultaneous clicks cannot edit and run the same workflow concurrently.
3. **Read-Only Repeatable-Read Snapshots:** Fetching full run detail (joining Run, Tasks, Attempts, Artifacts, and Approvals) or reading cursor-paginated event streams executes inside a **Repeatable-Read Read-Only transaction**, eliminating cross-table read tearing if tasks complete milliseconds apart during a read.
4. **Shared Row Lock Guards:** Before updating a task, saving an attempt, recording an approval, or completing a task, the storage transaction locks the owning active `RUNNING` `Execution Run` row in shared mode and checks in the same snapshot whether `Workflow Blueprint` still points to that run, guaranteeing terminated runs cannot accept late straggler task writes.
5. **Transaction-Scoped Sequence Advisory Lock:** Without serialization, Transaction 100 could receive auto-increment sequence `100`, pause briefly before committing, and let Transaction 101 commit sequence `101` first—causing a polling browser cursor to jump to `101` and skip `100` forever! By holding a brief **transaction-level advisory lock** around every `Event Log` insert until commit, events always become visible in strict gapless sequence order (`<= 1 ms` critical section, completely outside external LLM calls).
6. **Commit-Before-Broadcast Ordering:** Durable task/run changes and scoped events *always commit to storage first* before broadcasting onto the 1,000-slot asynchronous **Event Bus**. Even if a browser tab drops a push frame due to its 256-slot non-blocking buffer overflowing, durable database state remains intact and 5-second cursor polling heals any gap.
7. **Audit Deduplication Rule:** Because scoped transactions and reservation-scoped event emissions already write their run-scoped events to storage *prior* to Event Bus broadcast, the asynchronous **Audit Logger** subscriber emits structured logs for every event and writes to database storage **only as a fallback when `run identifier` is empty**, preventing double writes and primary-key collisions.

### Caching Architecture & Consistency Trade-Offs
- **Model Catalog Cache (Server RAM):** Protected per provider by an exclusive mutex + shared completion signal channel. Stores known model lists for `1 minute` on success or caches a `5 second` cooldown on failure (`3 second` network fetch timeout). Concurrent requests trigger **single-flight coalescing** (zero stampedes); metrics endpoints read the last cached snapshot directly with zero network calls.
- **Frozen Stage Artifact View (Execution RAM):** At the start of each **Directed Acyclic Graph (DAG)** wave, tasks capture a zero-copy prefix view of accumulated runtime artifacts, lazily sorted once by `(Task ID, Artifact ID)` so parallel tasks inside Stage $k$ see an identical deterministic artifact history regardless of sibling completion order.
- **Browser UI Reconciliation Cache (Browser RAM & Local Storage):** Only the light/dark theme string is saved persistently in browser local storage. Operational event feeds live strictly in tab RAM, reconciling WebSocket frames (up to `200`) and 5-second cursor poll responses (up to `500`) in an associative map keyed by unique event ID, clearing automatically if the backend signals a cursor reset.

---

## 6. Complete Lifecycles & State Machines of Stateful Entities

Every stateful entity transitions under strict rules enforced across domain methods, executor coordination, and conditional storage updates.

### A. Workflow Blueprint (Live Projection Lifecycle)
The `Workflow Blueprint` record serves as the dashboard projection and has intentionally **4 states**:

```mermaid
stateDiagram-v2
    [*] --> PENDING : Blueprint Created / Reset for New Run
    PENDING --> RUNNING : Execution Starts (when run is projected)
    RUNNING --> COMPLETED : Execution Completes (while still projected)
    RUNNING --> FAILED : Execution Fails or Canceled or Crash Sweep
    COMPLETED --> PENDING : Blueprint Replaced or New Run Relaunched
    FAILED --> PENDING : Blueprint Replaced or New Run Relaunched
```

- **Important Boundary:** Because `Workflow Blueprint` only has 4 states (`PENDING`, `RUNNING`, `COMPLETED`, `FAILED`), **both run cancellation and server-crash interruption map onto `FAILED`** inside the projection table, while the exact distinction (`CANCELED` vs. `INTERRUPTED` vs. `FAILED`) lives on the underlying `Execution Run` record! Replacing or relaunching a projected run resets timestamps/statuses cleanly back to `PENDING`. *(Note: blueprints remain `COMPLETED` or `FAILED` indefinitely after finishing unless replaced or relaunched.)*

### B. Execution Run (Immutable Execution Instance Lifecycle)
`Execution Run` tracks the authoritative execution history across **6 states** (2 active, 4 terminal—plus child spawning on resume):

```mermaid
stateDiagram-v2
    [*] --> QUEUED : Queued on Admission or Resume Request
    QUEUED --> RUNNING : Executor Starts First Stage
    QUEUED --> FAILED : Preparation or Middleware Error Before Start
    QUEUED --> CANCELED : Caller / Shutdown / Watchdog Cancels Queued Run
    QUEUED --> INTERRUPTED : Startup Crash Sweep After Reboot
    RUNNING --> COMPLETED : All Planned Stages Finish Cleanly
    RUNNING --> FAILED : Required Task Fails or Checkpoint Error
    RUNNING --> CANCELED : Active Cancellation / Timeout / Task Deadline
    RUNNING --> INTERRUPTED : Startup Crash Sweep Cleans Stale Running Run

    FAILED --> [*] : Terminal (may spawn Child Run on Resume)
    CANCELED --> [*] : Terminal (may spawn Child Run on Resume)
    INTERRUPTED --> [*] : Terminal (may spawn Child Run on Resume)
    COMPLETED --> [*] : Final Terminal (cannot resume)
```

| State | Entry Trigger | Terminal? | Valid Transitions & Conditions | Persistence / Lineage Impact |
| :--- | :--- | :--- | :--- | :--- |
| **`QUEUED`** | Admitted & snapshot committed | No | -> `RUNNING` on executor pickup; -> `FAILED`/`CANCELED` on pre-start error/cancel; -> `INTERRUPTED` on reboot | Holds frozen static `Definition`, initial `Execution Tasks`, and cloned inherited `Execution Artifacts` |
| **`RUNNING`** | Conditional queued-to-running update | No | -> `COMPLETED`, `FAILED`, `CANCELED`, or `INTERRUPTED` (startup) | Emits workflow-started audit event, unlocks stage execution, permits shared-lock task commits |
| **`COMPLETED`** | All stages pass without unpermitted required-task failures | **Yes (Strict)** | None (resume rejected with HTTP `409 Conflict`) | Marks blueprint `COMPLETED` if still projected |
| **`FAILED`** | Required task error (lacking task-level continue-on-failure) or engine/checkpoint error | Yes (Resumable) | Spawns *new child* `Execution Run` pointing to this parent on resume | Cancels unfinished tasks/attempts, expires pending approvals |
| **`CANCELED`** | Caller cancellation, shutdown signal, workflow timeout, or watchdog timeout | Yes (Resumable) | Spawns *new child* `Execution Run` pointing to this parent on resume | Cancels unfinished tasks/attempts, expires pending approvals |
| **`INTERRUPTED`** | Server restart crash sweep detects leftover `QUEUED`/`RUNNING` runs | Yes (Resumable) | Spawns *new child* `Execution Run` pointing to this parent on resume | Marks non-terminal tasks/attempts `CANCELED`, approvals `EXPIRED`, updates projected workflow `FAILED` |

### C. Task & Execution Task Lifecycle
Both projected tasks (`Task`) and immutable run tasks (`Execution Task`) progress across **7 states** (`PENDING`, `RUNNING`, `WAITING_FOR_APPROVAL`, plus 4 terminal states: `SKIPPED`, `COMPLETED`, `FAILED`, `CANCELED`):

```mermaid
stateDiagram-v2
    [*] --> PENDING : Blueprint Created / Inherited Unfinished Task Reset
    PENDING --> SKIPPED : Stage Gate Fails (condition or dependency reason)
    PENDING --> RUNNING : Stage Worker Starts Task
    PENDING --> CANCELED : Stage or Run Aborted Before Task Starts
    RUNNING --> WAITING_FOR_APPROVAL : Task Requires Human Approval
    RUNNING --> COMPLETED : Execution & Schema Validation Pass
    RUNNING --> FAILED : Exhausted Retries / Non-Retryable / Config Error
    RUNNING --> CANCELED : Timeout / User Cancellation / Crash Recovery
    WAITING_FOR_APPROVAL --> RUNNING : Human Approves Decision
    WAITING_FOR_APPROVAL --> FAILED : Human Rejects Approval
    WAITING_FOR_APPROVAL --> CANCELED : Timeout / Run Cancel / Crash Sweep (Approval EXPIRED)

    SKIPPED --> [*]
    COMPLETED --> [*]
    FAILED --> [*]
    CANCELED --> [*]
```

- **Nuances & Verified Transition Triggers:**
  - `SKIPPED` distinguishes `skip reason`: `"condition"` (branch condition false or all-join/zero-completed optional parent) vs. `"dependency"` (any direct parent `FAILED`, `CANCELED`, or `dependency`-skipped—which always blocks regardless of join rule!).
  - When a task carries **resume history** into a child `Execution Run`, previously `COMPLETED` tasks **stay `COMPLETED`** alongside cloned artifacts (and are skipped immediately during stage execution without calling providers again); `PENDING`, `FAILED`, `CANCELED`, `SKIPPED`, and `WAITING_FOR_APPROVAL` tasks all reset cleanly back to `PENDING` (zeroing the attempt counter and clearing prior outputs).
  - Rejecting an approval returns an explicit rejection error (which is non-canceled and non-retryable -> transitions task to `FAILED`), whereas timeouts, user run cancellations, or server crashes while waiting transition the waiting task to `CANCELED`.

### D. Execution Attempt Lifecycle
An `Execution Attempt` record captures granular diagnostic detail inside `Execution Attempt` storage (`(run, task, attempt)` composite key) under these exact rules verified in implementation:
- **Creation Trigger:** An attempt starts at `RUNNING` only inside task execution state (incrementing the attempt counter on `Execution Task`). It persists into the `Execution Attempt` store **only if inside a durable Run AND either (a) the attempt fails/errors OR (b) the task is executing a bounded per-item loop** (recording iteration index and item attempt). A non-loop task succeeding on Attempt 1 leaves its state in `Execution Task` and `Execution Artifact` without creating an extra row in `Execution Attempt`.
- **Conditional Persistence Guard:** Updates refuse to overwrite an attempt whose status is already terminal (`COMPLETED`, `FAILED`, `CANCELED`, `SKIPPED`), except that startup crash reconciliation or run termination updates any leftover non-terminal `Execution Attempt` rows to `CANCELED`.

### E. Human Approval Lifecycle
Human approvals bridge persistent `Human Approval` records and an active **in-memory approval waiting registry** holding a one-slot signal channel:

```mermaid
stateDiagram-v2
    [*] --> PENDING : Task Enters Approval Gate (Durable Save + RAM Channel Created)
    PENDING --> APPROVED : Operator Approves (Durable Decision First -> Signal Channel)
    PENDING --> REJECTED : Operator Rejects (Durable Decision First -> Signal Channel)
    PENDING --> EXPIRED : Task Timeout / Run Canceled / Startup Crash Sweep
    APPROVED --> [*]
    REJECTED --> [*]
    EXPIRED --> [*]
```

- **Commit Order Safety:** When an operator clicks Approve or Reject while the task is actively waiting in RAM, the server updates the durable approval row conditionally (requiring `status = PENDING` AND parent run still `RUNNING`) *before* delivering the boolean signal onto the waiting worker's memory channel. If the task timed out or crashed milliseconds earlier, the conditional update matches zero rows (HTTP `409 Conflict`), preventing phantom approvals!

### F. Stateless / Append-Only & Static Entities
- **Agent Profiles:** Created/updated atomically when blueprints reference inline providers/models or registered via CLI/plugins. Static across runs via frozen snapshots inside `Execution Run`; never automatically deleted when workflows are deleted.
- **Artifacts (`Execution Artifact` & `Projected Artifact`):** Write-once immutable outputs recorded atomically on task completion. Resumes clone inherited completed artifacts under brand-new artifact IDs rather than mutating parent run rows.
- **Checkpoints (`Execution Checkpoint`):** Append-only stage progress markers committed after each stage wave completes. Stage `0` runs cleanly even before any checkpoint row exists.
- **Event Logs & Model Token Totals:** Append-only immutable telemetry log (`Event Log`) with gapless sequence numbers; `Model Token Totals` is a monotonically increasing summary aggregate keyed by model name (`"unknown"` fallback if missing).

---

## 7. Crash Survival, Startup Reconciliation & Actual Guarantees vs. Ideal Assumptions

### How Crash Recovery Actually Works at Startup
1. **Acquire Schema Ownership:** PostgreSQL mode claims its dedicated session advisory lock (HTTP `409 Conflict` if another instance still holds it).
2. **Conservative Crash Sweep:** Before opening HTTP routes or starting the overdue task watchdog, startup executes a single atomic sweep across all `Execution Runs` still in `QUEUED` or `RUNNING`:
   - Marks those stale runs `INTERRUPTED` with `"server stopped before the execution finished"` and timestamp.
   - Marks all non-terminal `Execution Tasks` and `Execution Attempts` under those runs `CANCELED`.
   - Marks any `PENDING` `Human Approvals` under those runs `EXPIRED`.
   - Updates any `Workflow Blueprint` whose active run pointer matches an interrupted run to `FAILED` (without touching newer blueprints whose active run pointer moved elsewhere!).
   - Records a durable workflow-interrupted audit event in the `Event Log`.
3. **Human-Triggered Resume:** Why doesn't the server auto-restart interrupted runs on boot? Automatically re-running crashed runs could silently re-fire non-idempotent paid LLM calls, clash with new deployments, or violate operator intent. Instead, an operator inspects the full run detail view, verifies inputs/approvals, and triggers explicit **Resume** (optionally supplying an idempotency key), which validates the parent's latest Version-2 checkpoint hash against the frozen snapshot, clones completed artifacts, resets unfinished tasks to `PENDING`, and runs in a child `Execution Run`.

### Actual Implemented Guarantees vs. Idealized Assumptions

Understanding the boundary between **what this codebase actually enforces** and **what an ideal hypothetical system might do** is essential for safe operation:

| Architectural Aspect | What the Project Actually Guarantees | Important Limitation / Gap vs. Ideal System |
| :--- | :--- | :--- |
| **Multi-Instance Scaling** | Single-executor PostgreSQL session advisory lock cleanly prevents two active servers from corrupting one schema (fail-fast `409`). | Intentionally **single active server per schema**; cannot horizontally load-balance active orchestrator execution across two replicas sharing one database. |
| **Background Resumed Run Timeouts** | Per-task and per-run cancellation timers inside the executor fire reliably while the process runs. | The background overdue-task watchdog queries **projected live task records joined with active blueprints**—meaning an older historical resume running **unprojected** does *not* appear in that background watchdog query (relying instead on per-run/per-task timers). |
| **Human Approval Survival Across Restarts** | Crash recovery reliably expires dangling `PENDING` approvals cleanly (`EXPIRED`) and preserves audit history. | Pending approval waiters rely on an active in-memory worker and channel; **approvals cannot pause across a server restart** without transitioning the run to `INTERRUPTED` and requiring Resume (which re-enters that pending approval gate). Moreover, active approval listing reads live executor RAM, not historical database tables. |
| **Bounded Loop Mid-Failure Recovery** | Individual failed loop-item attempts are persisted in `Execution Attempts` for diagnostics, and valid limit checks block oversized loops upfront. | Completed sub-items inside a bounded per-item loop live only in worker RAM until the *entire* loop finishes and commits one aggregate `{"items": [...]}` artifact. Crashing on item 4 of 5 requires resuming that task from item 0 (no per-item mid-loop checkpointing). |
| **First-Try Success Attempt History** | Failed retries and every loop iteration record persistent `Execution Attempt` rows cleanly. | A normal (non-loop) task that succeeds on Attempt 1 updates `Execution Task` and `Execution Artifact` directly **without writing a row in `Execution Attempts`**. |
| **Deleted Workflow Audit Retention** | Deleting a blueprint cleans up live projection tables cleanly while keeping `Execution Runs`, scoped `Artifacts/Attempts/Approvals/Events`, and `Model Token Totals` intact. | Any *unscoped* legacy events (lacking a run identifier) tied to that workflow are permanently removed, and auto-generated `Agent Profiles` remain stored in the agent catalog rather than being garbage-collected automatically. |
| **Auth Session Survival Across Restarts** | Ephemeral random signing keys prevent leaked static defaults cleanly. | Restarting the server rotates the in-memory session signing key, logging out all interactive browser cookie sessions immediately until users re-authenticate. |
| **Event Bus vs. Durable Audit Persistence** | Run-scoped database writes commit atomically *before* Event Bus broadcast; slow browsers drop WebSocket frames cleanly without blocking execution. | In-memory Event Bus (`1,000` slots) and subscriber queues (`256` slots) can still drop unscoped live broadcasts or unscoped audit persistence under extreme flood bursts (tracked via dropped counters). Browser live tabs keep at most `500` polled + `200` live events in RAM. |
| **CLI & In-Memory Store Mode** | Standalone CLI and test suites share exact relational validation and cursor invariants via the In-Memory Store. | **Zero persistence across process exit** (the standalone CLI always uses volatile RAM storage; server mode without a database configuration defaults to volatile RAM storage unless configured). |
| **Agent Short-Term Memory Registry** | An in-memory conversation registry is initialized in RAM and attached to execution contexts. | Standard LLM workflow tasks do **not** persist multi-turn agent chat memory across restarts or runs; cross-task state flows explicitly via Task outputs and Artifacts. |

---

## 8. Conceptual Self-Assessment (Data Lifecycle, Consistency & Recovery)

Test your understanding by answering these questions before checking the solutions below:

1. **Conceptual (Dual-Model Justification):** Why does `Execution Run` avoid declaring a foreign-key constraint pointing to `Workflow Blueprint`, whereas `Workflow Blueprint` holds a reference pointing *to* its current projected `Execution Run`? What would break during workflow deletion and historical resume if those directions were reversed?
2. **Consistency Scenario (Event Cursor Ordering):** Imagine PostgreSQL relied solely on an auto-incrementing identity column *without* holding a short transaction-level advisory lock during event inserts. Trace step-by-step how Transaction A (emitting event 500) and Transaction B (emitting event 501) can cause a polling browser UI to miss event 500 permanently.
3. **Lifecycle & Crash Scenario:** A workflow `wf-release` (global policy: continue-on-failure) launches `run-10` with two parallel tasks in Stage 1 (`Build` requiring human approval and currently paused awaiting review, and `Verify` running its 2nd retry). Suppose `run-10` **crashes** mid-flight when the container restarts. On restart, what exact states do `run-10`, `Build`, `Verify`, `Build`'s `Approval`, and `wf-release` settle into? Later, after an operator replaces `wf-release` and launches a new `run-11`, the operator triggers Resume on old `run-10` into `run-12`. Explain `run-12`'s projection behavior and trace what happens to `wf-release`'s live status when `run-12` completes!

<details>
<summary>Check Answers</summary>

1. If `Execution Run` held a foreign key enforcing existence of a parent row in `Workflow Blueprint`, then deleting a `Workflow Blueprint` would either fail (blocking cleanup of the UI list) or require cascading deletes that wipe out immutable historical audit trails, costs, artifacts, and child lineage! Instead, having `Workflow Blueprint` hold an optional forward pointer *to* its current projected `Execution Run` lets blueprint deletion clear projection records cleanly while preserving `Execution Runs` and allowing an operator to audit or even historically resume a deleted workflow's failed run without touching live views.
2. Suppose Transaction A receives identity `500` first, then spends 4 milliseconds writing JSON token totals before committing. Meanwhile Transaction B starts 1 millisecond later, acquires identity `501`, and commits immediately at `t = 2 ms`. At `t = 3 ms`, a browser cursor poller queries `sequence > 499` and sees committed row `[501]`, updating its local cursor to `501`. When Transaction A finally commits row `500` at `t = 5 ms`, the browser's next poll requests `sequence > 501`—**never retrieving `500`**! The transaction-level advisory lock prevents Transaction B from allocating `501` and committing before Transaction A commits `500`, preserving strict visibility order.
3. On server restart after `run-10` crashes:
   - Startup crash recovery transitions `run-10` from `RUNNING` -> **`INTERRUPTED`** with `"server stopped before the execution finished"`.
   - Both non-terminal tasks `Build` (`WAITING_FOR_APPROVAL`) and `Verify` (`RUNNING`) transition -> **`CANCELED`**. Any non-terminal `Execution Attempt` rows under `Verify` also transition -> **`CANCELED`**.
   - `Build`'s `PENDING` `Approval` transitions -> **`EXPIRED`**.
   - Because `wf-release`'s active run pointer was `run-10`, the projected `Workflow Blueprint` transitions -> **`FAILED`**, and projected tasks `Build`/`Verify` mark **`CANCELED`**.
   - Later, `wf-release` is replaced and `run-11` launches (pointing `wf-release`'s active run pointer to `run-11`). When the operator resumes `run-10` into `run-12`, admission compares `wf-release`'s active run pointer (`run-11`) against `run-10` (`parent`): they do **not** match, so `run-12` runs **unprojected**. `run-12` reloads `run-10`'s *old* frozen definition snapshot, keeps any Stage 0 completed tasks, resets `Build` and `Verify` to `PENDING`, executes cleanly using its own `Execution Task` / `Human Approval` / `Execution Artifact` rows, and finishes `run-12` as **`COMPLETED`**—all while leaving `wf-release` and today's `run-11` untouched!

</details>
