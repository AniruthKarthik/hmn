# Phase 7: Systems Engineering Principles, Failure Behavior & Guarantees — `supabase-gitops`

> **How to Read This Document**  
> This guide examines `supabase-gitops` like a **senior systems engineer conducting a reliability, security, and scalability review**. Across eleven engineering dimensions, it separates *what the system truly guarantees* from *what breaks under stress, crashes, duplicates, or attacks*. Every specialized concept is explained from first principles before naming it or connecting it to the project. Absent mechanisms are called out explicitly—nothing is invented.

---

## 1. Concurrency & Parallelism

**The problem & what happens without it.** When several developers push changes or two operators press "deploy" at the same moment, tasks run simultaneously. Without rules governing overlap, two jobs can apply conflicting schema changes to the same database, push competing commits to the same branch, or waste compute validating outdated commits whose results nobody will ever read.

**First-principles concept.** **Parallelism** runs independent tasks at the same time on separate machines to finish faster. **Concurrency control** manages overlapping tasks that share a resource (a database, a Git branch, or a port). Two opposite policies solve different needs: **mutual exclusion** (forcing competing jobs to queue strictly one at a time, often first-in-first-out) protects shared mutable state, whereas **latest-wins superseding cancellation** immediately stops an obsolete older job whenever newer input arrives for the same target.

**How this project handles it.**
- **Parallelism across PR checks:** Four validation workflows launch simultaneously on four independent virtual machines whenever a migration pull request opens.
- **Mutual exclusion (queue, never cancel):** Eight stateful or live-database workflows (backup, keep-alive, drift capture, deploy, promote, docs, types, restore drill) serialize under named lock groups so at most one instance executes at a time.
- **Latest-wins cancellation:** Three pull-request workflows (security audit, performance advisor, preview manager) cancel older in-flight runs automatically when a newer commit arrives on the same branch/PR.
- **Unprotected gaps:** Migration linting and scheduled drift alerts declare **no** concurrency group, allowing overlapping runs. Inside CI, hardcoded container ports (`5433`–`5439`) never collide because each job gets its own isolated virtual machine—**however**, running the local migration lifecycle script twice simultaneously on one developer laptop *will* collide on hardcoded host port `5439`.

**Scenario — Two operators trigger Deploy within 5 seconds:** The first run acquires the production deployment lock and executes Preview → Apply. The second run waits queued in the control plane without interrupting the first. Once the first finishes (success or failure), the second begins cleanly against the updated remote migration history.

**Where guarantees stop:** Concurrency groups lock *only within a single workflow*. Nothing prevents an operator from running **Single-Stage Forward Deployment** and **Two-Stage Production Promotion** at the exact same second—those two workflows use *different* lock names!

---

## 2. Synchronization & Coordination

**The problem & what happens without it.** Distributed tasks running on separate machines share no RAM and no local disk. Without explicit coordination checkpoints, a production rollout could execute before staging succeeds, a bot could overwrite a developer's brand-new commit, or local files could silently disagree with live database history.

**First-principles concept.** Distributed systems coordinate without shared memory using **dependency graphs** (stage B refuses to start until stage A reports completion), **human gating checkpoints** (pausing execution for explicit approval), **optimistic concurrency control** (letting a writer prepare its update freely, then checking for newer remote changes right before saving and replaying on top if safe), and **state reconciliation** (comparing two independent records before mutating either).

**How this project handles it.**
- **Execution ordering:** Multi-stage pipelines chain jobs explicitly (`Preview → Apply`, `Staging → Production`).
- **Human gate:** The promotion pipeline binds its production job to a protected environment supporting required reviewer approval.
- **Optimistic Git commits:** Automated bots (type sync, doc sync, drift capture) commit locally, fetch newer remote commits, replay their commit on top (**rebase**), and push—**single attempt only**, with no retry loop if another commit lands during that tiny window.
- **Dual-store sync:** Single-stage deploy and reverse drift capture compare local migration files against remote migration history before acting. *(Two-stage promotion skips blocking and silently reverts unrecognized remote entries instead.)*

**Execution Timeline — Bot Type-Sync Racing a Developer Push:**
```text
t = 0s   Deployment starts (branch head at Commit C1)
t = 25s  Developer Alice pushes README update (branch head moves to C2)
t = 50s  Deployment generates new TypeScript types on top of C1 -> Commit B1
t = 52s  Bot pulls C2, rebases B1 cleanly onto C2 -> Commit B1'
t = 53s  Bot pushes B1' (history: C1 -> C2 -> B1', zero lost work)
```

**Where guarantees stop:** If Alice had edited the *exact same generated types file* instead of the README, the rebase hits a merge conflict and aborts with a failure exit code—requiring manual cleanup.

---

## 3. Reliability & Fault Tolerance

**The problem & what happens without it.** Cloud jobs routinely encounter unreachable databases, bad credentials, crashed containers, or malformed inputs. A system that masks those failures turns safety nets into illusions.

**First-principles concept.** **Reliability** is behaving correctly across expected conditions; **fault tolerance** is continuing safely or degrading predictably when parts fail. A crucial principle is **fail-closed design**: when an automated guard cannot verify safety (missing credential, broken connection, ambiguous history), it **refuses to proceed** rather than guessing or proceeding silently.

**How this project handles it.**
- Every shell block across all thirteen workflows enforces strict error propagation (halt on command failure, unset variable, or failed pipeline stage).
- Drift detection and reverse drift capture explicitly capture CLI exit codes instead of swallowing failures—guaranteeing an unreachable database reports *"Infrastructure Error"*, never *"No drift"*.
- Backup refuses missing/short passphrases; restore refuses mismatched checksums; single-stage deployment refuses mismatched remote history; staging promotion refuses a missing staging secret (unless ephemeral staging is explicitly toggled on).

**What is intentionally absent (no false claims):** There are **no automatic circuit breakers** (repeatedly tripping after consecutive outages), **no multi-region failover**, **no automated rollback execution** (failed non-transactional deployments require an operator to restore the saved snapshot manually), and **no built-in off-site backup replication** (only documentation showing how an operator could add cloud object storage).

**Where guarantees stop:** Four specific places still swallow errors silently: (1) Cloud Mode preview API calls, (2) silent production history auto-revert in promotion, (3) the secondary table-inventory query in the keep-alive sentinel, and (4) the direct remote-history SQL query inside drift capture (which falls back to parsing tabular CLI output).

---

## 4. Error Handling, Retries & Timeouts

**The problem & what happens without it.** Operations talking over networks or waiting for containers can either fail transiently (a database still initializing 1 second after launch) or hang forever (a dead remote host accepting no packets).

**First-principles concept.**
- A **timeout** imposes a hard ceiling on waiting so stuck tasks release resources and fail visibly.
- A **polling/retry loop** repeats a check until success or a maximum attempt limit—in mature systems often using **exponential backoff** (increasing the wait between retries—1s, 2s, 4s, 8s—to avoid hammering a struggling service).

**How this project handles it.**
- **Job timeouts (outer ceiling):** Every workflow enforces a hard limit—**10 minutes** (lint, RLS audit, advisor, docs, types, keep-alive, deploy preview), **15 minutes** (backup, restore, drift alert, preview, deploy apply, staging, production), or **20 minutes** (reverse drift capture).
- **Connection timeout:** **Only** the Keep-Alive Sentinel configures an explicit database connect timeout (**15 seconds**). Other workflows rely on OS/CLI defaults and the outer job timeout.
- **Polling & retries (no exponential backoff anywhere):** Sandbox startup polls every **1 second** with **no inner attempt limit** (if PostgreSQL refuses to boot, the loop spins until the 10–15 minute job timeout kills it). Role/schema bootstrapping retries up to **10 times** at fixed 1-second intervals—with a subtle bug: if all 10 attempts fail, a standard shell loop exits cleanly (`0`), proceeding *without* the expected roles!
- **No network/API retries:** Database pushes, backups, webhook POSTs, and Supabase Management API calls are single-shot attempts with no retry or backoff logic.

**Scenario — External Supabase database is unreachable:**
- *Keep-Alive Sentinel:* Fails after **~15 seconds** with a clear connection diagnostic and unpause guide.
- *Backup / Drift Alert / Deploy:* Wait up to the TCP client default timeout (or 15-minute job cap), fail visibly with non-zero exit code, and never report false success.
- *Optional Webhook:* Single-shot best-effort POST; if Slack/Discord returns 503 or times out, error is ignored so the main job status stays accurate.

---

## 5. Crash Recovery & Persistence Guarantees

**The problem & what happens without it.** Machines crash, networks drop, and people accidentally delete tables. Without clear durability boundaries, operators do not know whether half-applied updates stay broken or whether backups actually survive loss.

**First-principles concept.** **Crash recovery** restores a system to a consistent state after an unexpected halt. In relational databases, most failures inside an atomic **transaction** roll back automatically, whereas **non-transactional** operations can leave partial changes on disk. **Point-in-Time Recovery (PITR)** replays continuous write-ahead logs to rewind a database to any exact second; **periodic logical backups** only rewind to the last scheduled snapshot (**Recovery Point Objective, or RPO**, up to 7 days here!).

**How this project handles it.**
- **Runner crash mid-job:** Ephemeral virtual machine dies cleanly; Git history, secrets, and prior artifacts survive untouched. Live DB transactional migrations roll back cleanly.
- **Backup crash mid-stream:** Pipeline failure stops artifact upload; prior weekly backups remain intact.
- **Restore drill crash mid-run:** Cleanup handlers run unconditionally (even on failure) to stop containers and erase decrypted plaintext from temporary disk.
- **What is ABSENT:** No continuous write-ahead log archiving or PITR (that is a paid Supabase platform feature outside this repository). No automated single-transaction flag on the restore drill (unlike the manual recovery runbook). No off-repository durability: **deleting the GitHub repository deletes every backup artifact along with it**. No backup coverage for `auth`, `storage`, or `vault` schemas—restoring `public` alone cannot recover user accounts or uploaded files.

**Scenario — Migration fails halfway through:**
- *Normal transactional DDL (creating table A, failing on invalid table B):* PostgreSQL rolls back table A automatically; production schema stays clean.
- *Non-transactional DDL (e.g., concurrent index build followed by failing statement):* Earlier step may remain committed; operator must inspect the database, restore from the 30-day plaintext pre-migration snapshot artifact, and mark the failed migration reverted manually.

---

## 6. Scalability & Resource Management

**The problem & what happens without it.** Techniques that finish in 5 seconds on a 2-table demo database behave very differently when a database grows to 100 tables, 500 migrations, and 50 gigabytes of rows.

**First-principles concept.** **Horizontal scaling** adds more independent workers; **vertical scaling** gives one worker more CPU/RAM/disk. **Connection pooling** reuses a small pool of database connections across many short web requests (using either *transaction mode*, which lends a connection only per transaction, or *session mode*, which keeps one connection per client session).

**How this project handles it.**
- **Multi-project scaling:** Because each repository copy runs on isolated cloud runners, scaling across *many small projects* scales cleanly without shared servers.
- **Single-database scaling limits:**
  - *Logical backup (`pg_dump`)* reads rows over a single direct connection (`port 5432` or session pooler—**explicitly rejecting transaction pooler port `6543`**, because schema/dump operations require session-level state), then compresses/encrypts on one runner CPU. Multi-gigabyte databases risk hitting runner disk limits (during restore decryption, which writes plaintext to disk) or the **15-minute** backup/restore job timeout.
  - *Artifact storage limits:* GitHub enforces per-artifact/repo storage quotas and a hard **90-day** retention ceiling.
  - *Shadow DB replay cost:* Every reverse drift capture replays *all* historical migrations from zero—cost grows linearly with total migration history length.
  - *Restore row counting:* Exact row counts scan every row in every restored table.
  - *Case A/B history check:* Executes one sequential remote query per missing remote migration version (`N` round trips for `N` missing versions).

**Scenario — Database grows 100× (from 50 MB to 5 GB, 200 migrations):** Streaming backup slows down significantly (network + single-core AES-256) and may time out at 15 minutes; restore drill writes 5 GB of plaintext SQL to runner `/tmp` and scans all rows during verification, risking disk exhaustion or timeout. At that scale, teams must transition off GitHub Actions artifacts to platform-native physical backups/PITR or direct cloud-object streaming.

---

## 7. Performance & Potential Bottlenecks

| Hotspot | Why It Happens | Typical Impact |
|---|---|---|
| **Cold Docker image pull** | Fresh runner VMs pull `postgres:17-alpine` on nearly every job | Adds several seconds per run (and **inflates** Keep-Alive's reported latency, which wraps container launch!) |
| **CLI installation overhead** | Seven workflows install Supabase CLI `2.121.0` fresh per run | Fixed startup overhead before real work begins |
| **Cumulative sandbox replay** | Every PR check, doc build, and drift capture replays all migrations from empty | Grows linearly with migration count unless periodically squashed into a new baseline |
| **Sequential `Case A/B` SQL probes** | Checks missing remote versions one query at a time | Noticeable latency only when dozens/hundreds of versions are missing |
| **Exact `COUNT(*)` during restore** | PostgreSQL MVCC requires scanning visible rows | Fast on small tables; dominant cost on multi-million-row backups |
| **Inline container setup duplication** | Four places duplicate setup instead of sharing the bootstrap script | Maintainability drag (not runtime cost) |

---

## 8. Authentication, Authorization & Security

**The problem & what happens without it.** This system handles keys capable of rewriting production databases and reading every customer row. One leaked credential, tampered external plugin, or missing access-control rule compromises the entire database.

**First-principles concept.**
- **Authentication** proves *who* is calling (database password, bearer token, passphrase, signed session claim).
- **Authorization** decides *what* that identity may touch (least-privilege token scopes, database roles, Row-Level Security).
- **Supply-chain integrity** verifies third-party automation code cannot silently change underneath you (immutable 40-char cryptographic commit hash pinning vs. mutable tags).
- **Defense in depth** layers multiple independent safeguards so one slip does not cause total compromise.

**Implemented defenses:**
- Every third-party GitHub Action is pinned to an immutable 40-character commit hash.
- Every workflow declares minimal top-level token permissions (`contents: read` whenever writing is unnecessary; `contents: write` only where bots commit).
- Backup passphrases come strictly from encrypted secrets (≥ 16 chars in backup) and travel via private file descriptor `3`—never command-line flags or plaintext manual inputs.
- Protected GitHub Environments separate `staging` and `production` secrets and enable required-reviewer approval.
- PR checks enforce row-level security enablement across every `public` table as a blocking gate.
- Repository visibility **must be Private** (otherwise any logged-in GitHub user can download encrypted backup artifacts and read schema summaries).

**Scenario — Unauthorized user probes protected resources:**
- *External anonymous user on live Supabase DB:* Blocked on any `public` table that passed the RLS gate *and* actually defines restrictive owner policies. *(Caution: remember the CI behavioral suite only thoroughly tests a synthetic probe table—it does not guarantee real application policies have no `USING (true)` read leaks!)*
- *Logged-in stranger on GitHub:* Blocked from artifacts and summaries **only if the repository is Private**.
- *Fork PR contributor:* GitHub automatically withholds repository secrets from fork PRs, so the Performance Advisor and PR Preview safely fall back to isolated local containers.
- *Residual internal attack surfaces to know:*
  - Same-repo PR branches *do* receive `SUPABASE_DB_URL` inside the Performance Advisor workflow.
  - Database connection URLs (containing DB passwords) appear in client command-line arguments during execution.
  - Unsanitized workflow inputs/outputs (like `repair_versions`, `repair_action`, branch names, and step outputs) are interpolated directly inside shell commands—a known injection hazard if a malicious string reaches them.
  - Pre-migration schema snapshots are stored as **plaintext SQL** (structure only) for 14–30 days.
  - The `postgres:17-alpine` container image tag is mutable (not digest-pinned).
  - Two unused write permissions remain declared (`issues: write` in drift alert, `pull-requests: write` in PR preview).

---

## 9. Network Communication & Reliability

**The problem & what happens without it.** Every remote interaction crosses the public internet between cloud providers—subject to packet loss, DNS glitches, TLS handshake failures, and dropped TCP connections.

**How this project communicates:**
- **Outbound-only architecture:** Runners never accept inbound network connections; they open outbound connections to Supabase (`TLS` over `TCP`, port `5432` or session pooler), GitHub APIs (`HTTPS`), Docker Hub (image pulls), and optional webhook endpoints (`HTTPS POST`).
- **Connection lifetime:** Each containerized database client invocation opens a **brand-new TCP connection** and closes it upon exit—there is no persistent connection pool across steps.
- **No network-layer retries or backoff:** Interrupted TCP streams fail the step immediately (`pg_dump` propagates failure through `pipefail`; `psql` stops on error). Only Keep-Alive bounds initial connect wait explicitly (`15s`).
- **Webhook reliability:** Single best-effort HTTP POST with errors suppressed (`|| true`)—if the messaging service is down during a failed deploy, **the alert is silently lost**, though the GitHub workflow run itself still turns red.
- **Cloud branching API:** Single HTTP call with error suppression (`|| true`)—if Supabase's Management API fails, the preview step masks the error and exits green.

**Scenario — Network drops halfway through a weekly backup:** TCP resets → `pg_dump` returns non-zero → `pipefail` propagates non-zero through the pipe → workflow aborts *before* computing checksums or uploading a partial artifact → `always()` writes failure summary and attempts one webhook POST → last week's valid backup remains untouched in Artifact Storage.

---

## 10. Monitoring, Logging & Observability

**The problem & what happens without it.** Automation that runs silently in the background can break for weeks before anyone notices—especially scheduled backups, drift checks, and free-tier keep-alive pings.

**First-principles concept.** **Observability** answers *"what happened, how fast, and why did it fail?"* from the outside, conventionally through three pillars: **logs** (timestamped event records), **metrics** (numeric measurements over time), and **traces** (end-to-end timelines across components). **Alerting** pushes urgent anomalies to humans automatically.

**What IS implemented:**
- **Logs:** Full step-by-step console output stored with each workflow run (with secret values masked by the runner).
- **Rich job summaries:** **12 of 13 workflows** publish human-readable Markdown summaries (migration lists, RLS matrices, advisor warnings, restore counts, checksums, health status, unpause instructions); the standalone type-generation workflow omits a step summary and logs only to console output.
- **Annotations:** Inline `::warning::` and `::error::` markers highlight issues directly on PR diffs and run pages.
- **Point-in-time health telemetry:** Keep-Alive measures elapsed probe time (includes Docker startup overhead!) and lists online public tables; Restore Drill logs restore duration, table count, PK/FK/index counts, and SHA-256 hash.
- **Optional push alerts:** Best-effort Slack/Discord webhook payloads carrying genuine job status on 5 workflows (`backup`, `keepalive`, `deploy`, `promote`, `test-restore`).

**What is ABSENT (and one observability bug):**
- **No** time-series metrics database (e.g., Prometheus), **no** alerting dashboards, **no** distributed tracing, **no** paging/on-call escalation.
- **No** automatic GitHub Issue creation on schema drift (despite documentation warnings).
- **No** alert when schedules stay silently disabled (newly copied templates log "skipped" without notifying anyone).
- **Observability bug in Restore Drill:** Its final summary checks *only* whether the integrity-verification step passed—ignoring whether the negative-test step failed! A broken negative test produces a **red job badge** and a **failed webhook**, alongside a **green `"Drill passed / 4/4 verified"` summary banner**.
- **Observability bug in Schema Advisor:** Lint errors emit an error annotation without returning non-zero—producing a **green check badge** despite real schema lint errors.

---

## 11. Testing Strategies & Correctness Guarantees

Think of verification as a layered pyramid. Understanding **both** what each layer *proves* and what it *cannot prove* prevents overconfidence:

| Layer | What It ACTUALLY Proves | What It Does NOT Prove |
|---|---|---|
| **Static filename & line-start DDL scan** | Valid 14-digit lowercase snake-case names; flags leading `DROP`/`TRUNCATE` | Monotonic order (checked only at deploy!), inline `ALTER TABLE ... DROP COLUMN`, `;`-chained statements |
| **Lifecycle container test (`postgres:17-alpine`)** | Clean replay of all SQL migrations once; synthetic transaction rollback; valid constraints | Re-run idempotency; index/FK count assertions; Supabase GoTrue/PostgREST/Storage parity |
| **RLS Audit (static + probe)** | Zero `public` tables leave RLS disabled; flags zero-policy lockouts & literal `'true'` write policies; Postgres engine enforces isolation on synthetic table | `SELECT`/`UPDATE`/`DELETE` tenant isolation on *real* application tables; non-literal always-true policies (`1=1`, `(true)`); blank-insert probe fooled by `NOT NULL` |
| **Performance Advisor** | Missing PKs & unindexed leading-key FKs reported as warnings | Does **not** block merge on `supabase db lint` errors |
| **Cold DR Restore Drill** | Downloaded archive matches SHA-256; decrypts with current key; restores ≥ 1 table with valid constraints/indexes; sample reads succeed | Completeness against expected table/row counts (manifest omits them!); `auth`/`storage`/`vault` recovery; single-transaction atomicity |
| **Negative DR Test Suite (4 cases)** | Wrong passphrase fails GPG; tampered bytes fail GPG; malformed SQL halts `psql` with `ON_ERROR_STOP=1` | Zero-byte dump case tests bash `-s` directly rather than exercising restore logic |
| **Manual / Cloud Mode** | Optional Supabase Cloud Branch provides full platform fidelity when paid credentials exist | Not exercised automatically without cloud tokens; API errors masked by `|| true` |

**Duplicate Trigger Scenario — Same webhook/manual dispatch runs twice:**
- *Backup run twice:* Produces two separate timestamped encrypted bundles (safe; wastes compute/storage; serialized by lock).
- *Deploy run twice:* Second run sees the migration already recorded in remote history and pushes nothing (idempotent via migration tracking!).
- *Keep-Alive run twice:* Simply resets the inactivity clock twice (completely safe and read-only).
- *Reverse Drift Capture run twice:* Second run finds `Case D` with zero new diff and commits nothing (safe!).

---

## Conceptual Troubleshooting & Scenario Questions

Diagnose each situation using the project's *actual* implemented behavior:

1. **While a pull request's commit A is still running checks, commit B is pushed. The Migration Linter keeps running both commits, while Security Audit, Performance Advisor, and PR Preview cancel commit A. Why?**
2. **A database migration passes all four PR checks cleanly, yet fails during Single-Stage Forward Deployment with *"Non-monotonic migration timestamp detected."* How did it get past PR validation?**
3. **A scheduled backup runs every Sunday and suddenly stops creating artifacts—yet no error email or alert arrives, and the Actions tab shows runs labeled *"skipped."* What is the most likely cause?**
4. **During a disaster recovery drill, the summary banner proudly reports *"Drill passed — 4/4 Negative Tests Verified"*, yet Slack receives a `failure` webhook and the run icon is red. Explain the exact mechanism behind that contradiction.**
5. **Your database grows to 8 GB and the weekly backup job suddenly starts failing right at the 15-minute mark. Why didn't splitting the SQL across multiple CPUs help, and what architectural shift fixes it?**
6. **A developer accidentally commits a table with RLS enabled, a wide-open policy `FOR ALL USING (true) WITH CHECK (true)`, and a required `NOT NULL` column `email`. Why does the RLS security audit's *behavioral* script print `[PASS] Anonymous write safely blocked`?**
7. **While debugging a paused Supabase Free Tier database, Keep-Alive reports `Connection Latency: 4,200 ms` even after you unpause it—why is the number so much higher than a normal 30 ms ping?**

<details>
<summary><strong>Check Your Answers</strong></summary>

1. **Different concurrency configurations.** Security Audit, Performance Advisor, and PR Preview declare per-ref concurrency groups with `cancel-in-progress: true`. Migration Linting omits a concurrency group entirely, so superseded runs execute side by side.
2. **Check mismatch between PR lint and Deploy.** The PR linter checks only the filename regex (`14 digits + lowercase snake-case`). Strict monotonic timestamp ordering (`curr > prev`) runs only inside the Single-Stage Forward Deployment preview phase.
3. **Opt-in schedule variable unset (or turned off).** GitHub still evaluates cron triggers, checks the activation variable guard, logs skipped, and exits cleanly—with no built-in alert when schedules remain disabled.
4. **Decoupled summary condition.** The Restore Drill summary checks only `steps.verify.conclusion == "success"` and never inspects `steps.negative-tests.conclusion`. When the negative suite fails afterward, the job itself fails (turning the badge red and sending `failure` to the webhook), while the summary still prints the success banner.
5. **Single-stream logical dump + hard 15-min timeout.** `pg_dump` runs over one connection feeding one AES-256 CPU stream into a 90-day GitHub Artifact. Fixing it requires switching to platform-native physical backups/PITR or streaming directly to external cloud object storage with higher/custom compute timeouts.
6. **False pass via `NOT NULL` catching.** Suite 2 tests `INSERT INTO table DEFAULT VALUES` as `anon` and treats `not_null_violation` identically to `insufficient_privilege` as a pass! (Only the static catalog exact-`'true'` check would emit a non-blocking *warning*.)
7. **Measurement boundary includes container startup.** Keep-Alive starts its timer *before* running `docker run --rm postgres:17-alpine psql ...` and stops it after the container exits—so it measures container startup + TLS handshake + query + teardown, not pure network round-trip time.

</details>
