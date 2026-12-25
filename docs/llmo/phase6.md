# Phase 6 — Conceptual Data Architecture & Lifecycle Guide

> **How to Read This Guide:** This document explains *all* information managed by LLM Orchestrator from a database-systems perspective without assuming prior database expertise and without showing raw SQL schemas or source code. Every database concept is taught from first principles before showing how this project applies it. Concrete example records and conceptual diagrams illustrate how data is structured, owned, validated, synchronized, protected, retired, and recovered across crashes—while clearly separating *actual* guarantees from *idealized* assumptions.

---

## 1. Foundational Data & Storage Concepts (First Principles)

Before examining the project's entities, six core ideas explain why its storage behaves the way it does.

- **Relational Tables, Primary Keys, and Foreign Keys:** Information is organized into *tables* (rows represent individual records; columns represent named attributes). A **primary key** uniquely identifies each row. A **foreign key** declares that a column must match an existing primary key in another table, preventing "orphan" records (such as an output claiming to belong to a deleted task). A **composite key** combines two columns together (for instance, *task ID + workflow ID*) so a record can never point to the right task name inside the *wrong* workflow.
- **Transactions & ACID Guarantees:** A **transaction** groups several reads and writes into one all-or-nothing operation. *Atomicity* ensures either every step succeeds or none do; *Consistency* keeps all constraints intact; *Isolation* hides half-finished work from concurrent readers; *Durability* ensures committed records survive sudden crashes.
- **Isolation Levels (*Read Committed* vs. *Repeatable Read*):** Under **read committed**, every statement inside a transaction sees the latest committed data from other transactions as of that moment—crucial after waiting on a lock so you see the newly committed budget hold right before making your own reservation. Under **repeatable read**, the entire transaction sees one consistent photograph taken when it started—crucial when paging through search chunks or event logs so moving inserts do not distort rankings or skip items.
- **Locking (Shared, Exclusive, Advisory, and Skip-Locked):** A *shared lock* lets multiple readers verify a row simultaneously while blocking writers from altering it. An *exclusive lock* lets one writer modify a row safely. An *advisory lock* is a named lock coordinated by agreement among application processes rather than tied to a specific data row (used here to elect a single executor and serialize event sequences). *Skip locked* lets competing job consumers skip rows another consumer already grabbed instead of waiting in line.
- **Indexing & Keyset Cursors:** An **index** is a sorted shortcut allowing the database to jump straight to matching rows instead of reading the whole table. A **keyset cursor** remembers the last seen sorted key and asks for rows strictly after it, staying fast and duplicate-free even while new rows arrive continuously.
- **Schema Isolation vs. Row-Level Security:** Many multi-tenant systems mix all customers inside shared tables and rely on *row-level security* rules to hide other tenants' rows on every query. **This project deliberately does NOT use row-level security.** Instead, it gives every workspace its own separate **database schema** (an isolated namespace of tables) and pins each database connection to that single namespace. A single binding record permanently stamps which workspace owns that schema so two tenants can never accidentally share tables or cross-read rows.
- **Schema Migrations:** Software evolves over time. Rather than deleting and recreating databases on upgrades, numbered migration scripts evolve tables incrementally (currently 45 forward/backward steps) while recording the exact applied version and running with bounded lock and statement timeouts.

---

## 2. Why Dual Storage Exists (PostgreSQL vs. In-Memory)

The platform hides all persistence behind a single storage contract spanning 21 domain areas and provides two implementations:

| Aspect | PostgreSQL Store (Production) | In-Memory Store (Dev / Testing / CLI) |
|---|---|---|
| **Survives restarts?** | **Yes** — durable disk-backed transactions | **No** — lost the instant the process stops |
| **Schema isolation & ownership fencing** | Yes — pinned schema + session advisory lock + owner epoch | Single process only; no cross-process lock |
| **Concurrent budget & job locking** | Real transactional row locks & `skip locked` | Process-local mutex locks |
| **Archived pre-run legacy artifacts** | Retained and readable | Always empty |
| **Typical use** | Production, staging, shared hosting, persistence tests | Quick local startup (`make run`), `orch` CLI, fast unit tests |

Because `DATABASE_URL` defaults to empty, the platform **starts in volatile memory mode by default**—making first-run onboarding effortless while clearly displaying an in-memory warning banner in the web interface. Production mode strictly requires PostgreSQL with fallback disabled.

---

## 3. Major Categories of Information & Data Ownership

The system manages **five distinct pillars of information**, each owned by a specific logical layer:

| Pillar | What Information Lives Here | Authoritative Owner (Mutator) |
|---|---|---|
| **1. Authoring & Catalog** | Mutable workflow definitions, task specs, reusable versioned skills, versioned agents, versioned workflow templates, template instances, declarative HTTP tools, MCP server definitions | Access Edge (authoring/publish APIs) validated by Domain Core |
| **2. Execution & Governance** | Immutable execution runs, per-run tasks, retry attempts, artifacts, stage checkpoints, human approvals, side-effect ledger, goal coordination handoffs, workspace budget & usage reservations, cumulative model token totals | Orchestration Engine & Agent Subsystem |
| **3. Security & Tenancy** | Workspace binding + owner epoch, workspace members (roles & hashed keys/subjects), opaque encrypted credential blobs, model connections & policies, OAuth/IMAP-SMTP connector grants, external workers & keys, published app tokens | Access Edge & Cryptographic Vault |
| **4. Files, Memory & Knowledge** | Versioned binary file uploads & retention dates, scoped key-value domain memories with TTL, knowledge documents & text/vector chunks with ACLs & provenance chains | Capabilities Bridge & Access Edge (file/doc uploads) |
| **5. Automation, Channels & Telemetry** | Cron/interval schedules & deliveries, event triggers & deliveries, channel identity mappings & deliveries, voice call sessions, published apps/releases/runs, commit-ordered audit event logs | Scheduler, Inbound Webhook Edge, App Layer, Event Bus/Audit Logger |

---

## 4. Conceptual Entity-Relationship Views

To keep relationships readable, the entities are split into two diagrams: **Core Execution & Governance** and **Enterprise Platform (Catalog, Apps, Automation & Knowledge)**.

### 4.1 Core Execution & Governance Entities

```mermaid
erDiagram
    WORKFLOW ||--o{ TASK : "contains draft"
    WORKFLOW ||--o{ EXECUTION_RUN : "launches"
    EXECUTION_RUN ||--o| EXECUTION_RUN : "resumes from (parent)"
    EXECUTION_RUN ||--o{ RUN_TASK : "snapshots & runs"
    RUN_TASK ||--o{ TASK_ATTEMPT : "records retries"
    RUN_TASK ||--o{ ARTIFACT : "produces"
    EXECUTION_RUN ||--o{ CHECKPOINT : "saves stage progress"
    EXECUTION_RUN ||--o{ APPROVAL : "pauses for"
    EXECUTION_RUN ||--o{ ACTION_EFFECT : "governs side effects"
    EXECUTION_RUN ||--o{ USAGE_RESERVATION : "reserves spend/tokens"
    EXECUTION_RUN ||--o{ HANDOFF : "delegates child runs"
    EXECUTION_RUN ||--o{ EVENT_LOG : "emits ordered history"
    EXECUTION_RUN ||--o{ WORKER_ASSIGNMENT : "offloads remote work"
    EXTERNAL_WORKER ||--o{ WORKER_ASSIGNMENT : "claims with lease"
```

**Why Runs Snapshot Workflows:** Notice that *draft workflow* and *execution run* are separate entities. A builder may edit or even delete a workflow definition on Tuesday, yet Monday's execution run must remain completely faithful to what actually executed on Monday—including the exact prompts, agent versions, skill instructions, and task settings. That is why every run stores its own **immutable snapshot** instead of pointing live to mutable draft rows.

### 4.2 Enterprise Platform Entities

```mermaid
erDiagram
    WORKSPACE_BINDING ||--o{ MEMBER : "governs access"
    CREDENTIAL ||--o{ MODEL_CONNECTION : "authenticates"
    CREDENTIAL ||--o{ CONNECTOR_GRANT : "seals OAuth/mail tokens"
    CREDENTIAL ||--o{ MCP_SERVER : "authenticates tool host"
    CREDENTIAL ||--o{ TOOL_ACTION : "binds origin secret"
    SKILL_VERSION ||--o| SKILL_HEAD : "latest published"
    AGENT_VERSION ||--o| AGENT_HEAD : "latest published"
    TEMPLATE_VERSION ||--o| TEMPLATE_HEAD : "latest published"
    TEMPLATE_VERSION ||--o{ TEMPLATE_INSTANCE : "materializes"
    TEMPLATE_INSTANCE ||--|| WORKFLOW : "backs"
    TEMPLATE_INSTANCE ||--o{ PUBLISHED_APP : "exposes safely"
    PUBLISHED_APP ||--o{ APP_RELEASE : "pins bindings & snapshot"
    PUBLISHED_APP ||--o{ APP_RUN : "tracks user runs"
    SCHEDULE ||--o{ SCHEDULE_DELIVERY : "deduplicates slots"
    EVENT_TRIGGER ||--o{ TRIGGER_DELIVERY : "deduplicates webhooks"
    KNOWLEDGE_DOC ||--o{ KNOWLEDGE_CHUNK : "splits into passages"
    FILE_RECORD ||--o{ FILE_VERSION : "versions binary blobs"
    CHANNEL_IDENTITY ||--o{ VOICE_SESSION : "authorizes caller"
    CHANNEL_IDENTITY ||--o{ CHANNEL_DELIVERY : "deduplicates messages"
```

---

## 5. Concrete Example Records (Conceptual View)

Seeing representative rows makes the abstract model tangible.

**Example — Execution Run Record:**
| Run ID | Workflow | Parent Run | Status | Trigger Source | Started | Definition Snapshot |
|---|---|---|---|---|---|---|
| `run-101` | `weekly-briefing` | *(none)* | `INTERRUPTED` | `operator:alice` | `10:00Z` | Frozen workflow + agents + skills |
| `run-102` | `weekly-briefing` | `run-101` | `COMPLETED` | `operator:alice` | `10:15Z` | Inherited from `run-101` |

**Example — Action Side-Effect Ledger Record:**
| Idempotency Key | Run / Task | Operation | Param Digest | Status | Resolution |
|---|---|---|---|---|---|
| `act-9f2c...` | `run-101 / post-slack` | `slack.post` | `sha256:a41e...` | `UNCERTAIN` | *(awaiting operator)* |
| `act-9f2c...` | `run-101 / post-slack` | `slack.post` | `sha256:a41e...` | `RESOLVED` | `applied` by `bob` |

**Example — Versioned File & Binary Blob:**
| File ID | Latest Version | Revoked | Expires At | Size | Stored Content |
|---|---|---|---|---|---|
| `file-77` | `2` | `false` | `2027-01-25` | `9.2 MiB` | Version 1 (retained until expiry) & Version 2 bytes + SHA-256 checksum |

**Example — Knowledge Chunk with Optional Vector:**
| Doc / Chunk | Allowed Roles | Provenance | Text Snippet | Embedding |
|---|---|---|---|---|
| `doc-9 / #3` | `["operator"]` | Parent file `file-77` + upload actor | `"Revoke compromised API keys via..."` | Numeric array `[0.02, -0.14, ...]` *(or empty for BM25-only)* |

**Example — Usage Reservation:**
| Reservation ID | Day | Run | Reserved Tokens | Reserved Micro-USD | Retain on Failure | Status |
|---|---|---|---|---|---|---|
| `res-412` | `2026-12-25` | `run-102` | `2,400` | `1,800` (\$0.0018) | `true` | `SETTLED` |

---

## 6. Permanent vs. Temporary vs. Derived Data

Understanding what *survives a crash* versus what *lives only in memory* prevents dangerous operational assumptions:

| Lifetime Class | Examples | Survives Process Restart? |
|---|---|---|
| **Permanent (PostgreSQL)** | Workflow definitions, immutable run snapshots, task states/outputs, attempts, artifacts, checkpoints, approvals, action side-effect ledger, handoffs, members, encrypted credentials, model connections, connector grants, catalog versions, templates, published apps, schedules/deliveries, triggers/deliveries, files (until expiry), domain memories (until TTL), knowledge docs/chunks, audit event logs, cumulative model token totals, workspace budget & usage reservations, MCP servers, voice sessions (until retention expiry) | **Yes** *(when PostgreSQL is configured)* |
| **Expiring / Pruned Data** | Uploaded file versions (max 366-day retention), voice call sessions/transcripts, domain memories with TTL, pending OAuth states (`5 min`), browser cookies (`12 hr` max) | Files/voice/memories: **yes until pruned**; OAuth states & session signing key: **no** |
| **Volatile In-Memory Only** | Session HMAC signing key (restarts log out all browser users!), active approval wait channels, workflow overlap FIFO queue waiters, per-goal token budget counters, model-pool 30s outage cooldowns & token buckets, cached model catalogs, internal metrics collector slice, trace span ring buffer (last 500), operational alert tracker, buffered event bus queues (`1,000` / `256`), open WebSocket connections | **No** — reset/rebuilt on restart |
| **Derived Projections** | Active queue cursor view, cumulative model token totals table, commit-ordered event sequence feed, per-run latency percentiles & estimated USD cost | Token totals & event sequences persist in PostgreSQL; cost/percentile analytics recomputed on read from stored events & pricing config |

---

## 7. Complete Lifecycle State Machines for Major Stateful Entities

### 7.1 Execution Run
- **States:** `QUEUED`, `RUNNING`, `COMPLETED`, `FAILED`, `CANCELED`, `INTERRUPTED`.
- **Terminal states:** `COMPLETED`, `FAILED`, `CANCELED`, `INTERRUPTED` (immutable once reached; resuming creates a *new* child run linked via parent ID).

```mermaid
stateDiagram-v2
    [*] --> QUEUED : Admitted (API, schedule, trigger, app, voice, resume)
    QUEUED --> RUNNING : Executor claims slot & passes quota
    QUEUED --> FAILED : Quota rejected before start
    QUEUED --> CANCELED : Operator cancels while queued
    QUEUED --> INTERRUPTED : Restart on queued goal or unowned app run
    RUNNING --> COMPLETED : All stages succeed (or tolerated)
    RUNNING --> FAILED : Required task fails or fatal budget/policy error
    RUNNING --> CANCELED : Explicit cancellation
    RUNNING --> INTERRUPTED : Server crash/restart before completion
```

### 7.2 Task (Within a Run)
- **States:** `PENDING`, `RUNNING`, `WAITING_FOR_APPROVAL`, `COMPLETED`, `FAILED`, `SKIPPED`, `CANCELED`.
- **Triggers:** Dependency/condition gate skips (`SKIPPED`), worker dispatch (`RUNNING`), approval requirement (`WAITING_FOR_APPROVAL`), completion commit (`COMPLETED`), exhausted retries or hard error (`FAILED`), parent cancel (`CANCELED`).

```mermaid
stateDiagram-v2
    [*] --> PENDING : Run snapshot created
    PENDING --> SKIPPED : Unmet branch condition or blocked dependency
    PENDING --> RUNNING : Dependencies satisfied & slot acquired
    PENDING --> CANCELED : Run canceled before start
    RUNNING --> WAITING_FOR_APPROVAL : Sensitive action or manual gate
    WAITING_FOR_APPROVAL --> RUNNING : Approved & digest verified
    WAITING_FOR_APPROVAL --> FAILED : Rejected, expired, or invalidated
    WAITING_FOR_APPROVAL --> CANCELED : Run canceled while waiting
    RUNNING --> COMPLETED : Output validated & atomically saved
    RUNNING --> FAILED : Exhausted retries or non-retryable error
    RUNNING --> CANCELED : Context canceled
```

### 7.3 Human Approval
- **States:** `PENDING`, `APPROVED`, `REJECTED`, `EXPIRED`, `INVALIDATED`.
- **Triggers:** Created `PENDING` before pause; human approves (`APPROVED`) or rejects (`REJECTED`); deadline timer or server restart expires it (`EXPIRED`); parameter drift detected on wake-up marks it `INVALIDATED`. Every state except `PENDING` is terminal.

### 7.4 External Action Side-Effect
- **States:** `PENDING`, `SUCCEEDED`, `FAILED`, `UNCERTAIN`, `RESOLVED` (with resolution `applied` or `not_applied`).
- **Rule:** `PENDING` and `UNCERTAIN` block automatic retries. Only `FAILED` or `RESOLVED (not_applied)` permit re-execution.

### 7.5 Usage Reservation (Budget Accounting)
- **States:** `RESERVED`, `SETTLED`, `RELEASED`.
- **Triggers:** Created `RESERVED` prior to provider call; finalized to `SETTLED` with actual reported tokens/micro-USD after call returns; moved to `RELEASED` only on clear pre-dispatch / zero-token configuration failure (otherwise retained when `retain_on_failure` is true).

### 7.6 External Worker Assignment
- **States:** `QUEUED`, `CLAIMED`, `SUCCEEDED`, `FAILED`, `CANCELED`, `EXPIRED`.
- **Triggers:** Enqueued `QUEUED`; external worker polls with `skip locked` → `CLAIMED` (bumping lease epoch and setting deadline); matching-epoch result → `SUCCEEDED` or `FAILED`; overdue deadline → `EXPIRED`; task/run cancel or worker revocation → `CANCELED`.

### 7.7 Connector Grant (OAuth / IMAP-SMTP)
- **States:** `PENDING`, `CONNECTED`, `INSUFFICIENT_SCOPES`, `EXPIRED`, `REVOKED`, `ERROR`.
- **Triggers:** Initial enrollment (`PENDING`), successful OAuth exchange with all required scopes (`CONNECTED`), missing scopes (`INSUFFICIENT_SCOPES`), token expiry (`EXPIRED`), explicit revoke (`REVOKED` — guarded by refresh mutex so an in-flight refresh cannot resurrect a revoked grant), or upstream token failure (`ERROR`).

### 7.8 Coordination Handoff (Parent Goal → Child Step)
- **States:** `DELEGATED`, `COMPLETED`, `FAILED`, `CANCELED`.
- Recorded as `DELEGATED` *before* launching the child specialist so crashes never erase delegation history; transitions to terminal status once the child completes, fails, or is canceled.

### 7.9 Voice Call Session
- **States:** `CONSENT_REQUIRED`, `ACTIVE`, `RESPONDED`, `HANDOFF_REQUESTED`, `CANCELED`, `FAILED`, `ENDED`.
- Enforces caller consent before launching goal runs (`ACTIVE`), records reply (`RESPONDED`), escalates to human (`HANDOFF_REQUESTED`), handles hangup (`ENDED`/`CANCELED`) or error (`FAILED`), and is purged automatically after its retention window elapses.

### 7.10 Trigger Delivery (Inbound Webhook Log)
- **States:** `DISPATCHED`, `FAILED`, `REJECTED`, `DUPLICATE`.
- Recorded *only after* cryptographic signature verification and live authorization checks pass (preventing attackers from poisoning delivery deduplication records).

---

## 8. Data Consistency, Synchronization & Caching

- **Atomic Multi-Record Commits:** Completing a task writes the task status, output, and artifact together. Creating a run via trigger, schedule, app, or voice commits the run row, task snapshots, inherited artifacts, live actor verification, and deduplication record in *one indivisible transaction*—preventing phantom triggers or double-dispatched schedules.
- **Serialization Against Lost Events:** Every event appended in PostgreSQL takes a brief transaction-scoped advisory lock before assigning its monotonic sequence number and updating cumulative model token totals, guaranteeing readers never skip an out-of-order commit.
- **Optimistic Concurrency Everywhere Users Edit:** Files require a matching version tag (`If-Match`), domain memories require `expectedVersion`, connectors/schedules/triggers/voice/apps verify `updated_at`, tool actions verify `action_revision`, and Google/CRM connectors use ETags / document revisions.
- **Minimal, Safe Caching:** Only immutable or softly stale metadata is cached in memory—the provider model-list catalog (1-minute TTL, coalesced refresh), health cooldown states (30 seconds), and the UI's storage-mode flag. Execution state, permissions, revocation flags, and secrets are **never** served from stale caches during security-sensitive decisions.

---

## 9. Data Validation, Retention & Protection

- **Input & Format Validation:** Strict unknown-field rejection on JSON/YAML, maximum body sizes (`1 MiB` default; up to configured `MAX_FILE_BYTES`, default `8 MiB`, hard ceiling `64 MiB`), magic-byte sniffing on uploaded images/audio/video/PDFs, UTF-8 validity checks on text files, image pixel bounds (`1024×1024` inline), XLSX zip-bomb caps and `inlineStr` formula-injection prevention, and regex checks blocking inline secret patterns in catalog inputs.
- **Encryption & Access Control:** Secrets live encrypted inside a dedicated credentials table using AES-256-GCM bound to workspace and record identity; keys/tokens for auth are stored only as one-way SHA-256 digests. Published apps strip internal prompts/credentials and filter outputs through explicit allowlists and forbidden-key lists.
- **Retention & Pruning:** Files require an explicit expiry window between now and `366` days; voice sessions require retention expiry; both are pruned at startup *and* every 30 seconds by the background supervisor. Domain memories support optional TTL pruning. Execution runs, artifacts, action effects, and audit logs are retained indefinitely unless deleted directly from the database.

---

## 10. Actual Guarantees vs. Idealized Assumptions

To reason honestly about production risk, distinguish what the storage layer *actually guarantees* from what someone might *assume*:

| Topic | Actual Guarantee Today | Common False Assumption to Avoid |
|---|---|---|
| **Multi-tenant isolation** | Dedicated PostgreSQL schema per workspace + `workspace_binding` check | Not row-level security inside shared tables |
| **Vector knowledge storage** | Portable numeric array (`real[]`) + Go-side cosine similarity; safe BM25 fallback | **Not** native indexed `pgvector` SQL ANN search (`vector(N)`, HNSW, `<=>`) |
| **Owner-epoch fencing** | Enforced on durable run, task, event, and worker mutations | Bypassed on some admin/legacy writes (members, credentials, MCP servers, non-run edits) |
| **Postgres vs. Memory parity** | Broad functional parity across 21 interfaces | Small known gaps exist (e.g., memory `FinishRun` omits canceling worker assignments; Postgres `ListFiles` drops `SourceFile` lineage; `ReleaseUsage` missing-ID return differs) |
| **Browser session persistence** | Signed 12-hour cookie with CSRF token | Ephemeral per-process signing key logs out all users on restart; no server-side revocation list |
| **Observability durability** | Token totals & event logs persist in PostgreSQL | Metrics collector slice, trace span buffer (500), and alert tracker are **in-memory only** |
| **Single-executor assumption** | Strongly enforced via advisory lock + owner epoch | Multiple active executor replicas cannot share one PostgreSQL schema yet |

---

## 11. Data Lifecycle, Consistency & Recovery Questions

Test your grasp of the data architecture:

1. Why does every execution run copy a full snapshot of its workflow, agents, and skills instead of linking directly to the editable workflow table?
2. Why does the platform use separate database schemas per workspace rather than a single shared table with a `workspace_id` column?
3. Trace what happens to each entity when the server crashes mid-run and restarts: (a) a `RUNNING` execution run, (b) a `PENDING` approval, (c) a `PENDING` side-effect ledger row, (d) a `RESERVED` budget hold with `retain_on_failure = true`, and (e) an in-memory browser session cookie.
4. Why must a **task's status**, **task output**, and **produced artifact** be committed inside one transaction?
5. Explain why `connector_grants` uses a lock during OAuth token refresh to prevent a race with revocation.
6. What is the difference between a **primary key**, a **composite foreign key**, and a **unique deduplication constraint**—and give one real example of each in this project?
7. If you inspect a backup taken on plain `postgres:17-alpine`, why do knowledge embeddings still restore cleanly without needing the `pgvector` extension installed?
8. Why does the system treat `UNCERTAIN` as a non-retriable state on `action_effects` rather than automatically resetting it to `PENDING` after a restart?
