# Phase 9: Visual Architecture & Diagram-Based Learning Guide — `supabase-gitops`

> **How to Use This Guide**  
> This self-contained atlas contains **16 focused diagrams** covering every architectural angle of `supabase-gitops`—from a 10-second whiteboard sketch to deep component coupling, sequences, data flows, state machines, concurrency, networking, failures, deployment, algorithms, and trust boundaries. Every diagram represents the **actual verified implementation** (conceptual simplifications are labeled explicitly). No file names, class names, or function names are required to understand any diagram.
>
> **Legend of Visual Conventions:** Solid arrows represent active runtime requests, data writes, or control transitions. Dotted arrows represent optional, asynchronous, conditional, or currently unused links. Every diagram ends with **how to draw it from first principles** and a **natural spoken explanation** ready for a technical interview.

---

## Diagram 1 — System Context (Level 0)

**What it represents:** The outermost boundary separating `supabase-gitops` from external people, clocks, cloud platforms, and notification channels.  
**When it is useful:** Opening any design review, README overview, or interview explanation to establish *what the system is and is not* in 30 seconds.

```mermaid
flowchart LR
    DEV["Developer or Operator"]
    CLK["Optional Calendar Clock"]
    SYS["Supabase GitOps Automation"]
    DB["Hosted Supabase PostgreSQL"]
    GH["Code Hosting and Artifact Platform"]
    CHAT["Optional Team Chat Webhook"]

    DEV -->|"Schema proposals, confirmations, dashboard edits"| SYS
    CLK -->|"Scheduled wake-up ticks"| SYS
    SYS -->|"Migrations, audits, exports, heartbeats"| DB
    DB -->|"History, metadata, public rows, health"| SYS
    SYS -->|"Docs, types, captured SQL, encrypted bundles"| GH
    SYS -.->|"Optional status JSON"| CHAT
```

**Elements:** *Developer or Operator* drives human workflows (proposing changes, approving rollouts, editing tables in the cloud dashboard); *Optional Calendar Clock* fires weekly/monthly/3-day timers once opted in; *Supabase GitOps Automation* is the entire control-plane logic; *Hosted Supabase PostgreSQL* holds live schema and customer data; *Code Hosting and Artifact Platform* supplies version control, ephemeral compute, secret storage, and 90-day artifacts; *Optional Team Chat Webhook* receives alerts.  
**Connections:** Human/clock triggers enter left; bidirectional SQL/export traffic links right to Supabase; outputs and state persist to the hosting platform; optional dotted alert leaves to chat.  
**Step-by-step:** (1) An actor or clock triggers an event. (2) Automation wakes transiently and reads rules/secrets from the hosting platform. (3) It checks, migrates, exports, or pings Supabase. (4) It writes updated artifacts/commits back to the hosting platform and optionally notifies chat. End users never touch this box.  
**Blank-sheet reconstruction:** Start with one central box. Put the two event sources on the left (humans, clock), the two required cloud dependencies on the right/bottom (Supabase DB, Git hosting platform), and one dotted optional output (chat).  
**Spoken interview explanation:** *"This project isn't a user-facing web app—it's an event-driven database automation control plane. Developers and optional schedules trigger workflows that inspect, migrate, back up, or monitor a hosted Supabase PostgreSQL database, saving versioned changes and encrypted artifacts back to a private GitHub repository with optional webhook alerts."*

---

## Diagram 2 — Simplified High-Level Architecture (Level 1)

**What it represents:** Opens the central box into its **six logical subsystems** orbiting one passive Versioned Control Store. *(Conceptual simplification: omits internal helper scripts, individual workflows, and duplicated links.)*  
**When it is useful:** Explaining core responsibilities and why boundaries exist before discussing detailed interactions.

```mermaid
flowchart TB
    STORE["Versioned Control Store"]
    S1["1. Validation and Quality Gates"]
    S2["2. Controlled Delivery"]
    S3["3. Drift Reconciliation"]
    S4["4. Resilience and Recovery"]
    S5["5. Contract and Doc Sync"]
    S6["6. Availability Monitoring"]
    DB["Hosted Supabase Databases"]
    ART["Expiring Artifact Storage"]

    STORE -->|"Proposed SQL"| S1
    STORE -->|"Approved SQL and secrets"| S2
    STORE -->|"Local baseline"| S3
    S3 -->|"Captured SQL diff"| STORE
    STORE -->|"Committed SQL"| S5
    S5 -->|"Docs and type contracts"| STORE
    S2 -->|"Inline type refresh"| STORE

    S2 -->|"Forward migrations and dumps"| DB
    S3 -->|"Read-only drift checks"| DB
    S4 -->|"Read-only public export"| DB
    S6 -->|"Heartbeat query"| DB

    S2 -->|"Plaintext pre-deploy snapshots"| ART
    S4 -->|"Encrypted backup bundle"| ART
    ART -->|"Latest bundle for cold drill"| S4
```

**Elements:** *Versioned Control Store* holds ordered SQL, configs, secrets, docs, and types. The six subsystems isolate validation (no prod writes), forward delivery (`Git -> DB`), reverse drift (`DB -> Git`), encrypted backup/restore drills, schema doc/type sync, and free-tier keep-alive monitoring. *Expiring Artifact Storage* holds 14–90 day bundles outside Git.  
**Connections:** Solid links trace data and control flow across Git, live DBs, and Artifact Storage. Notice *S1* never mutates production, and *S4* connects to the database read-only while testing restores cold from *ART*.  
**Step-by-step:** Proposed changes enter *S1* before merge; approved changes flow forward via *S2* (saving snapshots to *ART*) and refresh docs via *S5*. Manual dashboard edits are caught and pulled back by *S3*. *S4* exports encrypted copies to *ART* and independently drills restoration. *S6* keeps free-tier databases awake.  
**Blank-sheet reconstruction:** Draw the central Git store, ring it with six numbered boxes grouped by direction (validate, forward, reverse, backup/DR, docs/types, keep-alive), then attach Supabase DB on one side and Artifact Storage on the other.  
**Spoken interview explanation:** *"Internally, all workflows group into six logical subsystems around the Git repository: PR quality gates, forward deployment/promotion, reverse drift capture, encrypted backup and restore drills, living docs/type generation, and a keep-alive sentinel. Splitting them separates uncredentialed checks from mutating deployments and read-only backups."*

---

## Diagram 3 — Detailed Component Architecture & Coupling (Level 2)

**What it represents:** Expands each subsystem into its real logical components, explicitly showing **shared reuse vs. duplication** and the **unused reusable type-generation link**.  
**When it is useful:** Conducting architecture reviews, refactoring discussions, or explaining real maintenance trade-offs honestly.

```mermaid
flowchart TB
    subgraph S1["Validation and Quality Gates"]
        LINT["Migration Linter"]
        RLS["Security Auditor"]
        ADV["Performance Advisor"]
        PREV["PR Preview Manager"]
    end

    subgraph S2["Controlled Delivery"]
        DEP["Single-Stage Deployer"]
        PROM["Two-Stage Promoter"]
    end

    subgraph S3["Drift Reconciliation"]
        DA["Drift Detector"]
        CAP["Reverse Drift Capturer"]
    end

    subgraph S4["Resilience and Recovery"]
        BKP["Encrypted Backup Creator"]
        RST["Restore Drill Verifier"]
        NEG["Negative Failure Tester"]
    end

    subgraph S5["Contract and Doc Sync"]
        DOC["Schema Doc Generator"]
        TYP["Standalone Type Generator"]
    end

    subgraph S6["Availability Monitoring"]
        KA["Keep-Alive Sentinel"]
    end

    HELP["Shared Sandbox Helper"]
    INLINE["Duplicated Inline Container Setup"]

    HELP -->|"Standard PG 17 bootstrap"| ADV
    HELP -->|"Standard PG 17 bootstrap"| DOC
    HELP -.->|"Optional ephemeral staging"| PROM

    INLINE --> LINT
    INLINE --> RLS
    INLINE --> PREV
    INLINE --> RST

    RST -->|"Runs 4 failure scenarios"| NEG
    DEP -.->|"Expected reusable call (UNUSED)"| TYP
    PROM -.->|"Expected reusable call (UNUSED)"| TYP
```

**Elements:** Shows all 13 workflow components plus the *Negative Failure Tester* helper and *Shared Sandbox Helper*. *Duplicated Inline Container Setup* represents four components bootstrapping PostgreSQL 17 independently instead of calling the shared helper.  
**Connections:** Solid arrows show real runtime invocation; dotted arrows highlight *unused* reusable interfaces (both deploy pipelines generate types inline without the standalone empty-file guard) and conditional reuse (ephemeral staging).  
**Step-by-step:** Start with the six clusters, add the *Shared Sandbox Helper* feeding three consumers, contrast it with the four inline duplicates, connect *Restore Drill Verifier* to *Negative Failure Tester*, and mark the bypassed *Standalone Type Generator* link.  
**Blank-sheet reconstruction:** List the 6 subsystem boxes, count 4-2-2-3-2-1 components inside them (14 logical boxes total), then add the shared helper vs. inline duplication hub underneath to remember the real coupling picture.  
**Spoken interview explanation:** *"Every box here is a transient workflow or helper—not a microservice. A key architectural observation is partial consolidation: the shared sandbox helper powers three consumers, while four others still duplicate container setup inline, and both deploy pipelines inline type generation instead of calling the standalone reusable workflow, accidentally bypassing its empty-file guard."*

---

## Diagram 4 — Sequence: Pull-Request Validation (4 Parallel Tracks)

**What it represents:** Concurrent execution of all four PR checks when a developer submits (and later updates) a migration proposal.  
**When it is useful:** Explaining parallelism, superseding cancellation, and why PR checks behave differently from deployment checks.

```mermaid
sequenceDiagram
    actor Dev as Developer
    participant CP as Control Plane
    participant L as Migration Linter
    participant S as Security Auditor
    participant P as Performance Advisor
    participant V as PR Preview Manager
    participant EXT as Cloud API or Live DB

    Dev->>CP: Open PR with new SQL migration
    par Four Concurrent Runners
        CP->>L: Track A (uncredentialed, NO cancel lock)
        L->>L: Format regex, line-start drop scan, single-pass replay, rollback probe
        L-->>CP: Pass or Fail plus warnings
    and
        CP->>S: Track B (uncredentialed, cancel older)
        S->>S: Sandbox PG 17, synthetic probe, RLS-off gate, warnings
        S-->>CP: Fail if RLS off, warn on lockout or broad writes
    and
        CP->>P: Track C (cancel older)
        P->>P: Sandbox PG 17, missing PK and unindexed FK checks
        P->>EXT: Schema lint (live DB if secret visible, else sandbox)
        P-->>CP: Summary (green even on lint error)
    and
        CP->>V: Track D (cancel older)
        alt Both Cloud API tokens configured
            V->>EXT: Create or update preview branch (errors swallowed)
        else No API tokens
            V->>V: Sandbox PG 17 replay, count tables, destroy
        end
        V-->>CP: Summary (no PR comment posted)
    end
```

**Elements:** Developer, Control Plane, four independent ephemeral runners, and optional external services.  
**Connections:** One PR event fans out into four parallel tracks. Track C optionally reads a live DB secret on same-repo PRs; Track D optionally calls Supabase's Management API.  
**Step-by-step:** Open PR triggers all four simultaneously. Track A validates naming/SQL once in a container without checking monotonic timestamps. Track B gates on RLS enabled and runs synthetic + blank-insert probes. Track C reports PK/FK gaps and runs lint (without failing on lint errors). Track D picks Cloud Mode or local fallback. A second push cancels Tracks B, C, and D—leaving Track A running both commits.  
**Blank-sheet reconstruction:** Draw four horizontal swimlanes starting from one `par` fork. Label each lane with two tags: *cancels older?* (No, Yes, Yes, Yes) and *can see secrets?* (No, No, Same-repo only, Same-repo only).  
**Spoken interview explanation:** *"Opening a migration PR fans out to four independent runner VMs concurrently. Two stay strictly uncredentialed, while the advisor and preview manager can see optional secrets on same-repo PRs. Three tracks cancel superseded runs when new commits arrive, though migration linting lacks a concurrency lock—and schema lint errors currently warn without failing the build."*

---

## Diagram 5 — Sequence: Forward Delivery & Two-Stage Promotion

**What it represents:** Contrasts **Single-Stage Forward Deployment** (strict history blocking) with **Two-Stage Promotion** (staging gate, approval pause, and silent production auto-revert).  
**When it is useful:** Explaining release safety, human approval gates, and the exact divergence between the two deployment paths.

```mermaid
sequenceDiagram
    actor Op as Operator
    actor Rev as Reviewer
    participant STG as Staging Stage
    participant SDB as Staging or Ephemeral DB
    participant PRD as Production Stage
    participant PDB as Production DB
    participant ART as Artifact Storage
    participant GIT as Version Control

    Op->>STG: Trigger Promotion (confirm = promote)
    STG->>STG: Require staging URI (fail closed unless ephemeral opt-in)
    STG->>STG: Host collision check (skipped if prod secret hidden)
    STG->>SDB: Dump snapshot, push migrations, verify list
    STG->>ART: Save plaintext staging snapshot (14d)
    STG-->>Rev: Pause at Production Approval Gate
    Rev-->>PRD: Approve rollout
    PRD->>PDB: Compare remote vs local history
    opt Unknown remote versions exist
        PRD->>PDB: Silently mark reverted (differs from Single-Stage!)
    end
    PRD->>PDB: Dump snapshot, push migrations, verify list
    PRD->>ART: Save plaintext production snapshot (30d)
    PRD->>GIT: Inline type refresh and commit (no empty-file guard)
```

**Elements:** Operator, Reviewer, Staging Runner, Staging/Ephemeral DB, Production Runner, Production DB, Artifact Storage, Version Control. *(Simplification: Single-Stage Deploy omits Staging/Reviewer and adds monotonic timestamp checking, blocking history audit, and non-empty dump verification.)*  
**Connections:** Sequential handoff enforced by job dependency and environment approval gate; snapshots flow to Artifact Storage; type updates commit back to Git.  
**Step-by-step:** Operator triggers promotion → Staging validates secret isolation (failing closed if missing) → deploys and snapshots → pauses for human approval → Production audits history (silently reverting unmanaged remote versions in Promotion, whereas Single-Stage Deploy blocks!) → snapshots, pushes, verifies, and commits inline types.  
**Blank-sheet reconstruction:** Draw `Operator -> Staging -> [Approval Gate] -> Production -> Git Types`, with snapshot arrows dropping downward into Artifact Storage at both stages. Mark the exact two differences vs. Single-Stage Deploy right beside the Production box.  
**Spoken interview explanation:** *"Promotion enforces a staging-before-production chain with a protected environment approval gate between them. Staging fails closed if its secret is missing—though its hostname-collision check is skipped if the production secret is scoped solely to the production environment. Notice one key inconsistency: Single-Stage Deploy blocks on unrecognized remote history, whereas Promotion silently marks unknown versions reverted."*

---

## Diagram 6 — Sequence: Reverse Schema Drift Capture

**What it represents:** How manual edits made in the Supabase web dashboard are safely turned back into versioned SQL migration files.  
**When it is useful:** Explaining bi-directional GitOps reconciliation and how data rows are prevented from leaking into Git.

```mermaid
sequenceDiagram
    actor Op as Operator
    participant DB as Live Supabase DB
    participant CAP as Drift Capture Runner
    participant SH as Shadow PG 17 Container
    participant GIT as Version Control

    Op->>DB: Manual table edit via web dashboard
    Op->>CAP: Trigger capture (confirm = capture)
    CAP->>DB: Query migration history
    DB-->>CAP: Remote version set
    CAP->>CAP: Run 4-case classifier (stop on UNPUSHED, Case C, Case B)
    CAP->>SH: Replay local migrations from scratch
    CAP->>DB: Compare live schema against shadow DB
    SH-->>CAP: Generate consolidated DDL diff file
    CAP->>CAP: Reject empty, comment-only, or leading DML
    CAP->>GIT: Commit, rebase-pull, and push migration file
```

**Elements:** Operator, Live DB, Drift Capture Runner (20-min timeout), CLI-managed Shadow PG 17 Container, Version Control.  
**Connections:** Read-only history and schema comparison against Live DB; internal replay inside Shadow DB; write-back commit only to Git.  
**Step-by-step:** Dashboard edits live schema → operator explicitly confirms capture → runner compares local vs. remote versions (aborting on ambiguity or missing SQL) → replays committed baseline in a shadow DB → computes consolidated diff (aborting loudly on any CLI error) → rejects empty/comment-only/leading-DML files → commits and pushes back to Git.  
**Blank-sheet reconstruction:** Trace the reverse horseshoe: `Dashboard -> Live DB -> Capture Runner <-> Shadow DB -> Safety Filter -> Git`. Put the 4-case classifier gate right before the shadow DB.  
**Spoken interview explanation:** *"Reverse capture runs strictly read-only against production. It first classifies local vs. remote migration history into four cases so it refuses to pull over ambiguous baselines, then replays local files into a shadow PostgreSQL container to compute a consolidated schema diff, strips out risk of data leaks by rejecting leading DML, and commits the new migration back to Git."*

---

## Diagram 7 — Sequence: Encrypted Backup & Cold Restore Drill

**What it represents:** Two completely disconnected scheduled runs linked **only** through expiring Artifact Storage—proving recovery cold.  
**When it is useful:** Explaining streaming encryption, secret handling, SHA-256 tamper verification, and cleanup discipline.

```mermaid
sequenceDiagram
    participant BKP as Backup Runner (Weekly)
    participant DB as Live Supabase DB
    participant ART as Artifact Storage (90d)
    participant RST as Restore Runner (Monthly)
    participant SB as Disposable PG 17
    participant NEG as Negative Test Suite

    BKP->>BKP: Validate passphrase >= 16 chars
    BKP->>DB: Logical export of public schema and rows
    DB-->>BKP: SQL stream via in-memory pipe
    BKP->>BKP: AES-256 encrypt (key via fd 3), SHA-256, JSON manifest
    BKP->>ART: Upload encrypted bundle

    ART-->>RST: Download latest bundle (or on-demand dump fallback)
    RST->>RST: Verify SHA-256 checksum (abort before decrypt on mismatch)
    RST->>RST: Decrypt via fd 3 to temp plaintext file
    RST->>SB: Restore SQL (stop on error, no single transaction)
    RST->>SB: Check tables >= 1, constraints, indexes, sample reads
    RST->>NEG: Test wrong key, corrupt bytes, 0-byte, bad SQL
    RST->>SB: Remove container and purge temp plaintext (always)
```

**Elements:** Weekly Backup Runner, Live DB, 90-day Artifact Store, Monthly Restore Runner, Disposable PG 17, Negative Test Suite.  
**Connections:** Top half writes encrypted bundle; blank gap represents days/weeks with **zero shared memory or disk**; bottom half downloads, checks hash, decrypts, restores, verifies, tests failures, and cleans up unconditionally.  
**Step-by-step:** Backup streams `public` SQL through memory straight into AES-256 encryption reading passphrase from FD `3`, creates `.sha256` and metadata manifest, uploads for 90 days. Weeks later, Restore checks the hash first, decrypts via FD `3` to temp disk, restores to a clean container, verifies structural health (without manifest row baselines!), runs 4 negative tests, and wipes plaintext.  
**Blank-sheet reconstruction:** Split the page horizontally into *Sunday (Create)* and *1st of Month (Prove)*. Draw **only one object** crossing the middle line: the encrypted bundle in Artifact Storage.  
**Spoken interview explanation:** *"Backups and restore drills are intentionally decoupled across time and runners. Backup streams only the public schema through a Unix pipe into AES-256 using file descriptor 3 so neither plaintext nor the passphrase hits disk or process args. Weeks later, a cold runner validates the SHA-256 digest before decrypting, restores into an isolated container, runs structural and negative tests, and unconditionally wipes decrypted temp files."*

---

## Diagram 8 — Data-Flow & Privacy-Separation Diagram

**What it represents:** Where the **five distinct classes of data** enter, move, rest, and stop—making the privacy and platform boundaries unmistakable.  
**When it is useful:** Security reviews, compliance questions, and explaining why customer rows never enter Git.

```mermaid
flowchart LR
    GIT["Permanent Git Repo: DDL, Docs, Types"]
    SEC["Secret Store: URIs, Keys, Tokens"]
    PUB["Live Supabase: public Schema and Rows"]
    PLAT["Excluded Platform: auth, storage, vault"]
    ART_ENC["Artifact Store 90d: Encrypted public Bundle"]
    ART_PLN["Artifact Store 14-30d: Plaintext Schema Snapshots"]
    TMP["Ephemeral Runner: Sandboxes and Decrypted Temp SQL"]

    GIT -->|"DDL instructions"| TMP
    GIT -->|"Approved DDL"| PUB
    PUB -->|"Captured DDL (no leading DML)"| GIT
    PUB -->|"Catalog metadata"| GIT
    PUB -->|"AES-256 stream (rows stay off Git)"| ART_ENC
    PUB -->|"Schema-only dump"| ART_PLN
    ART_ENC -->|"Hash check and decrypt"| TMP
    SEC -.->|"Runtime injection only"| TMP
    SEC -.->|"DB credentials and fd 3 key"| PUB
    PLAT x--x|"EXCLUDED from backups"| ART_ENC
```

**Elements:** Permanent Git, Secret Store, Live `public` schema, Excluded Platform schemas, 90d encrypted artifacts, 14–30d plaintext snapshots, Ephemeral runner storage.  
**Connections:** DDL moves bidirectionally between Git and DB; catalog metadata flows to Git; customer rows move **strictly** from `public` → encrypted artifact → ephemeral restore → deleted; `x--x` marks the hard backup exclusion boundary.  
**Step-by-step:** Trace every arrow by data class—ask *"can customer rows follow this arrow?"* Only `PUB -> ART_ENC -> TMP` carries rows, and `PLAT` has zero outgoing backup arrows.  
**Blank-sheet reconstruction:** Put four corner stores (`Git`, `Secrets`, `Live DB`, `Artifacts`) plus `Excluded Platform` below Live DB and `Ephemeral Runner` in the middle. Draw one arrow per data class and put an `X` on `Platform -> Artifacts`.  
**Spoken interview explanation:** *"The single most important invariant is data separation: DDL and catalog metadata live in Git, credentials stay in encrypted secrets, and customer rows move exclusively from the public schema through AES-256 into 90-day artifacts and disposable restore containers—never into Git. Platform schemas like auth, storage, and vault are explicitly outside this backup boundary."*

---

## Diagram 9 — Entity Relationship Diagrams (Two Distinct Data Layers)

**What it represents:** Separates **9A (the system's real control-plane entities)** from **9B (the residual sample application schema found in seed/type fixtures)**. *(Clarification: `supabase/migrations/` is currently empty; older demo logs show `profiles` to `projects` instead.)*  
**When it is useful:** Preventing newcomers from confusing the project's operational state with sample business tables.

### 9A — Control-Plane Entities (Actual System State)

```mermaid
erDiagram
    MIGRATION_FILE ||--o| REMOTE_HISTORY_ENTRY : "tracked_by_version"
    MIGRATION_FILE }o--o| SCHEMA_DOC : "introspected_into"
    REMOTE_HISTORY_ENTRY }o--o{ LIVE_APP_SCHEMA : "shapes"
    LIVE_APP_SCHEMA ||--o{ ENCRYPTED_BACKUP : "exported_to"
    LIVE_APP_SCHEMA ||--o{ PREDEPLOY_SNAPSHOT : "snapshotted_before_push"
    LIVE_APP_SCHEMA ||--o{ TYPE_CONTRACT : "reflected_in"
    ENCRYPTED_BACKUP ||--|| CHECKSUM_SIDECAR : "verified_by"
    ENCRYPTED_BACKUP ||--|| BACKUP_MANIFEST : "described_by"
    ENCRYPTED_BACKUP ||--o{ RESTORE_DRILL_RUN : "tested_by"
    LIVE_APP_SCHEMA ||--o{ KEEP_ALIVE_PROBE : "checked_by"
```

### 9B — Residual Sample Application Model (Illustrative Only)

```mermaid
erDiagram
    PROFILES ||--o{ USER_SETTINGS : "has_settings"

    PROFILES {
        uuid id PK
        text username
        text full_name
        text avatar_url
        text website
    }

    USER_SETTINGS {
        uuid id PK
        uuid profile_id FK
        text theme
        boolean notifications_enabled
    }
```

**Elements & Connections:** In **9A**, each migration file maps optionally to a remote history entry; the live `public` schema produces snapshots, type contracts, backups, and heartbeat probes; each backup pairs 1:1 with its SHA-256 sidecar and metadata manifest (no row/table counts inside!) and is exercised by restore drills. In **9B**, `user_settings` holds a foreign key referencing `profiles`.  
**Step-by-step:** Start from `MIGRATION_FILE -> REMOTE_HISTORY_ENTRY -> LIVE_APP_SCHEMA`, then branch off backups (`+ sidecar + manifest -> drill`), snapshots, docs, types, and probes.  
**Blank-sheet reconstruction:** Remember the spine (`File -> History -> Live Schema`) and draw the four branches radiating from `Live Schema`. Draw `9B` separately labeled *"illustrative leftover fixture."*  
**Spoken interview explanation:** *"Because this is a reusable automation template, its real entities are control-plane records—migration files, history entries, encrypted backups with checksum/manifest sidecars, snapshots, and derived contracts. The migrations folder ships empty, while sample seed and type files illustrate a simple profiles-to-user-settings schema."*

---

## Diagram 10 — State Machines: Core Entity Lifecycles

**What it represents:** Valid states and transitions for the three most consequential stateful entities in the system.  
**When it is useful:** Debugging stuck migrations, expired backups, or paused free-tier databases.

### 10A — Migration File & Sync Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Drafted
    Drafted --> PRValidated: PR checks run
    PRValidated --> Rejected: Lint, syntax, or RLS-off error
    Rejected --> Drafted: Author fixes
    PRValidated --> Committed: Merged
    Committed --> BlockedMismatch: Deploy sees unknown remote versions
    BlockedMismatch --> Pending: Operator repairs history
    Committed --> Pending: History clean
    Pending --> Applied: Push succeeds
    Pending --> RolledBack: Transactional DDL error
    Applied --> Reverted: Manual repair or Promote auto-revert
```

### 10B — Encrypted Backup Bundle Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Streaming
    Streaming --> Failed: DB error or pipe break
    Streaming --> Stored90d: Encrypted, hashed, uploaded
    Stored90d --> TamperRejected: SHA-256 mismatch
    Stored90d --> DecryptFailed: Bad key or corrupt bytes
    Stored90d --> VerifiedRestore: Loaded and checks passed
    Stored90d --> ExpiredPurged: Age over 90 days
    ExpiredPurged --> [*]
```

### 10C — Free-Tier Database Availability Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Active
    Active --> IdleCounting: Zero queries
    IdleCounting --> Active: Keep-Alive heartbeat every 3d
    IdleCounting --> Paused: 7 idle days
    Paused --> Active: Manual dashboard restore
```

**Elements & Connections:** Rounded boxes are durable or observable states; arrows are triggering events or guard failures. Notice `Applied -> Reverted` in **10A** marks the history row without undoing physical DDL, and `Stored90d -> ExpiredPurged` in **10B** is irreversible unless externally replicated.  
**Step-by-step:** Walk each entity left-to-right from creation to steady/terminal state, explicitly checking failure exits (rejection, rollback, tamper abort, expiry, idle pause).  
**Blank-sheet reconstruction:** For every stateful object, ask three questions: *How is it born? What is its happy steady state? How does it fail, revert, or expire?*  
**Spoken interview explanation:** *"Every key asset follows a tight state machine—migrations move from drafted to validated, pending, and applied (with a rollback or silent-revert edge case in promotion), backups age out permanently after 90 days if not replicated off-site, and free-tier databases transition to paused after seven idle days unless reset by the 3-day heartbeat."*

---

## Diagram 11 — Concurrency & Execution Scheduling

**What it represents:** How simultaneous events are scheduled, serialized, canceled, or left unguarded across workflows.  
**When it is useful:** Answering *"what happens when two people click at once?"*

```mermaid
flowchart TD
    EV["Incoming Events"]
    EV --> SER["Serialized Queue (never cancel)"]
    EV --> CAN["Cancel Superseded (same ref or PR)"]
    EV --> NONE["No Concurrency Lock"]

    SER --> S_OPS["Backup, Keep-Alive, Capture, Deploy, Promote, Docs, Types, Restore"]
    CAN --> C_OPS["Security Audit, Performance Advisor, PR Preview"]
    NONE --> N_OPS["Migration Linter, Drift Alert"]

    S_OPS --> GAP["Cross-Workflow Gap: Deploy and Promote use DIFFERENT lock names"]
```

**Elements & Connections:** Incoming triggers bucket into three concurrency policies. The red-flag note highlights that *Deploy* and *Promote* serialize *with themselves* but **not with each other**.  
**Step-by-step:** Classify each workflow by one question: *Does it mutate state/push Git/touch prod?* If yes → queue (`cancel-in-progress: false`). If it's a repeatable PR check → cancel older (`true`). Remember the two unguarded exceptions and the cross-workflow gap.  
**Blank-sheet reconstruction:** Draw three buckets—`Queue`, `Cancel`, `None`—then add the warning link between `Deploy` and `Promote`.  
**Spoken interview explanation:** *"Eight stateful or live-DB workflows serialize FIFO so overlapping deploys or bot commits don't race. Three PR checks cancel obsolete runs when newer commits land. Two workflows omit locks, and Deploy and Promote use separate lock keys, so nothing stops an operator from triggering both against production simultaneously."*

---

## Diagram 12 — Network Communication & Protocol Map

**What it represents:** Every network hop, protocol, port, and direction—showing this is an **outbound-only** architecture.  
**When it is useful:** Firewall allowlisting, pooler debugging (`5432` vs `6543`), and diagnosing network failures.

```mermaid
flowchart LR
    RUN["Ephemeral Runner VM (No Inbound Ports)"]
    PG_LOC["Loopback Sandbox PG 17 (Ports 5433-5439)"]
    SUPA["Supabase Cloud DB (Port 5432 or Session Pooler)"]
    POOL["Transaction Pooler (Port 6543 - DO NOT USE)"]
    API["Supabase Management API"]
    HUB["Docker Hub Registry"]
    WH["Optional Chat Webhook"]

    RUN -->|"Loopback TCP or exec"| PG_LOC
    RUN -->|"Outbound TLS TCP (no retries)"| SUPA
    RUN x--x|"Session state incompatible"| POOL
    RUN -.->|"Outbound HTTPS Bearer (errors swallowed)"| API
    RUN -->|"Outbound HTTPS image pull"| HUB
    RUN -.->|"Outbound HTTPS POST (best-effort)"| WH
```

**Elements & Connections:** Zero inbound arrows reach the runner. All remote links are single-shot outbound connections; only Keep-Alive sets an explicit 15-second connect timeout.  
**Step-by-step:** Follow traffic outward: local loopback for sandbox containers, direct port `5432` (never `6543`!) to Supabase, HTTPS to Docker Hub, optional HTTPS to Management API and webhooks.  
**Blank-sheet reconstruction:** Put `Runner` on the left with a badge saying *Outbound Only*. Draw four destinations on the right labeled by protocol (`TLS TCP 5432`, `HTTPS Bearer`, `HTTPS Pull`, `HTTPS POST`) plus one crossed-out box for `Port 6543`.  
**Spoken interview explanation:** *"Runners expose zero inbound ports and open fresh outbound TLS connections per command—port 5432 or session pooler only, never the transaction pooler on 6543 because DDL and dumps need session state. Webhooks and Management API calls are single-shot with errors suppressed."*

---

## Diagram 13 — Failure-Handling, Error Propagation & Recovery Flow

**What it represents:** How errors propagate through strict shells, where they fail closed, where errors are swallowed, and how operators recover.  
**When it is useful:** Post-incident analysis, troubleshooting, and distinguishing safe aborts from silent bugs.

```mermaid
flowchart TD
    CMD["Command or Pipeline Step"]
    CMD --> MODE{"Error Handling Mode"}
    MODE -->|"Strict (set -euo pipefail)"| OK1{"Exit == 0?"}
    OK1 -->|No| ABORT["Fail Closed: Halt Step and Job"]
    ABORT --> CLEAN["Always-Run Cleanup: Stop DB and Purge /tmp"]
    CLEAN --> SUM{"Summary Check Accurate?"}
    SUM -->|Yes| REP["Report Failure + Snapshot Recovery Guide"]
    SUM -->|"Bug: Restore Drill"| BUG1["Red Badge + Failure Webhook, Green Summary!"]

    MODE -->|"Explicit Capture (set +e, save $?)"| DRIFT["Drift Pull: Infra Error vs In Sync vs Drift"]
    MODE -->|"Swallowed (|| true)"| MASK["Risky Sites: Cloud API, Promote Revert, Keep-Alive Inventory"]
    MODE -->|"No Exit 1 on Error"| BUG2["Schema Advisor Prints Error but Exits Green"]
```

**Elements & Connections:** Contrasts the four real error-handling patterns found in the repository: strict fail-closed propagation, explicit exit-code capture, risky error suppression, and two specific observability bugs.  
**Step-by-step:** Start at any command, branch by error mode, trace failed strict steps through unconditional cleanup, and flag the exact places where failure gets masked or misreported.  
**Blank-sheet reconstruction:** Draw one box splitting into *Good (Fail Closed / Explicit Capture)* on top and *Watch Out (Swallowed / Green Error / Summary Bug)* underneath.  
**Spoken interview explanation:** *"Every workflow enables strict `pipefail`, and drift detection explicitly captures CLI exit codes so outages never look like 'no drift.' The honest caveats are four remaining `|| true` sites, a schema advisor that annotates errors without exiting non-zero, and a restore summary that ignores negative-test failures."*

---

## Diagram 14 — Deployment & Infrastructure Topology (Level 3)

**What it represents:** Physical/virtual machine boundaries across developer laptops, GitHub cloud runners, Docker engines, and Supabase cloud hosting.  
**When it is useful:** Explaining what actually executes where, and clarifying local vs. CI vs. cloud fidelity.

```mermaid
flowchart TB
    subgraph Dev["Developer Workstation"]
        LSTACK["Local Supabase Stack (54320-54327)"]
    end

    subgraph GH["GitHub Cloud"]
        CP["Control Plane: Git, Secrets, Environments, Artifacts"]
        subgraph VM["Ephemeral Linux Runner VM (1 per Job)"]
            PROC["Shell, Python, CLI, gpg, psql"]
            subgraph DOCK["Runner Docker Engine"]
                PG["Short-Lived PG 17 (5433-5437, 5439)"]
                SHAD["Shadow DB (Drift Capture Only)"]
            end
            TMP["Temp Disk (/tmp, purged on exit)"]
            PROC --> PG
            PROC --> SHAD
            PROC --> TMP
        end
        CP -->|"Allocate VM and inject secrets"| VM
    end

    subgraph Supa["Supabase Cloud"]
        STG["Staging DB"]
        PROD["Production DB"]
        BR["Optional Preview Branch"]
    end

    Dev -->|"git push and PR"| CP
    PROC -->|"TLS 5432"| STG
    PROC -->|"TLS 5432"| PROD
    PROC -.->|"HTTPS API"| BR
```

**Elements & Connections:** Three outer infrastructure zones (*Developer Workstation*, *GitHub Cloud*, *Supabase Cloud*). Notice Docker containers live *inside* the ephemeral runner VM and vanish when the job ends.  
**Step-by-step:** Developers push code to GitHub's control plane (or run the full Supabase stack locally on `54320`–`54327`). Each job allocates a fresh VM hosting CLI processes + one short-lived PG 17 container (or shadow DB) talking outbound to Supabase's staging/production DBs.  
**Blank-sheet reconstruction:** Draw three big cloud/machine boxes (`Laptop`, `GitHub Cloud`, `Supabase Cloud`), nest `VM -> Docker -> PG 17` inside GitHub Cloud, and connect `Laptop -> GH CP` and `VM -> Supabase`.  
**Spoken interview explanation:** *"At runtime there are only three environments: a developer's laptop (which can run the full local Supabase stack), GitHub's ephemeral Linux runner VMs (each spinning up at most one short-lived PostgreSQL 17 container inside Docker), and Supabase's managed cloud databases. Zero persistent servers belong to this repo."*

---

## Diagram 15 — Algorithm: Four-Case Migration-History Preflight Classifier

**What it represents:** The exact decision tree used before Reverse Drift Capture runs a shadow database diff.  
**When it is useful:** Walking through edge cases of bidirectional database synchronization in a technical interview.

```mermaid
flowchart TD
    IN["Collect sorted local set L and remote set R"] --> DIFF["Compute R minus L and L minus R"]
    DIFF --> C1{"Both empty?"}
    C1 -->|Yes| D["Case D: In Sync -> Run Shadow DB Pull"]
    C1 -->|No| C2{"Both non-empty?"}
    C2 -->|Yes| C["Case C: Ambiguous Divergence -> ABORT"]
    C2 -->|No| C3{"Only L minus R non-empty?"}
    C3 -->|Yes| U["UNPUSHED: Local Ahead -> ABORT (deploy first)"]
    C3 -->|No| SQL["Only R minus L non-empty: Check stored SQL len > 10"]
    SQL --> C4{"All missing have SQL?"}
    C4 -->|Yes| A["Case A: Remote Ahead (SQL intact) -> Shadow DB Pull"]
    C4 -->|No| B["Case B: Missing SQL -> ABORT (3 manual options)"]
```

**Elements & Connections:** A pure binary decision tree partitioning the entire space of `(L, R)` pairs into five terminal leaves (`D`, `C`, `UNPUSHED`, `A`, `B`).  
**Step-by-step:** Sort both version sets, compute both one-sided set differences, test `both empty -> both non-empty -> local-only -> remote-only (+ SQL length probe)`. Only `D` and `A` advance to shadow-database diffing.  
**Blank-sheet reconstruction:** Build a 2×2 truth table of `(R \ L empty?, L \ R empty?)`—you immediately recover `D`, `UNPUSHED`, `C`, and `A/B`! Split `A/B` on *"is original SQL stored remotely?"*  
**Spoken interview explanation:** *"Instead of guessing or just comparing counts, the classifier computes both set differences between local files and remote history—forming a 2×2 partition: in sync (`D`), local ahead (`UNPUSHED`), diverged both ways (`C`), or remote ahead (`A`/`B`, split by whether original SQL exists remotely). Only `D` and `A` are allowed to proceed to shadow diffing."*

---

## Diagram 16 — Security Boundaries & Trust Zones

**What it represents:** Trust zones, credential flows, implemented defenses, and honest residual exposure points.  
**When it is useful:** Threat modeling and senior security reviews.

```mermaid
flowchart TB
    subgraph Z1["Zone 1: Untrusted External"]
        EXT["Internet / Fork PRs / Public Users"]
    end

    subgraph Z2["Zone 2: Private GitHub Control Plane"]
        REPO["Private Repo and 90d Artifacts"]
        SECS["Secrets and Protected Environments"]
        ACT["40-char SHA-Pinned Actions"]
    end

    subgraph Z3["Zone 3: Ephemeral Runners"]
        U_RUN["Uncredentialed: Lint, RLS Audit"]
        C_RUN["Credentialed: Deploy, Promote, Backup, Restore, Capture, Keep-Alive"]
    end

    subgraph Z4["Zone 4: Supabase Cloud"]
        PUB["public Schema (RLS Enforced, Backed Up)"]
        EXCL["auth, storage, vault (Platform Managed)"]
    end

    EXT x--x|"Blocked if repo Private"| REPO
    EXT -.->|"Secrets withheld on fork PRs"| U_RUN
    SECS -->|"Injected at runtime (fd 3 key, CLI-arg DB URI)"| C_RUN
    ACT --> U_RUN
    ACT --> C_RUN
    C_RUN -->|"TLS 5432"| PUB
    C_RUN -.->|"Same-repo PRs expose DB secret in Advisor"| PUB
```

**Elements & Connections:** Four concentric trust zones from untrusted internet to hosted database. Key implemented controls include mandatory private repo visibility, fork-PR secret isolation, 40-char SHA-pinned actions, FD `3` passphrase delivery, and RLS gate on `public`. Residual risks shown openly: CLI-arg DB URIs, same-repo PR advisor secret binding, plaintext pre-deploy schema snapshots, and shell interpolation of workflow inputs/outputs.  
**Step-by-step:** Trace an untrusted external actor (blocked by private repo and fork secret withholding), trace a credentialed runner (receives secrets briefly, enforces SHA-pinned actions, talks TLS to `public`), and note the exact gaps requiring attention for stricter compliance.  
**Blank-sheet reconstruction:** Draw four stacked zones (`Untrusted -> Private Platform -> Uncredentialed vs. Credentialed Runners -> Live DB public vs. Platform`), then mark each control *crossing* a zone border.  
**Spoken interview explanation:** *"Security relies on zone separation: uncredentialed PR checks are isolated from live credentials, external actions are pinned to immutable 40-character SHAs, the encryption key moves over file descriptor 3, and the repo must stay private to protect artifacts and summaries. Honest residual risks include DB URLs appearing in CLI args, shell interpolation of inputs/outputs, same-repo PR advisor secret access, and plaintext pre-deploy schema snapshots."*

---

## Mastery Tip: Deriving Any Diagram From Three Questions

You never need to memorize boxes and arrows. Whenever asked to sketch any part of `supabase-gitops`, ask three questions:

1. **What triggered this, and can it touch production?** (Separates uncredentialed PR checks, mutating delivery, read-only backup/drift/ping, and cold restore.)
2. **Which data class is moving?** (DDL → Git; customer rows → AES-256 pipe → 90d Artifact → cold sandbox; credentials → Secrets → runner RAM; excluded platform data → nowhere in this repo.)
3. **What is this component's lifetime and failure contract?** (Ephemeral VM + disposable container; fail closed vs. swallowed `|| true` vs. summary-check discrepancy.)

