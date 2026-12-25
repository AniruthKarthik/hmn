# Phase 1: Comprehensive Repository Investigation — `supabase-gitops`

> **Purpose & Durability Notice**  
> This document is the durable architectural baseline for subsequent learning phases (including sessions executed in completely fresh AI conversations). Every claim below was verified directly against the repository files at commit `88e514e` (`master`, one commit ahead of tag `v1.0.0` at `af7e3f3`) rather than trusted from documentation alone.  
> **Repository Root:** `/home/leomarshall/supagitops`  
> **Remote Origin:** Not inspected as authoritative runtime URL; repository template docs reference `AniruthKarthik/supabase-gitops`.  
> **Investigation Date:** 2026-12-22

---

## 1. Executive Summary

`supabase-gitops` is **not** a traditional runtime application (there is no backend server, frontend app, `package.json`, `Dockerfile`, or Edge Function source code). It is a **Database-as-Code (GitOps) CI/CD template repository** for hosted **Supabase PostgreSQL**, implemented entirely through:

- **13 GitHub Actions workflows** (`.github/workflows/*.yml`, 2,380 lines total),
- **6 helper/verification scripts** (`scripts/*`, 974 lines total across Bash, Python, and SQL),
- **Supabase CLI configuration & template artifacts** (`supabase/config.toml`, `supabase/seed.sql`, `types/database.types.ts`, empty `supabase/migrations/`), and
- **Operational documentation & community files** (`README.md`, `SECURITY.md`, `CONTRIBUTING.md`, `docs/*.md`, `.github/ISSUE_TEMPLATE/*`).

The repository is designed to be instantiated as a **private GitHub template repository**. Because it is shipped as a reusable template, `supabase/migrations/` is intentionally empty (containing only `.gitkeep`), while several residual template artifacts (`supabase/seed.sql`, `types/database.types.ts`, `docs/demo.md`) still reflect earlier example schemas that are no longer present as migrations.

Overall engineering discipline is notably strong in several areas—immutable 40-char SHA pinning for all third-party GitHub Actions, universal `set -euo pipefail` across every workflow `run:` block, `--passphrase-fd 3` GPG AES-256 streaming encryption, fail-closed staging-secret check, and removal of `|| true` from `supabase db pull`—while also exhibiting **important gaps between documented claims and actual implementation** (most notably: `drift-alert.yml` never opens GitHub Issues, `deploy-migrations.yml` duplicates `supabase gen types` instead of calling `generate-types.yml`, `audit_rls_behavior.sql` primarily tests a synthetic probe table, `test_local_migrations.sh` never re-applies migrations for idempotency, `verify_restore_integrity.sh` does not validate against `manifest.json`, and `promote-migrations.yml` silently auto-reverts unmanaged remote migration versions).

---

## 2. Project Inventory

### 2.1 Tracked Files (`git ls-files` — 32 files, plus empty dirs)

| Path | Lines | Size/Role | Notes |
|---|---:|---|---|
| **Workflows (`.github/workflows/`)** | **2,380** | **13 CI/CD pipelines** | **All operational logic lives here** |
| `.github/workflows/backup-database.yml` | 154 | Weekly/manual AES-256 `public` schema+data backup | Streams `pg_dump` -> `gpg`, uploads 90d artifact bundle |
| `.github/workflows/capture-supabase-migrations.yml` | 462 | Reverse drift capture (Dashboard -> Git migration) | Largest file; 4-case preflight classifier + shadow DB `db pull` |
| `.github/workflows/database-keepalive.yml` | 174 | Free-tier inactivity keep-alive & health probe | Added at HEAD `88e514e` (after `v1.0.0`) |
| `.github/workflows/db-advisor.yml` | 169 | Missing PK / unindexed FK / `supabase db lint` | PR + manual; uses `init_test_pg.sh` (port `5435`) |
| `.github/workflows/deploy-migrations.yml` | 292 | Forward deploy (`preview` + `deploy` jobs) | Monotonic check, repair, history audit, dump, push, type sync |
| `.github/workflows/drift-alert.yml` | 91 | Scheduled/manual drift detection (`db pull --declarative`) | Declares `issues: write` but does **not** create issues |
| `.github/workflows/generate-docs.yml` | 95 | Living `docs/schema.md` & Mermaid ER generator | Uses `init_test_pg.sh` (port `5436`), commits to branch |
| `.github/workflows/generate-types.yml` | 73 | TypeScript definition generator (`database.types.ts`) | Supports `workflow_call`, currently unused by callers |
| `.github/workflows/lint-migrations.yml` | 90 | PR migration naming, destructive DDL scan, lifecycle test | Uncredentialed; delegates lifecycle to `test_local_migrations.sh` |
| `.github/workflows/preview-database.yml` | 185 | PR ephemeral preview (Cloud Branching or Docker fallback) | Declares `pull-requests: write` but posts no PR comment |
| `.github/workflows/promote-migrations.yml` | 266 | Staging -> Production promotion pipeline | Enforces GH environments; optional ephemeral staging |
| `.github/workflows/rls-security-audit.yml` | 210 | PR RLS enablement, lockout, permissive write & probe audit | Custom container setup (port `5434`); runs `audit_rls_behavior.sql` |
| `.github/workflows/test-restore.yml` | 259 | Monthly/manual DR restore drill + negative test suite | Port `5433`; SHA-256 check, decrypt, restore, verify, negative suite |
| **Scripts (`scripts/`)** | **974** | **Reusable & verification tooling** | **All `.sh` and `.py` are `chmod +x`** |
| `scripts/audit_rls_behavior.sql` | 172 | SQL behavioral RLS suite (synthetic + anon probe) | Suite 1 synthetic probe; Suite 2 `INSERT DEFAULT VALUES` |
| `scripts/generate_schema_docs.py` | 182 | Postgres catalog introspector -> Markdown + Mermaid ER | Stdlib Python only (`sys`, `subprocess`, `re`, `datetime`) |
| `scripts/init_test_pg.sh` | 81 | Shared `postgres:17-alpine` + mock Supabase bootstrapper | Used by 3 workflows (`db-advisor`, `generate-docs`, `promote`) |
| `scripts/test_backup_negative.sh` | 155 | Negative DR test suite (4 scenarios) | Trap cleanup on `EXIT INT TERM` |
| `scripts/test_local_migrations.sh` | 189 | Local & CI migration lifecycle test (port `5439`) | Duplicates `init_test_pg.sh` inline |
| `scripts/verify_restore_integrity.sh` | 195 | Post-restore catalog, row count, constraint, index, JOIN checks | Hardcodes `profiles`+`user_settings` JOIN |
| **Supabase Config & Template Data (`supabase/`, `types/`)** | **606** | **Project config & residual fixtures** | |
| `supabase/config.toml` | 415 | Supabase CLI local stack config (`major_version = 17`) | Enables `[experimental.pgdelta]` |
| `supabase/migrations/.gitkeep` | 0 | Placeholder keeping migrations directory tracked | **No `.sql` migrations currently exist** |
| `supabase/seed.sql` | 17 | Fixture rows for `public.profiles` & `public.user_settings` | Residual; referenced tables lack migrations |
| `supabase/.gitignore` | 4 | Ignores `.branches` and `.temp` | |
| `types/database.types.ts` | 170 | Generated Supabase TS types (`profiles`, `user_settings`) | Residual; out of sync with empty `migrations/` |
| **Documentation & Governance** | **1,077** | **Guides, runbooks, policies, templates** | |
| `README.md` | 557 | Primary OSS guide, quickstart, Mermaid arch, matrices | Contains several verified inaccuracies (see §8) |
| `docs/schema.md` | 5 | Auto-generated schema doc (`2026-10-21 06:51:24 UTC`) | Accurately reports `*No public tables detected.*` |
| `docs/runbook_baselining.md` | 132 | Existing-project adoption & `migration repair` guide | |
| `docs/runbook_disaster_recovery.md` | 171 | Manual GPG decrypt, restore & verification checklist | |
| `docs/demo.md` | 157 | Walkthrough & sanitized historical job summaries | References `profiles` & `projects` (differs from `seed.sql`) |
| `SECURITY.md` | 40 | Vulnerability disclosure & security model | Repeats unimplemented `drift-alert.yml` issue claim |
| `CONTRIBUTING.md` | 94 | Dev setup, commit conventions, PR guidelines | |
| `LICENSE` | 21 | MIT License (`Copyright (c) 2026 Aniruth Karthik`) | |
| `.gitignore` | 36 | Ignores venv, `.env*`, dumps, keys, `ref.md`, `__pycache__` | Mentions `# Go build artifacts` (unused) |
| `.github/ISSUE_TEMPLATE/config.yml` | 8 | Disables blank issues; links Security & Discussions | |
| `.github/ISSUE_TEMPLATE/bug_report.md` | 45 | Bug report form (lists all 13 workflows) | Example CLI version `1.150.0` (workflows use `2.121.0`) |
| `.github/ISSUE_TEMPLATE/feature_request.md` | 22 | Feature request form | |

### 2.2 Non-Tracked / Empty Local Artifacts Observed
- `ref.md` (645 lines, gitignored at `.gitignore:35`): Historical portfolio hardening checklist ("Tasks A1–H2") marking items `[x]` with run IDs/commit hashes. **Not part of committed OSS repo**; many `[x]` claims overstate what is actually implemented (see §8).
- `.github/scripts/`: Empty directory.
- `supabase/snippets/`: Empty directory (root-owned locally).
- `supabase/.temp/` and `supabase/.branches/`: Gitignored Supabase CLI local cache/state (not inspected for secret safety, e.g., `start-secrets/`).
- `scripts/__pycache__/`: Empty gitignored directory.
- Local Git branches: `master` (active, HEAD `88e514e`), `test/harden-workflows`, `backup/pre-gitguardian-fix`. Tag: `v1.0.0` (`af7e3f3`).

### 2.3 Recent Architectural Evolution (`git log`)
Key commits show the repository evolved from a prototype with placeholder migrations into a hardened OSS template:
- `b18cc74` — Removed placeholder migrations (leaving `supabase/migrations/` empty while `seed.sql` and `types/database.types.ts` remained).
- `5101040` -> `d287d5a` — Hardening wave (Tasks A1–F2): staging fallback removal, `--passphrase-fd 3`, drift `|| true` removal, history audit, destructive DDL scan, negative DR tests, SHA-256 manifests, RLS probe, `pipefail`, SHA-pinned actions.
- `de532f4` — Mermaid architecture, runbooks, demo gallery (Tasks G1–H2).
- `ae7b91c` & `4434e98` — Added `repair_action`/`repair_versions` to deploy, `use_ephemeral_staging` & silent remote-history auto-repair to promote, and `--declarative` to `drift-alert.yml`.
- `af7e3f3` — Tagged `v1.0.0` OSS README & community files.
- `88e514e` — Added `database-keepalive.yml` (HEAD).

---

## 3. Architectural Components & Subsystem Map

The repository comprises **6 cooperating subsystems** orchestrated by GitHub Actions:

```mermaid
flowchart TB
    subgraph Git["Git Repository (Control Plane)"]
        MIG["supabase/migrations/*.sql<br/>(currently empty)"]
        SEED["supabase/seed.sql"]
        TYPES["types/database.types.ts"]
        DOCS["docs/schema.md"]
    end

    subgraph S1["1. PR Quality & Security Gates (Uncredentialed*)" ]
        LINT["lint-migrations.yml"] --> TLM["scripts/test_local_migrations.sh"]
        RLS["rls-security-audit.yml"] --> ARB["scripts/audit_rls_behavior.sql"]
        ADV["db-advisor.yml"] --> INIT["scripts/init_test_pg.sh"]
        PREV["preview-database.yml"]
    end

    subgraph S2["2. Forward Deployment & Promotion"]
        DEP["deploy-migrations.yml"]
        PROM["promote-migrations.yml"]
        STG[("Staging DB<br/>or ephemeral PG 17")]
        PROD[("Production Supabase DB")]
        PROM --> STG
        PROM --> PROD
        DEP --> PROD
    end

    subgraph S3["3. Drift Monitoring & Reverse Capture"]
        DA["drift-alert.yml"]
        CAP["capture-supabase-migrations.yml"]
        PROD -.->|"supabase db pull"| DA
        PROD -.->|"db pull + shadow DB"| CAP
        CAP -->|"git push"| MIG
    end

    subgraph S4["4. Encrypted Backup & DR Verification"]
        BKP["backup-database.yml"]
        RST["test-restore.yml"]
        VRI["scripts/verify_restore_integrity.sh"]
        TBN["scripts/test_backup_negative.sh"]
        ART[("GH Actions Artifacts<br/>90d .gpg + .sha256 + manifest.json")]
        PROD -.->|"pg_dump --schema=public"| BKP
        BKP -->|"AES-256 GPG"| ART
        ART --> RST
        RST --> VRI
        RST --> TBN
    end

    subgraph S5["5. Contract & Documentation Sync"]
        GD["generate-docs.yml"] --> PY["scripts/generate_schema_docs.py"]
        GT["generate-types.yml<br/>(workflow_call unused)"]
        GD -->|"git push"| DOCS
        DEP -->|"inline gen types"| TYPES
        PROM -->|"inline gen types"| TYPES
    end

    subgraph S6["6. Availability Sentinel"]
        KA["database-keepalive.yml"] -.->|"SELECT 'PONG' (3d)"| PROD
    end

    MIG --> S1 & S2 & S3 & S5
    SEED --> TLM
    INIT --> GD
    INIT -.->|"use_ephemeral_staging"| PROM
```

*\*Note: `db-advisor.yml` and `preview-database.yml` consume secrets when triggered on same-repository PRs if those secrets are defined at repository level.*

---

## 4. Technology Stack & Pinned Dependencies

| Layer | Technology / Tool | Exact Version / Tag | Verification Source |
|---|---|---|---|
| **CI/CD Orchestrator** | GitHub Actions (`ubuntu-latest`) | Runner OS unpinned (`ubuntu-latest`) | All 13 `.github/workflows/*.yml` |
| **Action: Checkout** | `actions/checkout` | `11bd71901bbe5b1630ceea73d27597364c9af683` (`v4.2.2`) | All 13 workflows |
| **Action: Upload Artifact** | `actions/upload-artifact` | `4cec3d8aa04e39d1a68397de0c4cd6fb9dce8ec1` (`v4.6.1`) | `backup`, `deploy`, `generate-docs`, `generate-types`, `promote` |
| **Action: Supabase CLI** | `supabase/setup-cli` | `b60b5899c73b63a2d2d651b1e90db8d4c9392f51` (`v1.6.0`), CLI **`2.121.0`** | `capture`, `db-advisor`, `deploy`, `drift-alert`, `generate-types`, `preview`, `promote` |
| **Database Engine (Local/CI)** | Docker `postgres:17-alpine` | Mutable tag (no `@sha256` digest pin) | `backup`, `keepalive`, `init_test_pg.sh`, `test_local_migrations.sh`, `test_backup_negative.sh`, `rls-security-audit`, `preview`, `test-restore` |
| **Target Database** | Supabase Hosted PostgreSQL | `major_version = 17` configured locally | `supabase/config.toml:42` |
| **Diff Engine (Local Config)** | `pg-delta` (experimental) | `enabled = true` | `supabase/config.toml:409-410` |
| **Encryption & Integrity** | GnuPG (`gpg`), `sha256sum` | Runner system version; AES-256 symmetric | `backup-database.yml`, `test-restore.yml`, `test_backup_negative.sh` |
| **Scripting** | Bash, Python 3 (stdlib only), SQL (`psql`), `jq`, `curl`, `gh` CLI | Runner system versions (`CONTRIBUTING.md` specifies Python 3.10+) | `scripts/*`, `.github/workflows/*` |
| **External APIs** | Supabase Management API | `https://api.supabase.com/v1/projects/{id}/branches` | `preview-database.yml:81,87,97` |
| **External Webhooks** | Slack/Discord-compatible HTTP POST JSON | Optional `WEBHOOK_URL` | `backup`, `keepalive`, `deploy`, `promote`, `test-restore` |

### 4.1 Container Port Allocation (No Shared Port Config)
| Script / Workflow | Container Name | Host Port | Auth Method | Uses `init_test_pg.sh`? |
|---|---|---:|---|---|
| `supabase/config.toml` (local CLI) | Managed by Supabase CLI | DB `54322`, Shadow `54320`, API `54321`, Studio `54323`, Pooler `54329` (off), Analytics `54327`, Inbucket `54324` | CLI defaults | N/A |
| `test-restore.yml` | `pg-restore-target` | `5433` | `POSTGRES_PASSWORD=postgres` | **No** (inline; adds 3 admin roles, omits `auth.uid()`/`BYPASSRLS`) |
| `rls-security-audit.yml` | `pg-rls-audit` | `5434` | `POSTGRES_PASSWORD=postgres` | **No** (inline; adds 3 admin roles, omits `auth.uid()`) |
| `db-advisor.yml` | `pg-advisor-target` | `5435` | `trust` (via `init_test_pg.sh`) | **Yes** |
| `generate-docs.yml` | `pg-doc-target` | `5436` | `trust` (via `init_test_pg.sh`) | **Yes** |
| `preview-database.yml` (fallback) | `pg-pr-preview` | `5437` | `POSTGRES_PASSWORD=postgres` | **No** (inline; omits `auth.uid()`/`BYPASSRLS`) |
| `promote-migrations.yml` (ephemeral staging) | `pg-staging-ephemeral` | `5437` | `trust` (via `init_test_pg.sh`) | **Yes** |
| `scripts/test_local_migrations.sh` | `pg-local-test-$RANDOM` | `5439` | `trust` | **No** (inline; duplicates `init_test_pg.sh`) |

---

## 5. Implementation Status Classification

### 5.1 Fully Implemented Functionality
- **AES-256 streaming `public` backup & checksum bundle** (`backup-database.yml`): Checks `BACKUP_ENCRYPTION_KEY` presence and length `>= 16`, streams `pg_dump --schema=public --clean --if-exists --quote-all-identifiers` into `gpg --batch --yes --symmetric --cipher-algo AES256 --passphrase-fd 3`, generates `.sql.gpg.sha256` and `manifest.json`, uploads 90-day artifact.
- **Unmasked `supabase db pull` exit-code handling** (`capture-supabase-migrations.yml:269-289`, `drift-alert.yml:44-60`): Properly disables `set -e` around command, checks `$?`, logs full output, and exits non-zero on failure.
- **4-case drift preflight classification** (`capture-supabase-migrations.yml:50-260`): Classifies `D` (in sync), `UNPUSHED` (local ahead), `C` (bidirectional divergence), `A_or_B` (remote ahead, splitting on stored SQL existence).
- **Forward deployment safeguards** (`deploy-migrations.yml`): Filename regex + monotonic timestamp check, optional manual `repair_action`/`repair_versions`, blocking remote-history audit, `--dry-run` preview, non-empty pre-migration `supabase db dump` uploaded for 30 days, `supabase db push --yes`, post-deploy `migration list`.
- **Fail-closed missing-staging guard** (`promote-migrations.yml:52-72`): Removed production fallback; fails if `SUPABASE_STAGING_DB_URL` is absent unless `use_ephemeral_staging == true`.
- **Catalog-based performance advisor checks** (`db-advisor.yml:50-101`): Queries missing PKs and unindexed FKs (using `pg_index.indkey[0:(array_length(c.conkey,1)-1)] = c.conkey`).
- **Schema documentation & Mermaid ER generator** (`scripts/generate_schema_docs.py` + `generate-docs.yml`): Introspects tables, table comments, columns, single/composite PKs, single/multi-column FKs; handles empty schemas cleanly; supports both Docker container and Postgres URI targets.
- **Standalone TypeScript type generator** (`generate-types.yml`): Uses atomic `.tmp` file + non-empty guard before overwriting `types/database.types.ts` and committing.
- **Shared PostgreSQL bootstrap script** (`scripts/init_test_pg.sh`): Starts `postgres:17-alpine`, polls `pg_isready` + `SELECT 1`, creates 6 Supabase roles with `BYPASSRLS` on `service_role`/`supabase_admin`, creates 4 schemas, mocks `auth.uid()` and `auth.role()`.
- **Database keep-alive sentinel** (`database-keepalive.yml`): Every 3 days (`0 6 */3 * *`), runs `SELECT 'PONG', now()::text, count(*) ...` with `PGCONNECT_TIMEOUT=15`, emits rich diagnostic troubleshooting on failure.
- **Supply-chain & shell hygiene**: All 3rd-party GitHub Actions pinned to full 40-char SHAs; every workflow `run:` step uses `set -euo pipefail`; all schedules default **off** via repository variable guards.

### 5.2 Partially Implemented Functionality
- **Behavioral RLS testing** (`scripts/audit_rls_behavior.sql`, `rls-security-audit.yml`): Suite 1 thoroughly tests a **synthetic** table (`_rls_behavioral_probe`) that it creates and drops itself. Suite 2 checks application tables **only** with `anon` `INSERT ... DEFAULT VALUES`, accepts `not_null_violation` as `[PASS]`, and only prints `[WARN]` (never fails) if anonymous insert succeeds. It does **not** test `SELECT`/`UPDATE`/`DELETE` or cross-tenant isolation on real application tables.
- **Deep restore integrity verification** (`scripts/verify_restore_integrity.sh`, `test-restore.yml`): Validates `TABLE_COUNT >= 1`, prints row counts, asserts zero unvalidated `pg_constraint` rows and zero invalid `pg_index` rows, runs `SELECT * LIMIT 5` per table, and runs a hardcoded `profiles`+`user_settings` JOIN **only if both tables exist**. It does **not** verify restored tables/rows against `manifest.json` or any trusted baseline.
- **Negative backup & DR tests** (`scripts/test_backup_negative.sh`): Scenarios 1 (wrong key) and 2 (corrupt bytes) genuinely exercise `gpg`. Scenario 3 (zero-byte dump) only tests bash `[ ! -s "$EMPTY_SQL" ]` without invoking restore logic. Scenario 4 tests `psql -v ON_ERROR_STOP=1` against `pg-restore-target` (leaving `negative_syntax_probe` behind).
- **Local migration lifecycle suite** (`scripts/test_local_migrations.sh`): Performs clean init, single-pass migration apply, conditional `seed.sql` (only if `public.profiles` exists), synthetic rollback probe, table count, and invalid-constraint check. It does **not** re-apply migrations for idempotency and does **not** check indexes or foreign keys.
- **PR migration linting** (`lint-migrations.yml`): Checks filename regex (no monotonic timestamp check!) and destructive DDL regex `^[[:space:]]*${pattern}` (misses `ALTER TABLE ... DROP COLUMN ...` and multi-statement lines, and only emits `::warning::`).
- **Database advisor lint gate** (`db-advisor.yml:115-120`): Emits `::error::` on `supabase db lint` failure or `ERROR` substring match, but does **not** `exit 1` (job still passes green).
- **Staging host-collision validation** (`promote-migrations.yml:79-92`): Compares hostnames via `sed -E 's|.*@([^:/]+).*|\1|'`, skipped entirely if `SUPABASE_DB_URL` is scoped solely to the `production` GitHub Environment (as recommended by `README.md`!). Also ignores port, database name, and pooler-vs-direct hostname aliases pointing to the same Supabase project.
- **Cloud PR preview branching** (`preview-database.yml:68-107`): Calls Supabase Management API with `curl ... || true` and `jq ... || true`, swallowing HTTP/API errors. Calls `supabase db push` without `--yes`.
- **Container helper consolidation** (`scripts/init_test_pg.sh`): Used by only 3 of 7 container-based workflows/scripts; `rls-security-audit.yml`, `test-restore.yml`, `preview-database.yml`, and `test_local_migrations.sh` still duplicate container startup inline.
- **Data-manipulation validator in drift capture** (`capture-supabase-migrations.yml:350-355`): Only matches `INSERT INTO`, `UPDATE `, `DELETE FROM`, `TRUNCATE ` at line start (`^[[:space:]]*`).
- **Default branch configurability**: Workflows use `github.ref_name` for git push targets, yet `deploy-migrations.yml` (`branches: [master]`, `if: github.ref == 'refs/heads/master' || startsWith(github.ref, 'refs/heads/test/')`) and `generate-docs.yml` (`branches: [master]`) still hardcode `master`.

### 5.3 Planned or Documented But Unimplemented Functionality
- **Automatic GitHub Issue creation on schema drift** (`drift-alert.yml`): Documented in `README.md:28,307,328` and `SECURITY.md:14`; `issues: write` permission is requested (`drift-alert.yml:10`), **but no issue creation step exists**.
- **`deploy-migrations.yml` invoking `generate-types.yml` via `workflow_call`**: Documented in `README.md:305,326`. `generate-types.yml` declares `workflow_call`, **but zero workflows call it**; `deploy-migrations.yml` and `promote-migrations.yml` duplicate `supabase gen types` inline (without empty-file protection).
- **PR comments from `preview-database.yml`**: Declares `pull-requests: write` (`preview-database.yml:22`), **never posts a PR comment**.
- **Backup manifest containing table counts, row counts, and FK metadata**: Marked `[x]` in gitignored `ref.md` (Task C2.1), **not implemented** in `backup-database.yml` (`manifest.json` stores only `timestamp`, `file_name`, `sha256`, `file_size`, `commit_sha`, `cipher`, `scope`).
- **Intentional RLS vulnerability test fixture**: Marked `[x]` in `ref.md` (Task E1.2), **not present** in repository.
- **Roadmap items** (`README.md:491-497`): Direct S3/R2 backup streaming, `auth.users` Management API export/restore, configurable default branch variable, enriched Slack/Discord webhook cards.
- **Local Supabase stack CI workflow (`supabase start`)**: Marked `[x]` in `ref.md` (Task D1.3), **no workflow runs `supabase start`**.
- **Go backend**: `.gitignore:21` comments `# Go build artifacts (for your future backend)`; no Go code exists.

### 5.4 Inferred Behavior & Uncertain Findings
- `capture-supabase-migrations.yml:178-186` queries `supabase_migrations.schema_migrations.sql` and `supabase_migrations.schema_migrations_stmts.statement`, while `docs/runbook_baselining.md:41-44` queries `version, name, inserted_at`. Supabase CLI v2 uses `statements` array in some versions; exact column schema in `2.121.0` was **not verified against a live database**.
- `drift-alert.yml:44,62` assumes `supabase db pull --declarative` outputs `"No schema changes found"` on clean state and exits `0` when drift exists (coupled with `[experimental.pgdelta] enabled = true` in `supabase/config.toml`). Exact behavior of CLI `2.121.0` was **not verified live**.
- `scripts/test_backup_negative.sh:132-137` fallback branch (when `pg-restore-target` is not running) executes `initdb -D /tmp/pgdata` inside `postgres:17-alpine` without dropping root privileges; PostgreSQL's `initdb` normally refuses to run as `root`.
- `preview-database.yml:103` runs `supabase db push --db-url "$BRANCH_DB_URL"` without `--yes` (may prompt or fail in non-interactive CI depending on CLI defaults).
- Live Supabase Cloud Branching API response schema (`.db_url` field in `POST /v1/projects/{id}/branches`) was **not verified** against Supabase's current API.

---

## 6. Major Execution Flows (Entry Point -> Final Outcome)

### 6.1 Pull Request Validation Flow
Triggered by `pull_request` on `supabase/migrations/**` (or workflow file changes):
1. **`lint-migrations.yml`** (uncredentialed) -> checks `^[0-9]{14}_[a-z0-9_]+\.sql$` -> greps leading destructive DDL (warns) -> runs `scripts/test_local_migrations.sh` (starts `pg-local-test-$RANDOM` on `5439`, scaffolds roles/schemas, applies `.sql` sequentially with `ON_ERROR_STOP=1`, runs `seed.sql` iff `public.profiles` exists, runs rollback probe `__test_rollback_probe`, counts tables & unvalidated constraints, destroys container via `trap`) -> writes Step Summary.
2. **`rls-security-audit.yml`** (uncredentialed) -> starts `pg-rls-audit` on `5434` with 9 mock roles (`service_role`/`supabase_admin` `BYPASSRLS`) -> applies `.sql` sequentially -> executes `scripts/audit_rls_behavior.sql` (Suite 1 synthetic probe; Suite 2 `anon` `INSERT DEFAULT VALUES` notice/warn) -> audits `pg_tables.rowsecurity = false` (fails exit 1), zero-policy lockouts (warns), exact-match `'true'` write policies (warns) -> removes container -> writes Step Summary with remediation SQL.
3. **`db-advisor.yml`** -> starts `pg-advisor-target` via `init_test_pg.sh` on `5435` -> applies `.sql` -> reports missing PKs & unindexed FKs (warns) -> runs `supabase db lint --schema public --level warning` against `SUPABASE_DB_URL` **if set** else `127.0.0.1:5435` (emits `::error::` on failure/ERROR match but **never exits 1**) -> removes container -> writes Step Summary.
4. **`preview-database.yml`** -> determines `mode` (`cloud` if both `SUPABASE_ACCESS_TOKEN` & `SUPABASE_PROJECT_ID` non-empty, else `isolated_ci`) and `action` (`destroy` on PR `closed`, else `create`).
   - *Cloud*: Lists/deletes branch `pr-<num>` or POSTs branch and runs `supabase db push` if `.db_url` returned (errors swallowed with `|| true`).
   - *Isolated CI*: Starts `pg-pr-preview` on `5437` (no `auth.uid()`/`BYPASSRLS`), applies `.sql`, counts public tables, stops/removes container.

### 6.2 Forward Deployment Flow (`deploy-migrations.yml`)
Entry: `push` to `master` (`supabase/migrations/**`) or `workflow_dispatch` (`confirm`, `repair_action`, `repair_versions`). Concurrency group `supabase-production-migrations` (`cancel-in-progress: false`).
1. **Job `preview`** (runs on `refs/heads/master` or `refs/heads/test/*`):
   - Validates filename regex AND strict monotonic 14-digit timestamp ordering.
   - If `repair_action != 'none'` and `repair_versions != ''`, loops `supabase migration repair --status ...` (unsanitized interpolation into bash).
   - Audits remote `supabase migration list` vs local filenames; fails with `Mismatched History` if remote has any version absent locally.
   - Runs `supabase db push --dry-run` and prints summary.
2. **Job `deploy`** (`needs: preview`; runs only if `confirm == 'deploy'` OR (`push` && `vars.AUTO_DEPLOY == 'true'`)):
   - Runs `supabase db dump -f /tmp/backup_schema.sql` (no `--schema public` flag!), aborts if empty, uploads plaintext schema artifact (30d retention).
   - Applies migrations via `supabase db push --yes`.
   - Logs post-deploy `supabase migration list`.
   - Runs `supabase gen types --lang=typescript --schema public > types/database.types.ts` (no `.tmp` guard), commits & pushes if changed.
   - Writes Step Summary (`always()`) and POSTs webhook (`always()`, genuine `job.status`).

### 6.3 Multi-Environment Promotion Flow (`promote-migrations.yml`)
Entry: `workflow_dispatch` with `confirm == 'promote'` and optional `use_ephemeral_staging` boolean. Concurrency `supabase-promotion-pipeline`.
1. **Job `deploy-staging`** (`environment: staging`):
   - Checks `SUPABASE_STAGING_DB_URL`: if empty and `use_ephemeral_staging == true`, boots `pg-staging-ephemeral` on `5437` via `init_test_pg.sh`; otherwise fails closed.
   - Validates URI matches `^postgres(ql)?://`.
   - If `SUPABASE_DB_URL` is visible in this job, compares hostnames via `sed` and fails on match.
   - Runs `supabase db dump` (no non-empty check), `supabase db push --yes`, `supabase migration list`, uploads `pre-staging-backup-<run_id>` (14d).
2. **Job `deploy-production`** (`needs: deploy-staging`, `environment: production` for required-reviewer gate):
   - Compares remote vs local migration versions; **if remote has versions absent locally, warns and silently runs `supabase migration repair --status reverted "$v" || true`**.
   - Runs `supabase db dump` (no non-empty check), `supabase db push --yes`, `supabase migration list`, uploads `pre-production-backup-<run_id>` (30d).
   - Inline `supabase gen types` (no `.tmp` guard), commits & pushes to `github.ref_name`.
   - Writes summary (hardcodes Staging as `Success`) and sends webhook (`always()`).

### 6.4 Drift Detection & Reverse Capture Flow
1. **`drift-alert.yml`** (cron `0 4 * * 1` gated by `ENABLE_ALL_SCHEDULES`/`ENABLE_SCHEDULED_DRIFT_ALERTS`, or manual):
   - Runs `supabase db pull --declarative --db-url "$SUPABASE_DB_URL"`.
   - Non-zero exit -> Step Summary `Workflow Infrastructure Error` + `exit $pull_exit`.
   - Zero exit + matches `"No schema changes found"` -> `Schema In Sync`.
   - Zero exit + no match -> `::warning::` + Step Summary `Schema Drift Detected` (no GitHub Issue created).
2. **`capture-supabase-migrations.yml`** (`workflow_dispatch`, `confirm == 'capture'`):
   - Runs `supabase migration list` + optional `psql` query on `schema_migrations`.
   - Classifies local vs remote into `D`, `UNPUSHED` (exit 1), `C` (exit 1), or `A_or_B` (queries stored SQL length -> `A` or `B` exit 1).
   - On `D` or `A`: snapshots `ls supabase/migrations/*.sql`, runs `supabase db pull` (Docker shadow DB), fails immediately on non-zero exit.
   - Diffs file list via `comm -13`. If new file(s) exist: rejects empty/comment-only files or leading DML (`INSERT INTO`/`UPDATE `/`DELETE FROM`/`TRUNCATE `), warns on `DROP TABLE`/`SCHEMA`/`DATABASE`.
   - Commits to `github.ref_name` with `git pull --rebase --autostash` and `git push origin "HEAD:${REF_NAME}"`.

### 6.5 Backup & Disaster Recovery Drill Flow
1. **`backup-database.yml`** (cron `0 2 * * 0` gated by `ENABLE_ALL_SCHEDULES`/`ENABLE_SCHEDULED_BACKUPS`, or manual):
   - Validates `BACKUP_ENCRYPTION_KEY` (non-empty, `>= 16` chars) and `SUPABASE_DB_URL`.
   - Pipes `docker run --rm postgres:17-alpine pg_dump "$SUPABASE_DB_URL" --schema=public --clean --if-exists --quote-all-identifiers` -> `gpg --batch --yes --symmetric --cipher-algo AES256 --passphrase-fd 3 3<<< "$BACKUP_ENCRYPTION_KEY"`.
   - Generates `<file>.sha256` and `manifest.json`, uploads `encrypted-database-backup-<ts>` (90d), writes summary, sends webhook.
2. **`test-restore.yml`** (cron `0 3 1 * *` gated by `ENABLE_ALL_SCHEDULES`/`ENABLE_SCHEDULED_RESTORE_DRILLS`, or manual with optional `backup_run_id`):
   - Downloads latest successful `backup-database.yml` artifact (or falls back to on-demand `pg_dump` + encrypt if none exists).
   - Verifies SHA-256 against `.sha256` if present; prints `manifest.json` if present.
   - Decrypts to `/tmp/restore_drill/restored_database.sql` via `--passphrase-fd 3`; fails if empty.
   - Boots `pg-restore-target` (`5433`), restores via `psql -v ON_ERROR_STOP=1` (no `--single-transaction`).
   - Runs `scripts/verify_restore_integrity.sh pg-restore-target 1`.
   - Runs `scripts/test_backup_negative.sh`.
   - Cleanup (`if: always()`): stops/removes container and `rm -rf /tmp/restore_drill`.
   - Writes summary (checks only `steps.verify.conclusion`, **not** `steps.negative-tests.conclusion`) and sends webhook.

### 6.6 Docs, Types & Keep-Alive Flows
- **`generate-docs.yml`**: `push` to `master` (`supabase/migrations/**`, `scripts/generate_schema_docs.py`) or manual -> `init_test_pg.sh pg-doc-target 5436` -> apply `.sql` -> `python3 scripts/generate_schema_docs.py pg-doc-target docs/schema.md` -> non-empty check -> cleanup -> upload artifact (30d) -> commit & push if changed -> publish summary.
- **`generate-types.yml`**: `workflow_dispatch` or `workflow_call` -> `supabase gen types --lang=typescript --schema public > types/database.types.ts.tmp` -> non-empty check -> `mv` -> upload artifact (30d) -> commit & push if changed.
- **`database-keepalive.yml`**: Cron `0 6 */3 * *` or manual -> verifies `SUPABASE_DB_URL` -> pulls `postgres:17-alpine` -> times `docker run --rm -e PGCONNECT_TIMEOUT=15 ... psql -c "SELECT 'PONG', now()::text, count(*) ..."` -> fetches table list (`|| true`) -> writes health report -> sends webhook.

---

## 7. Identified Engineering Mechanisms

### 7.1 Concurrency Control
11 of 13 workflows declare top-level `concurrency:` groups:
- **Serialized (`cancel-in-progress: false`)**: `backup-database`, `capture-supabase-migrations`, `deploy-migrations`, `generate-docs`, `generate-types`, `promote-migrations`, `test-restore`, `database-keepalive` — prevents overlapping mutations, git push races, or concurrent dumps.
- **Superseding (`cancel-in-progress: true`, per ref/PR)**: `db-advisor`, `preview-database`, `rls-security-audit`.
- **Unprotected (no `concurrency:`)**: `lint-migrations.yml`, `drift-alert.yml`.

### 7.2 Persistence & Retention Boundaries
| Artifact / Store | Contents | Encryption | Retention |
|---|---|---|---|
| Git repo (`supabase/migrations/`, `docs/schema.md`, `types/database.types.ts`) | DDL, schema docs, TS types | None (repo visibility) | Permanent |
| `encrypted-database-backup-<ts>` | `.sql.gpg` (`public` schema+data), `.sha256`, `manifest.json` | AES-256 symmetric GPG | 90 days (GH limit) |
| `pre-migration-backup-<run_id>` (`deploy-migrations.yml`) | Full `supabase db dump` schema SQL | **Plaintext** | 30 days |
| `pre-staging-backup-<run_id>` (`promote-migrations.yml`) | Staging `supabase db dump` schema SQL | **Plaintext** | 14 days |
| `pre-production-backup-<run_id>` (`promote-migrations.yml`) | Production `supabase db dump` schema SQL | **Plaintext** | 30 days |
| `database-schema-docs-<sha>` / `database-types-<sha>` | `docs/schema.md` / `types/database.types.ts` | Plaintext | 30 days |

Backup scope is deliberately restricted to `--schema=public`; `auth`, `storage`, `vault`, `graphql`, `realtime`, and system catalogs are excluded.

### 7.3 Security Mechanisms & Residual Risks
**Implemented defenses:**
- All 3rd-party GitHub Actions pinned to full 40-char commit SHAs.
- Least-privilege `permissions:` declared on every workflow (`contents: read` on read-only jobs; `contents: write` only on committing workflows; `issues: write` on `drift-alert`; `pull-requests: write` on `preview-database`; `actions: read` on `test-restore`).
- `BACKUP_ENCRYPTION_KEY` never accepted via `workflow_dispatch` inputs and never passed as a GPG CLI flag (`--passphrase-fd 3`).
- `test-restore.yml` purges `/tmp/restore_drill` in `if: always()`; `test_backup_negative.sh` purges `$TEST_DIR` via `trap ... EXIT INT TERM`.
- `promote-migrations.yml` isolates `staging` and `production` via GitHub `environment:` bindings.

**Residual risks identified:**
- `SUPABASE_DB_URL` (containing DB password) is passed on the command line to `pg_dump`, `psql`, and `supabase` CLI across workflows (visible in container/runner process lists).
- **Expression-to-shell injection**: `${{ inputs.repair_versions }}`, `${{ inputs.repair_action }}` (`deploy-migrations.yml:85-86`), `${{ github.ref_name }}` (`deploy`, `generate-docs`, `generate-types`, `promote`), and `${{ steps.*.outputs.* }}` (multiple workflows) are interpolated directly inside `run:` shell scripts rather than bound via `env:`.
- `promote-migrations.yml` silently auto-reverts unmanaged remote migration versions (`|| true`) instead of halting.
- `db-advisor.yml` passes `SUPABASE_DB_URL` on same-repo PRs.
- `backup-database.yml` has no explicit `rm -rf /tmp/backup_bundle_*` cleanup (minor on GH-hosted runners; note for self-hosted).
- `postgres:17-alpine` image tags are mutable (not digest-pinned).

### 7.4 Error Handling & Transactionality
- Every `run:` block in all 13 workflows begins with `set -euo pipefail` (verified programmatically with PyYAML).
- `psql` executions consistently pass `-v ON_ERROR_STOP=1`.
- Remaining `|| true` uses fall into 4 buckets:
  - *Benign*: cleanup (`docker stop`/`rm`), `ls`/`comm`/`grep` empty-result handling, best-effort webhook POSTs.
  - *Risky*: `preview-database.yml:82,97,100` (API `curl`/`jq` errors swallowed), `promote-migrations.yml:194` (silent `migration repair` failure swallowed), `database-keepalive.yml:121` (inventory query error captured into table variable), `capture-supabase-migrations.yml:68` (direct `psql` query falls back silently to parsing CLI table).
- `test-restore.yml:186` runs restore without `--single-transaction` (unlike `docs/runbook_disaster_recovery.md:97`).

---

## 8. Verified Discrepancies: Documentation vs. Actual Implementation

| Source Claim | Actual Implementation (Verified) | Impact |
|---|---|---|
| `README.md:28,307,328`, `SECURITY.md:14`: `drift-alert.yml` automatically opens GitHub Issues on drift | `drift-alert.yml` declares `issues: write` but only writes `$GITHUB_STEP_SUMMARY` and `::warning::` | High (misleads operators expecting Issue alerts) |
| `README.md:305,326`: `generate-types.yml` is triggered by `workflow_call (from deploy)` | Never called; `deploy-migrations.yml:238` and `promote-migrations.yml:220` duplicate `supabase gen types` without `.tmp` empty-file guard | Medium (risks committing empty TS file) |
| `README.md:300,321,381,439`: `lint-migrations.yml` validates monotonic timestamps | Only checks filename regex; monotonic check exists only in `deploy-migrations.yml:69-73` | Medium (out-of-order migrations caught late) |
| `README.md:421`, `docs/demo.md:26`, `ref.md` D2.1: `test_local_migrations.sh` re-applies migrations to prove idempotency | Applies migrations **once** (`scripts/test_local_migrations.sh:109-121`) | Medium |
| `docs/demo.md:28`: `test_local_migrations.sh` asserts foreign keys and indexes | Only counts tables and checks `NOT convalidated` constraints (no FK count, no index check) | Low–Medium |
| `README.md:302,323,440`, `docs/demo.md:83-85`: Behavioral RLS verifies app tables across 3 roles | Suite 1 tests synthetic `_rls_behavioral_probe`; Suite 2 only runs `anon` `INSERT DEFAULT VALUES` with warn-only outcome | High (false sense of app-policy proof) |
| `README.md:319,391`: Restore drill verifies row counts against backup baseline / manifest | `manifest.json` lacks table/row metadata; `verify_restore_integrity.sh` only asserts `TABLE_COUNT >= 1` and prints counts | High (partial data loss passes drill) |
| `test-restore.yml:237`: Unconditionally prints `Relational Read Viability: Verified (JOIN queries passed)` | `verify_restore_integrity.sh:166` only runs JOIN if `profiles` AND `user_settings` exist; silently skips otherwise | Medium |
| `test-restore.yml:224`: Summary declares drill passed when `steps.verify.conclusion == 'success'` | Ignores `steps.negative-tests.conclusion`, even though line 238 reports `4/4 Failure Scenarios Verified` | Medium |
| `README.md:319,367`: Checksum file named `manifest.sha256` | `backup-database.yml:79` creates `supabase_backup_<ts>.sql.gpg.sha256` | Low |
| `README.md:382`, `docs/demo.md`: `supabase/seed.sql` / `types` / `demo.md` consistency | `supabase/migrations/` is empty; `seed.sql` & `types/` reference `profiles`+`user_settings`; `demo.md` shows `profiles`+`projects` | Low–Medium (template drift) |
| `README.md:273-279`: Lists 5 schedule/deploy variables | Omits `vars.ENABLE_DATABASE_KEEPALIVE` accepted by `database-keepalive.yml:18` | Low |
| `preview-database.yml:22`: Declares `pull-requests: write` | Never writes any PR comment | Low |
| `db-advisor.yml` + `ref.md` F1.3: Errors highlighted/fail CI | Emits `::error::` annotation without `exit 1`; job exits green | Medium |
| `ref.md` F2.3: PR workflows cannot access production secrets | `db-advisor.yml:106` binds `SUPABASE_DB_URL` on same-repo PRs | Medium |
| `README.md:350`: `deploy-migrations` blocks mismatched remote history | True for `deploy-migrations.yml`, **false** for `promote-migrations.yml:190-196` (silently runs `--status reverted ... || true`) | High |
| `docs/runbook_disaster_recovery.md:97`: Restores with `--single-transaction` | `test-restore.yml:186` omits `--single-transaction` | Low–Medium |
| `ref.md` A2.3: Dynamic secret masking via `::add-mask::` | Zero workflows call `::add-mask::` (relies solely on GitHub's built-in secret masking) | Low |
| `README.md` / `learn/phase7.md` check: All workflows emit step summaries | 12 of 13 workflows write `$GITHUB_STEP_SUMMARY`; `generate-types.yml` does not | Low |
| `promote-migrations.yml:52-61`: Ephemeral staging container | `pg-staging-ephemeral` has no explicit `docker stop`/`rm` teardown step (relies on ephemeral runner termination) | Low |
| `supabase/config.toml` local stack flags | Default CLI config includes `db.pooler` disabled (`pool_mode = "transaction"`), `api.max_rows = 1000`, `edge_runtime.deno_version = 2`, `[experimental.pgdelta] enabled = true`, `[db.network_restrictions]` disabled | Informational |

---

## 9. Durable Context Quick Reference (For Future Sessions)

### 9.1 Secrets Referenced Across Workflows
- `SUPABASE_DB_URL` — Production direct/session Postgres URI (port 5432, not 6543). Used by `backup`, `capture`, `keepalive`, `db-advisor` (optional), `deploy`, `drift-alert`, `generate-types`, `promote`, `test-restore` (fallback).
- `SUPABASE_STAGING_DB_URL` — Independent staging Postgres URI. Used by `promote-migrations.yml` (`deploy-staging`).
- `BACKUP_ENCRYPTION_KEY` — GPG AES-256 symmetric passphrase (`>= 16` chars enforced in `backup`, non-empty in `test-restore`).
- `WEBHOOK_URL` — Optional Slack/Discord webhook (`backup`, `keepalive`, `deploy`, `promote`, `test-restore`).
- `SUPABASE_ACCESS_TOKEN` & `SUPABASE_PROJECT_ID` — Optional Supabase Management API credentials for `preview-database.yml` cloud mode.
- `GITHUB_TOKEN` — Built-in token (`capture`, `test-restore`).

### 9.2 Repository Variables Referenced Across Workflows
- `AUTO_DEPLOY` (`deploy-migrations.yml`)
- `ENABLE_ALL_SCHEDULES` (`backup`, `drift-alert`, `test-restore`, `keepalive`)
- `ENABLE_SCHEDULED_BACKUPS` (`backup-database.yml`)
- `ENABLE_SCHEDULED_DRIFT_ALERTS` (`drift-alert.yml`)
- `ENABLE_SCHEDULED_RESTORE_DRILLS` (`test-restore.yml`)
- `ENABLE_SCHEDULED_KEEPALIVE` (`database-keepalive.yml`)
- `ENABLE_DATABASE_KEEPALIVE` (`database-keepalive.yml`, undocumented alias)

### 9.3 Key Line-Range References
- `backup-database.yml`: encryption & manifest `L32-L100`, artifact `L102-L107`, webhook `L142-L154`.
- `capture-supabase-migrations.yml`: preflight 4-case classifier `L44-L120`, Case A/B SQL check `L158-L215`, `db pull` `L262-L315`, DML validator `L317-L371`, commit `L373-L407`.
- `database-keepalive.yml`: schedule gate `L18`, heartbeat probe `L50-L107`, table inventory `L114-L122`.
- `db-advisor.yml`: PK/FK advisor SQL `L50-L101`, `supabase db lint` `L103-L130`.
- `deploy-migrations.yml`: sequence check `L56-L75`, repair `L77-L89`, history audit `L91-L148`, dump `L192-L212`, inline gen types `L234-L253`.
- `drift-alert.yml`: `permissions` `L8-L10`, `db pull --declarative` `L43-L68`, summary-only notify `L71-L81`.
- `generate-types.yml`: atomic `.tmp` gen `L31-L52`, `workflow_call` `L5`.
- `lint-migrations.yml`: filename regex `L21-L32`, destructive scan `L34-L64`.
- `preview-database.yml`: mode select `L43-L68`, cloud API `L70-L107`, fallback container `L109-L162`.
- `promote-migrations.yml`: staging validation `L44-L95`, prod silent auto-repair `L162-L197`, inline gen types `L215-L234`.
- `rls-security-audit.yml`: inline container `L26-L73`, behavioral script `L84-L90`, SQL compliance checks `L92-L156`.
- `test-restore.yml`: artifact fetch/fallback `L34-L78`, checksum `L80-L110`, decrypt `L112-L133`, restore `L178-L191`, verify `L193-L198`, negative suite `L200-L205`, cleanup `L207-L214`.
- `scripts/audit_rls_behavior.sql`: Suite 1 synthetic probe `L61-L141`, Suite 2 app-table loop `L147-L172`.
- `scripts/generate_schema_docs.py`: catalog queries `L20-L95`, Mermaid builder `L110-L134`.
- `scripts/init_test_pg.sh`: roles/`BYPASSRLS`/`auth.uid()` bootstrap `L30-L76`.
- `scripts/test_backup_negative.sh`: Scenario 1 `L50-L63`, Scenario 2 `L68-L84`, Scenario 3 `L89-L109`, Scenario 4 `L114-L149`.
- `scripts/test_local_migrations.sh`: migrate `L106-L122`, conditional seed `L127-L138`, rollback probe `L143-L169`.
- `scripts/verify_restore_integrity.sh`: table count `L29-L48`, constraints `L66-L122`, indexes `L124-L152`, JOIN `L166-L174`.

### 9.4 Static Checks Executed During Investigation
- `bash -n scripts/*.sh` — **PASS** (all 4 shell scripts syntactically valid).
- `python3 -c "import ast; ast.parse(open('scripts/generate_schema_docs.py').read())"` — **PASS**.
- PyYAML parse & `set -euo pipefail` audit of all 13 workflows — **PASS** (zero missing `pipefail`, valid YAML).
- **Not executed**: Runtime Docker scripts (`test_local_migrations.sh`, `test_backup_negative.sh`, `init_test_pg.sh`, `verify_restore_integrity.sh`) and live database workflows were not run to avoid side effects and because no Supabase credentials were provided.

---

## 10. Areas That Could Not Be Confidently Verified

1. **Live Supabase CLI `2.121.0` exact behavior & output strings**:
   - Whether `supabase db pull --declarative` with `[experimental.pgdelta] enabled = true` prints `"No schema changes found"` and exits `0` when drift exists (`drift-alert.yml:44,62`).
   - Exact schema of `supabase_migrations.schema_migrations` (`sql` vs `statements`, `name`, `inserted_at`, and existence of `schema_migrations_stmts`) queried by `capture-supabase-migrations.yml:178-186` and `docs/runbook_baselining.md:41-44`.
   - Whether `supabase migration list` column `$2` always holds the 14-digit remote version in CLI `2.121.0` (`capture`, `deploy`, `promote`).
   - Whether `supabase db push --db-url "$BRANCH_DB_URL"` without `--yes` runs non-interactively in `preview-database.yml:103`.
   - Whether `supabase db dump` without `--schema public` (in `deploy-migrations.yml:197` and `promote-migrations.yml:106,201`) succeeds against hosted Supabase non-superuser roles without permission errors.
2. **Supabase Management API Branching Contract**:
   - Whether `POST /v1/projects/{id}/branches` currently returns `.db_url` directly (`preview-database.yml:97-101`).
3. **GitHub Repository Settings & Remote State**:
   - Repository visibility (private vs public), branch protection rules, configured `staging`/`production` Environment required reviewers, actual repository secrets/variables, and historical GitHub Actions run logs referenced in `docs/demo.md` and `ref.md` cannot be inspected from the local filesystem.
   - Contents of local git branch `backup/pre-gitguardian-fix` and gitignored `supabase/.temp/` were intentionally not inspected.
4. **Runtime Execution of Docker-Based Scripts**:
   - `scripts/test_local_migrations.sh`, `scripts/test_backup_negative.sh` (especially Scenario 4's standalone `initdb` as root inside `postgres:17-alpine`), `scripts/init_test_pg.sh`, and `scripts/audit_rls_behavior.sql` were statically analyzed rather than executed.
   - Whether `backup-database.yml`'s `pg_dump` runs cleanly against a live hosted Supabase DB with RLS policies referencing `auth.uid()` and whether `test-restore.yml` (which omits `auth.uid()`) can restore such a dump without failing under `ON_ERROR_STOP=1`.
5. **Action SHA Authenticity**:
   - The three pinned 40-char SHAs match their comment labels structurally, but were not resolved against GitHub's API to verify tag-to-commit correspondence.
6. **Bash `3<<<` Temp-File Behavior on Runner**:
   - On bash `>= 5.1`, short here-strings use pipes; on bash `< 5.1`, they create temporary files. Runner bash version on current `ubuntu-latest` was not checked.
