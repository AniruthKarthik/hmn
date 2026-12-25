# Phase 8 — Architecture Review, Trade-Offs & Evolution Roadmap

> **How to Read This Guide:** This document evaluates LLM Orchestrator the way a principal architect reviews a real production codebase: examining *why* major decisions were made, comparing each against genuine alternatives explained from first principles, distinguishing **documented motivations** from **reasoning inferred from the implementation**, listing concrete flaws without sugar-coating them, and laying out a prioritized redesign plan tied strictly to actual bottlenecks rather than fashionable buzzwords.

---

## Part 1 — Significant Design Decisions & Trade-Off Analysis

> **Evidence Note:** The project's own design-decisions summary records ten structural choices (separate immutable runs, persist-before-202, stage frontiers, explicit resume, commit-before-live-delivery, HttpOnly cookie sessions, one executor per schema, durable schedule admission, persisted authorization evidence, and conservative prompt budgeting). Choices beyond those ten—such as language selection, modular monolith layout, Go-side vector search, and stdlib dependencies—are **inferred from the implementation** rather than claimed as explicit author intent.

### Decision 1 — Modular Monolith vs. Microservices vs. Serverless Functions *(Inferred)*
- **Problem & Choice:** Orchestrate web APIs, DAG execution, scheduling, approvals, RAG, connectors, and media inside **one compiled server process** divided into internal modules, rather than splitting each subsystem into separate network services or cloud functions.
- **How alternatives work:** *Microservices* run each concern (scheduler, approvals, RAG, connector gateway) as its own independently deployed process communicating over HTTP or message queues. *Serverless functions* execute short-lived stateless tasks on demand in a managed cloud with zero always-on server.

| Approach | Strengths | Weaknesses |
|---|---|---|
| **Modular Monolith *(Chosen)*** | Simple deployment (1 binary + DB); zero internal network latency; local ACID transactions across subsystems; easy local dev & debugging | Single process memory/CPU blast radius; must scale whole server together; media OCR/`ffmpeg` competes with API traffic |
| **Microservices** | Independent team ownership & scaling; isolate heavy media workers natively | Distributed transactions become hard; huge operational overhead (service discovery, tracing, versioning, retries between internal calls) |
| **Serverless Functions** | Zero idle cost; automatic per-task elasticity | Hard to hold long-lived WebSocket streams, advisory locks, in-memory approval waits, or stateful 15s schedulers; cold-start latency |

- **When to choose an alternative:** Split out **media/OCR/video** and **untrusted tool execution** into separate worker services once heavy jobs start hurting API latency—without splitting the whole control plane into microservices.

---

### Decision 2 — Go + Minimal Standard-Library Dependencies & React SPA *(Inferred)*
- **Problem & Choice:** Build the backend in **Go** using standard-library HTTP routing and hand-written SQL (only 8 direct external libraries) and the frontend as a **React + TypeScript single-page application**.
- **How alternatives work:** *Python* dominates AI prototyping libraries (rich ML/OCR ecosystems) but has heavier runtime packaging and historically trickier high-concurrency threading. *Heavy web frameworks & ORMs* generate boilerplate and hide SQL queries behind object abstractions. *Server-rendered HTML templates* generate pages on the backend without a separate JavaScript build step.

| Approach | Strengths | Weaknesses |
|---|---|---|
| **Go + stdlib + React SPA *(Chosen)*** | Single static binary; native lightweight concurrency (`goroutines`) + built-in race detector; predictable SQL locks & exact query plans; rich interactive DAG canvas in browser | Verbose error handling & hand-written SQL parity maintenance; fewer native AI/document libraries (requires shelling out to `poppler`, `tesseract`, `ffmpeg`) |
| **Python + Framework** | Native ML/PDF/embedding libraries; fast prototyping | Larger container images; weaker compile-time safety; trickier race/concurrency guarantees |
| **ORM-Based Backend** | Faster CRUD scaffolding | Obscures `FOR UPDATE`, `SKIP LOCKED`, advisory locks, and exact index usage critical to fencing and budgets |

- **When to choose an alternative:** If core innovation moves from *reliable execution orchestration* to *heavy local ML inference or Python-native data science pipelines*, delegating ML workers to Python services makes sense.

---

### Decision 3 — Dedicated Schema per Workspace vs. Row-Level Security vs. Separate Databases *(Documented + Inferred)*
- **Problem & Choice:** Host up to 100 workspaces inside one PostgreSQL server by giving each workspace its **own dedicated schema** pinned at the connection level, validated by a single workspace-binding row.
- **How alternatives work:** *Shared tables with Row-Level Security (RLS)* keep one set of tables and attach database policies filtering every query by current tenant ID. *Database-per-tenant* runs completely separate PostgreSQL databases (or clusters) per customer.

| Approach | Strengths | Weaknesses |
|---|---|---|
| **Schema-per-Workspace *(Chosen)*** | Strong namespace isolation; zero risk of a forgotten `WHERE tenant_id = ?` leaking rows; easy per-tenant backup/drop; single DB cluster cost | Migrations must run once per schema; each workspace opens its own connection pool; awkward for cross-tenant analytics |
| **Shared Tables + RLS** | Single migration, single pool, scales smoothly to 10,000+ small tenants | Subtle policy misconfiguration risks leaks; harder to back up or restore a single tenant independently |
| **Separate DB per Tenant** | Maximum physical blast-radius & regulatory isolation | Highest cost, connection overhead, and operational orchestration complexity |

- **When to choose an alternative:** At **1,000+ small workspaces**, move to shared tables with RLS (and a single pooled connection layer) because per-schema migrations and per-workspace connection pools stop scaling cleanly.

---

### Decision 4 — Dual Storage Contract (PostgreSQL + Default In-Memory Store) *(Inferred)*
- **Problem & Choice:** Abstract 21 storage sub-interfaces behind one contract with both **PostgreSQL** and a **volatile in-memory store** (default when no database URL is set).
- **How alternatives work:** *PostgreSQL-only* requires a running DB (often Docker) for every developer run and test. *Embedded SQLite* stores real SQL durably in one local file without needing a separate server.

| Approach | Strengths | Weaknesses |
|---|---|---|
| **Dual PG + Memory *(Chosen)*** | Zero-dependency first run (`make run`), fast unit tests, self-contained `orch` CLI | Maintaining **two** implementations causes subtle behavioral drift (12 verified parity gaps in Phase 1!) |
| **PostgreSQL-Only** | Zero parity bugs; real SQL locks/constraints tested everywhere | Slower developer onboarding; requires DB container for smoke tests |
| **Embedded SQLite + PG** | Local persistence without external DB server | Still has SQL dialect divergence (`advisory locks`, `SKIP LOCKED`, `jsonb`, `real[]`) |

- **When to choose an alternative:** If parity bugs continue multiplying, keep the memory store strictly for narrow unit tests or run an ephemeral PostgreSQL instance in local dev while adding shared contract-test suites that assert identical behavior across both stores.

---

### Decision 5 — Single Fenced Executor per Schema (`owner_epoch`) vs. Multi-Executor Queue vs. Temporal *(Documented)*
- **Problem & Choice:** Enforce **strictly one active executor per PostgreSQL schema** using a session advisory lock plus monotonic `owner_epoch` fencing, rather than coordinating multiple competing executors or adopting an external durable workflow engine (like Temporal).
- **How alternatives work:** *Multi-executor distributed queues* lease individual runs/tasks to any healthy worker node using heartbeats and database leases. *External workflow engines* (Temporal/Cadence) run a dedicated cluster storing event-sourced replay histories.

| Approach | Strengths | Weaknesses |
|---|---|---|
| **Single Fenced Executor *(Chosen)*** | Dramatically simpler admission queues, in-memory approval waits, and scheduler ownership; zero extra cluster to operate; ironclad split-brain protection | Hard horizontal ceiling: one process owns all active execution for a given schema; restarts interrupt every active run in that workspace |
| **Multi-Executor Lease Queue** | Seamless horizontal scaling & rolling deploys without interrupting active runs on other replicas | Much harder approval wake-up routing, overlap queueing, fencing per-run instead of per-schema, and scheduler leader election |
| **External Engine (Temporal)** | Battle-tested durable execution, timers, retries, and horizontal scaling out of the box | Heavy operational footprint; strict deterministic-code replay constraints; huge learning curve for self-hosted teams |

- **When to choose an alternative:** Move to **per-run leasing across multiple executors** when a single workspace exceeds one machine's memory/CPU or needs zero-interruption rolling deployments.

---

### Decision 6 — Rigid Kahn Stage Frontiers vs. Dynamic Ready-Queue DAG Scheduler *(Documented)*
- **Problem & Choice:** Group tasks into static **sorted parallel stages** (Stage 0 → Stage 1 → Stage 2), executing Stage `k+1` only after *every* task in Stage `k` finishes, and running `for_each` loops sequentially.
- **How alternatives work:** A *dynamic ready-queue scheduler* launches any task the instant its own direct prerequisites finish—even while unrelated slower branches from earlier levels are still running.

| Approach | Strengths | Weaknesses |
|---|---|---|
| **Rigid Stage Frontiers *(Chosen)*** | Deterministic plans; trivial stage-level progress checkpoints; clean frozen artifact snapshots preventing sibling races | Straggler effect: one 90s task in Stage 1 stalls an unrelated Stage 2 task whose own prerequisite took 2s |
| **Dynamic Ready-Queue** | Better overall wall-clock utilization on skewed graphs | Harder to define clean stage checkpoints and reproducible artifact visibility across concurrent waves |

- **When to choose an alternative:** When workflows regularly combine fast and very slow parallel branches (e.g., 1s lookup alongside 5-minute video transcription), switching to per-task readiness with explicit prerequisite-only artifact passing cuts total latency significantly.

---

### Decision 7 — Explicit Resume & Fail-Closed Ledger vs. Automatic Crash Replay *(Documented)*
- **Problem & Choice:** After a restart, **never automatically re-run previously `RUNNING` workflows**; mark them `INTERRUPTED`, mark pending external actions `UNCERTAIN`, and require explicit human resolution and resume.
- **How alternatives work:** *Automatic crash replay* restarts incomplete workflows immediately on boot to maximize hands-off availability.
- **Trade-off:** Automatic replay risks **double-billing paid AI calls** and **sending duplicate irreversible emails/messages**. This project explicitly favors **safety and cost control** over unattended auto-resume—except for `QUEUED` ordinary workflows that had never started running yet. That is a sensible default for AI workflows with real side effects; it becomes undesirable only for strictly idempotent, read-only high-availability pipelines that operators want auto-healed without manual clicks.

---

### Decision 8 — Best-Effort Live WebSocket + Cursor Recovery vs. Message Broker *(Documented)*
- **Problem & Choice:** Commit events to PostgreSQL first (serialized by an advisory lock), then push best-effort notifications over an in-memory WebSocket hub that disconnects slow clients—letting them catch up via cursor polling.
- **How alternatives work:** A *persistent message broker* (Kafka, NATS, Redis Streams) decouples producers from consumers with durable replayable topics outside the application database.

| Approach | Strengths | Weaknesses |
|---|---|---|
| **PG Commit + Best-Effort WS *(Chosen)*** | Zero extra infrastructure; durable ordered history guaranteed by ACID DB; slow browsers never stall execution | Event insert lock serializes writes per schema; multi-node fanout would require a shared pub/sub bus |
| **Dedicated Broker (Redis/NATS/Kafka)** | Massive event throughput; durable consumer groups; easy multi-node WebSocket fanout | Extra stateful cluster to deploy, secure, monitor, and back up; dual-write consistency risk between DB and broker |

- **When to choose an alternative:** Introduce Redis/NATS pub/sub only when moving to **multiple executors/API replicas** or sustained bursts above thousands of events/second per workspace.

---

### Decision 9 — Go-Side Hybrid BM25 + `real[]` Vector Search vs. Native `pgvector` / Vector DB *(Inferred)*
- **Problem & Choice:** Store optional embedding vectors as standard PostgreSQL numeric arrays (`real[]`), run a best-effort `CREATE EXTENSION IF NOT EXISTS vector` block that silently no-ops if absent, and compute BM25 + cosine similarity **in Go** over paged rows (128/page).
- **How alternatives work:** *Native `pgvector` indexing* stores `vector(N)` columns with HNSW/IVFFlat approximate nearest-neighbor indexes executed in SQL (`<=>`). *Dedicated vector DBs* (Qdrant, Pinecone, Milvus) offload similarity indexing to a specialized cluster.

| Approach | Strengths | Weaknesses |
|---|---|---|
| **Go-Side `real[]` + BM25 *(Chosen)*** | Works out of the box on plain `postgres:17-alpine`; zero extra service; clean backup/restore; easy exact ACL filtering before scoring | Linear $O(C \cdot d)$ scan & memory paging; breaks down past tens of thousands of chunks per workspace |
| **Native `pgvector` + HNSW** | Sub-10ms indexed ANN search inside PostgreSQL with transactional consistency | Requires `pgvector` container image; filtered ACL + HNSW requires careful tuning to avoid recall loss |
| **Dedicated Vector DB** | Scales to hundreds of millions of vectors | Separate infrastructure, sync lag, harder transactional ACL/provenance consistency |

- **When to choose an alternative:** For a real production RAG deployment above ~50k chunks per tenant, migrate to a real `vector(N)` column + HNSW index (keeping `real[]` only as fallback or removing it once standardized on `pgvector/pgvector:pg17`).

---

### Decision 10 — Ephemeral Cookie Sessions + AES-GCM Vault + OIDC Subject Mapping *(Documented + Inferred)*
- **Problem & Choice:** Issue browser sessions using an `HttpOnly` HMAC cookie signed with a per-process random key (plus CSRF checks), encrypt stored secrets with AES-256-GCM bound to workspace+record ID, and map SSO users strictly by issuer+subject digest.
- **How alternatives work:** *Database-backed sessions* persist session tokens for instant revocation and survival across restarts. *External Key Management Systems (KMS)* (AWS KMS, HashiCorp Vault) store master keys inside dedicated hardware/managed services with automatic rotation and audit trails.
- **Trade-off:** Ephemeral signing keys require zero extra tables, **but** log out every browser user on every deploy and prevent horizontal API scaling without sticky sessions. Keeping `VAULT_KEY` in environment variables is simple for self-hosting, **but** lacks managed envelope encryption and automatic key rotation.

---

## Part 2 — Honest Critical Evaluation of the System

### 2.1 Security & Isolation Weaknesses
1. **Unchecked connector grants in webhook automation:** Webhook automation resolves OAuth tokens without checking revocation, expiry, delegated ownership, or scopes. *Fix:* Route it through the exact same strict token validation helper used by other connectors.
2. **Literal-IP-only SSRF check:** Outbound URL checks examine only literal IP addresses and `"localhost"`, allowing DNS names resolving to loopback or cloud metadata (`169.254.169.254`) through if listed in `allowedHosts`. *Fix:* Validate resolved IPs inside a custom dial-time network dialer (preventing DNS rebinding too).
3. **Permissive HTTP redirects on credentialed connectors:** Google, Slack, Discord, WhatsApp, and CRM clients allow up to 3 redirects within allowed hosts instead of refusing redirects entirely when carrying credentials. *Fix:* Standardize on a no-redirect HTTP client for all credentialed requests.
4. **Empty caller bypass on delegated checks:** Eleven connector helpers skip delegated-user ownership checks when internal caller identity is blank. *Fix:* Fail closed whenever a delegated grant is resolved without a non-empty caller ID.
5. **Unfenced autonomous goal prompt:** Goal text enters the planner prompt without `<untrusted_data>` fencing. *Fix:* Wrap goal input in the existing fencer and preserve clear instruction boundaries.
6. **Missing global edge protections:** The Go server lacks global HTTP rate limiting and security headers (HSTS, `X-Frame-Options`, global CSP), and omits `X-App-Token` from CORS allowed headers. *Fix:* Add lightweight middleware for security headers and configurable rate limits, plus add `X-App-Token` to CORS headers.
7. **Unredacted unwrap & legacy logger:** Error unwrapping on redacted wrappers can leak underlying response errors; the legacy console event logger prints raw payloads; `redact.go` skips typed Go maps/slices and misses patterns like `AKIA...`, JWTs, and DB passwords in URLs. *Fix:* Scrub inside unwrap/error paths, remove or redact the legacy logger, and extend redaction recursively over typed containers.
8. **Stdio MCP isolation weaker than sandbox helper:** Local stdio MCP servers inherit `PATH`/`HOME`/`TMPDIR`/`LANG` without scratch-dir isolation or process-group termination. *Fix:* Reuse the process-group kill and minimal-env isolation pattern already built for media subprocesses.

### 2.2 Correctness & Behavioral Bugs
1. **Non-OpenAI adapters advertise tool support they lack:** Anthropic, Gemini, and Groq declare tool calling supported without translating tools or tool calls—misleading routing decisions and breaking workflows that select those providers for agent loops. *Fix:* Either implement tool translation in those three adapters or flip their advertised flag to `false` until implemented.
2. **Unwired MCP write-tool approval helper:** Production binding paths never call the helper that authorizes side-effecting MCP tools, blocking legitimate approved MCP writes. *Fix:* Wire MCP write tools into the existing human-approval digest flow.
3. **Goal coordinator approval dead-end:** A goal step marked `RequiresApproval` emits an event and blocks siblings without any continuation mechanism—and can finalize the parent run as `COMPLETED` when zero specialists ran! *Fix:* Introduce an explicit `WAITING_FOR_APPROVAL` parent/step state or reject `RequiresApproval` steps cleanly until continuation exists.
4. **`Store` parity gaps (12 documented mismatches):** Including memory `FinishRun` omitting worker-assignment cancellation, Postgres `ListFiles` losing `SourceFile` lineage, `ReleaseUsage` missing-ID mismatch, and ignored JSON decode errors in several scanners. *Fix:* Add a single parameterized contract-test suite executed identically against both implementations.
5. **`owner_epoch` fencing gaps:** Several admin/legacy mutations (members, credentials, MCP servers, non-run edits) bypass the epoch check, while read-only `CheckRunQuota` takes it unnecessarily.
6. **Workspace token-estimate mismatch:** The workspace budget estimator omits image and tool-definition tokens (unlike the per-goal estimator), allowing temporary under-reservation until settlement.
7. **SSE RPC map leak & internal metrics type bug:** Failed SSE requests leak pending response channels until stream close; `MetricsEventHandler` silently drops `int64`/`float64` token counts; `RetryPolicy` exponential math lacks overflow clamping.

### 2.3 Scalability & Operational Constraints
1. **Single-executor-per-schema lock:** Prevents multi-replica horizontal scaling and zero-downtime rolling updates without interrupting active runs.
2. **Default `pgxpool` sizing × 100 workspaces:** Risk of connection-limit exhaustion on PostgreSQL in shared hosting.
3. **Go-side linear vector scan:** Unsuitable for large RAG corpora (100k+ chunks per workspace).
4. **Heavy media subprocesses co-located with API server:** OCR and `ffmpeg` spikes can degrade HTTP/WS responsiveness.
5. **Ephemeral session key & unbounded in-memory metrics/alerts:** Restarts wipe sessions, active alerts never expire, and the internal metrics slice grows indefinitely.
6. **Operational drift:** `scripts/backup-restore-drill.sh` defaults to migration `42` (should be `45`), `docker-compose.yaml.example` omits Slice 1–5 env vars, `ui/nginx.conf` hardcodes `9m` upload cap without automated check, and `README.md`/`architecture.md`/`todo.md` contain stale claims.

### 2.4 Unnecessary Complexity & Incomplete Features
- **Dead / unused hooks:** `internal/plugin` registry (never registered anywhere), `dag.ErrDuplicateTask`, `Agent.Memory`, `NewShortTermMemory`, `dsl.WorkflowDefinition.InputSchema` (parsed and discarded), `StreamChunk` (no `Stream` method on `Provider`).
- **Hardcoded built-in dispatch:** Most built-in workers bypass `WorkerRegistry` lookup, creating asymmetric extensibility.
- **UI gaps:** No screens for `/api/v1/mcp/servers` or `/api/v1/decisions/classify`, no domain-memory explorer on `ArtifactsPage`, no `openrouter` entry in UI model types, stale env catalog in Command Palette, inconsistent raw-role checks on 3 pages, and missing `withCredentials` on the Axios client.
- **Minimal stubs:** `CapabilityAwareRouter` is alphabetical sort only; `social.*` requires a loopback gateway; `writeSimplePDF` is ASCII-only Helvetica.

---

## Part 3 — Prioritized Redesign Roadmap (Driven by Need, Not Hype)

### Tier 1 — Fix Immediately (Correctness, Security & Honesty; Low Architectural Cost)
- Close the **security bugs**: `automation.invoke` grant checks, dial-time DNS-safe SSRF guard, no-redirect credentialed clients, fail-closed empty caller check, goal prompt fencing, stdio MCP process-group isolation, global security headers + basic rate limiter, and `redactedError.Unwrap()`.
- Align **truthful contracts**: set `SupportsTools = false` (or implement translation) on Anthropic/Gemini/Groq; wire `WithMCPWriteApproval` into approval gates; fix goal `pendingApprovals` finalization; sync `backup-restore-drill.sh` (`45`), `docker-compose.yaml.example`, `ui/types/models.ts` (`openrouter`), and `searchCatalog.ts`.
- Remove or wire dead code (`internal/plugin`, `InputSchema` validation) and fix the small bugs (`ListFiles` lineage, `FinishRun` assignment cancel in memory, SSE map leak, `estimateRequestTokens` images/tools).
- Add explicit `pgxpool` sizing caps configurable via environment (`DB_MAX_CONNS`).

### Tier 2 — Scale to 10×–50× Load (Targeted Evolution, Still Simple)
- **Native `pgvector` Indexing:** Switch `embedding` to a real `vector(N)` column with HNSW index on `pgvector/pgvector:pg17` (and embed auto-indexed document/OCR/video outputs with surfaced error warnings).
- **Persistent Sessions & Observability:** Move browser sessions to PostgreSQL (eliminating restart logouts and enabling multi-replica API servers); replace the unbounded in-memory metrics slice with bounded/aggregated counters and optional OpenTelemetry export; expire resolved/stale alerts.
- **Isolate Heavy Media Workers:** Offload PDF OCR and `ffmpeg` video jobs onto existing **external leased workers** so CPU/memory spikes stop contending with the API/scheduler process.
- **Dynamic Ready-Queue DAG Option:** Allow tasks to start immediately when *their own* prerequisites finish instead of waiting on slow unrelated stage siblings.
- **Complete Missing UI Surfaces:** Add settings panels for MCP server registry, Decision Classifier, and domain memory explorer.

### Tier 3 — Enterprise / Multi-Region Guarantees (Only When Workload Demands It)
- **Per-Run Distributed Leasing (Multi-Executor per Schema):** Replace the schema-wide advisory lock with per-run lease epochs so multiple orchestrator replicas execute different runs within the *same* workspace simultaneously and rolling restarts do not interrupt active runs.
- **Shared Pub/Sub Fanout (e.g., Redis/NATS):** Broadcast committed events across multiple API/WebSocket nodes so browsers stay live regardless of which replica holds their socket.
- **Database-Backed Approval Waiters:** Replace in-memory wait channels with durable event-driven wakeup so approvals survive deployments and span multiple replicas.
- **KMS / Envelope Encryption & RLS Migration:** Integrate cloud KMS for master-key rotation, and only adopt RLS inside shared tables if tenant count climbs into the thousands per cluster.

---

## Architecture Defense Questions & Hypothetical Redesign Scenarios

1. **Defend Without Pretending It's Perfect:** A reviewer asks, *"Why didn't you just build this on Kubernetes microservices with Kafka and Temporal from day one?"* Give a grounded 60-second answer citing the real strengths *and* naming the exact point where this monolith must evolve.
2. **Design Trade-Off Drill:** Explain why `docs/design-decisions.md` favors **explicit resume** and **commit-before-live-delivery**—and describe a specific real-world customer workload where those exact choices would be *inferior* to alternatives.
3. **Spot the Biggest Risk Today:** Among all flaws found in Part 2, choose the **top 3** you would fix before exposing this server to untrusted multi-team production traffic, and justify the ordering.
4. **Redesign Scenario A (100× RAG Scale):** A customer wants to upload 2 million internal PDF pages per workspace with sub-200ms hybrid search and strict per-role ACLs. What breaks first in the current architecture, and what is the *smallest* realistic redesign that solves it?
5. **Redesign Scenario B (Zero-Downtime Deploys):** A team deploys 10 times a day and complains that every deploy logs out operators and interrupts 20-minute workflows. Outline the exact three architectural changes (in priority order) needed to eliminate both pain points.
6. **Redesign Scenario C (10,000 Small Workspaces):** Explain why the current `WORKSPACES_JSON` + schema-per-workspace + per-workspace `pgxpool` model cannot run 10,000 free-tier tenants on one server, and sketch the tenant-model redesign required.

