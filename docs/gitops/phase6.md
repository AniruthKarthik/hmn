# Phase 6: Data Architecture, Persistence & Lifecycle Management — `supabase-gitops`

> **How to Read This Document**  
> This guide explains **what information exists in `supabase-gitops`, where it lives, who owns it, how it stays consistent, how it survives crashes, and what states it moves through over time**. No prior database expertise is assumed: every database and state-management concept is explained briefly from first principles before showing how the project uses (or fails to use) it.
>
> Rather than raw SQL or programming-language code, you will see **conceptual tables, example records, entity-relationship diagrams, data-flow maps, and state machines**. Wherever the project's *actual* guarantee falls short of an *ideal* production system, that gap is stated explicitly.

---

## 1. Two Layers of Data in This Project

A common mistake when first studying a database automation repository is confusing **the application's tables** with **the automation system's own state**. In `supabase-gitops`, there are **two distinct layers**:

1. **Control-Plane Data (The Project's Real Data).** This is the operational information that `supabase-gitops` actively creates, reads, updates, encrypts, verifies, and expires—migration files, migration-history records, encrypted backup bundles, pre-deployment snapshots, generated type/documentation contracts, secrets, configuration switches, and health/audit telemetry.
2. **Application Domain Data (Owned by the Adopter).** These are the business tables and user rows inside the hosted Supabase database's `public` schema. Because this repository is shipped as a reusable template, its migration folder is **intentionally empty**—meaning it defines no active production schema on its own. However, leftover sample fixtures and type definitions illustrate a small two-table user-profile model (and older demonstration summaries show a slightly different two-table example).

Understanding how **both** layers interact—and separating what *this project controls* from what *the cloud platform controls*—is the foundation of its data architecture.

---

## 2. Core Data Concepts (First Principles)

Before mapping the project's storage, let us establish the six foundational ideas used throughout this document:

- **Primary Key & Foreign Key (Referential Integrity).** A **primary key** is a unique label identifying one specific record inside a collection (ensuring no duplicate identities). A **foreign key** is a reference stored in one record that must match an existing primary key in another collection (preventing "dangling" links to deleted or nonexistent records). Together, they guarantee **referential integrity**—relationships always point to real data.
- **Index (Fast Lookup Structure).** Without an index, finding matching records requires scanning every record sequentially. An index stores a separate sorted lookup structure trading modest extra storage and write cost for fast lookups and joins.
- **Transaction & Atomicity.** A **transaction** groups multiple updates into one all-or-nothing operation. If every step succeeds, the result commits permanently; if any step fails, every partial change rolls back cleanly (**atomicity**).
- **Concurrency Control & Locking.** When two actors attempt to modify the same record or file at the same moment, uncoordinated writes can overwrite each other or leave mixed state. **Locking** (or queuing) forces conflicting writers to take turns rather than colliding.
- **Idempotency.** An operation is **idempotent** if running it twice produces the exact same final state as running it once (for example, loading a seed record that updates or skips on conflict rather than inserting duplicates).
- **Row-Level Security (RLS).** Instead of checking permissions only inside client apps, the database engine attaches visibility rules directly to each table, filtering rows automatically based on the caller's verified identity.
- **Durability vs. Ephemerality.** **Durable** data survives process exits, server restarts, and crashes because it is written to persistent storage (like committed database disks or version control). **Ephemeral** data exists strictly in memory or temporary storage for the duration of one task and disappears afterward.

---

## 3. Major Information Types, Ownership & Persistence Tiers

Every piece of information touching this system falls into one of **four persistence tiers**, each with its own owner and storage technology:

| Persistence Tier | Information Type | Authoritative Owner | Storage Medium | Typical Lifespan |
|---|---|---|---|---|
| **Permanent (Versioned)** | Migration instruction files (DDL), project config, workflow rules | Engineering team (via Git) | Version-control repository | Permanent (full commit history) |
| **Permanent (Derived)** | Type definitions, living schema documentation & ER diagram | Automation bots (committed to Git) | Version-control repository | Permanent (updated on drift/deploy) |
| **Permanent (Live State)** | Live application structure & user rows (`public`), migration history table | Hosted Supabase PostgreSQL | Managed cloud database disk | Until modified/deleted or project paused/deleted |
| **Permanent (Platform-Owned)** | Auth accounts (`auth`), file metadata/objects (`storage`), Vault keys (`vault`), system catalogs | Supabase Cloud Platform | Managed cloud services | Outside this project's backup control |
| **Permanent (Encrypted Config)** | DB connection strings, backup passphrase, API tokens, webhook URL | Repository / Environment Admin | Hosting platform Secret Store | Until manually rotated or deleted |
| **Expiring (Artifact Store)** | Encrypted application backup bundle (`.sql.gpg`, checksum, manifest) | Backup Creator | Pipeline Artifact Storage | **90 days** (platform maximum) |
| **Expiring (Artifact Store)** | Pre-deploy plaintext schema snapshots (single-stage / prod / staging) | Deploy & Promotion Pipelines | Pipeline Artifact Storage | **30 days** (prod/deploy), **14 days** (staging) |
| **Expiring (Artifact Store)** | Archived copies of generated docs & type definitions | Doc / Type Generators | Pipeline Artifact Storage | **30 days** |
| **Ephemeral (Single Run)** | Sandbox DB rows, synthetic RLS probe records, decrypted restore SQL, logs, step outputs | Individual Runner VM | Container memory / runner `/tmp` | Seconds to ~20 min (destroyed on exit) |

### Why Each Storage Mechanism Was Chosen
- **Version Control (Git)** is ideal for *small, text-based, slowly changing structural instructions* where peer review, exact diffs, and permanent history matter. It is **unsuitable** for raw user rows (leaks private data forever, bloats history) or secrets (permanently exposed in past commits).
- **Managed Cloud PostgreSQL** holds *mutable, relational, high-concurrency live state* requiring strict keys, transactions, and instant queries.
- **Secret Store (with Environment Scoping)** keeps *credentials* encrypted at rest and injected strictly into authorized jobs at runtime—never entering files or logs.
- **Artifact Storage** bridges *time and compute boundaries*, letting a backup created on Sunday be retrieved cold by a fresh restore-drill machine weeks later without putting data into Git or paying for separate object storage. Its trade-off is a hard **90-day expiry** and coupling to the repository itself.
- **Ephemeral Containers & Temporary Directories** isolate *untrusted or destructive tests* (broken SQL, negative corruption drills, restore checks) so nothing ever touches live storage or contaminates subsequent runs.

---

## 4. Conceptual Data Model (Entities & Relationships)

### 4.1 Control-Plane Entity Relationship Diagram

This diagram models the real operational entities managed by `supabase-gitops` and how they link together:

```mermaid
erDiagram
    MIGRATION_FILE ||--o| REMOTE_HISTORY_ENTRY : "tracked_by_version"
    MIGRATION_FILE }o--o| GENERATED_DOC : "introspected_into"
    REMOTE_HISTORY_ENTRY }o--o{ LIVE_APP_SCHEMA : "shapes"
    LIVE_APP_SCHEMA ||--o{ ENCRYPTED_BACKUP_BUNDLE : "exported_to_public_only"
    LIVE_APP_SCHEMA ||--o{ PREDEPLOY_SNAPSHOT : "snapshotted_before_push"
    LIVE_APP_SCHEMA ||--o{ TYPE_CONTRACT : "reflected_in"
    ENCRYPTED_BACKUP_BUNDLE ||--|| CHECKSUM_SIDECAR : "verified_by"
    ENCRYPTED_BACKUP_BUNDLE ||--|| BACKUP_MANIFEST : "described_by"
    ENCRYPTED_BACKUP_BUNDLE ||--o{ RESTORE_DRILL_RUN : "tested_by"
    LIVE_APP_SCHEMA ||--o{ KEEP_ALIVE_PROBE : "checked_by"
```

### 4.2 Conceptual Records (Control Plane)

**Entity: Migration File (Desired Structural Step)** — Lives in Git; represents one atomic step of schema evolution.

| Version Stamp | Descriptive Name | Origin | Immutable Once Applied? |
|---|---|---|---|
| `20261201090000` | `initial_baseline` | Operator baseline dump | Yes (never edit applied files) |
| `20261205143022` | `add_orders` | Developer pull request | Yes |
| `20261210081500` | `remote_schema` | Reverse drift capture bot | Yes (consolidated diff) |

**Entity: Remote History Entry (Actual Applied Record)** — Lives inside the database's internal migration tracking table; records which versions the target database believes have executed.

| Version Stamp | Status | Optional Stored SQL | Target Environment |
|---|---|---|---|
| `20261201090000` | Applied (marked via baseline repair) | Absent or baseline record | Production |
| `20261205143022` | Applied | Present (or CLI-dependent) | Staging / Production |
| `20261115000000` | Reverted (legacy reconciled) | Absent | Production |

**Entity: Encrypted Backup Bundle + Metadata** — Lives in Artifact Storage (90 days); captures application rows *without* entering Git.

| Bundle Timestamp | Scope | Cipher | Checksum (SHA-256) | Git Commit | Retention |
|---|---|---|---|---|---|
| `20261220_020000` | `public` only | AES-256 | `a94f...c201` | `88e514e` | 90 days |

*What is deliberately **missing** from the manifest:* per-table names, expected row counts, and foreign-key counts. That means the manifest proves **which file** was created and **when**, not **how many rows** every table must contain after restoration.

### 4.3 Residual Sample Application Schema (Illustrative Template Model)

Although no active migration files ship in the repository, its sample seed file and type definitions depict a simple two-table domain model *(while historical demonstration summaries depict a slightly different variant linking profiles to projects rather than user settings)*:

```mermaid
erDiagram
    PROFILES ||--o{ USER_SETTINGS : "has_settings"

    PROFILES {
        uuid id PK
        text username
        text full_name
        text avatar_url
        text website
        timestamp created_at
        timestamp updated_at
    }

    USER_SETTINGS {
        uuid id PK
        uuid profile_id FK
        text theme
        boolean notifications_enabled
        timestamp created_at
        timestamp updated_at
    }
```

**Sample Conceptual Records (from the repository's sample fixture data):**

| Profile ID (short) | Username | Full Name | Linked Setting Theme | Notifications? |
|---|---|---|---|---|
| `...0001` | `johndoe` | John Doe | `dark` | Enabled |
| `...0002` | `janedoe` | Jane Doe | `light` | Disabled |
| `...0003` | `alice` | Alice Developer | `system` | Enabled |

Notice two instructive data-engineering details in that sample fixture:
- It uses **upsert / conflict-safe loading** (updating existing names on username conflict, or ignoring duplicate setting IDs) so reloading sample data stays **idempotent** rather than crashing on duplicates.
- Its foreign key points `user_settings → profiles`, enforcing that no settings record can exist for a nonexistent profile.

---

## 5. CRUD Operations Across the System

Mapping **Create, Read, Update, Delete** across control-plane entities clarifies *who is allowed to touch what*:

| Entity | Create | Read | Update | Delete |
|---|---|---|---|---|
| **Migration File** | Developer PR or Drift Capture Bot | All PR checks, Deploy, Promote, Drift, Doc Generator | Never (append-only convention; edits only before apply) | Manual developer removal only |
| **Remote History Entry** | Forward Deploy / Promote push, or manual Baseline repair | Drift Detector, Capture Classifier, Deploy Audit, Verify | Status flipped (`applied`/`reverted`) by manual repair or silent Promote auto-repair | Rare manual DB admin action |
| **Application Rows (`public`)** | End-user app (outside this repo) or seed fixture in sandbox | Encrypted Backup Creator, Restore Verifier, Keep-Alive (count only) | End-user app (or synthetic probe in sandbox) | End-user app (never by backup/audit jobs) |
| **Encrypted Backup Bundle** | Backup Creator (or Restore Drill on-demand fallback) | Restore Drill / Operator manual download | Never (immutable artifact) | Auto-purged after **90 days** |
| **Pre-Deploy Snapshot** | Single-Stage Deploy & Two-Stage Promote | Operator during emergency recovery | Never (immutable artifact) | Auto-purged after **14–30 days** |
| **Docs & Type Contracts** | Schema Doc Gen, Type Gen (standalone or inline) | Developers, frontend/backend builds | Overwritten when schema changes | Manual removal |
| **Sandbox Container Data** | Sandbox Bootstrap + migrations + synthetic probe | Audit/Advisor/Doc/Restore scripts | Synthetic probe updates User A/B test rows | Completely destroyed on job exit |

---

## 6. Entity Lifecycles & State Machines

### 6.1 Migration File & Remote Synchronization Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Drafted: Developer writes file<br/>(or Drift Capture creates diff)
    Drafted --> PRValidated: Linting, RLS, Advisor & Preview run
    PRValidated --> Rejected: Bad filename / missing RLS / SQL error
    Rejected --> Drafted: Developer fixes & pushes update
    PRValidated --> Committed: PR merged to default branch
    Committed --> Pending: Preview confirms version<br/>absent from remote history
    Committed --> BlockedMismatch: Deploy sees unknown remote versions
    BlockedMismatch --> Pending: Operator repairs history or baselines
    Pending --> Applied: Push succeeds & history updated
    Pending --> RolledBack: Transactional DDL error<br/>(partial risk if non-transactional)
    Applied --> Reverted: Manual repair OR silent<br/>Promote auto-revert (if missing locally)
    Applied --> [*]
```

- **Terminal / Steady State:** `Applied` on both local Git and every target environment.
- **Dangerous Transition to Watch:** `Applied → Reverted` occurs **silently** inside Two-Stage Production Promotion whenever a remote version lacks a local file—marking history reverted without rolling back the underlying table changes!

### 6.2 Encrypted Backup Bundle Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Streaming: Backup job starts<br/>(passphrase >= 16 chars verified)
    Streaming --> FailedNoArtifact: DB unreachable / pipe failure
    Streaming --> Packaged: AES-256 encrypted + SHA-256<br/>+ JSON manifest written
    Packaged --> Stored90d: Uploaded to Artifact Storage
    Stored90d --> DownloadedForDrill: Monthly drill or manual recovery
    DownloadedForDrill --> TamperRejected: SHA-256 mismatch<br/>(aborts before decrypt)
    DownloadedForDrill --> DecryptFailed: Wrong passphrase / corrupt ciphertext
    DownloadedForDrill --> VerifiedRestore: Restored & checks passed<br/>(plaintext purged after)
    Stored90d --> ExpiredPurged: Age > 90 days<br/>(platform auto-delete)
    ExpiredPurged --> [*]
```

- **Important Persistence Distinction:** `Stored90d` is **not** permanent archival storage. After 90 days—or if the repository itself is deleted—the bundle vanishes forever unless replicated externally (e.g., to object storage with immutability locks).

### 6.3 Ephemeral Sandbox Database Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Absent
    Absent --> Starting: Runner launches PG 17 container
    Starting --> Ready: Readiness poll passes<br/>(pg_isready + SELECT 1)
    Ready --> Bootstrapped: Mock roles, schemas<br/>(& optional helpers) created
    Bootstrapped --> Populated: Migrations / backup SQL loaded
    Populated --> Inspected: Checks, audits, docs, or restore run
    Inspected --> Destroyed: Always-run cleanup trap stops & removes
    Starting --> Destroyed: Job timeout (10-15m)
    Populated --> Destroyed: SQL error halts execution
    Destroyed --> [*]
```

- Every sandbox starts from zero and ends at zero. No business or test data ever persists across runs.

### 6.4 Derived Contract (Docs & Type Definitions) Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Current: Matches committed/live schema
    Current --> Stale: Migration merged or DB altered
    Stale --> Regenerating: Doc Gen or Type Gen runs
    Regenerating --> AbortedSafe: Empty output caught<br/>(Docs & Standalone Types ONLY)
    AbortedSafe --> Stale: Previous valid file preserved
    Regenerating --> CorruptedEmpty: Empty output NOT caught<br/>(Inline Deploy/Promote Types!)
    Regenerating --> Current: Output valid -> artifact saved<br/>& bot commits if changed
```

### 6.5 Free-Tier Hosted Database Availability Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Active: Queries executing normally
    Active --> IdleCounting: 0 query activity
    IdleCounting --> Active: Keep-Alive heartbeat<br/>(every 3d) resets 7-day timer
    IdleCounting --> Paused: 7 consecutive idle days<br/>(if schedules disabled)
    Paused --> Restoring: Operator manually clicks<br/>Restore in cloud dashboard
    Restoring --> Active: Instance resumes (1-2 min)
```

---

## 7. Caching, Transactions, Locking & Synchronization

Because this is an automation system rather than a web application with a Redis cache or read replicas, each classic database concern shows up in a very specific form:

| Mechanism | Implemented? | Actual Project Behavior & Caveat |
|---|---|---|
| **Application Caching** | **No** | No query cache, CDN, or Redis layer exists. Every check queries fresh state. (Docker container images are cached transiently only if the runner platform caches them.) |
| **Transactions (Writes / Migrations)** | **Partial** | Every SQL client call sets stop-on-error. PostgreSQL wraps most structural DDL in automatic transactions so failures roll back cleanly—**except** non-transactional statements (concurrent indexes, vacuum, certain enum edits). The local migration test explicitly verifies rollback on a synthetic failing transaction. |
| **Transactions (Restore Drill)** | **Gap** | The manual recovery runbook recommends `--single-transaction` for all-or-nothing restores, **but** the automated restore drill omits it—meaning a mid-restore failure leaves earlier tables inside the disposable container (harmless only because the container is destroyed immediately afterward). |
| **Locking / Concurrency** | **Yes (Workflow Level)** | Eleven workflows declare named concurrency locks (8 serialize mutations FIFO; 3 cancel older PR checks). Two workflows (linting, drift alert) omit locks. PostgreSQL itself manages row/table locks during DDL pushes. |
| **Synchronization** | **Eventual / Manual** | Two stores must stay synchronized: **Git** and **Live DB**. Forward sync (`Git → DB`) runs on deploy/promote. Reverse sync (`DB → Git`) is **manual**, never automatic. Bot commits back to Git use optimistic rebase-before-push. |
| **Backup Point-in-Time Consistency** | **Logical Snapshot** | PostgreSQL's `pg_dump` uses **MVCC** (Multi-Version Concurrency Control—each running transaction sees one frozen consistent snapshot of all rows) so the exported `public` schema is internally consistent *within `public`*, **not** coordinated atomically with `auth`, `storage`, or `vault` (which are excluded). |

---

## 8. Data Consistency, Validation, Protection & Crash Survival

### Data Consistency Guarantees vs. Actual Gaps
- **Guaranteed:** Referential integrity within restored `public` schemas (invalid constraints/indexes fail verification); strict monotonic migration timestamps during single-stage deployment; rejection of empty/comment-only/leading-DML generated drift files; blocking of unrecognized remote history in single-stage deployment; zero-drift-error masking (CLI errors never pretend "no drift").
- **Not Guaranteed (Important Gaps):**
  - *Row-count completeness on restore:* Restores assert only `table count ≥ 1`, not exact match against a backup-time row manifest.
  - *Cross-schema integrity:* Backing up only `public` means foreign keys referencing `auth.users(id)` can break or dangle if restored onto a fresh database without first restoring `auth.users` separately via Supabase's Management API!
  - *Staging-vs-production isolation:* Skipped silently if the production secret is scoped exclusively inside the `production` environment; misses pooler/direct DNS aliases.
  - *Idempotent migration re-runs:* Local migration testing applies migrations once, not twice.
  - *Strong security proof on real tables:* RLS audit proves engine enforcement on a synthetic probe table, not full `SELECT`/`UPDATE`/`DELETE` tenant isolation on every application table.

### Data Protection Summary
- **At Rest (Live DB):** Managed by Supabase PostgreSQL encryption and RLS (enforced as mandatory gate for all `public` tables).
- **At Rest (Backups):** AES-256 symmetric encryption + SHA-256 integrity sidecar inside a **mandatory private repository**.
- **At Rest (Pre-Deploy Snapshots):** **Plaintext SQL schema** stored for 14–30 days in Artifact Storage (schema structure only, no user rows—still sensitive if repo were public!).
- **In Transit:** TLS over TCP to hosted Supabase; HTTPS for APIs and webhooks; in-memory Unix pipe during backup export; private file descriptor `3` for GPG passphrase. *(Database connection URLs containing passwords remain visible in client CLI process arguments during execution.)*
- **On Runner Cleanup:** Decrypted restore plaintext is unconditionally deleted in cleanup steps/traps even on crash.

### What Survives Crashes, Restarts & Outages?

| Failure Scenario | What Survives | What Is Lost / Needs Recovery |
|---|---|---|
| **Runner VM crashes mid-job** | Git history, committed migrations, live DB state (transactional DDL rolls back), previous Artifacts, Secrets | Current run's in-progress temp files; must re-run job (non-transactional DDL requires snapshot repair) |
| **Live DB crashes / corrupted** | Git migrations (structure), last 90d encrypted `public` backup bundles, last 30d pre-deploy snapshots | Changes written *after* the last backup; **`auth` users, `storage` files, and `vault` secrets** (unless backed up separately!) |
| **Free-tier DB paused (idle >7d)** | All schema & data preserved by Supabase | Live availability until operator clicks Restore in dashboard |
| **Git repository deleted** | Live Supabase DB continues serving traffic | **All** migration history, docs, workflows, AND **all** Artifact Storage backups (coupled to the repository!) |
| **Backup passphrase lost** | Live DB continues running | Every existing `.sql.gpg` backup becomes **permanently unreadable** (no backdoor exists in AES-256) |

---

## 9. End-to-End Conceptual Data Flow Summary

```mermaid
flowchart LR
    subgraph Permanent["Permanent Durable Stores"]
        GIT[("Git Repository<br/>(DDL, Docs, Types, Config)")]
        SEC[("Encrypted Secret Store")]
        DB[("Supabase PostgreSQL<br/>(public + history table)")]
        PLAT[("Excluded Platform Data<br/>(auth, storage, vault)")]
    end

    subgraph Expiring["Expiring Artifact Store"]
        ENC[("Encrypted public Backup<br/>+ SHA-256 + manifest (90d)")]
        SNAP[("Plaintext Schema Snapshots<br/>(14d staging / 30d prod)")]
    end

    subgraph Transient["Ephemeral Runner Memory / Disk"]
        SB[("Disposable PG 17 Sandbox<br/>(destroyed on exit)")]
        DEC["Temp Decrypted SQL<br/>(purged on exit)"]
    end

    GIT -->|"DDL instructions"| SB
    GIT -->|"Approved DDL"| DB
    DB -->|"Captured DDL (no DML)"| GIT
    DB -->|"public stream + AES-256"| ENC
    DB -->|"Schema snapshot"| SNAP
    DB -->|"Catalog metadata"| GIT
    ENC -->|"Download + SHA-256 check"| DEC
    DEC -->|"Restore & verify"| SB
    SEC -.->|"Transient runtime injection"| SB
    SEC -.->|"Passphrase (fd 3) & DB URI"| DB
```

Look at that diagram and notice the single most important invariant in the entire data architecture: **no arrow carries live customer rows into Git**, and **no arrow carries data out of the excluded platform schemas (`auth`, `storage`, `vault`) into the backup store**.

---

## 10. Data Lifecycle, Consistency & Recovery Self-Check

Test your mastery of the data architecture before checking the brief answers below:

1. **If a developer restores a valid `public`-schema backup into a brand-new empty Supabase project, why might foreign keys referencing user accounts break even though the backup passed its monthly restore drill?**
2. **Explain why `supabase-gitops` stores migration files in Git, encrypted backups in Artifact Storage, and connection passwords in the Secret Store—rather than putting all three in Git.**
3. **Why does losing the backup encryption passphrase make every archived backup permanently unrecoverable even though the SHA-256 checksums still match?**
4. **What happens to a repository's encrypted backups if someone accidentally deletes the GitHub repository itself?**
5. **Contrast what happens to `types/database.types.ts` if type introspection returns empty output during the *standalone* type-generation workflow versus during the *deployment* workflow.**
6. **Suppose a table in `public` is updated by a live customer at 02:00:05 while `pg_dump` started at 02:00:00. Does the backup contain a half-updated broken table? Why or why not?**
7. **In the Two-Stage Promotion pipeline, what subtle state inconsistency can occur if someone applied a migration manually on production and then forgot to add its file to Git before promoting?**

<details>
<summary><strong>Check Your Answers</strong></summary>

1. **Cross-schema exclusion.** Backups are scoped strictly to `public`. Supabase's `auth.users` table is excluded, so any `public` foreign key referencing `auth.users(id)` has missing target rows until authentication users are exported and restored separately.
2. **Different lifespans, sizes, and threat models.** Git keeps every revision forever—ideal for small text DDL, catastrophic for secrets (permanent leak) and live user rows (permanent privacy leak + bloat). Artifact Storage expires binary dumps after 90 days, and the Secret Store encrypts credentials and injects them only when authorized.
3. **Hashing verifies integrity, not recoverability.** SHA-256 proves the ciphertext has not changed since creation, while AES-256 without the matching passphrase has no backdoor or recovery mechanism.
4. **Coupled retention.** GitHub Actions Artifacts belong to the repository; deleting the repository deletes every stored backup bundle along with it (which is why off-site immutable object storage is recommended for long-term DR).
5. **Atomic guard vs. overwrite.** Standalone type generation writes to a temporary file, detects zero bytes, deletes it, and preserves the valid committed file. The inline step inside Deploy/Promote writes straight to the target path without a non-empty guard, risking overwriting valid types with an empty file.
6. **No—MVCC snapshot consistency.** PostgreSQL's `pg_dump` reads a single frozen snapshot of `public` as of the start of its transaction, so concurrent customer writes after 02:00:00 do not tear or corrupt the exported rows (though writes after 02:00:00 are simply absent until the next backup).
7. **Silent history divergence.** Production promotion marks the unknown remote version as `reverted` inside the tracking table (suppressing errors) without undoing the actual DDL change on the tables—making the history table disagree with the physical schema.

</details>

