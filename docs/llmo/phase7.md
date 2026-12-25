# Phase 7 — Engineering Principles, Failure Behavior & Operational Guarantees

> **How to Read This Guide:** This document explains *why* LLM Orchestrator behaves the way it does under normal load, concurrency, outages, crashes, malformed inputs, and attacks. Every specialized concept is explained from first principles *before* its technical name is used. Every implemented guarantee is paired honestly with the exact conditions under which that guarantee **stops holding**, and absent protections are explicitly called out rather than invented.

---

## 1. Concurrency and Parallelism

### Fundamental Problem & Concept
Running tasks one at a time wastes most of the server's life waiting on remote AI vendors, databases, and external APIs. **Concurrency** structures work so multiple operations make progress during overlapping time slices; **parallelism** executes them truly simultaneously across multiple CPU cores. Without structured concurrency, a 50-task independent workflow takes 50× longer than one task—yet unbounded parallelism can launch thousands of simultaneous calls, exhausting memory, file descriptors, and provider quotas.

### How This Project Addresses It
- **Bounded Stage Fan-Out:** Inside each topological execution stage, the executor spawns at most **100** concurrent lightweight worker routines (never more than the stage's task count), pulling work indices atomically from a shared counter.
- **Sequential Iteration Inside Tasks:** Array-based `for_each` loops (1–100 items) run **sequentially** inside a single task, keeping item ordering and retries simple.
- **Bounded Background Scheduling:** The scheduler runs at most **4** concurrent scheduled workflows at once and rotates fairly past the last dispatched schedule so heavy schedules cannot starve others.
- **Non-Blocking Event Fanout:** The internal event bus uses a fixed 1,000-slot queue, 256-slot buffered subscriber queues, and 256-slot per-WebSocket client queues so slow observers never stall active execution workers.

### Guarantees & Where They Break
- **Guarantee:** Stage memory and goroutine counts stay strictly capped even on 1,000-task graphs; a single slow browser dashboard cannot block a running workflow.
- **Breaks when:** One huge task runs a 100-item sequential `for_each` loop (no intra-task parallelism), or a single task inside Stage 1 stalls while Stage 2 waits on the rigid stage barrier. In shared multi-workspace hosting, each workspace spawns its own independent executor and scheduler pool, so 100 busy workspaces multiply worst-case concurrency across the host process.

---

## 2. Synchronization and Coordination

### Fundamental Problem & Concept
Whenever two simultaneous workers touch the same piece of memory or the same database record, timing accidents (*race conditions*) can overwrite updates or corrupt state. **Mutual exclusion locks** (mutexes) allow only one writer at a time; **read-write locks** let many readers run together while isolating writers; **atomic operations** update counters indivisibly; and **condition/channel signaling** wakes sleeping waiters when a turn arrives.

### How This Project Addresses It
- **In-Memory Protection:** Workflows and tasks protect internal state with read-write locks (always acquired in consistent order: workflow lock before task lock to avoid circular **deadlocks**). Artifact snapshots freeze slice length under a read lock before launching a stage.
- **Per-Workflow Admission Serialization:** Overlap control ensures only one run of a given workflow executes at a time—either rejecting a second overlapping request (`409 Conflict`) or parking up to **8** waiters in a strict first-in, first-out queue (up to **64** admitted/waiting runs total per workspace), waking the next waiter via a closed signal channel.
- **Database Serialization:** Advisory locks coordinate single-writer schema ownership, event commit ordering, catalog/template publishing, knowledge writes, and per-call voice transitions. Lock ordering is intentionally aligned (for example, template upgrades lock in the same order as workflow deletion) to prevent database deadlocks.
- **Refresh vs. Revocation Guard:** OAuth connector refreshes hold a dedicated mutex so a concurrent revocation cannot be overwritten and resurrected by an in-flight token refresh.

### Guarantees & Where They Break
- **Guarantee:** Verified in automated tests with Go's race detector enabled; no duplicate concurrent runs for the same workflow; no out-of-order event sequence skips; no OAuth revoke/refresh resurrection race.
- **Breaks when:** Note the subtle gap in **agent execution** (it assumes callers pass immutable task/agent snapshots rather than locking them directly) and **multi-process coordination** (there is no distributed lock manager for running *two* active executors against the *same* database schema—the second process is refused at startup rather than sharing load).

---

## 3. Reliability and Fault Tolerance

### Fundamental Problem & Concept
External networks, AI models, and human operators fail routinely. **Fault tolerance** ensures partial failures stay contained instead of cascading into total platform outages or silent corruption.

### How This Project Addresses It
- **Task & Panic Isolation:** Every task runs inside panic-recovery guards that capture a stack trace and convert unexpected crashes into an ordinary failed task rather than crashing the entire server process. Subscriber panics on the event bus are similarly isolated.
- **Configurable Failure Policies:** Under default `FAIL_FAST`, one failing task cancels remaining sibling tasks in the stage. Under `CONTINUE_ON_FAILURE`, independent branches keep running while descendants depending on failed or skipped work are skipped cleanly.
- **Health Cooldowns & Fallbacks:** When a model connection suffers transient or server failures, the routing pool puts it on a **30-second cooldown**, routing subsequent traffic automatically to healthy eligible fallbacks (never downgrading `local_only` privacy ceilings).
- **Graceful Degradation:** Knowledge search falls back automatically from hybrid vector+keyword scoring to pure keyword (BM25) scoring whenever embeddings or database vector extensions are unavailable.
- **Subprocess Containment:** PDF, OCR, and video helpers run inside isolated process groups with minimal environments, timeouts, and group-kill cleanup so hung external utilities cannot leak zombie processes.

### Scenario — External AI Vendor Outage
Suppose OpenAI returns `503 Service Unavailable` across a busy workspace with an eligible Anthropic fallback configured:
1. Request 1 hits OpenAI → classified *transient* → OpenAI enters 30s cooldown → retry uses Anthropic and succeeds.
2. Requests 2–50 arriving during the next 30 seconds skip OpenAI completely without wasting latency waiting on timeouts.
3. After 30 seconds, the next request probes OpenAI again; if healthy, normal routing resumes.
*(If the task had `local_only` privacy, cloud fallbacks are blocked and the task fails cleanly rather than leaking private data.)*

### Where Reliability Breaks
- **Silent embedding degradation:** Embedding errors during knowledge ingestion or search silently degrade to BM25-only without surfacing an operator warning.
- **Goal approval gap:** A planned autonomous goal step marked for human approval blocks downstream steps, yet has no wired continuation loop to resume once approved.
- **Stdio MCP cleanup:** Local stdio tool servers terminate only the direct child process (not a full process group) and inherit control-plane `PATH`/`HOME`/`TMPDIR`/`LANG`.

---

## 4. Error Handling, Retries and Timeouts

### Fundamental Problem & Concept
If every layer blindly retries every error forever, a single struggling dependency triggers a **retry storm** that multiplies load and bills. Conversely, waiting forever without deadlines ties up worker slots permanently.

### How This Project Addresses It
- **Typed Failure Classification:** Provider errors distinguish *throttled* (`429`), *transient* (`408`/`5xx`/network timeout), *configuration* (other `4xx`), *response* (empty/malformed output), and *canceled*. Raw HTTP error bodies are stripped to prevent secret leaks.
- **Bounded Shared Retry/Fallback Budget:** Retries and fallback calls share **one** counter (`MaxRetries + 1 + 2`). Between retryable attempts, backoff waits up to 1 minute (honoring `Retry-After` headers clamped to `[0, 60]` seconds) with **10% random jitter** to prevent synchronized retry spikes.
- **Hard-Stop Errors:** Configuration errors, approval denials, uncertain external side effects, and budget-settlement failures **never retry**.
- **Layered Timeouts:**
  - HTTP server: Read `15s`, Write `60s`, Idle `120s`, graceful shutdown drain `30s`.
  - Database migrations: connect ≤ `5s`, lock ≤ `5s`, statement ≤ `15s`.
  - Outbound clients: OpenAI chat `30s` (images `2m`), connectors `15s`, embeddings `15s` default, decision backend `10s` default, WebSocket handshake `5s` / ping `25s` / read `60s` / write `5s`, media tools `30s` (video `60s`).
  - Per-task timeout: configurable up to `24h` (enforced via context cancellation and monitored by the 30s supervisor with a 5s grace margin).

### Scenario — Request Arriving Twice
A CI job calls `POST /workflows/nightly/execute` with `Idempotency-Key: job-991`, suffers a timeout reading the `202` response, and retries 2 seconds later. The database matches `job-991` to the already-admitted run and returns the **same** `runId` without launching a second execution. If instead an external `smtp.send` times out *after* transmitting the email body, the side-effect ledger marks the action `UNCERTAIN` and refuses to auto-retry until a human verifies whether the email arrived.

### Where Guarantees Break
- No global HTTP request-rate limiter protects public/operator endpoints from abusive bursts.
- `RetryPolicy` exponential calculation lacks overflow clamping for extreme attempt numbers (mitigated in practice by the `MaxRetries ≤ 20` validation cap).

---

## 5. Crash Recovery and Persistence Guarantees

### Fundamental Problem & Concept
Processes crash unexpectedly—power losses, out-of-memory kills, container deployments. Without explicit recovery rules, crashes leave behind phantom "running" records, duplicate side effects, or lost progress.

### Timeline — Server Crash Mid-Run & Restart

```text
T=0s   Run R1 starts; Stage 1 (fetch) completes & commits artifact + v2 checkpoint.
T=12s  Stage 2 (send-email) writes PENDING effect row, sends bytes...
T=13s  [CRASH] Process killed immediately (SIGKILL).
       - R1 is stuck RUNNING in PostgreSQL.
       - Approval A2 (for sibling task) is stuck PENDING.
       - Browser session cookies are signed with an ephemeral key in RAM.
T=20s  [RESTART] New server boots:
       1. Acquires PostgreSQL advisory lock; bumps owner_epoch (e.g. 7 -> 8).
          (If the old process somehow lingered and woke up, epoch 7 writes fail!)
       2. Interrupts R1 -> status becomes INTERRUPTED; completed Stage 1 stays intact.
       3. Expires pending approval A2.
       4. Marks PENDING effect send-email as UNCERTAIN (do NOT auto-retry!).
       5. Releases non-retained budget holds; keeps retain_on_failure holds.
       6. Cancels active leased worker assignments (PostgreSQL).
       7. Queued ordinary workflows resume automatically; queued goals become INTERRUPTED.
T=45s  Operator inspects UNCERTAIN email, resolves applied/not_applied, clicks Resume.
       New run R2 inherits completed Stage 1 without repeating paid AI calls!
```

### Guarantees & Where They Break
- **Guarantee:** Completed task outputs and stage checkpoints survive crashes in PostgreSQL; no crashed `RUNNING` workflow ever silently auto-re-executes; stale old executors are fenced out by `owner_epoch`.
- **Breaks when:** Running in **memory mode** (total data loss on restart), if an operator blindly marks a truly-sent `UNCERTAIN` effect as `not_applied` (causing a duplicate), or on non-fenced admin writes (members, credentials, MCP servers, legacy non-run updates). Restarting also **logs out all browser users** because the session signing key is generated fresh in memory per process.

---

## 6. Scalability and Resource Management

### Fundamental Problem & Concept
As traffic, file sizes, tenant counts, and data histories grow, systems hit hard limits in memory, CPU, database connections, and external quotas.

### How This Project Manages Resources
- **Per-Workflow & Workspace Caps:** Max 64 admitted/waiting workflow runs per workspace, max 8 queued per workflow, max 100 concurrent tasks per stage, max 4 concurrent scheduled workflows, max 1,000 tasks per workflow, max 2,000 total iterations per workflow, max 100 hosted workspaces per server process.
- **Payload & File Bounds:** `1 MiB` default JSON request cap; configurable `MAX_FILE_BYTES` (default `8 MiB`, hard ceiling `64 MiB`); `256 KiB` webhook body cap (`64 KiB` dry-run test); `256 KiB` inline image cap (`1024×1024`, max 2 images); `16 KiB` tool result truncation; `1,024` max pending OAuth/SSO attempts (`429` when full).
- **Connection Pooling:** Uses `pgxpool` connection pooling with schema-pinned connections so requests reuse open PostgreSQL sockets instead of handshaking per query.
- **Retention Pruning:** Supervisor deletes expired versioned files and voice sessions every 30 seconds and on boot.

### Where Scalability Hits Real Ceilings
- **Single executor per schema:** You can scale *vertically* (larger server) or *horizontally by tenant* (different schemas on separate instances), **not** horizontally with two active executors sharing one workspace schema.
- **Connection pool multiplication in shared hosting:** Each workspace opens its **own** `pgxpool` using **driver defaults** (no explicit max-connections cap configured). Hosting 100 busy workspaces inside one process can multiply open PostgreSQL connections rapidly unless PostgreSQL or an external pooler (like PgBouncer) is sized accordingly.
- **Go-side vector similarity:** Knowledge search loads authorized chunks in pages of 128 and computes cosine similarity linearly in memory (`O(chunks × dimensions)`), which works well for thousands of chunks but will become a CPU/memory bottleneck at millions without native database vector indexing.
- **Unbounded in-memory metrics collector:** The internal metrics slice grows continuously without eviction (though Prometheus export reads PostgreSQL aggregates directly).

---

## 7. Performance and Potential Bottlenecks

- **Database Indexes & Cursor Paging:** Workflow lists, active queues, runs, traces, and event feeds all use indexed keyset pagination (`O(log N + page)`), avoiding slow offset scans on large histories.
- **Likely Bottlenecks Under Heavy Load:**
  1. **Event commit serialization lock:** Every event insert inside a workspace schema takes a brief transaction advisory lock to guarantee strict commit ordering—high-frequency multi-thousand-events/sec bursts inside one workspace will serialize there.
  2. **Budget row lock:** Every model call takes an exclusive lock on the single workspace budget row during reserve/settle.
  3. **Sequential `for_each` & rigid stage barriers:** One slow task delays the whole next stage; 100 slow sequential iterations accumulate linearly.
  4. **In-memory knowledge scan:** Linear BM25 + cosine scoring over authorized chunks on every search query.
  5. **Large media/PDF processing:** OCR (up to 8 PDF pages) and `ffmpeg` transcoding run as CPU/memory-heavy local subprocesses inside the orchestrator container.

---

## 8. Authentication, Authorization and Security

### Scenario — Unauthorized Access Attempts
- **Forged or expired API/trigger/worker/app key:** Constant-time SHA-256 comparison rejects it with `401` (preventing timing leaks). Trigger keys are strictly confined to starting and polling *one* workflow; worker keys only claim/submit assignments; app tokens are blocked (`403`) from `/api/v1/session` and all operator APIs.
- **Cross-site request forgery via logged-in browser:** Cookie mutations require *both* matching origin *and* a matching `X-CSRF-Token` header; `SameSite=Strict` and `HttpOnly` protect cookies from cross-site scripts and embedding.
- **Stolen SSO login code or wrong-user email:** OIDC enforces HTTPS discovery/JWKS, PKCE S256, HMAC nonces, and matches members strictly by `sha256(issuer + "\x00" + subject)`—never email.
- **Tampered/transplanted encrypted secret:** AES-256-GCM binds `workspaceID + "\x00" + credentialID` as associated data, causing decryption to fail immediately if moved between records or workspaces.
- **Prompt injection in untrusted email:** Wrapped inside escaped `<untrusted_data>` fences; even if the model gets tricked, deterministic default-deny tool policies, parameter-digest approvals, origin/revision-bound credentials, and ACL narrowing stop unauthorized actions.
- **Forged Slack/Discord/WhatsApp/Voice webhook:** Cryptographic signature + ±5-minute skew + allowlists + live RBAC run *before* delivery deduplication so attackers cannot poison replay tables.

### Known Security Gaps (Honest Assessment)
1. **Connector check gap in webhook automation:** `automation.invoke` resolves connector tokens *without* checking grant status, delegated ownership, expiry, or scopes.
2. **No DNS-resolution SSRF check:** Outbound private-IP validation checks only literal IPs and `"localhost"`—a DNS hostname resolving to `127.0.0.1` or `169.254.169.254` bypasses it if allowed by host allowlists.
3. **Permissive redirects on several connectors:** Google, Slack, Discord, WhatsApp, and CRM clients allow up to 3 redirects within allowed hosts rather than blocking redirects outright on credentialed requests.
4. **Empty caller bypass on delegated checks:** Delegated-user ownership checks are skipped if internal caller identity is empty.
5. **Unfenced goal prompt:** Autonomous goal text is sent to the planner model without `<untrusted_data>` fencing.
6. **Missing global edge middleware:** No global HTTP rate limiter and no global security-header middleware inside the Go server (relying on Nginx / external reverse proxy for HSTS, `X-Frame-Options`, etc.). `X-App-Token` is absent from CORS `Allow-Headers`.
7. **Unredacted error unwrap / legacy logger:** `redactedError.Unwrap()` exposes underlying response errors verbatim; legacy `EventLogger` prints unredacted payloads.

---

## 9. Network Communication and Reliability

- **No-Redirect Credential Boundaries:** CLI trace/replay, OAuth exchanges, credentialed interop (`a2a`, credentialed `mcp`, credentialed `decision_backend`), and local-only providers block HTTP redirects so bearer tokens cannot follow redirects onto unintended hosts.
- **Protocol Framing & Verification:** JSON-RPC 2.0 protocol-version echo checks on credentialed MCP/A2A calls; TLS 1.2+ support on raw IMAP/SMTP; WebSocket heartbeats every 25s with read/write deadlines and automatic 3s client reconnect.
- **Interruptions Mid-Stream:**
  - *WebSocket drops:* Live buffer drops trigger disconnect; client polls commit-ordered cursor API to catch up with zero loss.
  - *Outbound read drops:* Classified transient (safe to retry for idempotent reads/LLM calls) or `UNCERTAIN` (halts for reconciliation/review on external writes).
  - *SSE client leak quirk:* On HTTP/transport error during SSE RPC send, pending response map entries stay until the SSE stream closes.

---

## 10. Monitoring, Logging and Observability

- **Structured Request & Audit Logs:** JSON structured output to stdout (`workspace_id`, `method`, `path`, `status`, `latency_ms`, `remote`); audit events pass through payload/string redaction before logging and persisting.
- **Metrics & Prometheus Export:** Live `/api/v1/metrics/export?format=prometheus` exposes workflow counts, queue depth, dropped live events, budget usage/reservations, unpriced calls, active alerts, and per-model cumulative token totals directly from durable store aggregates.
- **Trace & Cost Analytics:** Per-run trace endpoint merges ordered events, in-memory span timings (last 500), per-model tokens, median/p95 latencies, and estimated USD costs from `MODEL_PRICING_JSON`.
- **Alert Conditions (In-Memory):** Tracks 6 alert codes (`provider_rate_spike`, `stuck_run`, `dropped_live_events`, `budget_exhausted`, `uncertain_actions`, `unpriced_usage`).
- **Gaps:** No OpenTelemetry exporter, no persistent alert store (stuck-run and budget alerts never expire/reset), no dedicated audit DB table, strict `.(int)` token type assertion in the internal metrics event handler, and incomplete redaction for typed Go containers/certain secret patterns (`AKIA...`, JWTs, DB URLs).

---

## 11. Testing Strategies and Correctness Guarantees

The repository backs its core claims with multi-layered automated verification (176 Go test files, 4 UI unit suites, 5 Playwright Chromium browser smoke suites):

- **Race Detection Everywhere:** Standard test runs enable Go's race detector (`-race -count=1`) to catch concurrent memory access bugs dynamically.
- **Security & Isolation Matrices:** Four dedicated API matrix suites systematically probe unauthenticated calls (`401`), worker/trigger/app keys hitting forbidden routes (`403`), every RBAC role boundary, and cross-workspace tenant isolation.
- **Concurrency & Stress Tests:** High-fan-out stage tests (2× max workers + extras), concurrent budget enforcement tests, OAuth revoke-vs-refresh race tests, and 1,105-event WebSocket overflow recovery tests.
- **Live PostgreSQL & Crash/Restore Drills:** CI runs against both PostgreSQL 16 and 17—including `EXPLAIN ANALYZE` index verification at 1,000 rows, stale `owner_epoch` fencing rejection, migration down/up cycles (`45 → 42 → 45`), and a forced crash-and-multi-schema `pg_dump`/`pg_restore` drill.
- **Media & End-to-End Browser Smoke:** Dedicated CI job validates `pdftotext`, `pdftoppm`, `tesseract`, `ffprobe`, and `ffmpeg` inside the non-root production image; Playwright drives an ephemeral real Go backend with a deterministic fake model provider across builder, operator, provider editor, and published-app journeys.
- **Testing Gaps:** Zero unit tests in `internal/plugin/` and `internal/httpclient/`; missing direct tests for `RetryPolicy.CalculateDelay`, `Task.ValidateOutput`, `RestoreFromCheckpoint`, `JSONParser`, `EventBus` drop/shutdown/unsubscribe, and several `observer/` modules; no tests against native `pgvector/pgvector:pg17` indexing (since none exists in SQL); no automated test running inside this read-only phase.

---

## Troubleshooting & Scenario-Based Questions

1. **Mystery Latency Spike:** Under load, 50 simultaneous workflow runs start taking noticeably longer *even though* AI providers are replying quickly and CPU is low. Name **two** single-point serialization locks inside a workspace that could explain this.
2. **After-Deployment Logout:** Immediately after a clean rolling restart, every operator in the browser gets booted back to the login screen, and one running workflow now shows `INTERRUPTED`. Is this a bug or expected behavior? Explain both.
3. **Why Didn't It Fall Back?** An organization configured both a local Ollama model and OpenAI as fallback. Ollama went down for 2 minutes, yet requests failed immediately with zero OpenAI calls. What policy explains this?
4. **Shared-Host Connection Exhaustion:** An operator hosts 80 isolated workspaces in one process against PostgreSQL (default `max_connections = 100`) and suddenly starts seeing "too many connections" errors. Why did that happen?
5. **The Poisoned Webhook ID:** Explain what would break if incoming Slack requests recorded their delivery ID *before* checking the HMAC signature.
6. **Diagnosing Dropped Live Updates:** Your monitoring dashboard shows `orchestrator_events_dropped_total` climbing rapidly during a large workflow burst. Is execution history in PostgreSQL losing events too? How do browsers recover?
7. **Security Review Drill:** You allow `automation.invoke` to call an external endpoint carrying a revoked connector ID, and separately point `research.collect` at `http://internal.corp` (which resolves via DNS to `169.254.169.254`). Based on the *actual* current implementation, which barriers hold and which fail?

