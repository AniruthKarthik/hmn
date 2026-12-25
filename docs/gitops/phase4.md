# Phase 4: Execution Flows & Runtime Behavior — `supabase-gitops`

> **How to Read This Document**  
> This guide traces **how every significant operation actually executes at runtime**—from the initial event through validation, decision branches, state transitions, completion, and failure paths. It uses **conceptual component names** (such as *Control Plane*, *Validation Runner*, *Sandbox Database*, *Preflight Classifier*, *Artifact Store*, *Approval Gate*, and *Notification Dispatcher*) rather than source files, function names, or code fragments.
>
> **Minimal Context Reminder:** The system has no permanently running application server. Whenever an event arrives, the hosting platform temporarily allocates an isolated virtual machine (**runner**), executes a defined sequence of stages (sometimes spawning a disposable PostgreSQL 17 **Sandbox Database** container inside it), records outputs back to version control or expiring **Artifact Storage**, and destroys the runner immediately afterward.

---

## Master Operations Index

| # | Operation | Initiation Type | Primary Direction | Concurrency Behavior | Job Timeout |
|---|---|---|---|---|---|
| 1 | Pull-Request Validation Suite (4 parallel tracks) | Automated (PR event) / Manual | Read-only (except optional cloud preview) | 3 tracks cancel older runs; Linting has no guard | 10–15 min per track |
| 2 | Single-Stage Forward Deployment | Manual (`deploy`) / Automated merge | Version Control → Production DB | Serialized queue (no cancellation) | 10 min preview / 15 min apply |
| 3 | Two-Stage Multi-Environment Promotion | Manual (`promote`) | Version Control → Staging → Production | Serialized queue (no cancellation) | 15 min staging / 15 min prod |
| 4 | Schema Drift Alert | Scheduled (Mon 04:00 UTC) / Manual | Live DB → Alert Summary (read-only) | No concurrency guard | 15 min |
| 5 | Reverse Schema Drift Capture | Manual (`capture`) | Live DB → Version Control | Serialized queue (no cancellation) | 20 min |
| 6 | Encrypted Application-Schema Backup | Scheduled (Sun 02:00 UTC) / Manual | Live DB → Artifact Storage | Serialized queue (no cancellation) | 15 min |
| 7 | Cold Disaster-Recovery Restore Drill & Negative Tests | Scheduled (1st monthly 03:00 UTC) / Manual | Artifact Storage → Sandbox DB | Serialized queue (no cancellation) | 15 min |
| 8 | Living Schema Documentation Generation | Automated merge / Manual | Version Control → Sandbox → Docs | Serialized queue (no cancellation) | 10 min |
| 9 | Standalone Type-Definition Generation | Manual / Reusable call (currently unused) | Live DB → Type Definitions | Serialized queue (no cancellation) | 10 min |
| 10 | Database Keep-Alive & Health Sentinel | Scheduled (every 3d 06:00 UTC) / Manual | Heartbeat → Live DB (read-only) | Serialized queue (no cancellation) | 10 min |
| 11 | Operator Flows: Initial Baselining & Manual Restore | Human-executed locally | Bidirectional setup / emergency recovery | Manual operator control | N/A |

*Note: All calendar schedules are **disabled by default** until the operator enables the corresponding opt-in variable; when disabled, the scheduled trigger fires, evaluates its guard condition, and immediately skips execution.*

---

## Operation 1 — Pull-Request Validation Suite

**Realistic Scenario:** A developer adds a migration creating a `customer_orders` table (with a foreign key pointing to `profiles` and row-level security enabled) and opens a Pull Request (PR). Two minutes later, while checks are still running, they push a second commit adding an index on the foreign key.

**Execution Overview:** Four independent workflows receive the PR event simultaneously and run **concurrently** on four separate runners: the **Migration Linter**, the **Security Auditor**, the **Performance Advisor**, and the **PR Preview Manager**.

```mermaid
sequenceDiagram
    actor Dev as Developer
    participant CP as Control Plane
    participant L as Migration Linter Runner
    participant S as Security Auditor Runner
    participant P as Performance Advisor Runner
    participant V as PR Preview Manager Runner
    participant EXT as Optional Cloud Branch API / Live DB

    Dev->>CP: Open PR (add customer_orders migration)
    par Concurrent Validation Tracks
        CP->>L: Start Track A (no creds, no cancel lock)
        L->>L: Check filename format & destructive scan
        L->>L: Boot Sandbox DB, apply SQL, seed if profiles exists, rollback probe
        L-->>CP: Pass/Fail + destructive warnings + summary
    and
        CP->>S: Start Track B (no creds, cancel older)
        S->>S: Boot Sandbox DB (9 roles, bypass flags) & apply SQL
        S->>S: Run behavioral probe + RLS/lockout/write checks
        S-->>CP: Fail if RLS off; warn on lockout/permissive writes
    and
        CP->>P: Start Track C (cancel older)
        P->>P: Boot Sandbox DB & apply SQL
        P->>P: Query missing PKs & unindexed FKs
        P->>EXT: Run schema linter (live DB if secret visible, else Sandbox DB)
        P-->>CP: Warnings + lint summary (never exits non-zero on lint error)
    and
        CP->>V: Start Track D (cancel older)
        alt Both Cloud API credentials set
            V->>EXT: Create/update branch pr-N & push migrations
        else Missing API credentials
            V->>V: Boot Sandbox DB, apply SQL, count tables, destroy
        end
        V-->>CP: Preview status summary (no PR comment posted)
    end
```

### Stage-by-Stage Flow (12 Dimensions)

- **Trigger & Input:** Triggered by opening, updating, reopening, or closing a PR touching migration files (or the workflow definitions themselves). Inputs are the PR branch snapshot, PR number, lifecycle action (`opened`, `synchronize`, `closed`), and—for same-repository PRs only—optional repository secrets visible to the Performance Advisor and Preview Manager.
- **Initial Receiver & Preparation:** The **Control Plane** dispatches four separate runner jobs. On push of the second commit (`synchronize`), the Security Auditor, Performance Advisor, and Preview Manager **cancel** the first commit's still-running jobs immediately; the Migration Linter has no concurrency lock and therefore runs both attempts in parallel.
- **Track A — Migration Linter:** Validates every migration filename matches the 14-digit timestamp plus lowercase snake-case pattern (note: it does **not** check monotonic ordering here). Scans lines beginning with destructive statements (table/column/schema/database drops or truncations) and emits non-blocking warning annotations *(note: an inline `ALTER TABLE ... DROP COLUMN` does not start with `DROP COLUMN`, so it can evade that line-start scan)*. It then delegates to the local lifecycle harness, which boots a PostgreSQL 17 **Sandbox Database**, polls until ready, retries role/schema bootstrapping up to 10 times, applies each migration once with stop-on-error enabled, runs sample seed data *only if* a `profiles` table exists, executes a deliberate failing transaction to prove rollback leaves no orphan table, counts tables, asserts zero unvalidated constraints, destroys the container via an exit cleanup trap, and writes a summary. *(It does **not** re-apply migrations to test idempotency.)*
- **Track B — Security Auditor:** Boots its own Sandbox Database with nine mock roles (granting administrative bypass to service/admin roles), applies migrations sequentially, then runs the behavioral access suite. That suite first creates, tests, and drops a *synthetic* temporary table verifying anonymous rejection, owner-only authenticated reads/updates, and service-role bypass; second, it loops over real application tables with row-level security enabled and attempts a blank anonymous insert (logging a pass on privilege/check/not-null failure, or only a warning if allowed). Next, the auditor queries system catalogs: it **fails the entire track** if any public table disables row-level security, emits warnings for default-deny zero-policy tables and exact always-true write policies, destroys the container, and writes copy-ready remediation guidance.
- **Track C — Performance Advisor:** Uses the shared sandbox bootstrapper to launch a Sandbox Database, applies migrations, queries catalogs for tables lacking primary keys and foreign keys lacking leading indexes (emitting warnings), and runs the CLI schema linter against the live production credential *if present* (otherwise against the Sandbox Database). It always tears down the container and writes the report.
- **Track D — PR Preview Manager:** Checks whether both cloud-branching credentials exist. If yes (**Cloud Mode**), closing the PR deletes the named cloud preview branch; otherwise it requests branch creation via HTTPS API and runs migration push when a database URL is returned. If no (**Isolated CI Mode**), a create action boots a Sandbox Database (without mock identity helpers or bypass flags), applies migrations, counts public tables, and immediately destroys the container; a close action skips container work entirely.
- **State Changes & Completion:** No live production database or repository file is mutated (except optional cloud preview branch creation/deletion in Cloud Mode). Results appear as four independent PR check statuses, inline warning annotations, and formatted run summaries.
- **Failure Paths:**
  - *Bad filename or SQL syntax error in Track A:* Track fails immediately, cleanup trap removes the container, PR check turns red.
  - *Any public table missing row-level security in Track B:* Track fails red; if the earlier behavioral step failed instead, the summary still prints a misleading "one or more tables lack RLS" message because it checks only the later compliance step's outcome.
  - *Schema linter finds errors in Track C:* Emits an error annotation, yet **does not return a failure exit code**, so Track C still ends green!
  - *Cloud API returns HTTP 401/500 in Track D:* Error-swallowing fallbacks suppress the API failure, allowing the step to complete cleanly while printing a generic message.
  - *Readiness poll never succeeds:* Container startup polls once per second with no inner retry cap until the outer 10- or 15-minute job timeout aborts the run.

---

## Operation 2 — Single-Stage Forward Deployment

**Realistic Scenario:** After merging the `customer_orders` PR to the default branch, an operator manually triggers deployment with confirmation word `"deploy"` (and no history repair requested). Suppose instead that the team enabled `AUTO_DEPLOY=true`; then merging itself launches the exact same two-phase flow automatically.

```mermaid
flowchart TD
    T["Trigger: Merge to default branch<br/>OR Manual dispatch"] --> G1{"Ref is default branch<br/>or test branch?"}
    G1 -->|No| SKIP["Job Skipped"]
    G1 -->|Yes| P1["Preview Job (10m timeout)"]

    subgraph Preview["Phase 1: Preview & Gate"]
        P1 --> SEQ["Validate filename pattern &<br/>strict monotonic timestamps"]
        SEQ --> REP{"Repair requested &<br/>versions given?"}
        REP -->|Yes| DO_REP["Run migration repair<br/>for each version"]
        REP -->|No| AUD["Audit remote migration history<br/>vs. local files"]
        DO_REP --> AUD
        AUD --> MIS{"Any remote version<br/>missing locally?"}
        MIS -->|Yes| FAIL_H["FAIL: Mismatched History<br/>(zero DDL executed)"]
        MIS -->|No| DRY["Dry-run preview &<br/>publish pending list"]
    end

    DRY --> G2{"confirm == 'deploy' OR<br/>(push AND AUTO_DEPLOY)?"}
    G2 -->|No| END_P["Stop after Preview<br/>(safe dry-run only)"]
    G2 -->|Yes| D1["Apply Job (15m timeout)"]

    subgraph Apply["Phase 2: Snapshot, Apply & Sync"]
        D1 --> DUMP["Export pre-migration schema<br/>(abort if empty)"]
        DUMP --> ART["Upload plaintext snapshot<br/>artifact (30d retention)"]
        ART --> PUSH["Apply pending migrations<br/>(auto-confirm)"]
        PUSH --> VER["Verify final migration list"]
        VER --> GEN["Inline type generation<br/>(no empty-file guard)"]
        GEN --> DIFF{"Types changed?"}
        DIFF -->|Yes| COMMIT["Commit, rebase-pull & push<br/>type definitions"]
        DIFF -->|No| SUM["Summary + optional webhook<br/>(always runs)"]
        COMMIT --> SUM
    end
```

### Stage-by-Stage Flow (12 Dimensions)

- **Trigger & Input:** Triggered by a push touching migrations on the default branch (`master`) or a manual run supplying optional `confirm` text, `repair_action` (`none`, `reverted`, `applied`), and space-separated `repair_versions`.
- **Initial Receiver & Serialization:** Enters a **serialized concurrency queue** (no cancellation of in-flight runs) so two deployments can never race against production.
- **Sequential Phases (Preview → Apply):**
  1. **Preview Job:** Validates both filename format *and* strictly increasing 14-digit timestamps (catching out-of-order files that Track A of PR validation missed). If the operator requested history repair, it loops through each provided version and updates remote history first. Next, it queries the remote migration history table and compares it against local filenames: **if any remote version lacks a matching local file, it halts immediately with zero schema changes executed**. Otherwise, it runs a dry-run push and publishes the pending list to the run summary.
  2. **Gate Between Jobs:** The Apply Job depends on the Preview Job succeeding *and* requires either explicit confirmation `"deploy"` or an automated push with `AUTO_DEPLOY` enabled. Without that, the run ends cleanly after the safe preview.
  3. **Apply Job:** Exports the remote schema to a temporary file (not restricted to the `public` schema flag), verifies it is **non-empty** (aborting if empty), and uploads it as a **plaintext 30-day artifact**. It then applies all pending migrations, records post-deploy migration history, regenerates TypeScript definitions inline directly into the destination file, commits/rebases/pushes back to the branch *only if* the file changed, and finally (regardless of success or failure) writes the summary and fires an optional webhook carrying the genuine job outcome.
- **Data & State Changes:** Live production schema and migration history table advance; a 30-day plaintext snapshot artifact is created; the repository receives an automated commit if type definitions changed.
- **Concrete Example Output:** Preview displays `"Would push: 20261222120000_customer_orders.sql"`; Apply uploads `pre-migration-backup-<run_id>`, applies the migration, and pushes a commit titled `"chore(types): auto-sync database.types.ts after deployment"`.
- **Failure & Recovery Paths:**
  - *Out-of-order timestamp or mismatched remote history:* Preview exits non-zero; Apply never starts; production is untouched.
  - *Empty pre-migration dump:* Apply aborts immediately before applying migrations.
  - *Migration SQL fails mid-apply:* Transactional statements roll back automatically in PostgreSQL; non-transactional statements require downloading the pre-migration snapshot artifact and marking the failed version reverted manually. Type sync is skipped; summary and webhook still execute reporting failure.
  - *Inline type generation outputs empty text with exit 0:* Because this path omits the temporary-file empty guard, it overwrites committed types with an empty file.
  - *Concurrent push while committing types:* A rebase-pull attempts to replay the automated commit on top of the newer remote commit before pushing.

---

## Operation 3 — Two-Stage Multi-Environment Promotion

**Realistic Scenario:** A team maintains separate `staging` and `production` Supabase databases and triggers promotion manually with `"promote"` (or tests the pipeline without a staging database by toggling `use_ephemeral_staging` on).

```mermaid
sequenceDiagram
    actor Op as Operator
    actor Rev as Required Reviewer
    participant CP as Control Plane (Environments)
    participant STG as Staging Runner (env: staging)
    participant SDB as Staging DB (or Ephemeral PG 17)
    participant PRD as Production Runner (env: production)
    participant PDB as Production DB
    participant ART as Artifact Storage
    participant WH as Optional Webhook

    Op->>CP: Dispatch with confirm="promote"
    CP->>STG: Start Staging Job (serialized, 15m)
    STG->>STG: Validate staging URI & check non-empty
    alt Missing staging secret & ephemeral=false
        STG-->>CP: FAIL CLOSED (zero DB calls)
    else Missing staging secret & ephemeral=true
        STG->>SDB: Boot ephemeral PG 17 staging container
    end
    STG->>STG: Compare hostnames (if prod secret visible here)
    alt Same hostname as production
        STG-->>CP: FAIL: Target Collision
    end
    STG->>SDB: Dump schema (no empty check), push, verify list
    STG->>ART: Upload staging snapshot (14d)
    STG-->>CP: Staging Passed
    CP->>Rev: Pause at Production Environment Approval Gate
    Rev-->>CP: Approve rollout
    CP->>PRD: Start Production Job (15m)
    PRD->>PDB: Compare remote vs. local migration history
    opt Unmanaged remote versions exist
        PRD->>PDB: Silently mark reverted (ignores errors)
    end
    PRD->>PDB: Dump schema (no empty check), push, verify list
    PRD->>ART: Upload production snapshot (30d)
    PRD->>CP: Inline type refresh & commit if changed
    PRD-->>CP: Summary (hardcodes Staging="Success")
    PRD--)WH: Async POST genuine job status
```

### Key Stage-by-Stage Differences from Single-Stage Deployment
- **Trigger & Preparation:** Strictly manual (`confirm == "promote"`), serialized under its own concurrency lock.
- **Target Isolation & Subtle Bypass Risk:** The Staging Job runs inside the `staging` environment and **fails closed** when the staging connection string is absent unless the operator explicitly opts into an ephemeral container substitute. It validates URI format and compares staging vs. production hostnames—**however**, if the production credential is scoped exclusively to the `production` environment (so Staging cannot see it), the hostname-collision check is silently skipped. The comparison also ignores port numbers, database names, and pooler-vs-direct aliases.
- **Human Approval Gate:** Between the two jobs, the platform's protected `production` environment can pause indefinitely waiting for authorized reviewers to click Approve.
- **Critical Divergence in History Handling:** Once approved, the Production Job checks remote history, **but unlike Operation 2, it does not block on unrecognized remote versions**. Instead, it emits a warning and silently executes `migration repair --status reverted` (with error suppression) for every remote version missing locally before taking a snapshot and pushing!
- **Snapshot & Summary Nuances:** Neither staging nor production checks whether its pre-deploy dump is non-empty before pushing. Type generation is duplicated inline without an empty-file guard. The final summary hardcodes `"Staging Deployment: Success"` (true only because the production job cannot start unless staging succeeded).
- **Failure Paths:** Missing staging secret (without ephemeral flag) or matching hostname aborts staging before any DDL runs. Declined or ignored approval leaves production untouched. Any failure during production push halts type sync, still publishes the summary, and fires the webhook with the failed status.

---

## Operation 4 — Scheduled / Manual Schema Drift Alert

**Realistic Scenario:** Every Monday at 04:00 UTC (if schedules are enabled), the clock triggers an audit to check whether someone added a `phone_number` column directly in the Supabase web dashboard last week.

```mermaid
flowchart TD
    T["Trigger: Mon 04:00 UTC (opted in)<br/>OR Manual dispatch"] --> C{"Production credential set?"}
    C -->|No| F1["FAIL: Missing config"]
    C -->|Yes| P["Run declarative schema pull<br/>(error exit NOT suppressed)"]
    P --> E{"Exit code == 0?"}
    E -->|No| INFRA["FAIL: Workflow Infrastructure Error<br/>(logs exact CLI/network error)"]
    E -->|Yes| TXT{"Output says<br/>'No schema changes found'?"}
    TXT -->|Yes| SYNC["PASS: Schema In Sync"]
    TXT -->|No| DRIFT["PASS with ::warning::<br/>Schema Drift Detected<br/>(writes summary only — NO Issue created)"]
```

### Stage-by-Stage Flow
- **Trigger & Guard:** Calendar cron (Monday 04:00 UTC) gated behind `ENABLE_ALL_SCHEDULES` or `ENABLE_SCHEDULED_DRIFT_ALERTS`, or manual trigger. No concurrency lock is declared.
- **Processing & Three Discrete Outcomes:**
  1. **Exit code ≠ 0 (network error, bad password, paused DB, CLI crash):** Fails loudly, records the full error output under `"Workflow Infrastructure Error"`, and exits with the CLI's exact non-zero code—never misreporting an outage as "no drift."
  2. **Exit code = 0 and output confirms no changes:** Records `"Schema In Sync"`.
  3. **Exit code = 0 without the "no changes" phrase:** Emits a warning annotation and instructs the operator to trigger Reverse Drift Capture. *(Despite declaring issue-writing permission and documentation warnings, this workflow does **not** actually open a GitHub Issue.)*
- **State Changes:** Zero changes to the database, repository files, or issue tracker.

---

## Operation 5 — Reverse Schema Drift Capture

**Realistic Scenario:** After Operation 4 flags a dashboard-added `phone_number` column, an operator manually launches Reverse Drift Capture with confirmation word `"capture"`.

```mermaid
flowchart TD
    T["Trigger: Manual dispatch<br/>confirm == 'capture'"] --> PF["Preflight Classifier (20m timeout)<br/>Query remote list & local files"]
    PF --> CASE{"Compare Local vs. Remote Versions"}

    CASE -->|"Local extra only (UNPUSHED)"| H1["FAIL: Deploy pending files first"]
    CASE -->|"Both sides extra (Case C)"| H2["FAIL: Ambiguous baseline<br/>(manual repair required)"]
    CASE -->|"Remote extra (Case A or B)"| SQLC["Check if missing remote versions<br/>store original SQL text"]
    SQLC --> AB{"All missing versions<br/>have SQL > 10 bytes?"}
    AB -->|"No (Case B)"| H3["FAIL: Missing SQL<br/>(3 manual reconciliation options)"]
    AB -->|"Yes (Case A)"| PULL
    CASE -->|"Exact match (Case D)"| PULL["Snapshot file list & run<br/>shadow-DB schema pull<br/>(exit code NOT suppressed)"]

    PULL --> PERR{"Pull exit == 0?"}
    PERR -->|No| H4["FAIL: CLI / Shadow DB error<br/>(error logged in summary)"]
    PERR -->|Yes| NEW{"New file(s) created?"}
    NEW -->|No| CLEAN["PASS: Zero drift confirmed<br/>(no commit)"]
    NEW -->|Yes| VAL["Validate each file:<br/>inside migrations/, non-empty,<br/>not comments-only, no leading DML"]
    VAL --> RISK{"Contains DROP TABLE /<br/>SCHEMA / DATABASE?"}
    RISK -->|Yes| WARN["Emit warning annotation"]
    RISK -->|No| OKV
    WARN --> OKV["Rejected? -> FAIL<br/>Valid? -> Commit, rebase-pull & push"]
```

### Stage-by-Stage Flow
- **Trigger & Input:** Strictly manual with `confirm == "capture"`. Enters a serialized concurrency queue with a **20-minute timeout** (the longest in the system, accommodating shadow database startup).
- **Preflight Preparation & Classification:** Verifies the Docker daemon is reachable, lists local migration files, queries remote history (trying a direct database query first with silent fallback to parsing the CLI table output), and computes set differences into four mutually exclusive cases: `Case D` (in sync), `UNPUSHED` (local ahead — stop), `Case C` (both sides diverged — stop), and `Case A/B` (remote ahead — inspect stored SQL length per missing version, stopping on `Case B` when original SQL cannot be reconstructed).
- **Shadow Comparison & File Validation:** Before pulling, records the current migration directory listing. Runs the migration CLI's pull command, which launches an internal shadow PostgreSQL container, replays local history, diffs against the live database, and writes any difference to a new file. On non-zero exit, the job halts immediately and prints the error output to the summary. On success with new files, every generated file must pass four safety checks: (1) resides inside the migrations folder, (2) non-empty, (3) contains non-comment lines, and (4) contains **no** line-starting data-manipulation keywords (`INSERT`, `UPDATE`, `DELETE`, `TRUNCATE`) so real user rows cannot leak into version control. Destructive structural drops trigger warnings but do not block commit.
- **State Changes & Completion:** Valid file(s) are committed with a warning note that the file is a *consolidated diff* (not the original sequence of clicks), rebase-pulled onto the latest branch head, and pushed back. The live database is **never** modified.
- **Concrete Example:** Dashboard adds column `phone_number text` → Preflight returns `Case D` → Shadow pull generates `20261222141000_remote_schema.sql` containing `ALTER TABLE "public"."profiles" ADD COLUMN "phone_number" text;` → Validator approves → Bot pushes commit to repository.
- **Failure Paths:** Wrong confirmation word skips the job. Docker daemon unavailable fails early. `UNPUSHED`, `Case C`, `Case B`, CLI failure, or rejected DML leaves the repository untouched and exits non-zero.

---

## Operation 6 — Encrypted Application-Schema Backup

**Realistic Scenario:** Sunday at 02:00 UTC arrives (with scheduled backups enabled). The database holds `public.profiles` and `public.user_settings`, plus Supabase's internal `auth.users` and `storage.objects`.

```mermaid
flowchart LR
    T["Sun 02:00 UTC (opted in)<br/>OR Manual dispatch"] --> VAL["Validate key present & >= 16 chars;<br/>DB credential present"]
    VAL -->|"Missing / too short"| FAIL["FAIL closed (no dump run)"]
    VAL -->|"Valid"| PIPE["PG 17 client container dumps<br/>ONLY public schema + rows"]
    PIPE -->|"In-memory Unix pipe<br/>(no plaintext on disk)"| GPG["AES-256 symmetric encryption<br/>(passphrase via private fd 3)"]
    GPG --> BUNDLE["Write .sql.gpg + .sha256<br/>+ manifest.json"]
    BUNDLE --> ART["Upload 90-day artifact bundle"]
    ART --> END["Summary + optional webhook<br/>(always runs)"]
```

### Stage-by-Stage Flow
- **Trigger & Validation:** Weekly cron or manual run, serialized under its own concurrency lock (15-minute timeout). Accepts **no** manual passphrase input; strictly reads the encrypted repository secret and rejects missing keys or keys shorter than 16 characters, plus missing database credentials.
- **Streaming Encryption & Packaging:** Pulls the PostgreSQL 17 image to guarantee a version-matched export tool, then streams a logical dump scoped strictly to `--schema=public` (with clean/if-exists and quoted identifiers) **directly across an in-memory Unix pipe** into AES-256 symmetric encryption reading the passphrase over file descriptor `3`. No unencrypted SQL file is written to disk. Next, computes a SHA-256 digest saved in a companion `.sha256` file and writes a JSON manifest recording timestamp, filename, hash, file size, commit SHA, cipher, and scope (`public`). *(It does not record per-table or row-count baselines.)*
- **State Changes & Outputs:** Uploads `encrypted-database-backup-<timestamp>` to Artifact Storage (90-day expiry). Live database and Git history are untouched. Always writes a summary (including manual restore commands) and triggers the optional webhook with the true job status.
- **Excluded Boundary:** `auth.users`, `storage.objects`, `vault` secrets, and platform catalogs are deliberately absent from the archive.
- **Failure Paths:** If the database is paused or unreachable, the dump exits non-zero; strict pipeline-failure mode propagates that error through the pipe and marks the backup failed. *(Minor note: the temporary encrypted bundle folder on the runner is not explicitly deleted after upload, relying on runner destruction.)*

---

## Operation 7 — Cold Disaster-Recovery Restore Drill & Negative Tests

**Realistic Scenario:** On the 1st of the month at 03:00 UTC (with schedules enabled), the drill wakes up on a completely fresh runner with no prior files to prove that the latest encrypted backup can still be recovered—and that bad inputs still fail loudly.

```mermaid
sequenceDiagram
    participant CP as Control Plane
    participant R as Restore Drill Runner (15m)
    participant ART as Artifact Storage
    participant DB as Live DB (Fallback Only)
    participant SB as Disposable PG 17 (port 5433)
    participant NEG as Negative Test Suite
    participant WH as Optional Webhook

    CP->>R: Wake up (schedule or optional backup_run_id)
    R->>R: Require non-empty encryption passphrase
    R->>ART: Locate & download latest successful backup bundle
    alt No artifact found
        R->>DB: Create on-demand encrypted public dump (no manifest)
    end
    R->>R: Verify SHA-256 checksum (if companion file present)
    alt Checksum mismatch
        R-->>CP: FAIL: Tamper detection alert (abort before decrypt)
    end
    R->>R: Decrypt via private fd 3 to temp plaintext file (abort if empty)
    R->>SB: Boot isolated PG 17 (9 roles, no auth.uid/BYPASSRLS)
    R->>SB: Restore SQL with stop-on-error (no single transaction)
    R->>SB: Integrity Verifier (tables>=1, counts, constraints, indexes, sample reads)
    R->>NEG: Run 4 negative scenarios (wrong key, corrupt, 0-byte, malformed SQL)
    R->>SB: Stop & remove container + purge decrypted temp dir (always)
    R-->>CP: Summary (checks verify step only!)
    R--)WH: Optional webhook POST (genuine job status)
```

### Stage-by-Stage Flow & Notable Edge Cases
- **Trigger & Input:** Monthly cron or manual dispatch with an optional `backup_run_id`. Serialized concurrency (15-minute timeout). Checks passphrase presence (note: does not enforce the 16-character minimum that the backup workflow checks).
- **Fetch & Fallback Path:** Searches for the latest successful backup run (or uses the specified ID) and downloads its artifact bundle. If no artifact exists, it falls back to running an on-demand encrypted export directly from production—in which case no companion checksum or manifest exists to compare against.
- **Checksum & Decrypt:** When a checksum file is present, computes SHA-256 and **aborts before decryption** on any mismatch. Decrypts via file descriptor `3` to a temporary file and aborts if empty.
- **Isolated Restore & Structural Checks:** Launches a disposable PostgreSQL 17 container with nine stubbed roles (note: omits mock `auth.uid()`/`auth.role()` helpers and `BYPASSRLS`, meaning restoring a live backup containing policies that call `auth.uid()` could fail under stop-on-error). Loads the SQL stopping on the first error (without wrapping the whole restore in one transaction). Next, the Integrity Verifier asserts at least **1** table exists, prints row counts (without comparing against a manifest baseline), verifies zero invalid constraints and zero invalid indexes, runs `SELECT * LIMIT 5` per table, and runs a hardcoded join *only if* both `profiles` and `user_settings` exist.
- **Four Negative Failure Scenarios:** Runs after restoration: (1) wrong passphrase must fail GPG with no plaintext output, (2) truncated/tampered bytes must fail GPG, (3) zero-byte file check *(tests file emptiness in shell rather than exercising the restore pipeline)*, and (4) malformed SQL with stop-on-error against the running restore container must exit non-zero *(leaving a probe table in the disposable container right before teardown)*. A standalone container fallback exists when run locally without the drill container, though running `initdb` as root inside that fallback can fail.
- **Unconditional Cleanup & Subtle Summary Bug:** Even if any earlier step fails, the cleanup step stops/removes the container and deletes the decrypted temp directory. However, the summary formatter checks only whether the **integrity verifier** succeeded—meaning if the **negative test step** fails afterward, the summary still prints `"Drill passed"` and `"4/4 Failure Scenarios Verified"` even though the job badge turns red and the webhook reports failure!

---

## Operation 8 — Living Schema Documentation Generation

**Realistic Scenario:** A pull request adding `customer_orders` merges into `master`.

- **Flow:** Push event touching migrations or the generator script (or manual run) enters a serialized 10-minute job. Calls the **Shared Sandbox Helper** to launch PostgreSQL 17, applies committed migrations sequentially, runs the Python catalog introspector (extracting tables, table comments, columns, single/composite primary keys, and single/multi-column foreign keys—or emitting an explicit empty-state page if no tables exist), verifies the output file is non-empty, tears down the container unconditionally, uploads a 30-day artifact copy, **commits/rebases/pushes** if the Markdown changed (otherwise skips committing cleanly), and publishes the generated Markdown into the summary.
- **Failure Paths:** Broken migration SQL or catalog-query failure exits non-zero; container cleanup still runs. Empty output aborts before uploading or committing.

---

## Operation 9 — Standalone Type-Definition Generation

**Realistic Scenario:** An operator manually triggers type regeneration after updating the live database, or a future workflow invokes its reusable-call trigger.

- **Flow:** Enters a serialized 10-minute job. Validates the production database credential exists, generates TypeScript definitions from the `public` schema into a **temporary staging file**, verifies that temporary file is **non-empty** (deleting it and aborting if empty so committed definitions are never wiped out), atomically replaces the target file, uploads a 30-day artifact, and commits/rebases/pushes only if contents changed.
- **Current Architectural Note:** Although this workflow declares a reusable `workflow_call` interface, **no other workflow currently invokes it**—Operations 2 and 3 duplicate type generation inline without the temporary-file safeguard.

---

## Operation 10 — Database Keep-Alive & Health Sentinel

**Realistic Scenario:** Every 3 days at 06:00 UTC (if schedules are enabled), a lightweight check fires against a quiet side-project database on Supabase Free Tier to prevent its 7-day inactivity pause.

```mermaid
flowchart LR
    T["Every 3d 06:00 UTC (opted in)<br/>OR Manual dispatch"] --> C{"DB credential set?"}
    C -->|No| ERR["FAIL: Missing config summary"]
    C -->|Yes| PULL["Pull PG 17 image"]
    PULL --> PROBE["Timed query (15s connect timeout):<br/>SELECT 'PONG', now(), table count"]
    PROBE --> OK{"Exit == 0?"}
    OK -->|No| PAUSED["FAIL: Unhealthy summary +<br/>unpause/restore guide + webhook"]
    OK -->|Yes| INV["Secondary query: list public tables<br/>(errors swallowed into text)"]
    INV --> HEALTH["PASS: Healthy metrics +<br/>table inventory + webhook"]
```

- **Key Runtime Details:** Uses a strict 15-second connection timeout (`PGCONNECT_TIMEOUT=15`) inside the PostgreSQL client container. Measured latency wraps the entire container launch *plus* query, so reported milliseconds include Docker startup overhead, not pure network round-trip time. If the database is paused, the captured connection error is printed verbatim alongside step-by-step dashboard-restore instructions, and the job exits non-zero. On success, a secondary query fetches table names (note: its error stream is suppressed and captured into the output variable, so a transient failure strictly on the second query could display an error message inside the inventory table). Always sends the optional webhook with the genuine job status.

---

## Operation 11 — Operator-Executed Companion Flows

Two critical flows run **locally on a human operator's workstation** rather than inside automated pipelines:

1. **One-Time Existing-Database Baselining:** Before using Operations 2 or 5 on a database that already contains live tables, the operator inspects remote migration history, exports the current `public` schema DDL into a single timestamped starting migration file, marks that version as *already applied* in the remote history table (without executing its DDL), marks any obsolete untracked remote versions as reverted (or imports their historical SQL files), commits and pushes the baseline, and verifies clean status with the Migration Linter and Drift Alert.
2. **Manual Disaster Recovery:** During a real outage, an operator downloads the 90-day encrypted artifact bundle, verifies the SHA-256 checksum locally (aborting immediately on mismatch), decrypts using strict file permissions and a private file descriptor into a temporary file, restores against the chosen target database with stop-on-error *and* single-transaction safety, verifies tables/rows/constraints/indexes, and securely shreds/deletes the plaintext file.

---

## Cross-Cutting Alternative Paths Summary

| Mechanism | Where Actually Implemented | Behavior |
|---|---|---|
| **Cancellation** | PR Security Auditor, Performance Advisor, PR Preview Manager | Pushing a new commit to the same PR cancels superseded in-flight runs automatically. |
| **Serialized Queueing** | Backup, Keep-Alive, Capture, Deploy, Promote, Docs, Types, Restore | Overlapping triggers wait in line (`cancel-in-progress: false`) rather than aborting active mutations or pushes. |
| **Job Timeouts** | All 13 workflows | 10 min (lint/RLS/advisor/docs/types/keep-alive/deploy-preview), 15 min (backup/restore/drift/preview/deploy-apply/staging/prod), 20 min (capture). |
| **Connection Timeout** | Keep-Alive Sentinel | `PGCONNECT_TIMEOUT=15` seconds per probe query. |
| **Polling / Retry Loops** | All 6 sandboxed workflows/scripts + Capture/Deploy/Docs/Types | Container readiness polls every 1s with **no inner cap** (bounded only by job timeout); role/schema bootstrapping retries up to 10 times (note: exits 0 even if all 10 fail); Git commits run rebase-pull before pushing. |
| **Explicit Rejection (Fail-Closed)** | Deploy history mismatch, Capture Cases B/C/UNPUSHED & DML leak, Backup short/missing key, Restore checksum mismatch, Promote missing staging (no ephemeral flag) or matching host, RLS disabled | Aborts before performing unsafe mutation or decryption. |
| **Fallback Paths** | PR Preview (Cloud → local container), Performance Advisor (live DB → local container), Restore Drill (stored artifact → on-demand live dump), Promote Staging (missing secret → ephemeral container *only* if opted in), Capture preflight (direct query → CLI table parse) | Keeps workflows usable with minimal configuration—except where noted fallbacks soften safety or mask errors. |
| **Unconditional Cleanup** | Restore Drill, Negative Tests, Local Lifecycle Harness, Advisor, Docs, RLS Audit, Preview Fallback | Stops/removes disposable containers and purges temp decrypted files even after failures. *(Exception: Backup leaves its encrypted temp bundle on the ephemeral runner; ephemeral staging in Promote relies on runner teardown.)* |

---

## Flow-Reconstruction Exercises

Close the guide and trace each fresh scenario step by step—naming the triggers, components, decisions, data movements, state changes, and failure outcomes:

1. **The Out-of-Order Hotfix:** Two developers create migrations with timestamps `20261222150000` and `20261222140000`. The second one is merged after the first. Trace what happens during **PR Validation** (does Track A catch the out-of-order timestamp?) and then during **Single-Stage Forward Deployment**.
2. **The Accidental Data Leak During Drift Capture:** Someone manually inserts rows and creates a table in the dashboard, and somehow a generated drift-capture file begins with an `INSERT INTO` statement. Trace the exact gate in **Operation 5** that stops it, what state changes occur, and what remains untouched.
3. **The Scoped-Secret Staging Mistake:** An administrator configures `SUPABASE_STAGING_DB_URL` in the `staging` environment pointing to the *same* database host as production, and configures `SUPABASE_DB_URL` strictly inside the `production` environment (not at repository level). Trace **Operation 3** carefully—does the hostname-collision check catch the mistake?
4. **The Corrupted Monthly Backup Drill:** Storage corruption flips one byte in last Sunday's encrypted archive. Trace **Operation 7** from trigger to cleanup—which exact step aborts, does decryption ever run, are temp files deleted, and what does the summary report?
5. **The Failed Negative Test:** During a monthly restore drill, the backup restores and passes structural verification cleanly, *but* the negative test suite fails unexpectedly. Trace what the **job status badge**, **webhook payload**, and **Job Summary banner** each report!
6. **The Silent Free-Tier Pause:** Schedules were never enabled on a fresh copy of the template, and nobody queries the database for 10 days. Trace what happens on the next manual **Encrypted Backup** and **Keep-Alive Sentinel** runs.
