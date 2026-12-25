# Phase 3: System Architecture — `supabase-gitops`

> **How to Read This Document**  
> This guide teaches the architecture of `supabase-gitops` strictly through **responsibilities, boundaries, communication paths, and information flow**—without requiring you to read source code, memorize directory layouts, or possess prior system-design training. Every specialized architectural term is explained the first time it appears. Exact repository references are isolated in **Section 10** so the conceptual narrative stays uninterrupted.

---

## 1. Level 0: The Simplest Possible Picture

Before looking inside the machine, step back until the entire system fits inside a single box. Imagine drawing this project on a whiteboard for someone who has never heard of it:

```mermaid
flowchart LR
    DEV["Developer / Operator"] -->|"Proposed schema edits,<br/>manual confirmations,<br/>dashboard changes"| SYS["Supabase GitOps<br/>Automation System"]
    SCHED["Calendar Clock<br/>(Optional Schedules)"] -->|"Time-based wake-up signals"| SYS

    SYS -->|"Schema changes,<br/>read-only audits,<br/>backup queries, heartbeat"| SUPA["Hosted Supabase<br/>PostgreSQL Databases<br/>(Production & Optional Staging)"]
    SUPA -->|"Migration history,<br/>schema structure, data rows,<br/>health responses"| SYS

    SYS -->|"Updated docs, types,<br/>captured change files,<br/>encrypted archives, reports"| GH["Hosting Platform<br/>(Version Control & Storage)"]
    SYS -.->|"Optional HTTP status alerts"| CHAT["Team Notification<br/>Channel (Slack/Discord)"]
```

In this outermost view—often called a **system context diagram** (a map showing the boundary between *our* system and the outside world)—there are only two kinds of actors sending triggers in: **humans** (developers proposing changes, operators approving rollouts or manually triggering maintenance, and people editing tables directly in a cloud dashboard) and an **optional calendar clock** (waking up periodic backups, drift checks, recovery drills, and keep-alive pings).

Everything else sits across the boundary as an **external dependency**: the hosted Supabase PostgreSQL database(s) holding real application structure and data, the code-hosting platform providing version control, execution machines, secret storage, and downloadable artifact storage, and an optional messaging webhook for status alerts. The system itself serves **zero end-user web traffic**; end users never talk to it directly.

---

## 2. Overall Architecture & Architectural Patterns

### The Fundamental Distinction: Logical Components vs. Running Services

When newcomers see a diagram with a dozen boxes, it is tempting to imagine a dozen separate servers humming continuously in a data center—what industry calls **microservices** (independently deployed, always-running network services that talk to each other over persistent connections). **This project is NOT a microservices architecture.**

There is **no always-running process** owned by this system at all. When nobody pushes a change, opens a review proposal, clicks a button, or triggers a schedule, **zero computers belonging to this system are powered on**. Instead, it is an **event-driven, serverless automation architecture** (specifically, a **Continuous Integration and Continuous Delivery**—or CI/CD—control plane):

- A **logical component** here is a self-contained automation definition (a workflow) or a reusable helper routine—it exists at rest as text inside the version-control repository.
- At runtime, when an event fires, the hosting platform temporarily rents a fresh, disposable Linux virtual machine (called a **runner**), executes the component's steps from top to bottom, optionally spins up a short-lived isolated database container inside that same machine, saves any outputs or commits, and **destroys the entire machine seconds or minutes later**.

Keep that distinction firmly in mind throughout this document: **every box in the internal diagrams represents a logical responsibility that executes transiently inside ephemeral compute**, never a permanent background service.

### Architectural Patterns Used

Five classic software architecture patterns shape the entire system:

1. **Event-Driven Control Plane.** Instead of polling or waiting inside a custom server loop, every capability activates in response to discrete **events**: a proposed change, an accepted merge into the main branch, a calendar tick, or an explicit human command carrying a typed confirmation word.
2. **Hybrid GitOps Reconciliation.** **GitOps** treats version control as the single authoritative record of desired system state and uses automation to align live infrastructure with it. Because databases must preserve live user rows during structural transitions, this project combines *ordered forward instructions* (moving changes from version control to the database) with *periodic end-state comparison and reverse capture* (pulling visual cloud edits back into version control).
3. **Staged Pipeline with Fail-Closed Gates.** High-risk operations—especially database changes and backups—are organized as sequential stages (**validate → snapshot → apply → verify → synchronize**). A **fail-closed gate** means that whenever a prerequisite check fails, a credential is missing, or a tool exits with an error, execution stops immediately rather than guessing or falling back to a riskier default.
4. **Ephemeral, Shared-Nothing Sandboxes.** Every verification, documentation, preview, and restore task builds its own private, disposable database from scratch, does its work in isolation, and tears it down afterward. No test leaves residue that could corrupt the next test, and no test touches live customer data (with one deliberate exception noted in Section 5: the schema advisor optionally points a static linter at a live database when a credential is available).
5. **Store-and-Verify Artifact Lifecycle.** Large or sensitive binary outputs (encrypted backups, pre-deployment snapshots, generated reports) do **not** travel directly through long-lived databases or version history. They are written as versioned, expiring **artifacts** (downloadable bundles stored alongside pipeline history) that downstream verification runs later retrieve, integrity-check, and exercise independently.

---

## 3. Level 1: The Six Logical Subsystems

Opening the single box from Level 0 reveals **six major logical subsystems** orbiting a shared **Versioned Control Store** and supported by a single **Shared Sandbox Infrastructure Helper**:

```mermaid
flowchart TB
    STORE[("Versioned Control Store<br/>(Change History, Types, Docs,<br/>Secrets, Configuration)")]
    HELPER["Shared Sandbox Helper<br/>(Isolated PG 17 Bootstrap)"]

    subgraph S1["1. Validation & Quality Gates"]
        PRG["Linting, Security Audit,<br/>Performance Advisor, PR Preview"]
    end

    subgraph S2["2. Controlled Delivery"]
        DEL["Single-Stage Deployer &<br/>Two-Stage Promoter"]
    end

    subgraph S3["3. Drift Reconciliation"]
        DRF["Drift Detector &<br/>Reverse Drift Capturer"]
    end

    subgraph S4["4. Resilience & Recovery"]
        RES["Encrypted Backup Creator,<br/>Restore Drill & Negative Tester"]
    end

    subgraph S5["5. Contract & Doc Sync"]
        SYN["Schema Doc Generator &<br/>Type-Definition Generator"]
    end

    subgraph S6["6. Availability Monitoring"]
        MON["Keep-Alive & Health Sentinel"]
    end

    STORE -->|"Proposed changes & config"| S1
    STORE -->|"Approved changes & secrets"| S2
    STORE -->|"Local baseline & history"| S3
    S3 -->|"New captured change file"| STORE
    STORE -->|"Committed change files"| S5
    S5 -->|"Updated docs & type contracts"| STORE
    S2 -->|"Inline type refresh"| STORE

    S2 -.->|"SQL migrations & dumps"| DB[("Hosted Supabase<br/>Databases")]
    S3 -.->|"Diff inspection"| DB
    S4 -.->|"Read-only application export"| DB
    S6 -.->|"Periodic heartbeat query"| DB

    S4 -->|"Encrypted archive + checksum"| ART[("Artifact Storage<br/>(14-90 Day Expiry)")]
    S2 -->|"Pre-deploy plaintext snapshots"| ART
    ART -->|"Latest backup bundle"| S4

    HELPER -.->|"Standard test DB bootstrap"| S1
    HELPER -.->|"Standard test DB bootstrap"| S5
    HELPER -.->|"Optional ephemeral staging"| S2
```

### Why the System Is Divided Along These Six Boundaries

Good architectural boundaries isolate *different kinds of risk, privilege, and cadence*. Each boundary in this system exists for a clear reason:

- **Privilege Isolation (Blast Radius).** Validation and documentation work require **no write access to live databases** and mostly **no database credentials at all**. Separating them from delivery ensures a broken change proposal can be safely tested—even from an untrusted contributor—without exposing production keys.
- **Mutation Direction.** Applying approved history forward (`Git → Database`) and reconstructing unrecorded edits backward (`Database → Git`) have opposite failure modes and opposite human confirmations. Splitting them prevents accidental deployment during a drift capture or vice versa.
- **Execution Cadence.** Quality gates run whenever someone submits a proposal (high frequency, short runtime, cancelable if a newer revision arrives). Deployments run occasionally and must never overlap. Backups, drift audits, recovery drills, and heartbeats run on calendar timers measured in days, weeks, or months.
- **Read-Only vs. Destructive Operations.** Backups and health probes only *read* from production; separating them from deployment pipelines prevents maintenance tasks from accidentally altering schema structures.
- **Independent Verification.** The restore drill is intentionally separated from the backup creator so recovery is proven *cold*—retrieving a stored artifact in a fresh machine with no shared memory or temporary files from the backup job.

---

## 4. Level 2: Detailed Component Breakdown

Below is every major logical component inside those six subsystems. Remember: each runs transiently on demand; none is a persistent server.

### Central Passive Component: Versioned Control Store

- **What it is.** The repository itself, combining versioned text files (ordered database change files, seed fixtures, generated type definitions, generated schema documentation, configuration, and automation definitions) with the hosting platform's secret store and environment settings.
- **Why it exists.** Without a durable, auditable central record, automation has no baseline to test against, no history to deploy from, and no place to publish synchronized artifacts.
- **Responsibilities.** Preserves immutable change history; holds configuration switches controlling schedules and automatic deployment; stores encrypted credentials outside tracked files; acts as the coordination point between humans and automation.
- **Information received.** Human commits and review proposals; machine-generated commits containing captured schema differences, refreshed type definitions, and updated schema documentation.
- **Produces or changes.** Emits event triggers (push, pull request, schedule, manual dispatch) carrying commit identifiers, branch names, and authorization tokens.
- **Interactions.** Read by every subsystem; written to by the Reverse Drift Capturer, Schema Documentation Generator, Type-Definition Generator, Forward Deployer, and Two-Stage Promoter.
- **Impact if removed.** The entire system ceases to exist; there is no control plane, no desired state, and no automation definitions.

---

### Subsystem 1 — Validation & Quality Gates

#### Component 1A: Migration Linting & Lifecycle Verifier
- **What it is.** An uncredentialed automated checker triggered whenever database change files are proposed for review.
- **Why it exists.** Catches obvious naming mistakes, risky deletions, syntax errors, and non-atomic failures *before* code review finishes or any live database is touched.
- **Responsibilities.** Enforces the standard timestamped filename format; scans change files for destructive structural operations (table/column/schema/database drops and truncations) and raises warnings; launches a clean disposable PostgreSQL 17 container with stubbed platform roles; applies pending change files sequentially; optionally loads sample fixture rows when matching tables exist; runs a synthetic rollback test proving broken SQL inside a transaction leaves no partial table; checks table counts and constraint validity. *(Note: unlike documented claims, it does not currently verify monotonic timestamp ordering or re-apply migrations a second time for idempotency.)*
- **Information received.** Proposed change files and optional sample fixture rows from the Versioned Control Store.
- **Produces or changes.** Pass/fail check status, inline file warning annotations, and a structured run summary distinguishing raw PostgreSQL testing from a full cloud stack. Makes **zero** changes to live databases or repository files.
- **Interactions.** Reads from the Versioned Control Store; launches its own disposable PostgreSQL container inline (currently duplicating setup logic rather than calling the Shared Sandbox Helper).
- **Impact if removed.** Broken SQL, malformed filenames, and unreviewed destructive deletions would slip past review until deployment—when failure disrupts releases or risks data.

#### Component 1B: Security & Access-Control Auditor
- **What it is.** An uncredentialed security gate executed on proposed database changes.
- **Why it exists.** On hosted platforms where browsers can query tables directly through an API, a single table missing row-level security creates an immediate public data leak.
- **Responsibilities.** Starts an isolated PostgreSQL 17 container populated with nine platform-style roles (granting administrative bypass to trusted service roles); applies proposed change files; executes an active role-impersonation test suite; fails the check if **any** application table leaves row-level security disabled; warns about default-deny tables (security enabled with zero policies) and overly permissive write policies matching exact always-true expressions; prints copy-ready remediation SQL templates. *(Architectural caveat: the thorough multi-tenant isolation test exercises a synthetic temporary table created by the script itself; against real application tables it only tries an anonymous blank insert and logs a warning if allowed.)*
- **Information received.** Proposed change files from the Versioned Control Store.
- **Produces or changes.** Blocking pass/fail gate status, security warnings, and a table-by-table authorization matrix summary.
- **Interactions.** Reads from the Versioned Control Store; manages its own inline disposable container.
- **Impact if removed.** Unprotected tables, accidental lockouts, and risky write policies would reach production without automated review.

#### Component 1C: Performance & Schema Advisor
- **What it is.** A structural health inspector triggered on change proposals or manual runs.
- **Why it exists.** Relational schemas often work fine on ten sample rows and grind to a halt in production when foreign keys lack indexes or tables lack primary keys.
- **Responsibilities.** Boots a disposable PostgreSQL 17 container via the Shared Sandbox Helper; applies change files; queries database metadata catalogs to detect tables missing primary keys and foreign keys lacking matching leading indexes; invokes the Supabase CLI schema linter against either the live database credential (if present on same-repository proposals) or the local disposable container. *(Current limitation: when the schema linter finds errors, the component emits an error annotation but does not exit with a failure code, leaving the check green.)*
- **Information received.** Proposed change files; optionally the live production connection credential on non-fork proposals.
- **Produces or changes.** Advisory warnings, optional error annotations, and a summary report listing missing primary keys, unindexed foreign keys, and linter output.
- **Interactions.** Uses the Shared Sandbox Helper; reads from the Versioned Control Store; optionally connects read-only to the live Supabase database.
- **Impact if removed.** Developers lose automated early warnings about slow joins, cascade-delete table scans, and schema lint issues before merging.

#### Component 1D: Ephemeral Pull-Request Preview Manager
- **What it is.** A dual-mode preview orchestrator that creates and destroys temporary databases aligned to the lifecycle of a change proposal.
- **Why it exists.** Lets developers validate changes in a dedicated sandbox per proposal—either with full cloud-platform fidelity (when paid cloud branching is configured) or zero-cost local container fidelity.
- **Responsibilities.** Chooses **Cloud Mode** if both platform API credentials are configured, otherwise **Isolated CI Mode**; determines whether to create or destroy based on proposal lifecycle (opening/updating vs. closing). In Cloud Mode, calls the Supabase Management API over HTTPS to manage a named preview branch and apply pending migrations when a connection string is returned *(currently swallowing API errors silently)*. In Isolated CI Mode, starts a disposable PostgreSQL 17 container (without mock helper functions or bypass flags), applies change files, verifies table creation, and immediately removes the container.
- **Information received.** Proposal number and lifecycle event, change files, and optional cloud Management API credentials.
- **Produces or changes.** Temporary cloud preview branch (in Cloud Mode) and a status summary. *(Declares permission to comment on proposals but does not currently post comments.)*
- **Interactions.** Talks to the Versioned Control Store and optionally the Supabase Management API; manages its own inline fallback container.
- **Impact if removed.** No per-proposal cloud preview branches or standalone preview-lifecycle checks; developers would rely solely on the linting container and manual testing.

---

### Subsystem 2 — Controlled Delivery

#### Component 2A: Single-Stage Forward Deployer
- **What it is.** A two-phase delivery pipeline (preview phase followed by apply phase) targeting a single production database.
- **Why it exists.** Provides safe, repeatable forward rollouts for smaller teams operating without a separate staging database, preventing blind overwrites and out-of-order execution.
- **Responsibilities.**
  - *Preview phase:* Validates filename format **and** strict monotonic timestamp ordering; optionally repairs specified remote history entries when explicitly requested by an operator; compares local files against remote migration history and **blocks deployment** on any version missing locally; runs a dry-run preview showing pending updates.
  - *Apply phase (requires explicit confirmation word or opted-in auto-deploy flag):* Captures a pre-migration structural snapshot (verified non-empty and archived as a plaintext artifact for 30 days); executes pending migrations; verifies resulting migration history; regenerates and commits updated type definitions inline (without the standalone generator's empty-file guard); writes summary and sends optional webhook alert reflecting genuine job status.
- **Information received.** Committed change files, production database credential, optional manual repair instructions, optional webhook endpoint, and operator confirmation.
- **Produces or changes.** Alters live production schema and migration history; stores plaintext pre-migration snapshot artifact; commits refreshed type definitions to the repository; emits status summary and optional webhook payload.
- **Interactions.** Reads/writes the Versioned Control Store; mutates the production Supabase database; writes to Artifact Storage; optionally notifies the external webhook. *(Does **not** call the standalone Type-Definition Generator.)*
- **Impact if removed.** Teams without a staging database would lose automated forward deployment, pre-deploy snapshots, history-mismatch blocking, and post-deploy type syncing.

#### Component 2B: Two-Stage Staging-to-Production Promoter
- **What it is.** A multi-environment release pipeline enforcing sequential deployment through an isolated **staging** environment before **production**.
- **Why it exists.** Ensures changes prove themselves against a separate, production-like database—and pass an explicit human approval checkpoint—before touching live customers.
- **Responsibilities.**
  - *Staging stage:* Bound to the protected `staging` environment. Fails closed if the staging connection credential is missing unless an operator explicitly enables an ephemeral container substitute. Validates PostgreSQL URI formatting. When the production credential is visible to this job, checks hostname inequality to block accidental target collisions *(silently skipped if the production credential is scoped strictly inside the production environment)*. Dumps a staging snapshot (no non-empty check), applies migrations, verifies history, and uploads a 14-day artifact.
  - *Production stage:* Bound to the protected `production` environment (where human reviewer approval gates live). Unlike the Single-Stage Deployer, **silently marks unrecognized remote migration versions as reverted** before dumping a production snapshot (no non-empty check), applying migrations, verifying history, uploading a 30-day artifact, refreshing types inline (no empty-file guard), publishing a summary, and sending an optional webhook.
- **Information received.** Committed change files, staging and production credentials (isolated per environment), manual confirmation word, optional ephemeral-staging flag, and human approval.
- **Produces or changes.** Updates staging (or ephemeral) database, production database, Artifact Storage snapshots, repository type definitions, summaries, and webhook alerts.
- **Interactions.** Uses Shared Sandbox Helper when ephemeral staging is opted in; interacts with both Supabase databases, GitHub Environment gates, Artifact Storage, Versioned Control Store, and optional webhook.
- **Impact if removed.** Multi-environment teams lose staged validation, target-isolation enforcement, and required-reviewer release gates.

---

### Subsystem 3 — Drift Reconciliation

#### Component 3A: Scheduled Drift Detector
- **What it is.** A read-only monitoring workflow that periodically (or manually) asks whether the live database has diverged from committed migrations.
- **Why it exists.** Unrecorded edits made through a cloud web dashboard silently rot a GitOps setup; early detection lets teams reconcile differences before the next deployment collides.
- **Responsibilities.** Checks whether scheduled execution is opted in; requires a valid production connection credential; runs a declarative schema-pull comparison without suppressing errors; distinguishes three outcomes cleanly: (1) **infrastructure/connection failure** (exits non-zero, labels summary as infrastructure error), (2) **in sync**, or (3) **drift detected** (emits warning and summary instructing operators to run reverse capture). *(Important note: declares issue-writing permission, yet does **not** actually open GitHub Issues despite documentation warnings.)*
- **Information received.** Calendar tick (weekly, opted in) or manual trigger; production database credential; local migration baseline.
- **Produces or changes.** Step summary status and warning annotation. Makes **zero** changes to databases, repository files, or issue trackers.
- **Interactions.** Reads from the Versioned Control Store and inspects the production Supabase database read-only.
- **Impact if removed.** Manual dashboard edits accumulate invisibly until a future deployment or drift capture fails unexpectedly.

#### Component 3B: Reverse Drift Capture Engine
- **What it is.** The most complex component in the system—a manually confirmed workflow that turns unrecorded live-database schema changes back into versioned migration files.
- **Why it exists.** Sometimes teams intentionally experiment or fix emergencies in the cloud dashboard. Without a safe reverse path, developers would have to hand-write retroactive SQL from memory.
- **Responsibilities.** Requires explicit confirmation word; queries remote migration history and runs a **four-case preflight classifier** comparing local files against remote history:
  - *In Sync:* Local and remote versions match → proceeds to diff capture.
  - *Local Ahead (Unpushed):* Halts safely—tells operator to deploy instead.
  - *Bidirectional Divergence:* Halts safely—requires manual history repair.
  - *Remote Ahead:* Checks whether original SQL text is stored in the remote history table; proceeds if reconstructible, otherwise halts with reconciliation options.
  When safe to proceed, spawns a shadow database container via the migration CLI to compute the consolidated structural diff; fails loudly on any CLI or container error; validates every generated file is non-empty, contains real SQL (not just comments), and contains **no** leading row-manipulation statements (preventing accidental data leaks into version control); warns on destructive drops; commits and pushes the new migration file back to the repository.
- **Information received.** Manual confirmation, production database credential, local migration files, and remote migration history.
- **Produces or changes.** A new timestamped migration file committed to the Versioned Control Store (plus a detailed outcome summary). Never mutates the live database.
- **Interactions.** Reads from the production database (read-only); manages a CLI-controlled shadow Docker database internally; writes back to the Versioned Control Store.
- **Impact if removed.** The repository becomes strictly one-way (`Git → Database`); dashboard changes can no longer be reconciled automatically into version control.

---

### Subsystem 4 — Resilience & Recovery

#### Component 4A: Encrypted Backup Creator
- **What it is.** A scheduled (or manual) export-and-encryption pipeline producing tamper-evident archives of application data.
- **Why it exists.** Migrations record *structure*, not *customer rows*. Logical backups protect application data outside version control while staying compatible with non-superuser cloud accounts.
- **Responsibilities.** Validates that the encryption passphrase exists and meets minimum length (≥ 16 characters) and that the database credential exists; launches a disposable PostgreSQL 17 container solely to obtain a version-matched export tool; streams the **`public` application schema and all its rows** directly through an in-memory Unix pipe into AES-256 symmetric encryption using a private file descriptor for the passphrase; computes a SHA-256 tamper-detection checksum file and a small JSON metadata manifest (timestamp, filename, checksum, size, commit hash, cipher, scope—**not** table/row counts); uploads the bundle as a 90-day artifact; writes a summary and triggers an optional webhook.
- **Information received.** Weekly schedule (opted in) or manual trigger; production database credential; encryption passphrase from secrets; optional webhook endpoint.
- **Produces or changes.** Encrypted archive bundle (ciphertext, checksum, manifest) stored in Artifact Storage for 90 days; status summary; optional webhook alert. Never mutates the database or repository.
- **Interactions.** Reads from the production Supabase database (`public` schema only); writes to Artifact Storage; optionally notifies the external webhook.
- **Impact if removed.** No automated off-database copies of application rows exist within this system.

#### Component 4B: Disaster-Recovery Restore Drill & Integrity Verifier
- **What it is.** An automated monthly (or manual) rehearsal proving that stored encrypted backups actually decrypt and load cleanly into a fresh database.
- **Why it exists.** Untested backups frequently hide wrong passphrases, truncated downloads, or broken exports until an emergency strikes.
- **Responsibilities.** Retrieves the latest successful backup artifact (or an operator-specified run ID; falls back to creating an on-demand encrypted export if none exists); verifies the SHA-256 checksum against the companion checksum file when present; decrypts using the secret passphrase over a private file descriptor; starts an isolated PostgreSQL 17 container with nine stubbed roles (omitting helper functions and bypass flags); restores the decrypted SQL stopping immediately on error (without wrapping in a single transaction); executes structural verification asserting at least one table exists, printing row counts, confirming zero invalid constraints and zero invalid indexes, running sample reads, and performing a hardcoded join only if two specific legacy table names exist; invokes the Negative Failure-Mode Tester; unconditionally stops the container and deletes decrypted plaintext files; writes a report *(noting it currently checks only the verification step's outcome, not the negative-test step's outcome, for its summary banner)* and fires an optional webhook.
- **Information received.** Monthly schedule (opted in) or manual trigger; optional run ID; encryption passphrase; backup bundle from Artifact Storage; fallback production credential only if no prior artifact exists.
- **Produces or changes.** Verification report and optional webhook alert. Leaves zero persistent data after cleanup.
- **Interactions.** Reads from Artifact Storage; delegates failure checks to Component 4C; runs strictly inside its own disposable container (never restores onto live databases).
- **Impact if removed.** Backup viability becomes unverified guesswork.

#### Component 4C: Negative Failure-Mode Tester
- **What it is.** A reusable self-test script verifying that decryption and restoration fail safely when given bad inputs.
- **Why it exists.** Passing tests on good data never prove that broken archives or wrong keys will actually be caught.
- **Responsibilities.** Creates a small temporary encrypted fixture inside a protected temp directory (with cleanup traps on exit or interrupt) and exercises four failure cases: (1) decrypting with a wrong passphrase must fail without producing plaintext, (2) decrypting a truncated/corrupted archive must fail, (3) checking a zero-byte file *(currently tests file emptiness directly rather than calling the restore pipeline)*, and (4) executing malformed SQL with strict error halting must abort with a non-zero exit code (reusing the restore drill's running container when available, or attempting a standalone container fallback).
- **Information received.** Local execution environment (and optional active restore-drill container).
- **Produces or changes.** Pass/fail exit code and console diagnostics; cleans up all temporary files on exit.
- **Interactions.** Invoked by Component 4B during restore drills or directly by a developer locally.
- **Impact if removed.** Regressions in error detection or passphrase enforcement could go unnoticed until a real corrupted restore fails silently.

---

### Subsystem 5 — Contract & Documentation Sync

#### Component 5A: Living Schema Documentation Generator
- **What it is.** An automated publisher converting committed database migrations into human-readable Markdown documentation and visual Entity-Relationship diagrams.
- **Why it exists.** Hand-maintained database diagrams fall out of date within days; regenerating them from real database catalogs guarantees accuracy.
- **Responsibilities.** Triggers on merged migration or generator-script changes (or manual dispatch); boots a clean PostgreSQL 17 container via the Shared Sandbox Helper; applies migrations sequentially; runs a standalone Python catalog introspector extracting tables, comments, columns, single/composite primary keys, and single/multi-column foreign keys (rendering a clear empty-state message when no tables exist); rejects empty output; removes the container; archives a 30-day artifact; commits updated documentation back to the repository if changed.
- **Information received.** Committed change files from the Versioned Control Store.
- **Produces or changes.** Updated schema documentation and diagram committed to the repository, plus a downloadable 30-day copy and summary preview.
- **Interactions.** Uses the Shared Sandbox Helper; reads from and writes back to the Versioned Control Store; writes to Artifact Storage.
- **Impact if removed.** Engineers lose auto-generated visual ER maps and column directories synchronized with committed migrations.

#### Component 5B: Standalone Type-Definition Generator
- **What it is.** A dedicated workflow that introspects the live production database and emits strongly typed TypeScript definitions.
- **Why it exists.** Keeps application code strictly aligned with actual database columns and relationships, turning typos into compile-time errors.
- **Responsibilities.** Triggers manually or via a reusable workflow-call interface *(currently unused by other workflows)*; writes generated definitions to a temporary file first; aborts and deletes the temp file if empty (protecting valid committed definitions from silent wipeouts); atomically moves the file into place; uploads a 30-day artifact; commits changes back to the repository if different.
- **Information received.** Production database credential and manual or caller trigger.
- **Produces or changes.** Updated TypeScript definition file in the repository and a 30-day artifact.
- **Interactions.** Reads live production catalog metadata; writes to the Versioned Control Store and Artifact Storage.
- **Impact if removed.** On-demand safe type regeneration disappears (though inline duplication inside the deploy/promote pipelines would continue working—without the empty-file safeguard).

---

### Subsystem 6 — Availability Monitoring

#### Component 6A: Keep-Alive & Health Sentinel
- **What it is.** A lightweight scheduled probe verifying database reachability and preventing free-tier inactivity pauses.
- **Why it exists.** Supabase Free Tier automatically pauses projects after seven consecutive days of zero query activity, breaking subsequent backups and deployments.
- **Responsibilities.** Checks opt-in schedule switches (every 3 days); verifies credential presence; pulls a PostgreSQL 17 client container; runs a short timeout-bounded heartbeat query (`PONG`, server timestamp, public table count) measuring total elapsed time (note: includes container startup overhead, not pure network latency); queries the public table inventory *(error output currently swallowed on that secondary query)*; outputs either a healthy inventory dashboard or step-by-step dashboard-unpausing guidance on failure; fires an optional webhook.
- **Information received.** Three-day schedule (opted in) or manual trigger; production database credential; optional webhook endpoint.
- **Produces or changes.** Health telemetry summary and optional webhook alert. Makes **zero** data or schema modifications (the query itself is what resets the inactivity clock).
- **Interactions.** Queries the production Supabase database read-only; optionally notifies the external webhook.
- **Impact if removed.** Low-traffic free-tier databases pause automatically after seven idle days, causing silent failures across scheduled backups and drift checks.

---

### Cross-Cutting Infrastructure Component: Shared Sandbox Helper

- **What it is.** A small reusable bootstrap script that starts an isolated PostgreSQL 17 container, waits until it accepts real queries, and provisions stubbed Supabase roles (including administrative bypass flags), schemas, and mock identity helper functions.
- **Why it exists.** Eliminates repetitive container-readiness loops and guarantees consistent PostgreSQL simulation across workflows.
- **Responsibilities.** Cleans up any colliding container name; starts PostgreSQL 17 on a caller-specified host port using local trust authentication; polls until healthy; creates six standard roles, four schemas, and mock identity functions with retry tolerance.
- **Information received.** Desired container name and host port.
- **Produces or changes.** A running, ready-to-use ephemeral PostgreSQL container on the caller's runner machine.
- **Interactions.** Currently called by the **Performance & Schema Advisor**, **Living Schema Documentation Generator**, and **Two-Stage Promoter** (ephemeral staging mode). Four other places still duplicate inline setup instead of calling it.
- **Impact if removed.** Those three consumers would fail to initialize their disposable test or staging databases.

---

## 5. Component Interactions, Communication Channels & Coupling

Because components are not persistent servers, they rarely "call" each other directly across a network. Instead, information travels across **seven distinct communication mechanisms**:

| Mechanism | What Travels Through It | Example Connection |
|---|---|---|
| **Version-Control Events & Commits** | File contents, change diffs, branch refs, commit metadata | Developer PR → Quality Gates; Reverse Drift Capturer → new migration commit |
| **Artifact Storage Bundles** | Large/sensitive binary or text files across separate runs | Encrypted Backup Creator → 90-day store → Restore Drill |
| **In-Memory OS Pipes & File Descriptors** | Unencrypted SQL stream (pipe); secret passphrase (private handle `3`) | Database export tool → AES-256 encryption utility |
| **Database Wire Protocol (TCP/TLS)** | SQL queries, DDL statements, migration-history reads, exported rows | Forward Deployer, Drift Detector, Backup Creator, Sentinel → Supabase |
| **HTTPS REST API Calls** | JSON requests/responses authenticated by bearer token | PR Preview Manager → Supabase Management API |
| **Optional HTTP Webhooks** | Small JSON status payloads (`repository`, `status`, `run_id`) | Deploy, Promote, Backup, Restore, Keep-Alive → Slack/Discord |
| **Intra-Run Step Outputs & Environment Secrets** | Small strings (counts, file paths, exit states) and encrypted credentials | Secret Store → runner env; Restore Verifier → Summary formatter |

### Architectural Coupling & Notable Friction Points

Studying dependencies reveals where the architecture is cleanly decoupled—and where subtle friction remains:

```mermaid
flowchart LR
    DEP["Forward Deployer"] -.->|"Expected call (UNUSED)"| GT["Standalone Type Generator"]
    DEP -->|"Duplicated inline<br/>(no empty-file guard)"| INLINE["Inline Type Gen"]
    PROM["Two-Stage Promoter"] -->|"Duplicated inline<br/>(no empty-file guard)"| INLINE

    INIT["Shared Sandbox Helper"] --> ADV["Performance Advisor"]
    INIT --> DOCS["Schema Doc Generator"]
    INIT --> PROM

    DUP["Duplicated Inline Setup"] --> LINT["Lifecycle Verifier"]
    DUP --> RLS["Security Auditor"]
    DUP --> PREV["PR Preview Fallback"]
    DUP --> RST["Restore Drill"]
```

- **Strength — Low Cross-Component Coupling.** Almost every workflow can be triggered independently; removing the Documentation Generator or Keep-Alive Sentinel does not break Backups or Deployments.
- **Strength — Serialized Concurrency Locks.** Eight mutating, git-committing, or live-DB workflows serialize runs so two overlapping executions cannot race on commits or deployments. Three PR validation/preview workflows cancel older superseded runs automatically to save compute. *(Two workflows—migration linting and drift alerting—currently lack concurrency guards.)*
- **Friction — Duplicated Container Bootstrapping.** Because four components still inline container setup with slightly different role sets and helper functions (and hardcoded host ports `5433`–`5439`), updating a simulated Supabase role requires editing five places instead of one.
- **Friction — Bypassed Reusable Contract.** The Standalone Type-Definition Generator explicitly exposes a reusable call interface, yet both delivery pipelines re-implement type generation inline—accidentally losing the atomic empty-file safeguard.
- **Friction — Hardcoded Default Branch.** While commit pushes dynamically respect the current branch name, automatic push triggers in Forward Deployment and Documentation Generation still assume the default branch is named `master`.

---

## 6. End-to-End Data Flows

Different categories of data travel strictly different paths through the architecture. Keeping these **four data classes** separate is the quickest way to reason about privacy and correctness:

1. **Structural Instructions (DDL)** — Enter from developers (or reverse capture), live permanently in Git, travel through disposable test containers, and apply forward to live databases.
2. **Customer Application Rows (DML)** — **Never enter Git.** Exit production only through the Encrypted Backup Creator straight into AES-256 ciphertext, rest in Artifact Storage (90 days), and briefly exist in plaintext strictly inside disposable Restore Drill runners before destruction.
3. **Secrets & Credentials** — Live only in the hosting platform's encrypted Secret Store (or scoped Environment stores), injected transiently into runner memory for the step that needs them, and never committed or echoed into summaries.
4. **Derived Metadata & Telemetry** — Type definitions, schema docs/diagrams, health latencies, checksums, and job summaries flow outward from catalogs and checks to developers and dashboards.

### Flow A: Forward Structural Change (Developer → Production)

```mermaid
sequenceDiagram
    actor Dev as Developer
    participant GH as Version Control & CI
    participant SB as Disposable PG 17 Sandboxes
    participant DB as Supabase Database(s)
    participant ART as Artifact Storage

    Dev->>GH: Open PR with new timestamped SQL migration
    GH->>SB: Trigger Lint, RLS Audit, Advisor, Preview (isolated)
    SB-->>GH: Pass/fail gates & warnings
    Dev->>GH: Merge approved PR to default branch
    GH->>DB: Validate sequence, audit history, dry-run preview
    DB-->>GH: History matches; pending list confirmed
    GH->>DB: Export pre-migration schema snapshot
    GH->>ART: Upload snapshot artifact (14-30d)
    GH->>DB: Apply pending migrations (stop on error)
    DB-->>GH: Updated migration history
    GH->>GH: Regenerate & commit TypeScript types
```

### Flow B: Reverse Schema Drift Capture (Dashboard → Git)

```mermaid
sequenceDiagram
    actor Op as Operator
    participant DB as Live Supabase DB
    participant Cap as Drift Capture Runner
    participant Sh as Shadow PG 17 Container
    participant GH as Version Control

    Op->>DB: Edits table via cloud web dashboard
    Op->>Cap: Manually trigger capture ("capture" confirmation)
    Cap->>DB: Query migration history table
    DB-->>Cap: Version list (classify Case A/B/C/D/UNPUSHED)
    Cap->>Sh: Replay committed migrations into clean shadow DB
    Cap->>DB: Compare live schema against shadow DB
    Sh-->>Cap: Emit consolidated DDL diff file
    Cap->>Cap: Reject empty / comment-only / leading DML
    Cap->>GH: Commit & push new migration file
```

### Flow C: Backup & Cold Restore Verification

```mermaid
sequenceDiagram
    participant Sched as Optional Schedule
    participant Bkp as Backup Runner
    participant DB as Live Supabase DB
    participant ART as Artifact Storage (90d)
    participant Rst as Restore Drill Runner
    participant SB as Disposable PG 17

    Sched->>Bkp: Wake up (weekly)
    Bkp->>DB: pg_dump public schema + rows
    DB-->>Bkp: SQL byte stream (in-memory pipe)
    Bkp->>Bkp: Encrypt AES-256 (key via fd 3) + SHA-256 + manifest
    Bkp->>ART: Upload encrypted bundle

    Sched->>Rst: Wake up (monthly)
    ART-->>Rst: Download latest encrypted bundle
    Rst->>Rst: Verify SHA-256 checksum
    Rst->>Rst: Decrypt SQL (key via fd 3) to temp file
    Rst->>SB: Restore SQL (stop on error)
    Rst->>SB: Check tables, constraints, indexes, sample queries
    Rst->>Rst: Run 4 negative failure scenarios
    Rst->>Rst: Destroy container & purge plaintext temp files
```

---

## 7. External Services, Databases, and Infrastructure Boundaries

| External Service / Boundary | Role in Architecture | Data Exchanged | Operational Note |
|---|---|---|---|
| **GitHub Platform** | Hosts version control, runs ephemeral Linux VMs, stores encrypted Secrets/Environments, stores expiring Artifacts, hosts run summaries | Code, diffs, triggers, secrets, ciphertext bundles, logs | Repository **must stay Private** so signed-in strangers cannot download encrypted backup artifacts or read schema summaries. |
| **Supabase Hosted PostgreSQL** | System of record for live application data (`public` schema) and migration tracking history | DDL migrations, read-only catalog queries, `public` dumps, heartbeat pings | **Platform boundary:** `auth`, `storage`, `vault`, `graphql`, `realtime`, and system catalogs are **excluded** from backups because non-superuser roles cannot dump them cleanly. |
| **Supabase Management API** *(optional)* | Provisions and deletes persistent cloud preview branches for PRs | HTTPS JSON over bearer token | Requires paid Supabase plan and two API secrets; otherwise system silently falls back to local container previews. |
| **Container Image Registry (Docker Hub)** | Supplies `postgres:17-alpine` runtime image on demand | Image layer downloads | Image is referenced by mutable version tag rather than cryptographic digest. |
| **Notification Webhook** *(optional)* | Receives run completion alerts (Slack/Discord format) | Small JSON status text | Best-effort delivery; webhook failures do not fail the pipeline. |

---

## 8. How the System Starts and Becomes Operational

Because there is no persistent application server to launch with a startup command, "starting the system" means **provisioning the control plane and establishing the first shared baseline**:

1. **Template Instantiation.** An operator creates a **private** repository from the template. At this moment, the repository contains all thirteen workflows, helper scripts, configuration, and documentation—but **zero** migration files (so it does not clash with an existing database) and **all schedules disabled** (so nothing fails or consumes compute prematurely).
2. **Minimum Credential Injection.** The operator supplies two required secrets: the live database connection string (direct port `5432` or session pooler, **not** transaction pooler port `6543`) and a strong backup encryption passphrase (≥ 16 characters). Backup and keep-alive workflows become immediately runnable on demand.
3. **Optional Expansion.** As needs grow, the operator adds a separate staging database secret plus protected `staging` and `production` environments (enabling human approval gates), optional cloud-branching credentials, optional webhook URL, default-branch adjustments if using `main`, and repository variables activating automatic deployments or recurring schedules.
4. **Database Baselining (First Synchronization).**
   - *For an existing live database:* Export the current `public` schema into a single starting migration file, register its timestamp as already applied in the remote history table without re-running it, reconcile any obsolete remote versions, and commit.
   - *For a brand-new empty database:* Author the first migration file and commit it.
5. **Steady-State Operation.** Once baselined, the system stays dormant until events arrive—waking ephemeral runners strictly for the seconds or minutes needed to test, deploy, reconcile, back up, verify, document, or ping.

---

## 9. Deployment Topology: Machines, Containers, and Processes

The Level 3 view below shows where every physical/virtual boundary sits during execution:

```mermaid
flowchart TB
    subgraph DevLaptop["Developer Machine (Optional Local Workflow)"]
        CLI_LOCAL["Local CLI & Docker Engine"]
        L_SB["Local Supabase Stack<br/>(API 54321, DB 54322, Shadow 54320,<br/>Studio 54323, SMTP 54324, Analytics 54327)"]
        CLI_LOCAL --- L_SB
    end

    subgraph GHCloud["GitHub Cloud Infrastructure"]
        GH_CP["Control Plane<br/>(Git, Events, Secrets,<br/>Environments, Artifact Store)"]

        subgraph Runner["Ephemeral Linux Runner VM (Created per Job, Destroyed After)"]
            PROC["Shell / Python / CLI Process<br/>(gpg, psql, supabase CLI, curl, jq)"]
            subgraph Docker["Local Docker Engine (inside Runner)"]
                PG["Short-Lived postgres:17-alpine Container<br/>(Ports 5433-5437 or 5439)"]
                SHAD["CLI-Managed Shadow DB Container<br/>(During Drift Capture Only)"]
            end
            TMP["Ephemeral /tmp Files<br/>(Purged in cleanup traps)"]
            PROC -->|"Unix pipe / fd 3"| TMP
            PROC -->|"TCP loopback / docker exec"| PG
            PROC -->|"supabase db pull"| SHAD
        end

        GH_CP -->|"Allocates & injects secrets"| Runner
    end

    subgraph SupaCloud["Supabase Cloud Infrastructure"]
        STG_DB[("Staging PostgreSQL DB<br/>(Separate Host)")]
        PROD_DB[("Production PostgreSQL DB<br/>(Port 5432 / Session Pooler)")]
        PREV_BR[("Optional Cloud Preview Branch")]
        MGMT["Management API (HTTPS)"]
    end

    PROC -->|"TLS TCP (5432)"| STG_DB
    PROC -->|"TLS TCP (5432)"| PROD_DB
    PROC -.->|"HTTPS Bearer"| MGMT
    MGMT -.-> PREV_BR
    DevLaptop -->|"git push / PR"| GH_CP
```

Every execution job gets its own isolated runner VM; jobs do **not** share memory or disk unless they explicitly pass data through the GitHub control plane (Artifacts, step outputs, or Git commits). Inside a runner, the Docker engine hosts at most one short-lived PostgreSQL 17 container (or CLI-managed shadow container) mapped to a dedicated loopback port (`5433` for restore drills, `5434` for security audits, `5435` for performance advisor, `5436` for documentation generation, `5437` for preview fallback or ephemeral staging, `5439` for the local migration lifecycle script). On a developer's laptop, the local Supabase CLI configuration runs the full multi-service stack on ports `54320`–`54327`, offering higher platform fidelity than the lightweight single-container CI checks.

---

## 10. Repository Verification References

For readers or future sessions verifying claims in this document against the actual repository (at commit `88e514e`):

| Architectural Concept / Component | Authoritative Repository Files |
|---|---|
| Overall topology & event model | All 13 workflows under `.github/workflows/*.yml` |
| Migration Linting & Lifecycle Verifier (1A) | `.github/workflows/lint-migrations.yml`, `scripts/test_local_migrations.sh` |
| Security & Access-Control Auditor (1B) | `.github/workflows/rls-security-audit.yml`, `scripts/audit_rls_behavior.sql` |
| Performance & Schema Advisor (1C) | `.github/workflows/db-advisor.yml` |
| Ephemeral PR Preview Manager (1D) | `.github/workflows/preview-database.yml` |
| Single-Stage Forward Deployer (2A) | `.github/workflows/deploy-migrations.yml` |
| Two-Stage Promoter (2B) | `.github/workflows/promote-migrations.yml` |
| Scheduled Drift Detector (3A) | `.github/workflows/drift-alert.yml` |
| Reverse Drift Capture Engine (3B) | `.github/workflows/capture-supabase-migrations.yml` |
| Encrypted Backup Creator (4A) | `.github/workflows/backup-database.yml` |
| Restore Drill & Integrity Verifier (4B) | `.github/workflows/test-restore.yml`, `scripts/verify_restore_integrity.sh` |
| Negative Failure-Mode Tester (4C) | `scripts/test_backup_negative.sh` |
| Living Schema Documentation Generator (5A) | `.github/workflows/generate-docs.yml`, `scripts/generate_schema_docs.py`, `docs/schema.md` |
| Standalone Type-Definition Generator (5B) | `.github/workflows/generate-types.yml` |
| Keep-Alive & Health Sentinel (6A) | `.github/workflows/database-keepalive.yml` |
| Shared Sandbox Helper | `scripts/init_test_pg.sh` (called by `db-advisor.yml`, `generate-docs.yml`, `promote-migrations.yml`) |
| Local developer stack config & ports | `supabase/config.toml` |
| Baselining & DR operational procedures | `docs/runbook_baselining.md`, `docs/runbook_disaster_recovery.md` |
| Complete discrepancy audit & line numbers | `learn/phase1.md` (Sections 5, 8, and 9.3) |

---

## 11. Reconstructing the Architecture from Memory

Grab a blank sheet of paper and practice drawing the system in five quick passes (do not look back until pass 5):

1. **Pass 1 — Draw the outside boundary.** Put one box in the center (*Supabase GitOps Automation*). Add humans and the optional clock on the left, Supabase databases on the right, GitHub platform services at the top, and an optional alert channel at the bottom.
2. **Pass 2 — Place the central passive store.** Inside the box, draw the *Versioned Control Store* in the middle (holding change history, types, docs, secrets, and configuration switches).
3. **Pass 3 — Ring it with the six subsystems.** Group them by purpose: (1) *Validation & Quality Gates* (no prod writes), (2) *Controlled Delivery* (Git → DB), (3) *Drift Reconciliation* (DB → Git), (4) *Resilience & Recovery* (DB → Encrypted Artifact → Cold Restore Drill), (5) *Contract & Doc Sync* (Schema → Docs & Types), and (6) *Availability Monitoring* (Heartbeat → DB).
4. **Pass 4 — Add the arrows with labels.** Clearly mark **where raw customer rows travel** (only DB → pipe → AES-256 → Artifact → Disposable Restore Container → deleted; **never** into Git) versus **where DDL travels** (Developer ↔ Git ↔ Test Sandboxes → Live DB). Add the small *Shared Sandbox Helper* feeding three components, and note the dashed unused call from Delivery to Standalone Type Generation.
5. **Pass 5 — Annotate runtime lifetime.** Circle the automation components and label them **"Ephemeral runner VMs + short-lived containers (not persistent services)."** Mark the Supabase databases and GitHub storage as the only persistent state.

---

## 12. Architecture Comprehension Checklist

You truly understand this system's architecture when you can answer every question below without peeking:

- [ ] Why is it inaccurate to describe the thirteen workflows as thirteen microservices?
- [ ] What are the six logical subsystems, and why is each isolated into its own boundary?
- [ ] Which data class is strictly forbidden from entering Git, and what path does it take instead?
- [ ] How do the Single-Stage Forward Deployer and Two-Stage Promoter differ in how they handle unrecognized remote migration history?
- [ ] Why does the Reverse Drift Capture Engine run a four-case preflight classifier *before* starting its shadow database?
- [ ] Why can the system run backups and restore drills inside separate, unconnected runs without sharing memory or disk?
- [ ] Which three components reuse the Shared Sandbox Helper, and what trade-off exists because four others duplicate setup inline?
- [ ] What happens to the repository's type definitions if `generate types` outputs empty content in the standalone generator versus inside the deployment pipeline?
- [ ] Why must the hosting repository remain private?
- [ ] Which parts of a Supabase project sit *outside* this architecture's backup boundary, and why?
- [ ] What is the fidelity difference between a runner's disposable PostgreSQL 17 container and a developer's full local Supabase stack (or a cloud preview branch)?
- [ ] What steps turn a freshly cloned template (which starts dormant with zero migrations and disabled schedules) into an active, baselined GitOps system?
