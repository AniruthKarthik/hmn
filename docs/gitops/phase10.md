# Phase 10: Complete Project Revision & Technical Interview Guide — `supabase-gitops`

> **How to Use This Guide**  
> This capstone document consolidates Phases 1–9 into a self-contained revision and interview-preparation pack. Answers are written in **natural spoken engineering language**, grounded strictly in what the repository actually implements (never exaggerating guarantees or fabricating personal authorship). Remember: when discussing this project in an interview, clearly distinguish **what the repository implements** from **what you personally built, modified, or would improve**.

---

## Section 1 — Project Explanations (Three Depths)

### 1.1 The 30-Second Explanation
`supabase-gitops` is a reusable **Database-as-Code automation template** for hosted Supabase PostgreSQL projects. Normally, editing a cloud database through a web dashboard creates unreviewed changes, schema drift, and untested backups. This repository solves that by keeping database structure in version control and surrounding it with thirteen event-driven CI/CD workflows that validate pull requests in disposable PostgreSQL containers, promote migrations forward, pull dashboard edits back into Git, stream AES-256 encrypted `public`-schema backups into expiring artifact storage, rehearse cold restores, refresh docs and TypeScript types, and ping free-tier databases so they do not pause.

### 1.2 The 5-Minute Explanation
At a high level, `supabase-gitops` is **not** a running web service or microservice fleet—it is an event-driven control plane implemented entirely through GitHub Actions workflows and lightweight helper scripts, designed to live inside a **private** repository.

Everything orbits the Git repository as the source of truth across six logical subsystems:
1. **Validation & Quality Gates** run concurrently whenever a migration pull request opens. They spin up short-lived PostgreSQL 17 containers to check filename format, warn on destructive SQL, run a basic lifecycle and rollback probe, fail if any `public` table disables row-level security, flag missing primary keys and unindexed foreign keys, and optionally manage cloud preview branches.
2. **Controlled Delivery** pushes approved migrations forward—either through a single-stage pipeline (which checks strict monotonic timestamps, blocks on unrecognized remote history, takes a pre-deploy snapshot, pushes, and refreshes types) or a two-stage staging-to-production pipeline (which enforces environment separation and human approval gates).
3. **Drift Reconciliation** handles the opposite direction: a scheduled read-only check flags uncaptured dashboard edits (failing loudly on outages rather than pretending nothing changed), and a manually confirmed capture workflow classifies local-versus-remote history before diffing against a shadow database and rejecting accidental data-manipulation statements.
4. **Resilience & Recovery** separates *creating* backups from *proving* them. A weekly job streams only the `public` schema and rows through an in-memory Unix pipe straight into AES-256 encryption (passing the key over a private file descriptor) with a SHA-256 sidecar and 90-day artifact retention. A monthly cold restore drill downloads the archive on a fresh runner, verifies the checksum before decrypting, restores into a clean container, checks constraints/indexes, runs negative failure tests, and deletes plaintext afterward.
5. **Contract & Doc Sync** introspects PostgreSQL catalogs to keep Markdown ER diagrams and TypeScript definitions synchronized.
6. **Availability Monitoring** executes a lightweight heartbeat every three days (once schedules are opted in) so Supabase Free Tier projects do not pause after seven idle days.

An important part of explaining this project accurately is calling out its honest boundaries: backups cover only the `public` schema (excluding `auth`, `storage`, and `vault`), artifact storage caps at 90 days and lives with the repo, and a few implemented checks fall short of documentation claims—such as drift alerts not yet opening GitHub Issues, RLS behavioral tests focusing on a synthetic probe table, restore drills lacking manifest row-count baselines, and two-stage promotion silently reverting unrecognized remote history entries.

### 1.3 Detailed Technical Explanation
Architecturally, `supabase-gitops` follows five patterns: an **event-driven serverless control plane** (ephemeral Linux runners allocated per event, destroyed afterward), **hybrid GitOps** (imperative ordered SQL migrations forward to preserve live rows, paired with declarative shadow-database diffing backward), **staged fail-closed pipelines**, **shared-nothing ephemeral sandboxes** (`postgres:17-alpine` containers on loopback ports `5433`–`5439`), and a **store-and-verify artifact lifecycle**.

Technology choices intentionally favor zero build overhead and minimal supply-chain surface: Bash orchestration with strict error propagation (`set -euo pipefail`), dependency-free Python 3 for catalog introspection, `psql` and `pg_dump` inside `postgres:17-alpine` containers, Supabase CLI pinned at `2.121.0` (with experimental `pg-delta` enabled in local config), GnuPG AES-256 symmetric encryption, and SHA-256 digests. All third-party GitHub Actions are pinned to immutable 40-character commit hashes, token scopes follow least privilege, and all calendar schedules default off behind repository opt-in variables.

Internally, several algorithms and engineering mechanisms carry the real weight:
- **History reconciliation** sorts local and remote version sets, computes both one-sided set differences, and partitions reverse capture into five terminal outcomes (`Case D`, `UNPUSHED`, `Case C`, `Case A`, `Case B` based on stored SQL presence).
- **Static checks** use anchored regular expressions for filename format and destructive/DML scanning (fast, though vulnerable to multi-clause `ALTER TABLE ... DROP COLUMN` and semicolon-chained DML), while single-stage deployment enforces strict monotonic 14-digit timestamp ordering.
- **Catalog checks** enforce exact leftmost-prefix matching on composite foreign keys (`0`-based index vector slice matching the `1`-based constraint array), extract primary/foreign keys and comments for Mermaid ER rendering, and verify constraint/index validity after restoration.
- **Security & data separation** enforce strict separation across four data classes: DDL and metadata in Git, credentials in encrypted secrets (passphrase delivered over private file descriptor `3`), customer rows strictly in `public` → AES-256 pipe → 90-day artifacts → ephemeral restore container (wiped unconditionally), and excluded platform schemas outside the backup boundary.
- **Concurrency & failure discipline** serialize eight stateful/live-DB workflows FIFO, cancel superseded runs on three PR checks, use single-attempt optimistic rebase-pulls for bot commits, and set a 15-second connection timeout on the keep-alive probe.

Equally important in a senior-level explanation are the concrete engineering trade-offs and known gaps: `drift-alert` declares issue-writing permission without creating issues; `deploy` and `promote` inline type generation instead of calling the reusable standalone workflow (losing its atomic temp-file empty guard); `promote` silently reverts unknown remote versions and skips hostname collision checks when the production secret is scoped exclusively inside the `production` environment; `db-advisor` emits error annotations without exiting non-zero and binds the production DB secret on same-repo PRs; the restore drill ignores negative-test outcome in its summary banner and omits manifest row-count assertions; database connection URLs still appear in CLI arguments; and four workflows still duplicate inline sandbox bootstrapping.

---

## Section 2 — Project Knowledge Map

```mermaid
flowchart TB
    CORE["GitOps Control Plane (Private Repo)"]
    CORE --> FOUND["Foundations: SQL, DDL/DML, Transactions, RLS, Containers, AES-256, SHA-256"]
    CORE --> ARCH["6 Subsystems: PR Gates, Delivery, Drift, Backup/DR, Sync, Keep-Alive"]
    ARCH --> ALGO["Mechanisms: Set-Diff Classifier, Regex Scanners, Pipe+FD3, Leftmost-Prefix FK, Rebase-Push"]
    ARCH --> DATA["4 Data Classes: DDL (Git), Rows (90d AES-256), Secrets (Store), Platform (Excluded)"]
    ARCH --> OPS["Ops: FIFO Locks, Cancel PR, Fail-Closed, 10-20m Timeouts, Cold Drills"]
    ALGO --> GAPS["Key Trade-offs & Gaps: Inline Types, Synthetic RLS, No Manifest Counts, Silent Promote Revert, Summary-Only Drift"]
    OPS --> GAPS
    DATA --> GAPS
    GAPS --> NEXT["Redesign Tiers: T1 Fix Truth/Reuse -> T2 AST/Manifest/Real RLS -> T3 WORM/KMS/Auth/PITR"]
```

Everything connects along one spine: **stateful data requires disciplined change management** (Foundations) → **split by risk, privilege, and direction** (6 Subsystems) → **enforced by small, verifiable mechanisms** (Set Diff, Pipes, Catalogs, Locks) → **governed by strict data-class separation** (never put rows or secrets in Git) → **evaluated honestly against real limits** (what fails, leaks, or scales poorly) → **upgraded only when requirements justify the complexity** (Tiers 1–3).

---

## Section 3 — Technical Interview Questions

### A. Project Fundamentals

**Q1. What problem does `supabase-gitops` solve, and who is it *not* built for?**  
- *Concise answer:* It brings version-control discipline—review, automated checks, drift reconciliation, encrypted backups, and restore drills—to hosted Supabase PostgreSQL databases for solo devs and small teams. It is not a turnkey enterprise backup solution for Auth users, Storage files, Vault secrets, or multi-year compliance retention.  
- *Deeper explanation:* Hosted platforms encourage convenient dashboard edits that bypass history and review while restricting superuser access needed for platform-schema dumps. This template governs the `public` schema safely within those platform limits.  
- *Follow-up:* Why does the repository explicitly warn adopters to keep their copy private?

**Q2. Is this a microservices architecture?**  
- *Concise answer:* No. Nothing runs continuously. It is an event-driven, serverless CI/CD control plane where each workflow runs transiently inside an ephemeral runner VM and exits.  
- *Deeper explanation:* Confusing logical components (13 workflows) with independently running network services misrepresents resource usage, latency, failure modes, and cost. Only the hosted Supabase database and GitHub's platform stores persist between runs.  
- *Follow-up:* When *would* you replace these workflows with a dedicated always-on service?

**Q3. Why does the template ship with an empty migrations folder and all schedules disabled?**  
- *Concise answer:* To prevent conflicting starter tables when adopting an existing live database and to avoid wasting runner minutes or failing before credentials are configured.  
- *Deeper explanation:* Safe template ergonomics require an explicit onboarding baseline step and opt-in activation variables rather than failing noisily on first copy.  
- *Follow-up:* What residual artifacts in the repo can temporarily confuse first-time adopters?

### B. Foundational Computer Science Concepts

**Q4. Why can't you roll back a bad database deployment the same way you roll back a bad web server?**  
- *Concise answer:* Code is stateless and replaceable; databases are stateful and accumulate real user writes between deployments.  
- *Deeper explanation:* Replacing a live database with yesterday's snapshot destroys every row inserted since yesterday. Structural upgrades must transform existing state forward, relying on transactional rollback (where supported) or targeted recovery snapshots.  
- *Follow-up:* Which PostgreSQL DDL operations cannot roll back inside a standard transaction?

**Q5. What happens in PostgreSQL if you enable Row-Level Security on a table with zero policies?**  
- *Concise answer:* It becomes default-deny—ordinary application roles are completely locked out from reading or writing rows, while privileged bypass roles can still access it.  
- *Deeper explanation:* RLS evaluates the union of permissive policies; zero policies evaluates to false for every row. That prevents leaks, yet breaks the application—which is why the security auditor warns specifically on zero-policy lockouts.  
- *Follow-up:* How does `service_role` bypass RLS in Supabase's security model?

**Q6. Explain the difference between encryption and cryptographic hashing in the backup workflow.**  
- *Concise answer:* AES-256 symmetric encryption is reversible with the matching passphrase and provides confidentiality; SHA-256 hashing is one-way and detects accidental corruption or tampering before decryption.  
- *Deeper explanation:* Without encryption, anyone downloading the artifact reads customer data. Without hashing, a truncated or flipped archive isn't caught until decryption fails. Neither alone recovers data if the passphrase is lost.  
- *Follow-up:* Why doesn't a matching SHA-256 protect against an attacker who can rewrite *both* the archive and the checksum file?

### C. Architecture & Component Interactions

**Q7. Why are the six subsystems separated instead of combined into one mega-workflow?**  
- *Concise answer:* To isolate privilege levels, mutation directions, execution cadences, and failure blast radii.  
- *Deeper explanation:* PR checks run frequently with zero production write access; delivery runs rarely under serialized locks; backups are read-only; restore drills execute cold in separate runners with no shared temp state from the backup job.  
- *Follow-up:* Why is running restore verification inside a *separate* job stronger than verifying right after backup in the same run?

**Q8. Where is component reuse working well, and where is there notable duplication or unused wiring?**  
- *Concise answer:* The shared sandbox helper is reused by three workflows (advisor, docs, ephemeral staging). However, four other places still duplicate container setup inline, and both deploy pipelines inline type generation instead of calling the reusable standalone type workflow.  
- *Deeper explanation:* Duplicating inline logic causes subtle drift: different role counts, missing `auth.uid()` helpers inside the restore sandbox, and missing atomic temp-file empty guards on inline type generation.  
- *Follow-up:* How would you fix the type-generation duplication with minimal change?

**Q9. How do the two forward-deployment workflows differ on mismatched remote migration history?**  
- *Concise answer:* Single-stage deployment blocks with an explicit error and makes zero schema changes; two-stage production promotion warns and silently marks unrecognized remote versions as reverted (ignoring repair errors).  
- *Deeper explanation:* Silently rewriting migration history decouples the tracking table from actual physical tables without reverting the DDL—contradicting the strict fail-closed posture documented elsewhere.  
- *Follow-up:* What would be the safest unified policy for both workflows?

### D. End-to-End Execution Flows

**Q10. Walk through what happens from opening a migration PR to refreshing TypeScript types after merge.**  
- *Concise answer:* PR triggers 4 parallel tracks (lint, RLS audit, advisor, preview). On merge, either manual confirmation or `AUTO_DEPLOY=true` runs preview (monotonic check, history audit, dry run), then apply (snapshot, push, verify, inline type sync, rebase-push, optional webhook).  
- *Deeper explanation:* Three of the four PR tracks cancel older commits on the same PR; migration linting does not. Monotonic ordering isn't checked until deployment preview, and inline type sync lacks the standalone empty-file guard.  
- *Follow-up:* What happens if someone manually runs deployment without typing the confirmation word?

**Q11. Trace how a dashboard-added column gets safely back into Git.**  
- *Concise answer:* Drift alert flags divergence (summary/warning only—no issue ticket created). An operator runs reverse capture with `"capture"`; the preflight classifier confirms history is safe (`Case D` or `Case A`), a shadow container replays committed migrations, computes the diff, rejects empty or leading-DML files, and commits back to Git.  
- *Deeper explanation:* Crucially, capture never mutates the live database; it produces a *consolidated* diff rather than reconstructing each original dashboard click.  
- *Follow-up:* Why can't capture just run blindly if both local and remote have extra versions?

**Q12. Trace a monthly restore drill end to end—including what happens if no prior backup artifact exists.**  
- *Concise answer:* Fetch latest successful backup artifact (or fall back to creating an on-demand live dump with no manifest/checksum), verify SHA-256 if present, decrypt via FD `3`, load into a clean PG 17 container, verify constraints/indexes/table count ≥ 1, run 4 negative tests, unconditionally purge container and plaintext, write summary, send webhook.  
- *Deeper explanation:* The drill runs strictly against an isolated container so it can never overwrite live data, though it lacks manifest row-count assertions and ignores the negative-test step outcome in its summary banner.  
- *Follow-up:* What happens if a live backup contains RLS policies calling `auth.uid()` during restore?

### E. Internal Algorithms & Mechanisms

**Q13. How does the four-case preflight classifier work without comparing just counts or max timestamps?**  
- *Concise answer:* It sorts local (`L`) and remote (`R`) version sets and computes both set differences (`R \ L` and `L \ R`), partitioning every state cleanly into in-sync (`D`), local-ahead (`UNPUSHED`), both-diverged (`C`), or remote-ahead (`A`/`B` split by stored SQL presence).  
- *Deeper explanation:* Equal counts or equal maxima hide missing middle elements (`[1,2,4]` vs. `[1,3,4]`). Set difference finds exact discrepancies in linear time after sorting (`O(n log n)`).  
- *Follow-up:* What parsing asymmetry exists between local prefix matching and fallback remote table parsing?

**Q14. How does the performance advisor detect unindexed foreign keys, and why does column order matter?**  
- *Concise answer:* It compares the foreign key's ordered column array against the exact *leading prefix* of every index's column vector on that table (`0`-based slice `0..k-1`).  
- *Deeper explanation:* A composite B-tree index `(org_id, user_id)` cannot efficiently satisfy lookups filtering on `user_id` alone, and exact composite prefix matching prevents false "covered" results on reversed column order.  
- *Follow-up:* What false positive can the `ERROR` substring check on `supabase db lint` output trigger?

**Q15. What are the blind spots of the line-start static SQL scanners?**  
- *Concise answer:* They miss `ALTER TABLE ... DROP COLUMN` (doesn't start with `DROP COLUMN`), semicolon-chained statements on one line, and wrapped multi-line clauses.  
- *Deeper explanation:* Regular expressions lack syntactic grammar awareness; replacing them with a real SQL parser eliminates both false negatives and comment/string-literal false positives.  
- *Follow-up:* Why did the author anchor the DML rejector to line start in the first place?

### F. Data Architecture & State Management

**Q16. Why are migration files, encrypted backups, and credentials stored in three completely different places?**  
- *Concise answer:* Different lifespans, sizes, and threat models: Git keeps text DDL forever, Artifact Storage keeps encrypted binary dumps for 90 days (off Git history), and the Secret Store encrypts credentials and injects them only at runtime.  
- *Deeper explanation:* Putting live rows or secrets into Git leaks them permanently across clone histories and bloats storage; putting DDL in ephemeral artifacts loses history after 90 days.  
- *Follow-up:* What happens to every encrypted backup if the GitHub repository itself is deleted?

**Q17. What does `public`-only backup consistency mean with respect to MVCC and cross-schema integrity?**  
- *Concise answer:* `pg_dump` captures a frozen, internally consistent snapshot of `public` at one point in time via MVCC—but because `auth`, `storage`, and `vault` are excluded, cross-schema references like `auth.users(id)` are not backed up atomically alongside it.  
- *Deeper explanation:* Restoring `public` onto an empty Supabase instance without separately restoring Auth users breaks user-linked foreign keys.  
- *Follow-up:* How do you close that gap on hosted Supabase?

**Q18. Distinguish control-plane entities from the sample tables sitting in the repository.**  
- *Concise answer:* Control-plane entities (migration files, history rows, backup bundles, manifests, snapshots, docs/types) are the system's real data; `profiles`/`user_settings` exist only as leftover template fixtures (and `docs/demo.md` shows `profiles`/`projects`) with an empty `migrations/` folder.  
- *Deeper explanation:* Understanding that distinction keeps you from describing unused sample tables as an active production schema.

### G. Concurrency & Synchronization

**Q19. Why do mutating workflows use `cancel-in-progress: false` while PR checks use `true`?**  
- *Concise answer:* Canceling a half-finished deployment or git push risks partial state or stale locks; queuing runs FIFO protects mutations, whereas canceling outdated PR checks saves compute because only the latest commit matters.  
- *Deeper explanation:* Two workflows (migration linting, drift alert) omit concurrency locks altogether, and Deploy vs. Promote use different lock keys so they do not mutually exclude each other.  
- *Follow-up:* Why do hardcoded container ports (`5433`–`5439`) collide locally but not in CI?

**Q20. How do bot commits handle a human pushing to the branch while the workflow is running?**  
- *Concise answer:* Optimistic concurrency: commit locally, run a single rebase-pull (`--autostash`) onto the latest remote head, then push.  
- *Deeper explanation:* Avoids holding a long lock across the whole job; fails cleanly if both edited the exact same generated file or if another commit races during the narrow rebase-to-push gap.  
- *Follow-up:* Why does strict branch protection break this pattern?

**Q21. Why is connection-pooler port `6543` rejected in favor of direct port `5432` (or session pooler)?**  
- *Concise answer:* Port `6543` (transaction pooling) reassigns server connections after every transaction, breaking session-level features required by schema migrations, advisory locks, and logical dumps.  
- *Deeper explanation:* Direct or session-mode connections bind one backend session for the command's duration, preserving `SET` configs, prepared state, and snapshot transactions.

### H. Security & Reliability

**Q22. Why does streaming `pg_dump` into `gpg --passphrase-fd 3` improve security—and what credential still appears on the CLI?**  
- *Concise answer:* The pipe avoids writing unencrypted SQL to disk, and FD `3` keeps the encryption passphrase out of `/proc/<pid>/cmdline`. However, the database connection URL (containing the DB password) is still passed as a CLI argument to `pg_dump`, `psql`, and the CLI.  
- *Deeper explanation:* Passing DB credentials via `.pgpass` or environment variables would close that remaining process-table leak. Note also that bash `< 5.1` implements `<<<` with a brief temp file.  
- *Follow-up:* Why does the repo pin actions to 40-char SHAs while still referencing `postgres:17-alpine` by tag?

**Q23. What is the difference between failing closed and the four remaining `|| true` sites?**  
- *Concise answer:* Failing closed stops immediately whenever safety cannot be verified (like unmasked `db pull` errors or missing staging secrets). Four sites still suppress errors with `|| true`: Cloud preview API calls, Promote silent auto-revert, Keep-Alive table inventory, and Capture's direct SQL query fallback.  
- *Deeper explanation:* Benign `|| true` uses (cleanup, empty grep/comm matches, best-effort webhooks) are safe; suppressing mutation or API status masks real outages as apparent success.  
- *Follow-up:* Why is `set -o pipefail` essential alongside `set -e` for the backup command?

**Q24. How reliable are the workflow permissions and PR secret boundaries today?**  
- *Concise answer:* Every workflow declares least-privilege top-level permissions (`contents: read` for non-committing jobs), and fork PRs cannot see secrets. However, same-repo PRs expose `SUPABASE_DB_URL` to Performance Advisor, and two workflows retain unused write scopes (`issues: write`, `pull-requests: write`).  
- *Deeper explanation:* Moving the advisor strictly to the sandbox container removes unnecessary live-credential exposure on PR branches.

### I. Performance & Scalability

**Q25. Where does this architecture stop scaling, and why?**  
- *Concise answer:* It scales cleanly across many *small* projects, but hits ceilings on *large single databases* (multi-GB): single-stream logical `pg_dump`, disk-staged plaintext during restore, exact full-scan `COUNT(*)`, cumulative shadow-DB replay, 15-minute job timeouts, and 90-day artifact limits.  
- *Deeper explanation:* At tens of gigabytes, shift from CI logical dumps to hosted physical backups with WAL/PITR or direct cloud-object streaming.  
- *Follow-up:* Why does Keep-Alive report latency in seconds instead of tens of milliseconds?

**Q26. What makes `Case A/B` remote-history checking slower as drift grows?**  
- *Concise answer:* It issues one sequential remote database query per missing remote version rather than batching them into a single `WHERE version = ANY(...)` query.  
- *Deeper explanation:* Fine for 1–5 versions, noticeably slow for hundreds of legacy entries.

### J. Architectural Decisions & Alternatives

**Q27. Why choose Bash + stdlib Python + SQL over a compiled Go/Rust CLI?**  
- *Concise answer:* Zero build pipeline, minimal dependency supply-chain surface, and easy readability/customization inside a template repository—trading away strong typing, AST parsing, and unit testability.  
- *Deeper explanation:* Once parsing, state machines, and API integrations outgrow simple glue scripts, migrating the complex logic into a tested compiled helper pays off.

**Q28. Why use hybrid imperative migrations + declarative drift pull instead of purely declarative schema files?**  
- *Concise answer:* Imperative migrations preserve exact data-safe transformation intent going forward (like column renames), while declarative shadow diffing catches unrecorded dashboard edits backward.  
- *Deeper explanation:* Purely declarative diff engines struggle to distinguish "rename column" from "drop + recreate column" without extra hints, risking silent data loss.

### K. Failure Scenarios & Edge Cases

**Q29. What happens if the backup passphrase is lost—even with intact SHA-256 checksums?**  
- *Concise answer:* Every existing `.sql.gpg` backup becomes permanently unreadable; AES-256 has no backdoor, and SHA-256 only confirms the unreadable ciphertext wasn't altered.

**Q30. What happens if a promotion run points staging to production via a pooler alias—or with `SUPABASE_DB_URL` scoped inside the `production` environment?**  
- *Concise answer:* Both slip past the current host-collision check: pooler aliases have different hostnames from direct URLs, and environment-scoped production secrets appear empty to the staging job so the check is silently skipped.

**Q31. What happens during a restore drill if integrity checks pass but negative tests fail?**  
- *Concise answer:* The job fails (red badge, webhook sends `failure`), containers and temp files are still cleaned up, **but** the Job Summary prints `"Drill passed / 4/4 verified"` because it checks only the verification step's conclusion.

### L. Known Limitations & Potential Improvements

**Q32. If you had one afternoon to fix the top 5 issues without redesigning the architecture, what would you change?**  
- *Concise answer:* (1) Wire real GitHub Issue creation in `drift-alert` (or update docs), (2) remove silent auto-revert in `promote` and fix host-collision checking using a non-secret project ref, (3) call `generate-types.yml` via `workflow_call` from Deploy/Promote, (4) fix Restore Drill summary (`job.status`) and `db-advisor` exit code, and (5) bind all shell-interpolated inputs via `env:` and digest-pin `postgres:17-alpine`.

**Q33. What would you deliberately *not* add to this project?**  
- *Concise answer:* Kubernetes, microservices, Kafka, Redis, or GraphQL layers—none address a real bottleneck in a low-frequency database-automation control plane; they only add failure modes and operating cost.

---

## Section 4 — Scenario-Based Assessment

Attempt all 8 scenarios independently before opening the answer key:

1. **Duplicate Timestamp Merge:** Developer A merges `20261222120000_users.sql`. Developer B opens a PR with `20261222120000_roles.sql`. Which automated gates pass, and which exact gate catches it?
2. **Broken Wide-Open Policy:** A PR adds `public.invoices` with RLS enabled, a `NOT NULL` column `amount`, and `FOR ALL USING (true) WITH CHECK (true)`. What do the behavioral script, static audit, and overall PR check conclude?
3. **Truncated Download:** A backup download in the monthly restore drill loses its last 100 bytes. Does decryption execute? Does the container boot? What happens to `/tmp/restore_drill`?
4. **Direct Query Pipe Collision:** A table comment reads `"Maps user | org"` in PostgreSQL. What breaks in the living schema documentation output?
5. **1-to-1 Foreign Key + Reversed Composite Index:** Table `user_keys` has a unique FK on `(tenant_id, user_id)` and an index on `(user_id, tenant_id)`. What cardinality does the ER diagram draw, and does the Performance Advisor flag the FK?
6. **Concurrent Production Triggers:** One operator clicks Single-Stage Deploy while another clicks Two-Stage Promote 2 seconds later. Do the concurrency locks prevent them from overlapping?
7. **Half-Failed Restore Drill:** A backup of `public` contains an RLS policy referencing `auth.uid()`. Restore runs inside the automated drill's container (not via the shared bootstrap helper). What risk occurs?
8. **Silent `|| true` in Cloud Preview:** A team's `SUPABASE_ACCESS_TOKEN` expires. They open a PR touching migrations. Does Track D turn red?

<details>
<summary><strong>Check Your Reasoning</strong></summary>

1. **Passes PR Linting, fails Deploy Preview.** PR lint checks filename regex only (no monotonic check). Single-Stage Deploy Preview checks `curr > prev`, rejects the duplicate `20261222120000`, and halts before any DDL runs.
2. **Behavioral script prints `[PASS]` (fooled by `NOT NULL`), static audit emits a non-blocking `::warning::` (literal `'true'` match), and the overall PR check ends GREEN**—because only `rowsecurity = false` triggers `exit 1`.
3. **No decryption, no container boot, cleanup runs.** SHA-256 mismatch aborts immediately at the checksum step before GPG or Docker starts; the `always()` cleanup purges `/tmp/restore_drill`.
4. **Silent comment truncation.** The introspector splits `psql -At` lines on `|` and takes the first two elements, keeping `"Maps user "` and dropping `" org"`.
5. **Draws one-to-many optional (`||--o{`) and flags the FK as unindexed.** ER cardinality is hardcoded regardless of uniqueness, and `indkey[0:1]` (`[user_id, tenant_id]`) does not equal `conkey` (`[tenant_id, user_id]`).
6. **No.** Deploy uses lock `supabase-production-migrations`; Promote uses `supabase-promotion-pipeline`. Separate lock keys allow both to touch production simultaneously.
7. **Restore failure risk.** `test-restore.yml` creates 9 stubbed roles inline *without* defining `auth.uid()`/`auth.role()` or `BYPASSRLS`, so creating a policy calling `auth.uid()` can fail under `ON_ERROR_STOP=1`.
8. **No (masked failure).** Cloud Mode `curl` and `jq` calls append `|| true`, swallowing the 401 response and exiting 0 with a misleading success message.

</details>

---

## Section 5 — Diagram Reconstruction Checklist

Be able to sketch and narrate these **7 core diagrams** cold on a blank whiteboard (see `learn/phase9.md` for reference shapes):

- [ ] **System Context (Level 0)** — actors, clock, GitHub, Supabase, optional webhook.
- [ ] **Six Logical Subsystems (Level 1)** — orbiting Git store + DB + Artifact Storage.
- [ ] **Component Coupling (Level 2)** — shared helper (3) vs. inline duplicates (4) + bypassed type generator.
- [ ] **Data-Flow & Privacy Separation** — DDL vs. rows vs. secrets vs. excluded platform schemas.
- [ ] **4-Case Preflight Classifier** — 2×2 `(R \ L, L \ R)` truth table + SQL length split.
- [ ] **Backup-to-Cold-Restore Sequence** — pipe, FD `3`, SHA-256 gate, 90d artifact bridge, cleanup.
- [ ] **Trust Zones & Deployment Topology** — laptop vs. ephemeral VM/Docker vs. Supabase cloud + residual risks.

---

## Section 6 — Final Mastery Checklist

Check off each capability only when you can explain it aloud **without notes**:

- [ ] Explain why this is a serverless CI/CD control plane rather than microservices.
- [ ] Distinguish control-plane entities from the empty migrations folder and residual sample fixtures.
- [ ] Trace all 4 concurrent PR tracks, including which cancel superseded runs and which can see secrets.
- [ ] Contrast Single-Stage Deploy vs. Two-Stage Promote (history blocking vs. silent auto-revert, scoped-secret host check).
- [ ] Walk through Reverse Drift Capture's 4-case classifier, shadow DB diff, and DML rejection.
- [ ] Explain streaming pipe encryption, FD `3`, `pipefail`, SHA-256 tamper rejection, and the `public`-only boundary.
- [ ] Explain leftmost-prefix FK index matching (`indkey[0:k-1] = conkey`) and `|` delimiter fragility.
- [ ] Articulate every real gap honestly: summary-only drift alerts, synthetic RLS probe + `NOT NULL` false pass, manifest-free restore counts, Restore Drill summary bug, `db-advisor` green lint exit, inline type sync without temp guard, CLI-arg DB URLs, shell interpolation, and 90-day repo-coupled artifacts.
- [ ] Defend why Bash/GitHub Actions/vanilla PG 17 were chosen—and name the exact threshold where you'd upgrade to Tier 2 or Tier 3 solutions.
- [ ] Distinguish clearly in interviews between *what the repo implements* and *your own personal contributions*.

---

## Section 7 — Learning Coverage Audit

Every document (`learn/phase1.md`–`learn/phase9.md`) was cross-checked directly against the repository at commit `88e514e`.

### Gaps & Inaccuracies Caught and Corrected During This Audit

| Document | Finding Caught Against Actual Repository | Action Taken |
|---|---|---|
| `learn/phase7.md` (§10) | Stated *"Every workflow publishes human-readable Markdown tables"* — actually **12 of 13** workflows write `$GITHUB_STEP_SUMMARY`; `generate-types.yml` omits it. | **Corrected** in `learn/phase7.md` and recorded in `learn/phase1.md` §8. |
| `learn/phase5.md` (Mech. 3 & 4) | Two minor draft-phrasing artifacts (`free disk? Wait` and `? Actually`). | **Rewritten** cleanly into textbook prose in `learn/phase5.md`. |
| `learn/phase7.md` (Q1) | Minor draft-phrasing artifact (`exact same pull request commit—wait, no`). | **Polished** in `learn/phase7.md`. |
| `learn/phase1.md` (§8) | Did not note: (1) zero `::add-mask::` usage despite `ref.md` A2.3 claiming it, (2) `pg-staging-ephemeral` has no explicit `docker stop`/`rm` teardown step in `promote-migrations.yml`, and (3) extra default flags in `supabase/config.toml` (`db.pooler` disabled/`transaction`, `api.max_rows = 1000`, `edge_runtime.deno_version = 2`, `network_restrictions` disabled). | **Added** directly to `learn/phase1.md` §8. |

### Intentionally Verified & Appropriately Scoped Omissions
- **Boilerplate / community files** (`LICENSE`, `.github/ISSUE_TEMPLATE/*.md`, `CONTRIBUTING.md`): inventoried in Phase 1; rightly excluded from deep architectural chapters.
- **Uninspected external/local state**: gitignored `supabase/.temp/` (may hold local dev secrets), local branch `backup/pre-gitguardian-fix`, live Supabase CLI `2.121.0` `schema_migrations` column layout, Management API `.db_url` response schema, GitHub repo visibility/environment settings, and tag-to-SHA resolution remain transparently documented in `learn/phase1.md` §10 as **not confidently verified**.
- **Runtime Docker tests**: scripts were syntax-checked (`bash -n`, Python AST, PyYAML), not executed against Docker or live Supabase DBs.

### Final Coverage Verdict
Across Phases 1–10 (**3,900+ lines** of structured documentation), every significant workflow (13/13), script (6/6), config file, operational runbook, algorithm, data lifecycle, concurrency lock, security control, verified discrepancy, and redesign trade-off is accurately represented with zero application source files modified.

