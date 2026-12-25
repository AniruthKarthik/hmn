# Phase 7: Systems Engineering Principles, Reliability & Failure Analysis

> **Core Architecture** (7/10) · [Home](../README.md) · ← [Data & Consistency](06-data-and-consistency.md) · [Trade-Offs & Critique](08-tradeoffs-and-critique.md) →

## Current implementation reference

The latest verification used PostgreSQL 17.12 and the local browser fixtures. The running guarantees and unresolved recovery boundaries are recorded in the checkpoint map. [Checkpoint and reading order](../README.md).


## Real files and current foundation reference

F05 adds versioned binary files, workspace-bound handles, upload/download APIs, immutable revisions, expiry and revocation. The compiled file.create, file.read and file.write workers pass handles between tasks and runs. See [01-foundations-phase-f.md](../02-enterprise-platform/01-foundations-phase-f.md) for the full current contracts, call traces, limits and verification evidence. Earlier descriptions of JSON task outputs still apply to those existing artifacts.


 
## Durable execution admission and recovery

F04 preserves QUEUED admissions across a process crash. After the listener binds and all workspaces initialize, the owning runtime loads their immutable definitions and inherited artifacts and starts them once. Previously RUNNING work becomes INTERRUPTED. Committed task results remain available, and incomplete or uncertain work requires explicit continuation subject to the F06 effect ledger and reconciliation rules. Migration 18 stores owner_epoch. Database execution writes compare the active generation while holding a shared row lock, so results from an old runtime cannot commit after ownership transfer.

Overlap defaults to reject. WORKFLOW_OVERLAP_JSON in a self-hosted deployment or workflowOverlap in a shared workspace manifest can select queue for individual workflow IDs. Queued executions wait FIFO. Admission is capped at 64 reservations per workspace and eight waiting runs per workflow. Definition edits retain exclusive admission. Waiting runs can be canceled before they start. Graceful shutdown cancels admitted work. Forced process loss leaves unclaimed work available for startup recovery. Each tenant has an independent task limiter. F08 adds remote worker claims and result leases.



## Identity and credential HTTP contracts

GET /api/v1/session reports the current workspace, member, role, CSRF token and ssoEnabled. POST establishes a built-in user session. GET /api/v1/sso/start begins sign-in and GET /api/v1/sso/callback completes it. Owner-only GET/POST /api/v1/members and PUT/DELETE /api/v1/members/{id} manage identities. Owner-only PUT/DELETE /api/v1/credentials/{id} manages encrypted provider grants. REST permissions follow registered route patterns. WebSocket listeners attach to the selected workspace event bus and revoked memberships close active registered sockets.


## Workspace access (F02)

The WebSocket handler registers member sockets and rechecks membership after registration to cover concurrent revocation. Authentication errors reject new requests. Revoking an identity prevents future control operations while a previously admitted run belongs to the workspace.

## Workspace ownership (F01)

An owner mismatch stops startup. A named workspace also stops on PostgreSQL initialization failure even if memory fallback was enabled. The legacy default deployment retains its opt-in fallback for ordinary database outages.

This guide analyzes the **systems-engineering foundations, runtime reliability mechanisms, security defenses, observability pipelines, and verification strategies** implemented inside the **Large Language Model (LLM) Orchestrator**, building on [01-repository-overview.md](01-repository-overview.md) through [06-data-and-consistency.md](06-data-and-consistency.md). Rather than treating software design as an idealized wish list, every mechanism is examined strictly against what the running system enforces—covering both the guarantees it provides and the exact conditions under which those guarantees stop holding.

---

## 1. Concurrency and Parallelism

### First Principles: Overlapping Work vs. Simultaneous Execution
Modern servers handle many tasks at once. **Concurrency** means structuring a program so multiple independent activities can make progress during overlapping time periods (for example, pausing one task waiting on a remote network reply while advancing another). **Parallelism** means physically executing multiple computations at the exact same instant across multiple processor cores or independent remote services.

Without controlled concurrency, a system either processes workflows one-at-a-time (terrible throughput when remote **Artificial Intelligence (AI)** calls take seconds per step) or spawns unrestricted concurrent tasks that exhaust operating-system sockets, memory, and external vendor rate quotas.

### How the Project Implements It
The orchestrator layers three distinct forms of concurrency and parallelism:
1. **Multi-Workflow Server Concurrency (`64` Active Workflows):** An embedded web server accepts incoming requests concurrently across lightweight worker threads, allowing up to `64` distinct workflows to run concurrently in flight.
2. **Stage-Wave Task Parallelism (`100` Stage Workers):** Within each single workflow, the planner groups independent tasks of a **Directed Acyclic Graph (DAG)** into numbered stage waves. A bounded pool of up to `100` worker units per stage pulls independent tasks concurrently using an atomic shared index counter, ensuring zero spin-waiting or uneven manual partitioning.
3. **Intentionally Sequential Bounded Loops:** When a single task iterates over an extracted list of items, those items run **one after another sequentially** rather than fanning out in parallel—keeping partial loop accumulation simple and limiting burst spikes from one looping node.

> [!NOTE]
> **Concurrency Limits & Trade-Offs:** Each browser live connection runs two concurrent loops (a reader loop processing incoming ping replies/disconnects, and a writer/heartbeat loop sending events). Conversely, when running in server mode, central event-bus delivery deliberately uses **only `1` sequential dispatch worker** (whereas the standalone **Command-Line Interface (CLI)** uses `10`), trading raw event-dispatch parallelism for guaranteed causal ordering across subscribers.

---

## 2. Synchronization and Coordination

### First Principles: Preventing Destructive Interference
When two concurrent activities read and modify shared state at the same instant, **race conditions** occur: one writer silently overwrites another, or a reader observes half-updated memory ("torn reads"). Preventing races requires **synchronization**—coordinating *when* and *how* shared state can be touched:
- **Mutual Exclusion Locks (Mutexes) & Reader-Writer Locks:** Allow either one exclusive writer or many concurrent readers to hold access to an in-memory object at once.
- **Counting Semaphores:** Maintain a fixed pool of numeric permits; workers borrow a permit before touching a scarce resource and return it immediately afterward, capping active parallelism without blocking unrelated tasks permanently.
- **Cooperative Advisory Locks (Database):** Application-chosen locks stored inside a relational database, used either per long-lived database session (to coordinate leader election across containers) or per short database transaction (to serialize order-sensitive commits).
- **Conditional (Optimistic) State Guards:** Updates that succeed *only* if the target row still holds its expected prior state (for instance, transitioning from queued to running only if still queued).

### How the Project Coordinates State

```mermaid
flowchart TB
    Start(["Server Startup"]) -->|1. Dedicated Session Lock| DB[("Relational Database")]
    Req["Hypertext Transfer Protocol (HTTP) / Execution Request"] -->|2. Workflow Reservation Cap 64| MemLock["In-Memory Workflow Locks"]
    MemLock -->|3. Transaction Commit| DB
    Worker["Stage Worker Pool Cap 100"] -->|4. Conditional Approval & Pause| WaitCh["In-Memory Decision Channel"]
    Worker -->|5. Single-Attempt Critical Section| Sem["Global Concurrency Semaphore Cap 100"]
    Sem --> Provider["External AI Provider HTTP Call"]
    Sem -.->|Released Immediately Before Retry Sleep| Worker
```

1. **Multi-Process Leadership Lock:** At server boot against PostgreSQL, a dedicated database connection requests a non-blocking **session-level advisory lock** keyed to the hashed database name and schema namespace. If a second container boots against the same schema while the first is still running, startup aborts cleanly instead of permitting split-brain overwrites.
2. **Per-Workflow Reservations (`64`-Slot Cap):** Launching, updating, or deleting a workflow must first acquire its exclusive in-memory reservation—making it impossible to edit a workflow definition while an execution of that same workflow is active.
3. **Tightly Scoped Counting Semaphore (`100` Permits Default):** The global concurrency limiter is acquired **only inside an individual external model attempt** immediately before invoking provider adapters, and released via guaranteed cleanup the instant that single network call returns. It is **never** held across human approval pauses or retry backoff sleeps!
4. **Human Approval Commit-First Signaling:** Workers pausing for approval register a private one-slot signaling channel in memory *after* saving the pending approval durably. When an operator approves or rejects, the server executes the conditional database update (`pending -> approved/rejected` while run is still active) **before** sending on that in-memory channel—preventing stale phantom approvals after timeouts.
5. **Transaction Sequence & Shared-Row Database Coordination:** Every durable run-task update takes a **shared row lock** on its owning active execution row, while audit writes acquire a **transaction-level advisory lock** before assigning monotonic identity sequence numbers so concurrent commits never create out-of-order cursor gaps.
6. **Coordinated Graceful Shutdown (`30s` Window):** Upon receiving a termination signal, shutdown executes an ordered teardown: reject new admissions -> cancel live HTTP requests and WebSockets -> stop the overdue-task watchdog -> close HTTP listeners -> wait for active reservations to finish/persist final canceled states -> drain the Event Bus and buffered subscribers -> release the startup schema lock.

### When Guarantees Break Down
- **Split Storage / Uncoordinated In-Memory Runs:** Two separate processes using in-memory mode have no shared database advisory lock, and no distributed cluster consensus exists for multi-node active-active scaling against a single PostgreSQL schema.
- **Cross-Process Human Approval State:** In-memory approval notification channels vanish on process death; therefore approvals cannot survive restarts without failing into expiration cleanly.

---

## 3. Reliability and Fault Tolerance

### First Principles: Containing Blast Radius
Complex distributed workflows inevitably encounter partial failures: a plugin crashes, a model provider returns nonsense, or one slow browser stalls its network connection. **Fault tolerance** ensures that localized glitches remain contained rather than taking down unrelated workflows, other users, or the host process. Key patterns include **fault containment boundaries** (isolating crashable work behind recovery wrappers), **bulkheads** (partitioning shared capacity so one stalled consumer cannot starve the whole system), and **fallbacks** (switching automatically to secondary alternatives when primary paths fail).

### How the Project Isolates Failures
1. **Three-Layer Panic Recovery:** Unexpected runtime crashes inside custom tasks, reliability wrappers, or event subscribers are trapped locally inside protective recovery boundaries—converting unrecoverable runtime panics into ordinary structured errors rather than crashing the entire server process.
2. **Configurable Two-Level Failure Rules (`Fail-Fast` vs. `Continue-on-Failure`):** Unless overridden to continue on failure, one failing task triggers immediate stage cancellation so healthy sibling branches stop wasting Application Programming Interface (**API**) budget. Crucially, workflow-wide continuation keeps independent branches running, while the overall run verdict still turns `failed` unless the *specific failing task itself* explicitly opted to continue.
3. **Three-Valued Dependency Gating:** Downstream tasks cleanly distinguish *expected conditional skips* (allowing optional `"any"`-join summary nodes to continue) from *upstream crashes or cancellations* (which block downstream joins so incomplete corrupted data never masquerades as success).
4. **Slow-Subscriber Bulkhead Isolation:** The central asynchronous Event Bus feeds WebSockets over isolated `256`-slot per-socket non-blocking queues. When one user's Wi-Fi freezes and their socket queue fills, **only that single socket disconnects**, freeing its subscriptions cleanly without pausing the Event Bus or delaying healthy browsers or workers.
5. **Routing Fallbacks Across Agents (`1` Primary + `2` Fallbacks):** When a task routes dynamically by capability, sorted executor agents try sequentially under a shared per-item call budget whenever transient or rate-limit errors strike.

### Missing Fault-Tolerance Capabilities
- **No Unattended Crash Auto-Resume:** If the host restarts mid-run, interrupted runs remain `INTERRUPTED` until a human or external trigger explicitly evaluates and resumes them.
- **No Circuit Breaker State Machine:** While failed attempts fall back across sorted alternatives inside one item and backoff sleeps slow retries, there is **no persistent cross-workflow circuit breaker** temporarily blacklisting a down vendor across concurrent workflows for minutes at a time; every newly launched task will initially test the configured primary provider again.

---

## 4. Error Handling, Retries and Timeouts

### First Principles: Why Retrying Blindly Makes Outages Worse
Not all errors deserve a retry. Re-submitting a malformed request (`400 Bad Request`) or wrong credential (`401 Unauthorized`) wastes money and fails identically every time. Conversely, retrying an overloaded server (`429 Too Many Requests` or `503 Service Unavailable`) *immediately* in lockstep across 100 workers synchronizes traffic into a **thundering herd** that keeps the vendor down. Robust systems rely on:
- **Fault Classification:** Categorizing errors upfront into *transient/throttled* (retryable) vs. *permanent client/config* (fail-fast) vs. *cancellations*.
- **Exponential Backoff with Jitter:** Waiting progressively longer (`d, 2d, 4d...`) plus small random timing offsets ("jitter") to desynchronize competing retries, while honoring vendor `Retry-After` cooling hints.
- **Call Budgets & Hierarchical Timeouts:** Bounding worst-case retries + fallbacks and enforcing strict wall-clock deadlines at every layer so stalled external sockets never hang threads forever.

### Error Taxonomy, Retries & Fallback Matrix

| Failure Kind | Typical Cause | Switch to Fallback Agent? | Retry Same Task? | Body Leaked in Error? |
| :--- | :--- | :--- | :--- | :--- |
| **Transient** | Transport drop, network read timeout, HTTP `408` or `5xx` | **Yes** | **Yes** | No (status code only) |
| **Throttled** | HTTP `429 Too Many Requests` | **Yes** | **Yes** (floored by `Retry-After`) | No (status code only) |
| **Schema / Untyped Validation** | Valid HTTP `200`, missing required output schema field | **No** (stays inside same model retry) | **Yes** | Descriptive schema mismatch |
| **Configuration / Client** | HTTP `400`, `401`, `403`, missing vision flag, bad agent ID | **No** | **No** (immediate fail) | No raw vendor body exposed |
| **Malformed Contract** | Empty response text, corrupt JavaScript Object Notation (**JSON**) decoding error | **No** | **No** | No |
| **Canceled / Deadline** | User cancel, shutdown, task/workflow timeout | **No** | **No** | Context cancellation notice |

### Implemented Timeout & Backoff Rules
- **Backoff Calculation:** Supports immediate, fixed, or exponential delays capped tightly to `[0, 60s]`, adds up to `+10%` positive random jitter when non-zero, and takes the maximum against any vendor-returned `Retry-After` integer seconds or timestamp (likewise clamped `[0, 60s]` so buggy remote clocks cannot hang workflows for days).
- **Shared Retry-Plus-Fallback Budget:** Each loop item or task allocates `maximum retries + 1 + 2` maximum calls shared across all retries and fallback hops (`<= 2` fallbacks per attempt).
- **Nested Timeout Hierarchy:**
  - HTTP inbound server: `15s` read, `60s` response write, `120s` idle keep-alive.
  - WebSockets: `5s` handshake, `25s` ping heartbeat, `60s` pong read timeout, `5s` frame write timeout.
  - Outbound AI HTTP requests: `30s` per generation request across all four integrated provider adapters, `3s` for model discovery.
  - Storage operations: `15s` database migration/startup, `5s` write context (a detached `5s` persistence timeout strips prior caller cancellation so canceling a run still preserves a clean window to write terminal status!).
  - Workflow & Task deadlines: Optional user caps up to `24h`, backed by a `30s` periodic watchdog canceling projected tasks running `> 5s` past their deadline.

### Limitations in Timeout & Rate-Limiting Mechanics
- **Unwired Continuous Rate Limiter:** A thread-safe token-bucket rate limiter exists inside the executor package library, **but no default server or CLI path wires it into production requests**—concurrency limits (`100` active sockets), `429` backoff, and item call budgets carry the entire rate-control responsibility.
- **No Response Streaming:** All four registered provider adapters set streaming support to disabled; every model completion transfers as one JSON payload bounded by the `30s` HTTP client timeout (a slow 45s reasoning model response will abort at `30s`).
- **Watchdog Coverage Gap:** As established in [06-data-and-consistency.md](06-data-and-consistency.md), the periodic `30s` watchdog scans projected live tasks, so unprojected historical resumes rely solely on their in-process context timeout timers rather than watchdog queries.

---

## 5. Crash Recovery and Persistence Guarantees

### First Principles: Explicit Reconciliation Over Magical Resumption
If a server loses power halfway through a multi-step billable workflow, blindly re-executing every unfinished operation on reboot risks double-charging paid AI endpoints or running stale workflows. Reliable systems record state **before** reporting progress (**commit-before-broadcast**), sweep uncertain in-flight work cleanly into an explicit interrupted state on startup, and make resumes **explicit and verifiable** using content signatures.

### Actual Guarantees & Boundaries
- **Atomic Step Persistence:** Creating a run, completing a task with its artifact, recording an approval decision, and finishing a run each wrap all affected records in a single all-or-nothing database transaction.
- **Startup Reconciliation Sweep:** Before opening external traffic, startup recovers QUEUED runs automatically and marks only previously RUNNING runs INTERRUPTED, cancels incomplete tasks/attempts, expires pending approvals, marks projected parent blueprints `FAILED`, and logs an interruption audit event.
- **Version-2 Secure Hash Algorithm 256-bit (SHA-256) Blueprint Verification on Resume:** Compact progress checkpoints verify static blueprint integrity upon explicit user Resume while cloning completed parent artifacts safely.
- **Failure Gaps:**
  - *Bounded Loop Progress:* Completed sub-items inside a loop reside in memory until the final iteration succeeds; crashing mid-loop re-runs that task from item `0`.
  - *Ephemeral Modes:* Running without a PostgreSQL connection string (or using the CLI) offers **zero durability across restarts**.
  - *First-Try Non-Loop Tasks:* Succeeding on Attempt 1 writes `Execution Task` and `Execution Artifact` without creating a separate row in `Execution Attempt` history.

---

## 6. Scalability and Resource Management

### First Principles: Bounding Memory, Compute, and Growth
Unbounded inputs eventually kill every server through memory exhaustion or database saturation. **Resource management** bounds memory per operation (capping request bodies, images, DAG widths, prompt bytes, and queue buffers), while **scalability** ensures latency stays flat as total history grows from hundreds to millions of records.

### Implemented Caps & Growth Controls
- **Hard Admission Ceilings:** Rejects HTTP/WebSocket payloads exceeding `1` mebibyte (**MiB**); caps graphs at `1,000` tasks, `2,000` total work units (`1` per regular task, configured limit per bounded loop), `20` retries, `100` loop items, `24h` deadlines, `<= 2` images (`256` kibibytes (**KiB**) decoded, `1024x1024` pixels), and `128 KiB` prompt ceiling.
- **Bounded Queue & Pool Allocation:** Fixed `64` admission reservations, `100` stage worker units, `100` concurrency permits, `1,000` central event slots, `256` per-subscriber event slots, and client-side UI caps (`500` polled + `200` live events).
- **Logarithmic Database Growth via Keyset Pagination:** Sorted multi-column **Balanced Search Tree (B-Tree)** lookups (`limit + 1`) and a partial active-queue index keep page queries $O(\log N)$ independent of historical archive depth, instead of linear offset scans.

### Scalability Limitations
- **Single-Executor Bottleneck:** Because the startup advisory lock intentionally enforces one active engine instance per schema, scaling out to two active stateless backend pods sharing one database is **explicitly blocked (`409 Conflict`)**.
- **Unpaginated Legacy List Endpoints:** Calling workflows list, active queues list, or artifacts list *without* pagination parameters fetches entire result sets into memory cleanly for small installs, which degrades linearly under massive multi-year datasets.
- **Default Driver Connection Pool Settings:** PostgreSQL pooling uses driver defaults rather than exposing dedicated user flags for max/idle pool connections beyond connection-string tuning.

---

## 7. Performance and Potential Bottlenecks

### Performance Optimizations in Place
1. **Zero-Tokenizer Conservative Budgeting:** Measuring context size via `1` Unicode Transformation Format 8-bit (**UTF-8**) byte = `1` token avoids slow heavy tokenizer initialization and runs in linear single-pass string construction while preventing `400` token-overflow rejections.
2. **Pre-Computed Token Rollups:** Storing cumulative prompt/completion/total tokens atomically alongside event writes makes global metrics queries instant $O(\text{models})$ reads without ever scanning millions of historical event records.
3. **Single-Flight Time-to-Live (TTL) Model Catalog Cache:** Coalesces concurrent model discovery checks into one background network call every `60s` (`5s` cooldown on errors), while metrics reads inspect **Random Access Memory (RAM)** directly in nanoseconds.
4. **Zero-Copy Lazy Stage Artifact Views:** Taking slice prefix snapshots per stage avoids copying accumulated artifacts on every task spawn, sorting deterministically at most once per stage wave.

### Identified Potential Bottlenecks
- **Audit Sequence Advisory Lock:** Serializing *every* durable event insert through one transaction-level advisory lock guarantees gapless cursors, but under extreme concurrency (hundreds of tasks writing thousands of token/stage events per second), short ~1ms SQL writes queue sequentially behind that single lock.
- **Conservative Byte Budgeting Under-Utilization:** Unless explicit context-window overrides are supplied for non-GPT-4o models, default windows fall back to `8,192` bytes, and counting 1 UTF-8 byte per token packs roughly 3–4× fewer English words than subword tokenizers actually support.
- **Server-Mode Single Event-Dispatch Worker:** Server deployments process all central Event Bus deliveries sequentially through **1 worker** to guarantee strict event emission order across subscribers—capping dispatch rate to single-core handler speed (slow audit database writes are offloaded via an intermediate `256`-slot buffered channel so disk doesn't stall WebSockets).

---

## 8. Authentication, Authorization and Security

### First Principles: Defense in Depth Without Secret Leaks
Checking secrets with standard string comparison can leak key length and matching characters byte by byte through tiny microsecond timing variations (**timing side-channel attacks**). Accepting cookies from third-party web pages enables **Cross-Site Request Forgery (CSRF)** unless origins and double-submit anti-forgery tokens are verified. Reading cookies from JavaScript exposes credentials to **Cross-Site Scripting (XSS)**. Relying solely on **Cross-Origin Resource Sharing (CORS)** headers fails completely for cross-site WebSockets and simple form submissions.

### Implemented Security Controls
1. **Hash-First Constant-Time Comparison:** Every incoming API key or login password and stored secret is hashed through `SHA-256` into fixed 32-byte digests *first*, then compared in constant time—closing both content and length timing leaks.
2. **Ephemeral Hash-Based Message Authentication Code (HMAC) Session Cookies + Memory CSRF Tokens:** Browser logins trade the admin key once over an exact-origin connection for an script-inaccessible (`HttpOnly`), strictly same-site (`SameSite=Strict`), API-path-scoped, Transport Layer Security (**TLS**) aware `Secure` cookie (`12h` lifetime) signed by a random in-memory startup key using `HMAC-SHA256`, paired with a separate memory-only CSRF header required on all non-read mutations.
3. **Strict Same-Origin Parsing + WebSocket Heartbeat Re-Checks:** Validating the HTTP `Origin` checks TLS or reverse-proxy forwarded scheme headers (`X-Forwarded-Proto`), case-insensitive host match, and forbids *any* embedded userinfo credentials, path, query, or fragment. WebSockets validate the same strict origin rule (or an explicit non-wildcard configured allowed-origin whitelist) and re-verify session validity every `25s`.
4. **Scoped Least Privilege & Existence Masking:** Single-workflow automation tokens (`32–256` printable American Standard Code for Information Interchange (**ASCII**) characters excluding whitespace/commas and forbidden from matching the master key; boot fails if master key is empty) are confined strictly to launching that specific workflow (with mandatory idempotency key) and polling its run status—returning an indistinguishable `404 Not Found` if probing another workflow's valid run ID!
5. **Infrastructure Safety Guards:** Leaving the master admin key unset defaults server binding to loopback (`127.0.0.1`) and forces container Compose configuration editing off even when toggled on; Compose saves write to a hidden temp file and rename atomically only after validating a non-empty services block; upstream provider errors never echo raw HTTP bodies.

### Security Boundaries & Limitations
- **No Built-In HTTPS Termination or Per-IP Brute-Force Throttling:** Deployments rely on an upstream reverse proxy (such as Nginx) to terminate **TLS**, filter spoofed forwarded-protocol headers at the network edge, and enforce per-IP rate limiting.
- **Permissive Default CORS Header:** By default `Access-Control-Allow-Origin` sends `*`, relying deliberately on `SameSite=Strict` cookies, anti-forgery headers, and strict `Origin` parsing (rather than CORS alone) to protect authenticated browser mutations.
- **Unauthenticated Local Dev Mode:** When no master key is configured, all API endpoints are intentionally open for local experimentation.

---

## 9. Network Communication and Communication Reliability

### First Principles: Unreliable Networks & Dual-Path Delivery
**Transmission Control Protocol (TCP)** sockets drop silently, remote servers hang indefinitely without answering, and browsers drop offline temporarily. Streaming pushes alone lose messages if buffers overflow or connections blink; pure frequent polling wastes bandwidth and feels sluggish. Combining bounded **WebSocket push delivery** serving the **User Interface (UI)** with periodic **cursor-based HTTP polling** reconciled via unique event IDs yields both instant UI responsiveness and lossless recovery.

### Implemented Network Behavior
- **Inbound & Outbound Timeouts:** Inbound HTTP guards slow clients via read (`15s`), write (`60s`), idle (`120s`), and `1 MiB` body size limits; outbound provider clients allocate per-provider connection pools with explicit generation timeouts (`30s`) and discovery timeouts (`3s`).
- **WebSocket Health & Backpressure:** Each WebSocket upgrades within `5s`, tracks active socket shutdown cleanly, issues control `Ping` frames every `25s`, closes stale connections missing `Pong` replies past `60s`, enforces `5s` write deadlines, and aborts lagged tabs cleanly once their `256`-slot push channel saturates.
- **Browser Stream + Poll Reconciliation:** Browsers subscribe to live WebSocket pushes *while simultaneously* polling cursor event pages every `5s` (retaining `500` polled + `200` live events deduplicated in an associative map by unique event ID). When an in-memory server restarts with reset counters (requested cursor exceeding the highest stored sequence), a sequence-reset flag automatically clears stale browser slices and resynchronizes from event `1`.

### Network Reliability Gaps
- **No Outbound Provider Response Byte Cap:** While *inbound* requests cap payloads at `1 MiB`, outbound JSON responses from trusted AI vendor endpoints do not clamp body reads via a byte-limit wrapper prior to decoding.
- **No Token-by-Token Server-Sent Events (SSE)/WebSocket Model Streaming:** Provider responses return complete text after generation finishes rather than chunking partial words over network streams.

---

## 10. Monitoring, Logging and Observability

### First Principles: Knowing *Why* Something Broke Without Inspecting Code
To diagnose slow runs or silent failures in production, systems expose three signals: **health probes** (is the process alive and connected?), **structured logs** (machine-parseable JSON event lines), and **metrics/traces** (counts, queue depths, tail latencies, and costs). Notably, arithmetic *average* latency hides critical pain: nine fast `100 ms` calls plus one `4.9s` outlier average `580 ms`, whereas the **95th-percentile (`p95`) nearest-rank latency** exposes the slow tail directly.

### Implemented Observability Signals
1. **Liveness vs. Readiness Probes:** The unauthenticated health route responds unconditionally (`200 OK`, plus active storage mode) to verify the process is alive, whereas the readiness route performs a `2s` storage ping and returns `503 Service Unavailable` when PostgreSQL drops.
2. **Structured JSON Logging:** Emits machine-readable JSON standard-output records capturing every HTTP method, path, status, latency, and client address, startup reconciliation counts, provider registration events, task retries, panics, and full audit bus events.
3. **Operational Metrics Endpoint:** Returns real-time workflow status counts, active/waiting task queue depths, the live Event Bus dropped-event counter, instant cached provider model statuses (zero network overhead), and pre-aggregated prompt/completion/total token sums by model.
4. **Execution Trace & Cost Analytics:** Aggregates a full run detail snapshot alongside paginated run-event timelines, optional model cost estimates in United States Dollars (**USD**) from pricing configuration, and sanitized **nearest-rank median (`p50`) and 95th-percentile (`p95`) tail latencies** (guarding against corrupt negative, Not-a-Number (**NaN**), Infinity (**Inf**), or billion-scale outliers).

### Observability Gaps (Unwired Telemetry Stubs)
- **No Prometheus / OpenTelemetry Export:** Although minimal internal counter/gauge/histogram and span interface definitions exist inside the observer layer, **no Prometheus scrape endpoint or OpenTelemetry distributed trace propagation** is wired into live server routes; observability operates strictly through JSON logs and the JSON operational metrics + run trace API endpoints.

---

## 11. Testing Strategies and Correctness Guarantees

Confidence in complex concurrency, **Structured Query Language (SQL)** isolation, and recovery invariants relies on a multi-layered automated test suite designed to run continuously in **Continuous Integration (CI)**:

| Verification Layer | Mechanisms & Conditions Verified | Exact Guarantee Checked |
| :--- | :--- | :--- |
| **1. Core Domain & Validation Unit Suites** | Graph validation, cycle/work-unit caps, rational equality, strict radix-64 (**Base64**) & **PNG/JPEG** image bounds, UTF-8 rune clipping, single-pass placeholder interpolation, HTTP error/backoff math | Rejects invalid graphs & corrupt outputs upfront; prevents Unicode splits, injection loops & billing math corruption |
| **2. Concurrency & Race-Detector Stress Tests** | Automated runs compile and execute with host **data-race detection enabled** and test caching disabled: `20` parallel multi-step workflows, `203`-task wide stages over `100` workers / `4` semaphore permits | Proves shared memory snapshots, admission locks, counting semaphores & registries suffer zero data races or deadlocks |
| **3. Shutdown & Backpressure Resilience Tests** | Artificial stalled storage reads & active WebSockets interrupted by shutdown; intentional `1,105`-event live Event Bus overflow paired with cursor pagination | Confirms clean socket/request teardown during shutdown (`0` leaked sockets) and 100% lossless cursor recovery after live drops |
| **4. Ephemeral Isolated-Schema Postgres Integration Suite** | When a PostgreSQL integration test URL is configured (enforced in CI containers), creates randomized temporary schemas, applies all `19` migrations, inspects database execution plans at `1,000` rows, verifies deduplication, advisory locks & startup crash sweep | Proves database planner truly uses partial & C-collation B-Tree indexes, double writes don't double-count tokens, and crashes mark stale work safely |
| **5. Security, Origin & Scoped Trigger Matrix** | Validates hash-first timing compare, crafted URL origin rejections, CSRF double-checks, masked `404` probes, disabled Compose edits without master key, and startup shell checks forcing misconfigured boots to abort | Ensures security misconfigurations fail closed at boot and browser/CI threat vectors reject cleanly |
| **6. Dual-Path UI Tests & Headless Browser End-to-End Smoke** | Frontend unit tests verifying stream + poll reconciliation (reset handling & deduplication), production UI lint/build checks, plus real headless Chromium end-to-end automation against the compiled binary with an echo model adapter | Proves end-to-end integration from browser clicks through WebSockets, storage commits, and rendered trace views |

**Honest Verification Boundary:** Local unit runs skip PostgreSQL integration tests whenever the PostgreSQL test URL is unset (making CI or a local Postgres instance mandatory for SQL migration and query-plan validation); live paid external vendor requests are replaced by mock HTTP servers and local echo adapters during automated tests.

---

## 12. Real-World Behavior Under Seven Operational Scenarios

How does the actual codebase behave when things go wrong or traffic surges? Below are seven concrete scenarios traced strictly through verified mechanisms:

```mermaid
sequenceDiagram
    participant ClientA as User A (Web UI)
    participant API as Server Admission & Auth
    participant Store as PostgreSQL Store
    participant Exec as Executor Worker
    participant AI as Provider A / Fallback B

    Note over ClientA,AI: Scenario 3 & 4 — Duplicate Request + 429 Throttling + Fallback
    ClientA->>API: POST execute (Idempotency Header: "job-7")
    API->>Store: Pre-check deterministic run ID (Not found)
    API->>Store: Persist Queued Run & Reserve Workflow
    API-->>ClientA: 202 Accepted (deterministic SHA-256 run ID)
    ClientA->>API: Retry POST execute (Idempotency Header: "job-7")
    API->>Store: Pre-check deterministic run ID (Found!)
    API-->>ClientA: Immediate 202 Accepted (same run, 0 new runs)

    Exec->>Store: Transition Run (QUEUED -> RUNNING)
    Exec->>AI: Borrow Semaphore Permit -> Call Provider A
    AI-->>Exec: HTTP 429 (Retry-After: 4s)
    Exec->>AI: Decrement Shared Budget -> Instant Fallback to B
    AI-->>Exec: HTTP 503 Unavailable
    Note over Exec: Release Semaphore Permit Immediately!
    Note over Exec: Sleep max(jittered backoff, 4s Retry-After) holding 0 permits
    Exec->>AI: Attempt 2: Re-borrow Permit -> Call Provider A
    AI-->>Exec: HTTP 200 OK Valid JSON
    Note over Exec: Release Permit -> Atomic Commit Task + Artifact + Event -> Broadcast
```

### Scenario 1: Multiple Users Acting Simultaneously
- **Behavior:** Suppose User A clicks **Execute** on workflow `wf-demo` while User B clicks **Edit** or **Delete** on `wf-demo` milliseconds later. User A acquires the exclusive in-memory workflow reservation first; User B's reservation check immediately rejects with `409 Conflict` until User A's run finishes and releases the reservation. Meanwhile, if 20 different operators load the Providers page right after the `1`-minute cache expires, **single-flight coalescing** guarantees only `1` HTTP call goes to each provider while the other `19` requests await that single completion signal.

### Scenario 2: A Component Crashing Halfway Through an Operation
- **Behavior:** Suppose `run-5` is in `RUNNING`, Task 1 (`Stage 0`) committed cleanly with its Version-2 checkpoint, Task 2 is paused inside a human approval gate, and Task 3 (a bounded loop) completed 2 of 4 items in RAM when the server container suffers an abrupt uncatchable process kill.
  - Nothing partially written survives inside uncommitted transactions (rolled back automatically by PostgreSQL).
  - On restart, startup claims the schema lock, runs the crash sweep transitioning `run-5` -> `INTERRUPTED`, Tasks 2 and 3 -> `CANCELED`, and Task 2's approval -> `EXPIRED`.
  - When an operator triggers **Resume**, Stage 0 / Task 1 remains `COMPLETED` with its artifact cloned; Tasks 2 and 3 reset to `PENDING` (Task 3 re-runs all 4 loop items from index `0`), and `run-6` executes safely.

### Scenario 3: An External Service Becoming Unavailable
- **Behavior:** If **Provider A** returns HTTP `503` or `429` (`Retry-After: 4`), the task stays inside its single attempt, decrements the shared budget, and switches immediately to sorted Fallback **Provider B** (unless schema output validation failed, `401 Unauthorized` occurred, or a dedicated task agent was pinned). If all candidates inside Attempt 1 fail transiently, the worker **releases its global concurrency semaphore permit cleanly**, emits a retry telemetry event, sleeps for the jittered backoff floored at `4s` (`[0, 60s]`), and retries. Meanwhile, if **PostgreSQL** dies during runtime, the readiness probe switches to `503 Service Unavailable`, storage calls time out within `5s` (`Service Unavailable`), and active in-memory runs fail terminal persistence cleanly without crashing the liveness health probe.

### Scenario 4: A Request Arriving More Than Once
- **Behavior:** A reverse proxy times out reading the `202 Accepted` response and automatically replays the workflow execution request with the same idempotency header. Server hashing produces the identical deterministic run identifier, pre-checks storage summary (or catches duplicate-ID conflict under simultaneous arrival), and returns `202 Accepted` pointing cleanly to the exact existing run without starting a duplicate workflow. Likewise, retrying an identical audit event insert with the same event ID hits primary-key conflict protection inside a **Common Table Expression (CTE)** so cumulative token totals gain **zero** duplicate tokens.

### Scenario 5: Network Communication Being Interrupted
- **Behavior:** A user's laptop closes briefly while watching a busy workflow emit `300` events. The WebSocket connection's `256`-slot push buffer fills on event `257`, increments the server's live drop metric counter, cancels that connection's context, closes cleanly, and removes all `14` event subscriptions. Backend task execution proceeds completely unaffected and commits all `300` events to PostgreSQL. When Wi-Fi recovers seconds later, the UI WebSocket reconnects and the `5s` cursor poller fetches missed durable sequence entries (`201..300`), merging stream and poll feeds cleanly in memory by unique event ID with zero lost history.

### Scenario 6: System Load Increasing Significantly
- **Behavior:** Under heavy load:
  1. Concurrent workflows queue up safely until `64` run simultaneously; the **65th distinct workflow** receives immediate backpressure rejection (`503 Service Unavailable`: workflow admission limit reached) rather than exhausting host memory.
  2. Inside admitted workflows, even if `64` workflows launch `1,000` parallel tasks across their stages, stage pools cap at `100` workers each and external provider network sockets cap cleanly at `100` active permits via the global counting semaphore.
  3. Queue listings with cursor pagination stay logarithmic via the partial active-queue index, **though unpaginated calls** to workflow/artifact/queue endpoints and sequential audit sequence inserts behind the single transaction advisory lock represent the primary scaling ceiling under extreme multi-thousand-events-per-second bursts.

### Scenario 7: An Unauthorized User Attempting Protected Resources
- **Behavior:**
  - *Timing-attack brute-force:* Both submitted and stored API keys hash via `SHA-256` before constant-time comparison, revealing zero length or prefix match timing clues.
  - *Malformed Origin / Cross-Site Request Forgery:* An attacker page on `https://evil.site` (or forged `https://evil@orch.example.com/login`) fails `HttpOnly`/`SameSite=Strict` browser cookie rules, lacks the memory-held CSRF header, and fails strict scheme/host/zero-component origin verification -> `403 Forbidden`.
  - *Scoped Trigger Privilege Escalation:* A Continuous Integration key valid strictly for `wf-ci` attempts workflow deletion -> rejected with `403 Forbidden`; requests status on a valid run belonging to another workflow -> returns **`404 Not Found`** so valid foreign run IDs cannot even be enumerated!

---

## 13. Troubleshooting & Scenario-Based Self-Test

Diagnose each engineering failure before opening the answers below:

1. **Incident Diagnosis (Stuck Queue Latency vs. Concurrency Limit):** An operator sets the global concurrency limit to `2` during a test. Workflow A enters a human approval gate and stalls awaiting sign-off for 4 hours; Workflow B hits HTTP `429` and sleeps for `50s` backoff. Yet Workflow C launches and finishes its LLM call in `800 ms` immediately! Explain *precisely* why Workflow C did not wait behind Workflow A or Workflow B, and identify which concurrency boundary *would* block a 65th concurrent workflow.
2. **Failure Mode Analysis (Unwired Rate Limiter & Streaming Timeout):** A team deploys a new reasoning model via one of the external model adapters whose large responses take `45 seconds` to finish generating on the vendor's servers, and configures `0` retries. Trace exactly what happens at `t = 30s`, why no partial words reach the UI, and whether retrying helps if vendor load stays `> 30s`.
3. **Production Load Troubleshooting:** During a massive burst of `2,500` concurrent task completions per minute across 40 workflows, operators notice three symptoms simultaneously: (a) browser UIs show a gap indicator then recover missing logs after 5 seconds; (b) the metrics endpoint reports `480` dropped live events; and (c) the run trace endpoint still reconciles exact token counts matching `100%` of billed calls. Explain every symptom cleanly!

<details>
<summary>Check Answers</summary>

1. **Why Workflow C ran cleanly:** The global concurrency semaphore (`2` permits) is acquired *only inside the individual provider-attempt closure* and released immediately via guaranteed cleanup on attempt exit. Workflow A pauses for human approval *before* ever reaching the attempt closure (`0` permits held). Workflow B acquires 1 permit for Attempt 1, receives `429`, **releases its permit before logging attempt failure and sleeping `50s`** (`0` permits held). Thus both of the `2` global permits stay completely free for Workflow C! Conversely, if `64` distinct workflows were already active simultaneously at admission, Workflow 65 would be rejected immediately (`503 Service Unavailable`) because the workflow admission cap limits concurrent reservations to `64`.
2. **45s reasoning model under 30s timeout:** Because streaming generation is disabled across all four provider adapters and each provider's HTTP client defaults to a strict `30s` total request timeout, the outbound generation HTTP request aborts client-side at `t = 30s` with a network deadline/transport error (classified as a transient fault). With `0` retries, fallback switching does not trigger unless alternate agents exist (`<= 2` fallbacks inside Attempt 1 — which would also fail if routed to the same slow model!). Even with retries enabled, retries only repeat another `30s` fresh HTTP request, so every `45s` generation times out repeatedly until vendor response latency drops under `30s`.
3. **Event bursts & dropped live events:**
   - **Browser gap + 5s heal:** Either the `1,000`-slot central Event Bus queue overflowed briefly or individual WebSocket `256`-slot channels overflowed during the burst (`480` dropped events), causing slow sockets to disconnect and drop live push frames.
   - **100% accurate persisted trace & token totals:** Because all run-scoped events commit atomically to PostgreSQL **before** publishing onto the in-memory Event Bus, dropped-event counters affect *only* volatile in-memory streaming delivery (Event Bus / audit unscoped fallback / lagging WebSockets). Every task token-usage event persisted durably inside its serialized transaction before broadcast—and browser clients self-healed within `5s` by polling durable sequence cursors cleanly from the event endpoint!

</details>
