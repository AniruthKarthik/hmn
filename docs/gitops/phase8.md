# Phase 8: Architecture Review, Trade-Off Analysis & Redesign Roadmap — `supabase-gitops`

> **How to Read This Document**  
> This guide steps back from *how* the system works to ask the principal-architect question: **why was it built this way, what real alternatives existed, where does the current design fall short, and how should it evolve if requirements grow?**
>
> Every rationale clearly distinguishes **[Documented]** (explicitly stated in repository documentation or comments) from **[Inferred]** (architectural reasoning deduced from the implementation). Nothing is artificially glorified, and no fashionable technology is recommended without a concrete failure mode justifying it.

---

## Part 1: Significant Design Decisions & Trade-Off Analysis

### Decision 1 — Serverless Event-Driven Workflows vs. Always-On Control-Plane Service
- **Choice made:** All automation runs as short-lived, event-driven GitHub Actions workflows on ephemeral cloud virtual machines—zero persistent servers owned by the project.
- **Problem addressed:** Eliminates running, patching, monitoring, and paying for a dedicated 24/7 automation server just to run occasional database migrations, weekly backups, and PR checks.
- **Motivation:** **[Documented]** (zero-setup template adoption, no extra infrastructure, free-tier friendliness) and **[Inferred]** (natural fit with Git-hosted pull requests and secrets).

| Approach | How It Works | Key Advantages | Key Disadvantages | Best Fit When… |
|---|---|---|---|---|
| **GitHub Actions Workflows** *(Chosen)* | Platform rents a fresh Linux VM per event, runs steps, destroys VM | Zero idle cost, native PR/Secret/Environment integration, instant template reuse | Hard job timeouts (10–20 min), cold container starts, vendor lock-in, 90d artifact cap | Small teams, solo devs, light-to-medium Supabase DBs |
| **Dedicated Control-Plane Service** | Always-on daemon (e.g., containerized worker + scheduler) manages DB ops | Full control over CPU/RAM/disk, long-running multi-GB backups, local caching, custom locks | Hosting cost, uptime/patching burden, must build auth/UI/secret management yourself | Large orgs managing dozens of DBs or strict SLAs |
| **Cloud-Provider Native Ops Only** | Rely entirely on Supabase's dashboard, scheduled backups, and built-in branching | Minimal DIY code; physical PITR covers entire platform including Auth/Storage | Paid tiers required; weaker custom Git-review/policy gates; no repo-local docs/type sync | Teams paying for Pro/Enterprise with minimal custom CI needs |

---

### Decision 2 — Copy-as-Template Repository (Empty Migrations, Schedules Off) vs. Reusable Package
- **Choice made:** Ship as a private GitHub template starting with zero migration files and all scheduled workflows disabled until explicitly opted in.
- **Problem addressed:** Prevents starter-schema collisions on existing live databases, avoids fork-network noise, keeps backup artifacts/schema summaries private, and avoids burning CI minutes before setup finishes.
- **Motivation:** **[Documented]** (explicit template privacy warning, baseline adoption safety, FAQ explaining why schedules default to "skipped").

| Approach | How It Works | Key Advantages | Key Disadvantages | Best Fit When… |
|---|---|---|---|---|
| **Template Repo (Opt-In)** *(Chosen)* | Users copy repo privately and own all workflow files directly | Clean private history, full customizability, zero upstream runtime coupling | **Upgrade pain:** adopting upstream bug fixes requires manual cherry-picking; residual sample files cause minor confusion | Self-contained starter kits for small teams |
| **Centralized Reusable Workflows / Action** | Repos keep tiny caller files referencing a versioned central repo | One-line upgrades across 50 projects, zero drift between teams | Less transparent locally; requires cross-repo versioning governance | Multi-repo engineering organizations |

---

### Decision 3 — Shell + Standard-Library Python + SQL vs. Compiled CLI Tool
- **Choice made:** Orchestrate pipelines in Bash shell scripts, introspect catalogs with dependency-free Python 3, and run database checks in SQL (`psql`).
- **Problem addressed:** Zero compilation step, zero package-manager supply-chain surface (`node_modules`, pip installs), and direct transparency for operators inspecting CI logs.
- **Motivation:** **[Inferred]** (minimizes moving parts and dependencies; standard Unix/Docker tools are already present on runners).

| Approach | How It Works | Key Advantages | Key Disadvantages | Best Fit When… |
|---|---|---|---|---|
| **Bash + Stdlib Python + SQL** *(Chosen)* | Interpreted scripts glued directly to CLI/Docker tools | Zero build step, minimal external dependencies, instantly editable in Git | Fragile string/regex parsing, shell-injection hazards, weak unit-testability, subtle exit-code traps | Compact CI glue & simple single-purpose checks |
| **Compiled Single Binary (Go / Rust)** | One tested executable implements parsing, validation, and API calls | Strong typing, real SQL AST parsing, structured error types, easy unit testing, fast startup | Build/release pipeline overhead, higher barrier for casual template adopters to tweak | Complex multi-environment GitOps tools with many users |
| **Node.js / TypeScript Action** | Packaged JS/TS tool executed by GitHub Actions runtime | Native ecosystem with Supabase JS tooling & rich GitHub API SDK | Dependency bloat/churn, build bundling, supply-chain audit burden | Custom marketplace actions with deep GitHub API logic |

---

### Decision 4 — Hybrid Imperative Migrations + Declarative Drift Pull vs. Pure Declarative State
- **Choice made:** Forward changes use ordered, timestamped imperative SQL migration files; drift detection and reverse capture use declarative diffing against a shadow database (`supabase db pull`, with experimental `pg-delta` enabled in local config).
- **Problem addressed:** Preserves exact data-transformation intent going forward (renaming a column without dropping data), while still catching unrecorded dashboard edits backward.
- **Motivation:** **[Documented]** (bi-directional sync goals, baseline/capture runbooks) and **[Inferred]** (native alignment with Supabase CLI conventions).

| Approach | How It Works | Key Advantages | Key Disadvantages | Best Fit When… |
|---|---|---|---|---|
| **Hybrid Imperative + Drift Pull** *(Chosen)* | Ordered SQL steps forward; shadow-DB diff backward | Full control over data-safe transitions; works smoothly with Supabase CLI | History tracking table can diverge (`Case A/B/C`); shadow replay grows linearly with file count | Applications with live data and occasional dashboard edits |
| **Pure Declarative Desired-State** | Keep final table definitions only; tool computes `ALTER` plan automatically | Single clear snapshot of end state; no long migration chain | Ambiguous destructive intent (rename vs. drop+add destroys rows!) unless carefully hinted | Stateless/greenfield schemas or tightly controlled teams |

---

### Decision 5 — Vanilla `postgres:17-alpine` Sandboxes vs. Full Local Supabase Stack vs. Cloud Branches
- **Choice made:** Run fast PR/advisor/doc/restore checks against plain PostgreSQL 17 Docker containers with stubbed Supabase roles/schemas; optionally offer Supabase Cloud Branching for PR previews when paid credentials exist.
- **Problem addressed:** Full multi-service Supabase stacks take far longer to boot and consume more resources, while cloud branches require paid plans and API tokens.
- **Motivation:** **[Documented]** (fast <15–20s feedback, zero-cost uncredentialed CI, explicit Environment Classification Matrix).

| Approach | How It Works | Key Advantages | Key Disadvantages | Best Fit When… |
|---|---|---|---|---|
| **Vanilla PG 17 + Optional Cloud** *(Chosen)* | Lightweight single container with mocked roles/helpers | Very fast, zero cloud cost, zero secrets needed for basic PR checks | **Fidelity gap:** misses GoTrue, PostgREST, Storage, Edge Functions, and Supabase-specific extensions | Rapid syntax, constraint, and basic RLS gates |
| **Full Local Supabase Stack (`supabase start`)** | Launches Postgres + Auth + REST + Storage + Realtime containers | Near-production platform fidelity without paid cloud tokens | Heavy startup time/RAM/disk in CI; more flaky moving parts | Testing migrations using Auth triggers, Storage policies, or extensions |
| **Supabase Cloud Branches Only** | Spins up managed cloud branch per PR | 100% production parity | Costs money, slower, requires API tokens, fork PRs cannot access tokens | Production teams on paid plans prioritizing full fidelity |

---

### Decision 6 — Logical `public`-Schema Backups vs. Full Platform Backups / PITR
- **Choice made:** Scope automated dumps strictly to `--schema=public` using logical `pg_dump`.
- **Problem addressed:** Standard hosted Supabase connection roles lack superuser privileges to dump `auth`, `storage`, and `vault` without permission failures.
- **Motivation:** **[Documented]** (explicit non-superuser rationale and Platform Boundaries table).

| Approach | How It Works | Key Advantages | Key Disadvantages | Best Fit When… |
|---|---|---|---|---|
| **`public`-Only Logical Dump** *(Chosen)* | Portable SQL dump of app tables/rows/triggers/functions | Reliable on non-superuser hosted roles; human-readable/auditable; container-restorable | Excludes `auth`, `storage`, `vault`; RPO up to 7 days; slow on multi-GB DBs | Small/free-tier Supabase projects wanting app-data insurance |
| **Physical Backup + WAL / PITR** | Continuous binary disk + transaction-log archiving | Rewind to any second; fast multi-GB restores; captures entire cluster | Requires platform/superuser control (Supabase paid add-on) | Production systems where hours of data loss are unacceptable |
| **Multi-Service Export Bundle** | `public` dump + Management API user export + S3/Storage sync | Recovers app data, identities, and binary assets together | Higher complexity, extra API credentials, non-atomic across services | Complete self-managed DR independent of vendor snapshots |

---

### Decision 7 — GitHub Artifacts (90d) + Symmetric AES-256 vs. External Object Storage + KMS
- **Choice made:** Store encrypted backup bundles inside GitHub Actions Artifacts (90-day max) encrypted with symmetric GPG AES-256.
- **Problem addressed:** Keeps raw customer rows completely out of Git history with zero extra cloud accounts or billing setup.
- **Motivation:** **[Documented]** (30-second quickstart with only two secrets; explicit caveat recommending S3/R2 WORM storage for long-term compliance).

| Approach | How It Works | Key Advantages | Key Disadvantages | Best Fit When… |
|---|---|---|---|---|
| **GH Artifacts + Symmetric GPG** *(Chosen)* | Single shared passphrase encrypts; bundle saved next to CI runs | Zero external storage setup, built-in access control (when repo private) | **90-day hard expiry**, coupled to repo deletion, no WORM immutability, single shared passphrase (backup runner can also decrypt!) | Solo devs, MVPs, CI restore drills |
| **S3 / R2 Object Lock + Asymmetric/KMS** | Encrypt with **public key** (or KMS); stream directly to immutable bucket | Unlimited retention, tamper-proof WORM, survives repo deletion, compromised CI runner *cannot* decrypt old backups | Extra cloud account, IAM setup, billing, key-rotation lifecycle | Production apps & regulated compliance environments |

---

### Decision 8 — Secret Handling (FD `3` + SHA-Pinned Actions) & Direct TCP Networking
- **Choice made:** Pass encryption passphrases over private file descriptor `3`, pin all external GitHub Actions to 40-char commit SHAs, declare minimal token scopes, and connect directly over TLS TCP port `5432` (rejecting transaction pooler port `6543`).
- **Problem addressed:** Blocks process-list passphrase leaks, upstream mutable-tag supply-chain hijacks, over-privileged CI tokens, and pooler-induced migration/dump breakage.
- **Motivation:** **[Documented]** (`SECURITY.md`, README pooler note, hardening history).

| Trade-Off Dimension | Current Choice | Stronger Alternative | Why Current Exists / When to Switch |
|---|---|---|---|
| **Passphrase delivery** | FD `3` (`3<<< "$KEY"`) | Asymmetric public-key encryption or KMS | Simple with 1 secret; switch to public-key/KMS when limiting blast radius matters |
| **DB authentication** | Static connection URI secret (passed on CLI!) | Short-lived OIDC tokens or env-var/pgpass auth | Standard for hosted Postgres; avoid CLI arg exposure immediately via `.pgpass` / `PGPASSWORD` |
| **Database connection** | Direct port `5432` / session pooler | Transaction pooler (`6543`) — *unsuitable here* | DDL/dumps require session state; keep direct/session mode |

---

### Decision 9 — Concurrency Locks & Optimistic Bot Commits vs. Dedicated Lock / PR-Based Bots
- **Choice made:** Per-workflow concurrency groups (`cancel-in-progress: false` for mutating jobs, `true` for PR checks) plus direct rebase-before-push bot commits to the default branch.
- **Problem addressed:** Prevents overlapping runs of the same workflow and keeps docs/types/drift commits synchronized without requiring human clicks for routine updates.
- **Motivation:** **[Inferred]** (simplicity of GitHub-native primitives; automatic post-deploy contract freshness).

| Approach | How It Works | Key Advantages | Key Disadvantages | Best Fit When… |
|---|---|---|---|---|
| **Direct Bot Push + Rebase** *(Chosen)* | Bot commits directly onto default branch after rebase-pull | Zero manual PR overhead; contracts update immediately | Breaks if branch protection forbids bot pushes; single-attempt rebase fails on conflicts | Small teams with permissive default branch |
| **Bot Opens Automated PR** | Bot pushes branch and opens PR for review | Respects strict branch protection; human eyes review drift/types | Extra review friction; stale contracts linger until merged | Strict enterprise repositories with locked `main` |

---

### Decision 10 — Anchored Regex Scanners, Synthetic RLS Probe & Delimited Catalog Queries
- **Choice made:** Fast line-start regexes for destructive DDL/DML checks, a synthetic probe table + blank-insert loop for RLS behavior, and `|`-delimited text parsing for schema documentation.
- **Problem addressed:** Zero external parser dependencies and fast execution inside vanilla containers.
- **Motivation:** **[Inferred]** (lightweight implementation speed and simplicity over parser accuracy).
- **Clear trade-off:** Fast and dependency-free, **but** trades away real correctness guarantees (see Part 2). A real SQL parser (for DDL/DML), real-table role test fixtures (for RLS), and JSON catalog output (for doc generation) are strictly superior with modest effort.

---

## Part 2: Honest Critical Evaluation

| Severity | Issue / Limitation | Underlying Cause | Concrete Consequence | Realistic Conceptual Improvement |
|---|---|---|---|---|
| **High** | **Docs falsely claim `drift-alert.yml` opens GitHub Issues** | Workflow requests `issues: write` but only writes summary/warning | Operators expecting automatic issue alerts miss schema drift silently | Either add an issue-creation/deduplication step or update README & `SECURITY.md` to match reality |
| **High** | **Silent history auto-revert in Two-Stage Production Promotion** | Promotion runs `migration repair --status reverted ... \|\| true` on unknown remote versions | Masks real schema divergence and makes history table disagree with live tables | Align with single-stage deploy (fail closed by default); require explicit manual opt-in to repair |
| **High** | **RLS behavioral suite overstates real-table proof** | Suite 1 uses a synthetic table; Suite 2 runs `anon` `INSERT DEFAULT VALUES` catching `not_null_violation` as pass | Broken wide-open app policies can report `[PASS]`, giving false security confidence | Require adopter-supplied per-table test assertions (`SELECT`/`INSERT`/`UPDATE`/`DELETE` across roles) and fail on violations |
| **High** | **Restore drill does not prove data completeness** | Backup manifest lacks table/row baselines; verifier checks only `table count ≥ 1` | A backup missing 90% of tables or all rows still passes the monthly drill | Record table names, row counts, and FK counts in `manifest.json` and assert exact match on restore |
| **High** | **Scoped-secret host-check bypass & pooler alias gap** | Production secret invisible to staging job when environment-scoped; regex checks raw hostname string | Misconfigured staging pointing to production passes validation unchecked | Extract/compare canonical Supabase project ref (or check via dedicated non-secret host identifier variable) and fail closed if unverified |
| **Medium** | **Unused reusable `generate-types.yml` + missing empty-file guard** | Deploy & Promote inline `supabase gen types` directly instead of calling reusable workflow | Connection hiccup returning empty stdout wipes out committed TypeScript definitions | Invoke `generate-types.yml` via `workflow_call` so one atomic `.tmp` guard protects all callers |
| **Medium** | **Restore drill summary ignores negative-test outcome** | Summary checks `steps.verify.conclusion` only | Red failed run + failure webhook paired with green `"Drill passed / 4/4"` banner | Gate summary banner on overall `job.status` and report each step's conclusion independently |
| **Medium** | **Schema Advisor never fails CI on lint errors** | Emits `::error::` annotation without `exit 1`; binds prod DB secret on same-repo PRs | Broken schema lint passes green; same-repo PR branches receive live DB credentials | Decide explicitly whether lint errors block (exit non-zero); remove prod secret binding from PR triggers |
| **Medium** | **Line-start regex blind spots & missing PR checks** | Naive regexes; monotonic ordering omitted from PR linter; idempotency omitted from lifecycle script | `ALTER TABLE ... DROP COLUMN`, `;`-chained DML, and out-of-order timestamps evade PR gates | Add monotonic check to PR lint; adopt a lightweight SQL AST parser; add re-apply idempotency check |
| **Medium** | **Shell interpolation & CLI-arg password exposure** | Workflow inputs/outputs/ref names interpolated into bash; `SUPABASE_DB_URL` passed as CLI arg | Command-injection risk on crafted inputs; DB password visible in process lists | Bind all dynamic values via `env:`; pass DB credentials via `.pgpass` or environment variables |
| **Medium** | **Silent error suppression & minor bugs** | `\|\| true` in Cloud preview API, keep-alive inventory, promote repair; 10-retry role loop exits `0`; `\|` delimiter collision; `auth.uid()` missing in restore sandbox; `initdb` as root in standalone negative test | Masked failures, truncated doc comments, failed restores when RLS calls `auth.uid()` | Check HTTP/exit codes explicitly, fail if retry loop exhausts, serialize catalog queries as JSON, share `init_test_pg.sh` everywhere |
| **Medium** | **Cross-workflow lock gap & local port collision** | Separate lock names for deploy vs. promote; hardcoded port `5439` in local script | Deploy and promote could overlap against production; concurrent local test runs collide | Share one target-environment lock name; pick ephemeral/dynamic host ports (`-p 0`) |
| **Low** | **Coupling, drift & template hygiene** | 4 inline copies of sandbox setup; hardcoded `master` trigger; mutable `postgres:17-alpine` tag; unused `issues: write`/`pull-requests: write`; residual `seed.sql`/`types/`/`demo.md` mismatch; plaintext pre-deploy snapshots | Higher maintenance cost, confusion for first-time adopters, minor supply-chain/exposure surface | Consolidate sandbox helper, parameterize default branch, digest-pin container image, clean residual fixtures, encrypt pre-deploy snapshots |

### Scalability & Platform Boundaries (Honest Summary)
- **90-day repo-coupled backup retention** and **15-minute job timeouts** cap this design to small/medium databases (roughly sub-gigabyte to low single-digit gigabytes).
- **`public`-only backup scope** leaves `auth.users`, `storage` objects, and `vault` secrets completely unprotected by this repository.
- **No continuous PITR, metrics database, tracing, or built-in off-site replication** exist in the implementation.

---

## Part 3: Prioritized Redesign Roadmap (Earned Complexity Only)

If this project needed to serve **far more users, much larger databases, or strict production guarantees**, improvements should happen strictly in order of risk-reduction per unit of complexity:

### Tier 1 — Immediate Hardening (Same Architecture, Low Effort, High Payoff)
1. **Restore truthfulness & consistency:** Fix `drift-alert.yml` (create/deduplicate issues *or* remove issue claims), fix the Restore Drill summary to reflect both verification and negative tests, make `db-advisor.yml` exit non-zero on real errors (and avoid binding prod secrets on PRs), and remove silent auto-revert from `promote-migrations.yml`.
2. **Eliminate duplicated safety bugs:** Call `generate-types.yml` via `workflow_call` from Deploy and Promote; share `scripts/init_test_pg.sh` across all 7 sandbox sites (adding `auth.uid()`/`BYPASSRLS` consistently and failing loudly if 10 retries exhaust); move monotonic timestamp checking into PR linting.
3. **Close obvious security/robustness papercuts:** Bind every dynamic workflow expression via `env:`, switch DB clients to environment/pgpass credentials, digest-pin `postgres:17-alpine`, drop unused `pull-requests: write` (or implement PR comments), serialize catalog doc output as JSON, and fix standalone negative-test root execution.

### Tier 2 — Production-Grade Correctness Guarantees (Moderate Effort)
1. **Manifest-backed restore assertions:** Write expected tables, row counts, and FK/index totals into `manifest.json` during backup; assert exact parity during cold restore (and wrap automated restore in `--single-transaction`).
2. **Real SQL AST parsing & real-table RLS suites:** Replace line-start regexes with a proper SQL parser; replace synthetic-only RLS checks with declarative adopter-owned authorization test cases covering `SELECT`/`INSERT`/`UPDATE`/`DELETE` across all roles.
3. **Cross-workflow production locking & canonical host check:** Share a single production-target lock key across Deploy and Promote; verify project-reference equality via a non-secret project-ref variable so environment-scoped secrets never bypass collision protection.
4. **Full-stack CI lane:** Add an optional `supabase start` job for projects relying on Auth triggers, Storage buckets, or Supabase-only extensions.
5. **PR-based bot commits:** Allow teams with strict branch protection to opt into bots opening automated PRs instead of pushing directly to `master`/`main`.

### Tier 3 — High Scale, Compliance & Enterprise DR (Add ONLY When Justified!)
1. **Off-site WORM object storage + asymmetric/KMS encryption:** Stream backups directly to S3/R2 with Object Lock (solving the 90-day limit and repo-deletion coupling) and encrypt using a **public key** so compromised CI runners cannot decrypt historical backups.
2. **Complete platform recovery:** Add scheduled `auth.users` Management API export plus object-storage replication so recovery restores accounts, files, and `public` data together.
3. **Physical backups / PITR for multi-GB databases:** Above low single-digit gigabytes, abandon logical CI `pg_dump` backups entirely in favor of hosted physical backups and continuous WAL archiving.
4. **Structured observability & alerting:** Emit run metrics and failure alerts to a real alerting channel with retry/dead-letter handling and heartbeats that detect *disabled or missed* schedules.

> **What NOT to add:** Do **not** replace these workflows with Kubernetes, microservices, Kafka, Redis, or GraphQL servers. None of those solve a single real bottleneck in a low-frequency database-automation control plane—they would only multiply operational burden and failure modes.

---

## Architecture-Defense Questions & Hypothetical Redesign Scenarios

Practice answering each question **honestly and critically**—defending sound choices *without* pretending gaps do not exist:

### Architecture-Defense Questions
1. *"Why didn't you build a proper web service in Go or Python to orchestrate migrations and backups instead of thirteen YAML files?"*
2. *"Your project claims to be production-ready, yet backups exclude user accounts and uploaded files. Why is that acceptable—or isn't it?"*
3. *"If a senior security reviewer inspects your workflows today, what three real strengths will they praise, and what three real weaknesses will they flag immediately?"*
4. *"Why do you keep both ordered migration files AND a declarative drift-pull step instead of picking just one?"*
5. *"How would you justify running PR checks on vanilla `postgres:17-alpine` instead of booting the full Supabase stack on every pull request?"*
6. *"If someone asks whether your backup encryption is 'zero-trust,' how do you calibrate your answer accurately?"*

### Hypothetical Redesign Scenarios
1. **Scenario A (Compliance Audit):** A healthcare startup wants to adopt this template under a requirement for **7-year immutable backups** where even a compromised CI runner **cannot read past backups**. Which exact architectural decisions must change, and what stays the same?
2. **Scenario B (100-Gigabyte Database):** A customer's `public` schema grows to 100 GB with 500 writes/second. Why does the current backup + restore drill collapse, and what minimal redesign restores reliability without over-engineering?
3. **Scenario C (Strict Branch Protection & 12 Developers):** Nobody—not even bots—may push directly to `main`, and multiple developers merge migrations daily. Which three parts of the current repository break or become painful first, and how would you redesign them?

<details>
<summary><strong>Key Points to Hit in Your Answers</strong></summary>

- **Defense Q1:** Zero 24/7 hosting cost, native PR/Secret/Environment integration, easy private template adoption; trade-off is bash fragility, 10–20 min timeouts, and weaker AST parsing (justify moving to a compiled helper only once complexity outgrows shell).
- **Defense Q2:** Non-superuser hosted Postgres cannot dump `auth`/`storage`/`vault`; documenting that boundary transparently prevents false confidence—it is acceptable *only* when paired with separate Auth export and object-storage replication for apps needing full recovery.
- **Defense Q3:** *Strengths:* 40-char SHA pinning, FD `3` passphrase streaming + `set -euo pipefail`, fail-closed unmasked drift errors & missing-staging check. *Weaknesses:* CLI-arg DB URLs, shell interpolation of inputs/outputs, `db-advisor` binding prod secret on same-repo PRs (plus silent auto-revert in promote & synthetic-only RLS app-table proof).
- **Defense Q4:** Imperative migrations preserve data-transformation intent forward (avoiding accidental drop+recreate); declarative shadow diffing catches unrecorded dashboard edits backward.
- **Defense Q5:** Fast (<20s), zero-cost, uncredentialed checks catch 80%+ of syntax/FK/RLS-off mistakes immediately; full `supabase start` or paid cloud branches should complement it as a slower tier when Auth/Storage/extensions are used.
- **Defense Q6:** Avoid marketing buzzwords: symmetric encryption protects data at rest from artifact readers lacking the key, *but* the CI runner holds both the decryption key and DB credentials during execution—true separation requires asymmetric public-key encryption / KMS.
- **Scenario A:** Replace 90d GH Artifacts with S3/R2 WORM Object Lock; replace symmetric GPG with asymmetric public-key encryption (private key kept offline/in KMS); keep private repo, SHA pinning, and checksum verification; add external schedule-miss alerting.
- **Scenario B:** Replace logical `pg_dump`/restore drill in CI with hosted physical backups + continuous WAL/PITR (and separate staging restore testing); drop exact full-scan `COUNT(*)` checks in favor of catalog/metadata verification.
- **Scenario C:** Hardcoded `master` triggers, direct bot pushes in Deploy/Promote/Docs/Types/Capture, and missing monotonic check in PR lint / lack of shared deploy-vs-promote lock break first. Redesign with configurable default branch, bot-opened PRs, PR monotonic ordering, and one shared deployment lock per target environment.

</details>

