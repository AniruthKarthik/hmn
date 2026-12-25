# Phase 9: Complete Visual Architecture & Diagram Learning Guide

> **Core Architecture** (9/10) · [Home](../README.md) · ← [Trade-Offs & Critique](08-tradeoffs-and-critique.md) · [Revision & Interviews](10-revision-and-interviews.md) →

## Current implementation reference

The diagrams illustrate the core workflow and persistence design. For current extension paths and security boundaries, consult the indexed guides. Shared mode has one independent runtime per configured workspace. [Checkpoint and reading order](../README.md).


## Real files and current foundation reference

F05 adds versioned binary files, workspace-bound handles, upload/download APIs, immutable revisions, expiry and revocation. The compiled file.create, file.read and file.write workers pass handles between tasks and runs. See [01-foundations-phase-f.md](../02-enterprise-platform/01-foundations-phase-f.md) for the full current contracts, call traces, limits and verification evidence. Earlier descriptions of JSON task outputs still apply to those existing artifacts.


 
## Durable execution admission and recovery

F04 preserves QUEUED admissions across a process crash. After the listener binds and all workspaces initialize, the owning runtime loads their immutable definitions and inherited artifacts and starts them once. Previously RUNNING work becomes INTERRUPTED. Committed task results remain available, and incomplete or uncertain work requires explicit continuation subject to the F06 effect ledger and reconciliation rules. Migration 18 stores owner_epoch. Database execution writes compare the active generation while holding a shared row lock, so results from an old runtime cannot commit after ownership transfer.

Overlap defaults to reject. WORKFLOW_OVERLAP_JSON in a self-hosted deployment or workflowOverlap in a shared workspace manifest can select queue for individual workflow IDs. Queued executions wait FIFO. Admission is capped at 64 reservations per workspace and eight waiting runs per workflow. Definition edits retain exclusive admission. Waiting runs can be canceled before they start. Graceful shutdown cancels admitted work. Forced process loss leaves unclaimed work available for startup recovery. Each tenant has an independent task limiter. F08 adds remote worker claims and result leases.



## Current execution trust and limitations

An accepted run records the initiating member ID in its immutable definition. Subsequent authorization changes affect API access, while already submitted work belongs to its workspace. Shared runtimes have independent admission and worker concurrency. Each workspace currently supports one execution owner. F04 now recovers queued admissions and fences execution writes using the persisted owner generation. Approval attribution/durability, general tool scoping, budgets and remote sandbox workers are still pending and must not be inferred from the new user/credential controls.


## Workspace access (F02)

Add a membership check between the API entry point and protected route handlers. The owner manages users through Settings. A role check precedes execute, approval and cancel. Service keys go directly through header authentication.

## Workspace ownership (F01)

Read each runtime diagram as one workspace. Before the execution owner lock, insert the schema check. Shared hosting routes separate configured public hosts to independent runtime and storage boundaries, including live events and supervision.

This guide teaches the entire architecture, runtime behavior, data model, concurrency design, reliability mechanisms, algorithms, deployment setups, and security boundaries of the **Large Language Model (LLM) Orchestrator** strictly through diagrams.

Unlike code-level maps that merely list directory layouts or type definitions, every visual here models **conceptual subsystems, operating-system processes, behavioral sequences, state machines, and engineering invariants** verified against the running implementation. Conceptual simplifications and implemented limitations (such as inactive library extension interfaces or single-node scaling bounds) are explicitly labeled rather than hidden.

Every diagram includes eight structured study sections so you can both understand the design from first principles and redraw or explain any view cleanly on a whiteboard or during a principal-level architectural interview.

---

## 1. System Context Diagram (Level 0)

### What This Diagram Represents
This highest-altitude boundary map treats the entire orchestrator platform as a single opaque box, illustrating every external human user, automated caller, external **Artificial Intelligence (AI)** service, and external persistence system that exchanges information with it.

### When This Diagram Is Useful
Use this diagram during the first two minutes of any system overview, executive briefing, onboarding session, or architecture interview to establish **system scope**—showing immediately what the platform owns versus what lives outside its boundary.

### Complete Diagram

```mermaid
flowchart LR
    Human["Human Operators and Engineers (Browser UI or Terminal CLI)"]
    Auto["Automated Scripts and Continuous Integration Pipelines"]
    Core[["LLM Orchestrator Platform"]]
    Providers["External AI Model Providers (OpenAI, Anthropic, Google Gemini, Groq)"]
    Postgres[("PostgreSQL Relational Database (Optional Persistence Engine)")]

    Human -->|"Blueprint designs, launch/resume commands, approve/reject decisions"| Core
    Auto -->|"Scoped launch triggers with duplicate-prevention keys, trace polls"| Core
    Core -->|"Live WebSocket updates, outputs, usage analytics, terminal traces"| Human
    Core -->|"Accepted run identifiers, live status checks, audit events"| Auto
    Core -->|"Prompt text, bounded images, model catalog queries"| Providers
    Providers -->|"Generated replies, token counts, throttling and outage signals"| Core
    Core <-->|"Atomic state saves, snapshots, audit cursors, exclusive schema lock"| Postgres
```

### Important Elements & Responsibilities
- **Human Operators and Engineers:** Design workflows visually in a browser **User Interface (UI)** (**Single-Page Application**, **SPA**) or via text files on a terminal **Command-Line Interface (CLI)**, monitor runs in real time, decide human approval pauses, and inspect past run costs.
- **Automated Scripts and Continuous Integration (CI) Pipelines:** Programmatic callers invoking specific workflows automatically during builds or external jobs over the **Application Programming Interface (API)**.
- **LLM Orchestrator Platform:** Validates workflow graphs, enforces admission and concurrency limits, protects prompt context sizes, handles transient AI faults, persists run state, and broadcasts updates.
- **External AI Model Providers:** Four independent hosted cloud services generating natural-language or structured replies (and returning rate-limit or error signals) over encrypted internet calls.
- **PostgreSQL Relational Database (Optional):** External transactional disk database providing durable storage and multi-container conflict protection when persistent deployments require crash survival. *(Simplification note: local developer runs and standalone terminal runs omit PostgreSQL and hold volatile state strictly in internal memory.)*

### Connections & Directions
- **Callers to Platform (Inbound):** Blueprint definitions, execution triggers accompanied by optional idempotency keys (duplicate-prevention tokens), and approval decisions move inward.
- **Platform to Callers (Outbound):** Immediate acceptance acknowledgments, deduplicated live status events, final task artifacts, and latency/token analytics move outward.
- **Platform to AI Providers (Outbound Requests / Inbound Replies):** Bounded prompts and optional small images travel outward; generated completions, token usage counts, and HTTP status codes travel back.
- **Platform <-> PostgreSQL (Bidirectional):** Atomic transactions, execution run snapshots, numbered audit logs, and an exclusive schema ownership lock flow both ways.

### How the Represented System Works
1. External humans or build pipelines define multi-step task graphs or submit run commands carrying optional duplicate-prevention tokens.
2. The platform freezes a static blueprint snapshot, schedules dependency waves, assembles prompts within strict byte ceilings, and sends non-streaming requests to configured external providers.
3. State updates and token metrics save atomically to PostgreSQL (or volatile memory in local mode) before streaming live updates back to operators.

### How to Reconstruct on Paper
1. Draw one central double-bordered box labeled **LLM Orchestrator Platform**.
2. Place **Human Operators** and **Automated CI Pipelines** on the left; place **4 AI Model Providers** on the right; place **PostgreSQL (Optional)** underneath.
3. Draw directional arrows: *blueprints/triggers/approvals* in from the left, *live progress/outputs/analytics* back out left, *prompts/catalog polls* right to AI clouds, *replies/tokens/faults* back from AI clouds, and a bidirectional persistence/lock arrow down to PostgreSQL.

### Natural Spoken Explanation (Technical Interview)
> "At the context boundary, the LLM Orchestrator sits between human or CI callers on one side and four hosted AI model providers plus an optional PostgreSQL database on the other. Callers submit dependency-linked AI workflows, human approvals, and duplicate-safe run triggers; the platform handles validation, parallel scheduling, bounded retries, prompt sizing, and audit persistence, returning real-time execution streams, durable artifacts, and token/cost telemetry."

---

## 2. Simplified High-Level Architecture & Process Boundaries (Level 1)

### What This Diagram Represents
This physical-process view cracks open the Level 0 black box to distinguish **independent operating-system (OS) processes and network hops** from **co-located logical modules sharing one process memory space**.

### When This Diagram Is Useful
Consult this view before scaling, debugging cross-process failures, configuring containers, or answering *"which pieces are actually separate network services versus in-process packages?"*

### Complete Diagram

```mermaid
flowchart TB
    subgraph ClientSide["Client Workstation Processes"]
        Browser["Web Browser Process (SPA Visual Studio and Monitor)"]
        CLI["Terminal CLI Process (Dual Mode: Local Engine OR Remote Client)"]
    end

    subgraph ServerHost["Deployment Host / Container Network"]
        Proxy["Optional Reverse Proxy Process (Nginx or Local Dev Server)"]
        subgraph MainServer["Primary Orchestrator Server Process (Single Modular Monolith)"]
            WebLayer["Web and Security Gateway"]
            EngineLayer["Validator, Admission, Execution Engine, and Watchdog"]
            AILayer["Prompt Assembler, Provider Adapters, and Model Cache"]
            HubLayer["Storage Interface, Event Bus, and Audit Logger"]
            WebLayer --> EngineLayer
            EngineLayer --> AILayer
            EngineLayer --> HubLayer
            AILayer --> HubLayer
        end
        PGProcess[("Optional PostgreSQL Database Process")]
    end

    Clouds["External AI Model Clouds (OpenAI, Anthropic, Gemini, Groq)"]

    Browser -->|"HTTP JSON REST and WebSockets"| Proxy
    Proxy -->|"Forwarded HTTP/1.1, WebSocket Upgrade, Origin Metadata"| WebLayer
    Browser -.->|"Direct connection when unified container serves SPA"| WebLayer
    CLI -->|"Remote trace and replay HTTPS polling"| WebLayer
    HubLayer <-->|"Pooled TCP SQL, Transactions, Session Schema Lock"| PGProcess
    AILayer -->|"Outbound HTTPS Requests (30s timeout)"| Clouds
    CLI -.->|"Direct HTTPS model calls in local standalone terminal mode"| Clouds
```

### Important Elements & Responsibilities
- **Web Browser Process:** Runs compiled client-side browser code for visual graph building, approval reviews, and event streaming; never contacts AI vendors or PostgreSQL directly.
- **Optional Reverse Proxy Process:** Either a production **Nginx** web container or a local developer server serving frontend bundles and forwarding web traffic plus WebSocket upgrades under one address. Omitted entirely when the unified server container hosts static files directly.
- **Primary Orchestrator Server Process:** A single compiled **modular monolith** holding the web gateway, validator, planner, admission lock, parallel stage engine, agent prompt layer, provider adapters, event bus, and persistence layer in shared **Random-Access Memory (RAM)**.
- **Terminal CLI Process:** Operates in two distinct physical modes: *(1) remote inspector mode*, acting purely as an HTTP trace client to the server; or *(2) local execution mode*, embedding its own ephemeral copy of the compiler, execution engine, in-memory store, and provider clients without touching PostgreSQL or any server.
- **PostgreSQL Process:** Dedicated relational database engine running outside server memory (absent during memory-only fallback or standalone CLI runs).
- **External AI Model Clouds:** Hosted remote **Hypertext Transfer Protocol Secure (HTTPS)** endpoints.

### Connections & Directions
- **Browser -> Proxy -> Web Gateway (or Direct):** Sends **Hypertext Transfer Protocol (HTTP)** / **Representational State Transfer (REST)** **JavaScript Object Notation (JSON)** commands and upgrades persistent **WebSockets (WS)**; Proxy preserves original host, connection upgrade, and **Transport Layer Security (TLS)** scheme metadata.
- **In-Process Calls Inside Monolith:** Internal subsystems interact via fast direct function calls and memory channels—zero internal message brokers or network **Remote Procedure Calls (RPCs)**.
- **Storage <-> PostgreSQL Process:** Communicates over **Transmission Control Protocol (TCP)** connection pools using **Structured Query Language (SQL)** queries, binary JSON payloads, transactions, and locks.

### How the Represented System Works
Rather than splitting scheduling, prompting, and event logging into fragile network microservices, the platform bundles all coordination into one cohesive executable. Physical process boundaries exist only where hardware, client interaction, proxy termination, or disk persistence demands isolation—keeping internal handoffs nanosecond-fast while external network calls remain clean and observable.

### How to Reconstruct on Paper
1. Draw three horizontal bands: **Client Processes** (top), **Server Host** (middle), and **AI Clouds** (bottom).
2. Inside Client Processes place **Browser** and dual-mode **CLI**.
3. Inside Server Host draw one large **Primary Server Monolith** box holding four stacked layers (*Web Gateway -> Validator/Engine -> Prompt/Providers -> Storage/Event Bus*), place **Optional Reverse Proxy** beside it, and **Optional PostgreSQL** next to Storage.
4. Connect internal layers downward with solid arrows, connect external processes across network hops, and add the dotted CLI direct line down to AI Clouds for standalone runs.

### Natural Spoken Explanation (Technical Interview)
> "Physically, this system is a modular monolith rather than a microservice mesh—at most five OS processes exist: the user's browser, an optional Nginx or dev reverse proxy, the compiled orchestrator server binary, a dual-mode CLI binary, and an optional PostgreSQL database. Keeping validation, admission, stage execution, prompt budgeting, and event fan-out inside one process eliminates broker overhead for local-first reliability, while clean internal interface boundaries keep storage and provider integrations swappable."

---

## 3. Detailed Component Architecture Diagram (Level 2)

### What This Diagram Represents
This architectural deep-dive expands the internal server monolith from Level 1 into every cooperating logical subsystem, showing exact internal responsibilities, storage ports, and asynchronous publish-subscribe wiring. *(Accurate scope boundary: un-wired experimental library skeletons inside the codebase—such as agent tools, short-term conversation memory, observer plugins, token-bucket rate shapers, and cost routers—do not run in stock production paths and are intentionally omitted below.)*

### When This Diagram Is Useful
Use this diagram when designing new extensions, investigating how a subsystem triggers another, or tracing cross-cutting coupling (such as how admission locks coordinate with both HTTP edits and watchdog cancellations).

### Complete Diagram

```mermaid
flowchart TB
    Callers["Callers (Browser SPA, CI Automation, Remote CLI)"]

    subgraph Edge["Network Edge and Security Gateway"]
        Ingress["Request Router and Middleware Stack (Shutdown, Log, CORS, Auth/Origin/CSRF, 1 MiB Cap)"]
        WSHub["WebSocket Stream Hub (256-Slot/Socket, 25s Heartbeat + Re-Auth)"]
        StaticSPA["Static UI Bundle Server (Fallback Routing)"]
    end

    subgraph Planning["Stateless Definition and Graph Layer"]
        Compiler["YAML / JSON Text Compiler (CLI Local Mode)"]
        Validator["Structure, Ceiling, Image, and 3-State DFS Validator"]
        Planner["Kahn Alphabetical Stage Wave Planner"]
    end

    subgraph Execution["Admission and Stage Runtime Core"]
        Admission["Admission Controller (64 Reservations, Frozen Snapshots, Resume Preparer)"]
        StageExec["Stage Wave Executor (100 Stage Workers, Gating, Loops, Fallbacks)"]
        Semaphore["Global Attempt Counting Semaphore (Default 100 Permits)"]
        Approvals["Approval Coordinator (One-Time Records + In-Memory Signal Map)"]
        Watchdog["Overdue Execution Watchdog (30s Periodic Sweep)"]
    end

    subgraph Intelligence["AI Context and Provider Layer"]
        Assembler["Prompt Assembler and Reply Parser (UTF-8 Byte Budget, Token Capture)"]
        Catalog["Provider Registry and Model Catalog Cache (Single-Flight 1m TTL)"]
        Adapters["4 Native Provider HTTP Adapters (30s Timeout; Streaming Disabled)"]
    end

    subgraph PersistenceAndBus["Persistence Contract and Observability Hub"]
        StoreAPI[["Unified Storage Contract (Projections + Immutable History)"]]
        MemEngine[("In-Memory Deep-Copy Engine (Volatile RAM)")]
        PGEngine[("PostgreSQL Engine (ACID Transactions, 36 Migrations, Schema Lock)")]
        EventBus["Bounded Async Event Bus (1,000-Slot Queue; 1 Server / 10 CLI Workers)"]
        Audit["Buffered Audit Logger (256-Slot Queue; Stdout + Unscoped Persist)"]
        Analytics["Trace Latency (p50/p95) and Cost Calculator"]
    end

    Callers -->|"REST JSON + Auth Headers/Cookies"| Ingress
    Callers <-->|"WS Upgrade + Origin Check"| WSHub
    Callers -->|"Static Asset Requests"| StaticSPA

    Ingress -->|"Validate Save / Preview"| Validator
    Validator --> Planner
    Compiler --> Validator
    Ingress -->|"Reserve / Launch / Cancel / Resume"| Admission
    Ingress -->|"Submit Decision"| Approvals
    Ingress -->|"Trace and Metrics Queries"| StoreAPI
    Ingress -->|"Trace Calculations"| Analytics
    Ingress -->|"Model Discovery"| Catalog

    Admission --> Validator
    Admission --> StoreAPI
    Admission -->|"Spawn Background Run"| StageExec
    Watchdog -->|"Query Overdue Active Flows"| StoreAPI
    Watchdog -->|"Trigger Cancel Handle"| Admission

    StageExec --> Planner
    StageExec -->|"Pause Without Permits"| Approvals
    StageExec -->|"Lock Strictly Per Attempt"| Semaphore
    StageExec --> Assembler
    StageExec --> StoreAPI
    StageExec -->|"Post-Commit Publish"| EventBus

    Approvals --> StoreAPI
    Approvals --> EventBus

    Assembler --> Adapters
    Assembler -->|"Immediate Token Event"| EventBus
    Catalog --> Adapters
    StoreAPI --> MemEngine
    StoreAPI --> PGEngine

    EventBus --> WSHub
    EventBus --> Audit
    Audit -->|"Persist Only If Run ID Absent"| StoreAPI
```

### Important Elements & Responsibilities
- **Request Router & Middleware Stack:** Terminates incoming HTTP calls through ordered defensive filters (shutdown check, access logging, **Cross-Origin Resource Sharing** (**CORS**), multi-lane credential validation, **Cross-Site Request Forgery** (**CSRF**) checks, and `1` mebibyte (**MiB**) payload limit).
- **Text Compiler, Structural Validator & Stage Planner:** Pure, stateless components guaranteeing zero side effects while parsing **YAML Ain't Markup Language (YAML)** and JSON workflows, checking structural limits, rejecting circular graphs as valid **Directed Acyclic Graphs (DAGs)** via linear **Depth-First Search (DFS)**, and building deterministic waves.
- **Admission Controller:** Owns the `64`-workflow reservation lease table, creates frozen pre-launch definition snapshots, manages cancellation contexts, and orchestrates child run creation on resume.
- **Stage Wave Executor & Global Semaphore:** Steps through waves sequentially, fans out up to `100` stage workers, evaluates conditional branching/joins/sequential loops, runs panic/schema wrappers, enforces shared retry+fallback budgets, and isolates active outbound HTTP calls inside the `100`-permit global counting semaphore.
- **Approval Coordinator & Overdue Watchdog:** Approval Coordinator persists one-time pause gates and bridges in-memory wakeup signals without touching semaphore permits; Watchdog runs every `30s` as a safety timer backstop.
- **Prompt Assembler, Catalog Cache & Native Adapters:** Sizes prompts conservatively in **Unicode Transformation Format 8-bit (UTF-8)** bytes, handles JSON reply unwrapping, emits token counts, maintains a single-flight model inventory cache with a 1-minute **Time-to-Live (TTL)**, and communicates with OpenAI, Anthropic, Gemini, and Groq.
- **Unified Storage Contract:** Interchangeable repository abstraction backed either by a deep-copying in-memory store or transactional PostgreSQL with **Atomicity, Consistency, Isolation, Durability (ACID)** guarantees and a schema advisory lock.
- **Bounded Event Bus, Audit Logger & Trace Calculator:** Dispatches post-commit events asynchronously to WebSockets and structured stdout logs while preventing duplicate database audit rows, computing median (50th percentile, **p50**) and tail (95th percentile, **p95**) latencies alongside cost estimates.

### Connections & Directions
- **Dependency Direction Inward:** Outer edge handlers depend inward on Planning, Admission, Storage, and Providers; Planning depends on nothing external.
- **Control vs. Telemetry Split:** Control operations commit state synchronously to Storage *first*, and only then push lightweight event copies onto the **Event Bus** for **WebSocket Hub** and **Audit Logger** subscribers.
- **Watchdog Feedback Loop:** Queries overdue blueprints from Storage and triggers cancellation handles held inside the Admission Controller.

### How the Represented System Works
Requests enter through the Edge Middleware stack; definition saves validate immediately via Validator + Storage; execution requests acquire an exclusive reservation from Admission Control, persist a frozen queued snapshot, and spawn Stage Execution asynchronously. Stage Execution pulls wave tasks across workers, enters Approval pauses permit-free when flagged, acquires Global Semaphore permits solely around active Prompt Assembler + Adapter HTTP calls, commits results atomically to Storage, and emits events onto the Event Bus toward WebSockets and Audit logs.

### How to Reconstruct on Paper
1. Draw five vertical tiers left-to-right or top-to-bottom: **(1) Edge Gateway & WS Hub**, **(2) Pure Compiler/Validator/Planner**, **(3) Admission, Stage Engine, Semaphore, Approvals & Watchdog**, **(4) Prompt Assembler, Catalog Cache & 4 Adapters**, and **(5) Shared Basement: Unified Storage Port (Memory vs Postgres) alongside Bounded Event Bus & Audit/Analytics**.
2. Connect Edge downward to Validator, Admission, Approvals, Storage, Catalog, and Analytics.
3. Draw the two signature protective side-loops inside Execution: *Semaphore strictly below Stage Executor around Adapter calls* and *Approval Coordinator bypassing Semaphore completely*.
4. Finish with the *Commit-Before-Broadcast* arrow: Execution writes to Storage first, then emits to Event Bus -> WS Hub + Audit.

### Natural Spoken Explanation (Technical Interview)
> "Inside the monolith, components follow clean ports-and-adapters layering. The ingress gateway funnels validated calls through stateless graph validation into an Admission Controller capped at 64 active workflow reservations. Once Admission freezes the blueprint snapshot into Storage, a background Stage Execution Engine walks deterministic waves, coordinating approvals permit-free and funneling only active provider calls from the Prompt Assembler through a 100-permit global semaphore. Every durable transition commits to PostgreSQL or Memory first before broadcasting asynchronously across a 1,000-slot event bus to isolated 256-slot WebSocket tabs."

---

## 4. End-to-End Execution Sequence Diagrams

To keep each timeline crisp and readable, end-to-end orchestration is presented across two complementary sequences: **(4A)** primary workflow submission, admission, and stage completion, and **(4B)** human approval pauses and snapshot-preserving resumption.

### Diagram 4A: Primary Submission, Admission & Multi-Stage Execution Sequence

#### What This Diagram Represents
A chronological message trace showing exact handoffs, synchronous-to-asynchronous boundaries, permit acquisitions, and durable-before-live guarantees from saving a blueprint through workflow completion.

#### When This Diagram Is Useful
Read this diagram when verifying latency expectations, tracing why duplicate client retries never double-bill, or proving when the caller receives `202 Accepted` relative to durable persistence.

#### Complete Diagram

```mermaid
sequenceDiagram
    autonumber
    actor Caller as Operator or CI Script
    participant GW as Request Gateway
    participant Val as Validator and Planner
    participant Adm as Admission Controller
    participant Store as Storage Backend
    participant Exec as Stage Execution Engine
    participant Sem as Global Semaphore (100)
    participant AI as Prompt Assembler and Provider
    participant Hub as Event Bus and WS

    Caller->>GW: Save Workflow Definition (JSON)
    GW->>Val: Check caps, refs, images, and 3-state DFS cycles
    Val-->>GW: Valid DAG
    GW->>Store: Save blueprint and generated task agents (atomic)
    Store-->>GW: Committed
    GW-->>Caller: 201 Created

    Caller->>GW: Start Run (+ optional Idempotency Header)
    GW->>GW: Derive deterministic SHA-256 run ID if key supplied
    GW->>Store: Lookup prior run under derived ID
    alt Matching Run Found
        Store-->>GW: Existing summary
        GW-->>Caller: 202 Accepted (Replay existing run ID, 0 new execution)
    else Fresh Submission
        GW->>Adm: Borrow Exclusive Workflow Reservation (max 64 server-wide)
        GW->>Val: Verify >=1 task AND valid paired provider+model configs
        Adm->>Store: Atomic Persist: QUEUED Run + Frozen Snapshot + Tasks
        Store-->>Adm: Committed Durably BEFORE Ack
        Adm->>Exec: Spawn Background Execution Holding Reservation
        GW-->>Caller: 202 Accepted + Status Location
    end

    Exec->>Val: Build Deterministic Kahn Stage Waves
    Exec->>Store: Commit Run Transition QUEUED -> RUNNING
    Exec->>Hub: Broadcast Workflow Started

    loop For Each Stage Wave Sequentially
        Exec->>Exec: Freeze Read-Only Artifacts from Prior Stages
        par Up to 100 Stage Workers Run Wave Tasks Concurrently
            Exec->>Exec: Gate Dependencies, Joins, Branch Rules, Loop Limits
            Exec->>Sem: Acquire 1 Active Attempt Permit
            Exec->>AI: Budget UTF-8 Prompt -> Send HTTPS Generation Request
            AI-->>Exec: Return Reply + Usage Tokens
            Exec->>Store: Commit Token Usage Event (+ Serialized Sequence and Totals)
            Exec->>Hub: Broadcast Token Usage Event
            Exec->>Sem: Release Permit IMMEDIATELY (Outside Retry Sleep)
            Exec->>Store: Atomic Commit Task COMPLETED + Output Artifact
            Exec->>Hub: Broadcast Task Completed Event
        end
        Exec->>Store: Save Version-2 Stage Progress Checkpoint (SHA-256 Hash)
    end

    Exec->>Store: Commit Terminal Run Status + Audit Event
    Exec->>Hub: Broadcast Workflow Completed
    Hub-->>Caller: Push WebSocket Event (Reconciled with 5s Cursor Poll)
    Exec->>Adm: Release Workflow Reservation
```

#### Important Elements & Responsibilities
- **Request Gateway:** Enforces body limits, derives **Secure Hash Algorithm 256-bit (SHA-256)** run identifiers from idempotency headers, checks workflow trigger scopes, and issues synchronous responses.
- **Validator & Planner:** Verifies blueprint integrity upfront and partitions DAG stages deterministically once admitted.
- **Admission Controller:** Prevents simultaneous edits/launches on one workflow via reservation leases and freezes definitions prior to response acknowledgment.
- **Storage Backend:** Persists queued runs before network ack, serializes audit sequences alongside token totals, and isolates completed outputs.
- **Stage Execution Engine & Global Semaphore:** Launches concurrent stage workers, enforces gating, and wraps individual HTTP calls tightly in concurrency permits.
- **Prompt Assembler & Provider:** Checks conservative byte budgets and exchanges HTTPS messages with AI endpoints.
- **Event Bus & WS Hub:** Receives committed events asynchronously and forwards live updates alongside `5s` browser cursor reconciliation.

#### Connections & Directions
- **Synchronous Pre-Ack Path (Steps 1–17):** Bidirectional checks ending in `Store -->> Adm: Committed` strictly *before* `GW -->> Caller: 202 Accepted`.
- **Background Async Path (Steps 18–31):** One-way spawn into background execution, looping stages sequentially while executing tasks in parallel waves.
- **Commit-Before-Broadcast Pairs:** Every `Store` write step immediately precedes its matching `Hub` broadcast step.

#### How the Represented System Works
Authoring validates structural rules synchronously and stores editable templates. Submitting a run first checks idempotency keys against storage so network retries collapse cleanly to one `202 Accepted` response. Fresh runs lock a workflow reservation, freeze all blueprint/agent state into a queued run atomically before responding, then step wave-by-wave asynchronously: borrowing a concurrency permit strictly around active provider HTTP execution, recording paid token usage immediately on response (even before optional schema checks!), persisting task completion and checkpoints, and releasing the reservation cleanly on completion.

#### How to Reconstruct on Paper
1. Write 8 vertical lifelines left-to-right: **Caller, Gateway, Validator, Admission, Storage, Stage Engine, Semaphore, AI Provider, Event Hub**.
2. Draw **Save Block** (Caller -> Gateway -> Validator -> Storage -> 201).
3. Draw **Admit Block** with an `alt` branch for *Idempotent Replay* vs *Fresh Reserve + Pre-202 Snapshot Commit*.
4. Draw **Execution Loop**: Start transition, Stage Wave box containing *Acquire Semaphore -> Prompt/Call AI -> Save Token Totals -> Release Semaphore -> Commit Task/Artifact -> Save V2 Checkpoint*, ending in *Commit Run Finish -> Broadcast -> Release Reservation*.

#### Natural Spoken Explanation (Technical Interview)
> "Workflow runs follow a strict sync-validate, atomic-commit, async-execute boundary. Calling start first checks for an idempotent SHA-256 run key match; on a fresh submission, Admission takes a per-workflow lease and commits a frozen snapshot in `QUEUED` state before returning HTTP 202 so no accepted run vanishes on crash. Background workers march wave by wave, borrowing a global semaphore permit strictly around each provider HTTP call, committing token counts and artifacts inside ACID transactions, and broadcasting to WebSockets only after storage commit."

---

### Diagram 4B: Human Approval Gate & Snapshot-Preserving Run Resume Sequence

#### What This Diagram Represents
Shows how a pause-and-resume workflow operates safely without blocking global throughput—covering both live **human sign-off** mid-run and **child-run recovery** after failure, cancellation, or server crash.

#### When This Diagram Is Useful
Essential when explaining why long human reviews never exhaust model capacity permits, how double-clicks on approval buttons avoid corrupt races, and why editing a blueprint today never breaks yesterday's interrupted run on resume.

#### Complete Diagram

```mermaid
sequenceDiagram
    autonumber
    participant Worker as Stage Task Worker
    participant Appr as Approval Coordinator
    participant Store as Storage Backend
    participant Hub as Event Bus and WS
    actor Human as Operator (Browser / CLI)
    participant Adm as Admission Controller

    Note over Worker,Human: Part 1 — Permit-Free Human Approval Gate
    Worker->>Appr: Task Requires Human Approval (0 Global Permits Held!)
    Appr->>Store: Atomic Tx: Shared Run Lock -> Insert PENDING Approval + Task WAITING_FOR_APPROVAL
    Store-->>Appr: Committed
    Appr->>Appr: Register One-Time Decision Signal Channel in RAM
    Appr->>Hub: Broadcast Waiting-for-Approval Event
    Hub-->>Human: UI / Terminal Shows Pending Approval Prompt

    Note over Worker,Human: Other Unrelated Workflows Execute Normally Using Free Global Semaphore!

    Human->>Appr: Submit Approve / Reject (+ Approval ID)
    Appr->>Store: Conditional Update (WHERE Approval=PENDING AND Run=RUNNING)
    alt Run Already Finished, Timed Out, Canceled, or Already Decided
        Store-->>Appr: Zero Rows Matched -> Return 409 Conflict
    else Valid Decision Committed
        Store-->>Appr: Approval Marked APPROVED or REJECTED
        Appr->>Appr: Remove Map Entry & Deliver Signal on Channel
        Appr-->>Human: 200 OK Decision Accepted
        Appr-->>Worker: Unblock Suspended Task
    end

    Note over Worker,Adm: Part 2 — Later Failure / Restart Followed by Snapshot-Preserving Resume
    Human->>Adm: Request Resume on Terminal Parent Run (+ Optional Idempotency Key)
    Adm->>Store: Repeatable-Read Load Parent Detail (Snapshot + Tasks + Artifacts + V2 Checkpoint)
    Adm->>Adm: Verify Failed/Interrupted/Canceled Status & Validate V2 SHA-256 Hash
    Adm->>Store: Check Whether Blueprint Active Pointer == Parent ID (Sets Projected Flag)
    Adm->>Store: Atomic Commit: Child QUEUED Run (Parent Snapshot + Retained Done Tasks + Cloned Artifacts)
    Store-->>Adm: Committed
    Adm-->>Human: 202 Accepted (New Child Run ID)
    Adm->>Worker: Launch Child Run (Skips Inherited COMPLETED Tasks Automatically!)
```

#### Important Elements & Responsibilities
- **Stage Task Worker:** Suspends cleanly on a memory signal channel alongside task cancellation contexts without reserving concurrency permits.
- **Approval Coordinator:** Ties durable one-time database records (`PENDING` / `APPROVED` / `REJECTED` / `EXPIRED`) cleanly to live memory wakeup channels.
- **Storage Backend:** Enforces conditional updates guaranteeing approvals cannot resolve on already canceled or timed-out runs, and provides repeatable-read reads during resume reconstruction.
- **Admission Controller (Resume Role):** Reconstructs workflow graphs strictly from the parent run's frozen snapshot—ignoring post-launch blueprint edits or deletions—clones completed parent artifacts onto fresh IDs, resets unfinished tasks cleanly to `PENDING`, and computes whether live projections follow the resumed child.

#### Connections & Directions
- **Pause & Wakeup Loop (Steps 1–12):** Persist first -> register channel -> notify UI -> UI posts decision -> conditional DB commit *before* channel wakeup -> worker resumes or fails cleanly.
- **Resume Lineage Path (Steps 13–19):** Load immutable parent under snapshot isolation -> validate Version-2 checkpoint hash -> compare active blueprint pointer -> commit child run inheriting completed work -> skip done tasks on stage loop.

#### How the Represented System Works
Approval gates freeze execution at zero concurrency cost: workers release or never borrow global semaphore permits while awaiting human review. Simultaneous clicks or expired timeouts collide harmlessly at the conditional database update (`409 Conflict`). Later, if any run lands in `FAILED`, `INTERRUPTED`, or `CANCELED`, resuming constructs a brand-new linked **child run** from the parent's immutable snapshot—carrying completed artifacts forward under cloned identifiers and preserving live UI projection state only if a newer run hasn't superseded the workflow blueprint.

#### How to Reconstruct on Paper
1. Split vertically into two clear acts: **Top Half = Human Approval Pause**, **Bottom Half = Historical Resume**.
2. Top Half: Draw `Worker -> Coordinator -> Store (WAITING)` + `(Zero Semaphore Permits!)` note, draw `Human -> Coordinator -> Conditional Update -> Signal Channel -> Worker` branch.
3. Bottom Half: Draw `Human -> Admission -> Read Parent Snapshot & Checkpoint -> Compare Blueprint Pointer -> Save Child Run with Cloned Artifacts -> Skip Completed Tasks`.

#### Natural Spoken Explanation (Technical Interview)
> "Human approvals suspend tasks without holding any global semaphore permits—saving a `PENDING` approval record and waiting on an in-memory signal channel so unrelated runs keep flowing. When an operator approves, the backend performs a conditional database update requiring the run to still be `RUNNING` and the approval still `PENDING` before waking the worker, eliminating late-approval races. On resume after a crash or failure, Admission reloads the parent's frozen definition—never today's edited blueprint—clones completed artifacts onto a linked child run, and skips already completed tasks cleanly."

---

## 5. Data-Flow Diagram (Blueprint to Deduplicated Timeline)

### What This Diagram Represents
Traces how raw data objects change shape, copy cleanly across isolation boundaries, shrink under context ceilings, convert into vendor wire bytes, and reconcile back into structured outputs and deduplicated streams.

### When This Diagram Is Useful
Ideal for understanding memory isolation (why live runs never corrupt stored maps), prompt truncation behavior, why token costs still appear when JSON validation rejects a reply, and how UI logs self-heal after network drops.

### Complete Diagram

```mermaid
flowchart LR
    Input["Incoming JSON / YAML Payload (<= 1 MiB, Validated Schema + Images)"] -->|"Strict Decode & Synthesize Agents"| LiveStore[("Blueprint Projection Store")]
    LiveStore -->|"Launch Snapshot (Deep Copy + Reset)"| RunRec[("Immutable Run Snapshot & Tasks")]
    RunRec -->|"Stage-Start Shallow Prefix Clone & Lazy Sort"| View["Frozen Stage Artifact View (Read-Only)"]

    View -->|"Priority Packing: Item -> Direct Deps -> Older Artifacts"| Assembler["Prompt Assembler (1 UTF-8 Byte = 1 Token <= 128 KiB)"]
    Input -.->|"Inline PNG/JPEG <= 256 KiB, 1..1024px"| Assembler

    Assembler -->|"Vendor JSON Wire + Base64 Images"| Adapter["Provider HTTPS Adapter (30s Client Timeout)"]
    Adapter -->|"Raw Response Text + Exact Token Counts"| Telemetry["Immediate Pre-Validation Token Capture"]
    Telemetry -->|"Committed & Deduplicated by Event ID"| Rollup[("Audit Event Sequence + Token Totals")]

    Adapter -->|"Strip Code Fences + Parse JSON / Coerce String"| Validate["Schema Validation Wrapper"]
    Validate -->|"Valid Output Map"| ArtifactStore[("Execution Artifact (JSON Document) + Version-2 Hash Marker")]
    ArtifactStore -->|"Next Stage Frozen View"| View

    Rollup -->|"Post-Commit Async Push (1,000-slot)"| WS["256-Slot Live Socket Stream"]
    Rollup -->|"Keyset Cursor Poll Every 5s"| Poll["Browser Poll Slice (<= 500)"]
    WS -->|"Live Slice (<= 200)"| Merge["Browser Memory Map (Deduplicated by Event ID)"]
    Poll --> Merge
```

### Important Elements & Responsibilities
- **Blueprint Projection Store & Immutable Run Snapshot:** Separates editable drafts from frozen run inputs via cycle-safe deep copying (`(pointer address, type, slice length)` memoization so sub-slices copy cleanly).
- **Frozen Stage Artifact View:** Read-only slice snapshot taken once when each wave begins, sorted lazily on `(Task ID, Artifact ID)` so concurrent stage siblings never read out-of-order updates.
- **Prompt Assembler:** Computes conservative UTF-8 byte limits (`min(128 KiB, window - maxOutput - 32 - 2048 * images)`, where **KiB** stands for **kibibytes**), checks up to 2 attached **Portable Network Graphics (PNG)** or **Joint Photographic Experts Group (JPEG)** images encoded via **Radix-64 Binary-to-Text Encoding (Base64)**, protects >= 50% of remaining space for the interpolated user prompt, suppresses colliding display aliases, and trims overflows strictly along valid UTF-8 codepoint boundaries.
- **Immediate Pre-Validation Token Capture:** Records real billed model tokens *right after receiving provider HTTP bytes*—so malformed JSON replies still preserve honest cost accounting!
- **Schema Validation Wrapper:** Strips optional markdown fences, decodes JSON keys or maps plain strings, and checks required field types before committing outputs.
- **Browser Merge Map:** Unifies fast `200`-slot WebSocket arrivals with durable `500`-slot cursor polls into one deduplicated timeline (resetting automatically if server restarts reset sequence numbering).

### Connections & Directions
- Left-to-right data pipeline with two crucial internal forks: **(1)** raw vendor responses record token usage *before* schema checks can reject outputs, and **(2)** persisted audit events split into fast volatile WebSocket pushes plus reliable 5-second cursor backfill converging inside the browser map.

### How the Represented System Works
Validated definitions freeze into immutable snapshots at execution admission. Before each wave, finished artifacts form a frozen view feeding the Prompt Assembler, which substitutes template keys in one non-recursive pass and trims context safely along UTF-8 boundaries. Provider HTTP replies record billed token counts straight into transactional storage (deduplicated inside a **Common Table Expression** (**CTE**)), unwrap JSON outputs through schema checks, and commit artifacts alongside `~200`-byte Version-2 stage checkpoints before broadcasting events asynchronously to browser tabs.

### How to Reconstruct on Paper
1. Draw three horizontal lanes from left to right: **(Top) Blueprint -> Run Snapshot -> Stage Frozen View**, **(Middle) Prompt Assembler -> Provider Adapter -> Schema Check -> Artifact Feedback Loop**, and **(Bottom) Pre-Schema Token Capture -> Audit Sequence + Totals -> Dual Split (WS Push + 5s Poll) -> Deduplicated Browser Map**.
2. Annotate key ceilings directly on arrows: `1 MiB` input, `<= 256 KiB` images, `1 byte = 1 token <= 128 KiB`, `UTF-8 boundary clip`, and `500 poll + 200 live` merge map.

### Natural Spoken Explanation (Technical Interview)
> "Data moves through strict copy-and-freeze boundaries. Blueprint saves are deep-copied into immutable run snapshots at launch; at the top of each stage, completed artifacts freeze into a read-only view so concurrent workers never suffer race conditions. Inside each AI step, the Prompt Assembler treats 1 UTF-8 byte as 1 token to guarantee context safety without tokenizer dependencies. Crucially, token counts commit atomically *before* schema validation checks so failed parses still record real spend, and persisted events fan out to WebSockets while 5-second cursor polls converge in a browser deduplication map."

---

## 6. Conceptual Entity-Relationship Diagram (Two-Plane Persistence Model)

### What This Diagram Represents
Models all permanent and projected entities managed by the storage layer, their cardinalities, ownership boundaries, and why editable workflow projections sit completely decoupled from historical run deletion. *(Same conceptual model executes identically in PostgreSQL tables and in the In-Memory deep-copy store.)*

### When This Diagram Is Useful
Essential when understanding why deleting a workflow removes it from active dashboards without wiping cost history, artifacts, or resumable historical runs, and why non-loop tasks succeeding on Attempt 1 omit attempt-table clutter.

### Complete Diagram

```mermaid
erDiagram
    WORKFLOW_BLUEPRINT ||--o{ PROJECTED_TASK : "owns via cascading delete"
    WORKFLOW_BLUEPRINT ||--o{ PROJECTED_CHECKPOINT : "tracks latest projection"
    WORKFLOW_BLUEPRINT ||--o{ PROJECTED_ARTIFACT : "displays projected outputs"
    WORKFLOW_BLUEPRINT }o--o| EXECUTION_RUN : "optional pointer to live projected run"
    WORKFLOW_BLUEPRINT ||--o{ LEGACY_ARTIFACT : "retains pre-history workflow artifacts"
    AGENT_PROFILE ||--o{ WORKFLOW_BLUEPRINT : "referenced logically by tasks"

    EXECUTION_RUN ||--o| EXECUTION_RUN : "parent resume lineage (same workflow)"
    EXECUTION_RUN ||--|{ EXECUTION_TASK : "owns run-scoped tasks"
    EXECUTION_RUN ||--o{ EXECUTION_CHECKPOINT : "appends Version-2 stage hashes"
    EXECUTION_RUN ||--o{ EVENT_LOG : "records scoped audit trail"

    EXECUTION_TASK ||--o{ EXECUTION_ATTEMPT : "records errors and loop items"
    EXECUTION_TASK ||--o{ EXECUTION_ARTIFACT : "stores immutable JSON outputs"
    EXECUTION_TASK ||--o{ EXECUTION_APPROVAL : "tracks pause approval gates"

    EVENT_LOG }o..|| MODEL_TOKEN_TOTALS : "CTE conflict-safe atomic increment"
```

### Important Elements & Responsibilities
- **Workflow Blueprint (Projection Plane):** Holds the live editable workflow metadata and an optional pointer to its current projected execution run. Intentionally restricts status to 4 states (`PENDING`, `RUNNING`, `COMPLETED`, `FAILED`).
- **Projected Task / Projected Artifact / Projected Checkpoint:** Live dashboard tables synced *only* when an active run runs with its live projection flag enabled; cascading deletion removes them cleanly if the blueprint is deleted.
- **Agent Profile:** Persisted persona settings (provider, model, prompt rules) synthesized automatically for inline task models or registered upfront; preserved indefinitely even if workflows are deleted.
- **Execution Run (Immutable History Plane):** Self-contained run instance capturing the full frozen definition snapshot (cleaned blueprint, tasks, and embedded agents) plus parent resume pointer. **Crucially holds NO foreign-key enforcement requiring the parent `Workflow Blueprint` row to remain alive!**
- **Execution Task / Attempt / Artifact / Checkpoint / Approval:** Run-scoped immutable records keyed cleanly to `(run, task)` or `(run, id)`. *Implemented detail:* `Execution Attempt` records persist **only** when an attempt fails or inside bounded per-item loops—first-try non-loop successes store directly inside `Execution Task` and `Execution Artifact`.
- **Event Log & Model Token Totals:** Gapless sequence-ordered append-only log (`EVENT_LOG`) coupled transactionally via a SQL Common Table Expression (**CTE**) to deduplicated per-model cumulative counts (`MODEL_TOKEN_TOTALS`).
- **Legacy Artifact Archive:** Preserves historical artifacts created before durable execution runs were introduced.

### Connections & Directions
- **Blueprints -> Projected Children (Cascade Owned):** Replacing or deleting a blueprint cleans up its projected children cleanly.
- **Workflow Blueprint -> Execution Run (Optional Forward Link):** Points forward from live UI projection to active run—*never the reverse*—allowing blueprints to be edited or deleted safely while preserving audit trails.
- **Execution Run -> Self (`parent`):** Child runs created by Resume link cleanly back to failed/interrupted/canceled parents sharing the same workflow identifier.
- **Event Log -> Model Token Totals:** Dotted dependency represents atomic transactional aggregation gated by duplicate event ID filtering (`ON CONFLICT DO NOTHING`).

### How the Represented System Works
Splitting mutable dashboard projections from immutable run trees solves evolutionary workflow safety cleanly. Editing a template replaces projected rows safely without touching yesterday's `Execution Run`. Deleting a template explicitly deletes legacy unscoped workflow events and clears projected pointers/tables while leaving every `Execution Run`, `Execution Artifact`, token total, and audit entry untouched—allowing historical inspection or even historical unprojected resumption of a deleted blueprint!

### How to Reconstruct on Paper
1. Draw a horizontal dashed divider across the middle of the page: **Top = Live Projection Plane**, **Bottom = Immutable Execution Plane**.
2. Top Left: **Workflow Blueprint** branching down to **Projected Task, Projected Artifact, Projected Checkpoint, Legacy Artifact**, plus **Agent Profile** nearby.
3. Bottom Center: **Execution Run** (self-looping arrow for Resume Parent -> Child), branching down to **Execution Task** and **Execution Checkpoint**, with **Execution Task** branching out to **Attempt, Artifact, and Approval**.
4. Draw **one optional dashed pointer** crossing from Top (`Workflow Blueprint`) down to Bottom (`Execution Run`), plus **Event Log** feeding **Model Token Totals** on the bottom right.

### Natural Spoken Explanation (Technical Interview)
> "Our data model explicitly separates mutable live dashboard projections from immutable execution histories—inspired by Command Query Responsibility Segregation (CQRS). The editable `Workflow Blueprint` holds only an optional forward reference to its current projected `Execution Run`, never a cascading foreign key locking runs to blueprints. That way, deleting or redesigning a workflow template clears the main list without erasing historical `Execution Runs`, `Execution Artifacts`, or `Model Token Totals`—and old failed runs can still resume unprojected against their frozen parent snapshots."

---

## 7. State Machine & Lifecycle Diagrams

### Diagram 7A: Execution Run (`6`-State) & Blueprint Projection (`4`-State) Lifecycles

#### What This Diagram Represents
Captures all legal lifecycle states, transition triggers, resumable vs non-resumable terminals for `Execution Run`, and explicitly maps how those 6 authoritative run states project onto the simplified 4-state `Workflow Blueprint` table.

#### When This Diagram Is Useful
Consult when debugging why a canceled/interrupted run appears as `FAILED` in workflow dashboard lists, determining which terminal states allow Resume (`409 Conflict` checks), or explaining startup reconciliation transitions.

#### Complete Diagram

```mermaid
stateDiagram-v2
    [*] --> QUEUED : Admission Snapshot Committed or Resume Accepted
    QUEUED --> RUNNING : Stage Engine Starts Run
    QUEUED --> FAILED : Pre-Start Validation or Middleware Error
    QUEUED --> CANCELED : Caller Cancel / Shutdown / Pre-Start Abort
    QUEUED --> INTERRUPTED : Startup Crash Sweep Finds Stale Queued Run

    RUNNING --> COMPLETED : All Planned Stages Pass Without Unexcused Required Errors
    RUNNING --> FAILED : Unexcused Required Task Failure or Checkpoint Error
    RUNNING --> CANCELED : User Cancel / Shutdown / Workflow Deadline / Watchdog
    RUNNING --> INTERRUPTED : Startup Crash Sweep Finds Stale Running Run

    FAILED --> [*] : Terminal Resumable (Projects as FAILED)
    CANCELED --> [*] : Terminal Resumable (Projects as FAILED)
    INTERRUPTED --> [*] : Terminal Resumable (Projects as FAILED)
    COMPLETED --> [*] : Final Terminal - Resume Rejected 409 (Projects as COMPLETED)
```

> **Projection Mapping Rule (4-State Live Blueprint View):** Whenever a run runs with its live projection flag enabled, `QUEUED` maps to blueprint `PENDING` (until execution startup moves both to `RUNNING`), `RUNNING` maps to `RUNNING`, `COMPLETED` maps to `COMPLETED`, and **all three resumable terminal run states (`FAILED`, `CANCELED`, `INTERRUPTED`) collapse onto `FAILED`** inside the simplified 4-state `Workflow Blueprint` projection (`PENDING`, `RUNNING`, `COMPLETED`, `FAILED`)—until replaced or relaunched back to `PENDING`.

#### Important Elements & Responsibilities
- **`QUEUED` (Initial Durable State):** Holds frozen blueprint snapshot and reset task list committed strictly *before* returning HTTP `202 Accepted`.
- **`RUNNING` (Active Ownership State):** Unlocks concurrent stage execution and enforces shared-row lock guards on all task/artifact/approval persistence transactions.
- **`COMPLETED` (Final Non-Resumable State):** Terminal outcome rejecting future Resume requests with `409 Conflict`.
- **`FAILED` / `CANCELED` / `INTERRUPTED` (Resumable Terminals):** Distinct authoritative outcomes distinguishing unexpected logic/provider failures, deliberate cancellations/timeouts, and server reboots—allowing operators to inspect cause accurately and trigger explicit child-run Resume.

#### Connections & Directions
- **Only Forward Within One Run:** No arrow returns from any terminal state back to `RUNNING` or `QUEUED` on the same run ID; continuation always spawns a *brand-new child run* entering at `QUEUED`.
- **Crash Reconciliation Shortcut:** Boot sweep routes unclaimed QUEUED work back to execution and previously RUNNING work to INTERRUPTED.

#### How the Represented System Works
Runs enter `QUEUED` atomically upon admission and move conditionally to `RUNNING` once the background executor starts. Normal completion settles at `COMPLETED`; unexcused task errors settle at `FAILED`; explicit stops, shutdowns, or watchdog expirations settle at `CANCELED`; and ungraceful kills sweep to `INTERRUPTED` on next process startup. Meanwhile, live dashboard projections preserve a compact 4-state summary aligned only as long as no newer projected run replaces the active blueprint pointer.

#### How to Reconstruct on Paper
1. Draw 2 active states top-down: **`QUEUED`** -> **`RUNNING`**.
2. Below them draw 4 terminal boxes horizontally: **`COMPLETED`**, **`FAILED`**, **`CANCELED`**, **`INTERRUPTED`**.
3. Connect `RUNNING` cleanly to all 4 terminals, and connect `QUEUED` to `FAILED`, `CANCELED`, and `INTERRUPTED` (crash before start).
4. Circle **`FAILED`, `CANCELED`, `INTERRUPTED`** together labeled *"Resumable -> Child QUEUED Run; Projects as Blueprint FAILED"* and label **`COMPLETED`** *"Terminal Final (409 on Resume)"*.

#### Natural Spoken Explanation (Technical Interview)
> "An `Execution Run` has six strict states: two active states—`QUEUED` before execution begins and `RUNNING` once stages start—and four terminal states. `COMPLETED` is final and rejects resumes with 409 Conflict. `FAILED`, `CANCELED`, and `INTERRUPTED` are terminal for that immutable run yet permit explicit resumption by spawning a linked child run. Notice the projection nuance: `Workflow Blueprint` only has four dashboard states, so cancellations and startup crash interruptions intentionally project onto blueprint `FAILED` while immutable run history retains the exact distinction."

---

### Diagram 7B: Execution Task (`7`-State) & Human Approval (`4`-State) Lifecycles

#### What This Diagram Represents
Illustrates all seven states of a task (across both live projections and immutable `Execution Tasks`, highlighting dual skip causes and resume resets) paired directly alongside the four states of a `Human Approval` record.

#### When This Diagram Is Useful
Necessary when analyzing conditional joins (telling `condition` skips apart from `dependency` skips), troubleshooting why an approval rejection sets a task to `FAILED` without retrying while timeouts set it to `CANCELED`, and tracing resume task resets.

#### Complete Diagram

```mermaid
stateDiagram-v2
    state "Task Lifecycle (7 States)" as TaskFSM {
        [*] --> PENDING : Task Created or Unfinished Task Reset on Resume
        PENDING --> SKIPPED : Stage Gate Blocks (Condition Mismatch OR Broken Dependency)
        PENDING --> RUNNING : Stage Worker Starts Execution
        PENDING --> CANCELED : Stage or Run Canceled Before Task Starts

        RUNNING --> WAITING_FOR_APPROVAL : Approval Gate Configured (0 Global Permits Held)
        RUNNING --> COMPLETED : Attempts & Schema Pass (Persisted + Retained on Resume)
        RUNNING --> FAILED : Exhausted Retries / Non-Retryable / Config Error
        RUNNING --> CANCELED : Timeout / Shutdown / User Cancel / Crash Sweep

        WAITING_FOR_APPROVAL --> RUNNING : Human Approves Decision (Commit First)
        WAITING_FOR_APPROVAL --> FAILED : Human Rejects Decision (Non-Retryable Error)
        WAITING_FOR_APPROVAL --> CANCELED : Task Timeout / Run Cancel / Startup Crash Sweep

        SKIPPED --> [*]
        COMPLETED --> [*]
        FAILED --> [*]
        CANCELED --> [*]
    }

    state "Human Approval Gate (4 States)" as ApprovalFSM {
        [*] --> Appr_PENDING : Task Pauses (Record + In-Memory Signal Channel Created)
        Appr_PENDING --> APPROVED : Operator Approves (Requires Run=RUNNING & Approval=PENDING)
        Appr_PENDING --> REJECTED : Operator Rejects (Requires Run=RUNNING & Approval=PENDING)
        Appr_PENDING --> EXPIRED : Task Timeout / Run Canceled / Startup Crash Sweep
        APPROVED --> [*]
        REJECTED --> [*]
        EXPIRED --> [*]
    }
```

#### Important Elements & Responsibilities
- **Task Active States (`PENDING`, `RUNNING`, `WAITING_FOR_APPROVAL`):** Represent unscheduled work, active stage execution (gating/retries/model invocation), and permit-free human suspension.
- **Task Terminal States (`COMPLETED`, `FAILED`, `CANCELED`, `SKIPPED`):** Distinguish success (`COMPLETED`, inherited untouched by child resumes), unrecovered failure (`FAILED`, including explicit human approval rejection), interruption (`CANCELED`), and non-error graph skips (`SKIPPED`, tagged with either `"condition"` or `"dependency"` reason).
- **Approval Gate (`PENDING`, `APPROVED`, `REJECTED`, `EXPIRED`):** One-time review token ensuring human decisions never double-apply or land after cancellation.

#### Connections & Directions
- **Task `RUNNING <-> WAITING_FOR_APPROVAL` Loop:** Moves out to `WAITING_FOR_APPROVAL` before calling models, returns strictly back to `RUNNING` only upon committed `APPROVED` decision, or diverges directly to `FAILED` (human `REJECTED`) or `CANCELED` (`EXPIRED`).
- **Resume Reset Rule (Across Child Runs):** `COMPLETED` tasks stay `COMPLETED`; every other prior terminal/active status (`PENDING`, `FAILED`, `CANCELED`, `SKIPPED`, `WAITING_FOR_APPROVAL`) resets back to `PENDING` on child creation.

#### How the Represented System Works
Every stage task starts `PENDING`. Gating either routes directly to `SKIPPED` (`"condition"` or `"dependency"`) or allows transition to `RUNNING`. If approval is required, an atomic write transitions the task to `WAITING_FOR_APPROVAL` and creates a `PENDING` approval record linked to a memory wakeup channel. Operator rejection writes `REJECTED` and fails the task immediately (`FAILED`, zero retries); operator approval writes `APPROVED` and transitions back to `RUNNING` to invoke the AI model; timeouts or crashes mark the approval `EXPIRED` and the task `CANCELED`.

#### How to Reconstruct on Paper
1. Draw a left-to-right **Task Chain**: `PENDING -> RUNNING` above `SKIPPED` (with two annotations: *condition* vs *dependency*).
2. Below `RUNNING`, add the side detour **`WAITING_FOR_APPROVAL`**: draw return arrow on *Approve*, branch out to *FAILED* on *Reject*, and branch to *CANCELED* on *Timeout/Crash*.
3. Add **4 Terminal Boxes** from `RUNNING`/`PENDING`/`WAITING`: `COMPLETED`, `FAILED`, `CANCELED`, `SKIPPED`—noting *"Only COMPLETED skips reset on Resume!"*
4. Right side: Draw the small 4-state diamond **`PENDING` -> `{APPROVED, REJECTED, EXPIRED}`** annotated *"Conditional Commit Before Channel Signal"*.

#### Natural Spoken Explanation (Technical Interview)
> "Tasks track seven states—three non-terminal (`PENDING`, `RUNNING`, `WAITING_FOR_APPROVAL`) and four terminal (`COMPLETED`, `FAILED`, `CANCELED`, `SKIPPED`). Separating `SKIPPED` into conditional skips versus broken-dependency skips lets downstream `any`-join tasks safely run when optional branches are skipped without swallowing upstream failures. Meanwhile, `Human Approval` records synchronize four states conditionally in storage before waking the waiting worker channel, mapping explicit rejection to task `FAILED` and crashes or timeouts to `EXPIRED` plus task `CANCELED`."

---

## 8. Concurrency, Backpressure & Asynchronous Execution Diagram

### What This Diagram Represents
Illustrates every bounded pool, counting semaphore, synchronization queue, and worker-isolation bulkhead inside a single running orchestrator process—showing **exactly** where permits are held versus intentionally released so human pauses and retry backoffs never deadlock the system.

### When This Diagram Is Useful
Consult this diagram during capacity planning, load testing, diagnosing why a workflow hit admission limits (`503 Service Unavailable`), or proving in a concurrency design interview why paused approvals cannot starve other workflows.

### Complete Diagram

```mermaid
flowchart TB
    Incoming["Incoming Run Requests"] --> Tier1["Tier 1: Exclusive Workflow Reservations (Cap 64 Concurrent Workflows)"]
    Tier1 -->|"65th Workflow Rejected 503"| DropAdm["Immediate Backpressure Rejection"]
    Tier1 -->|"Acquired"| StageLoop["Sequential Stage Barrier Loop (Stage 0 -> Stage 1 -> ...)"]

    StageLoop -->|"Wave Tasks <= 1,000"| Tier2["Tier 2: Bounded Stage Worker Pool (Max 100 Workers via Atomic Task Index)"]
    Tier2 -->|"Loop Config Present"| SeqLoop["Sequential Per-Item Loop (1..100 Items One-at-a-Time; Aggregate Cap 2,000)"]
    Tier2 -->|"Single Item"| GateCheck

    SeqLoop --> GateCheck{"Requires Human Approval OR Backoff Sleep?"}
    GateCheck -->|"Approval Wait"| WaitHuman["Pause on In-Memory Channel (0 Global Permits Held!)"]
    GateCheck -->|"Retry Backoff Sleep"| Sleep["Jittered Sleep + Clamped Hint <= 60s (0 Global Permits Held!)"]
    WaitHuman -->|"Approved"| AttemptWrap
    Sleep -->|"Next Attempt"| AttemptWrap
    GateCheck -->|"Ready for AI Call"| AttemptWrap["Panic-Recovery -> Schema Validation Wrapper"]

    AttemptWrap -->|"Borrow Strictly Over Active Call"| Tier3["Tier 3: Global Attempt Counting Semaphore (Default 100 Permits)"]
    Tier3 -->|"Permits Busy -> Wait Fairly"| ProviderIO["External Provider HTTP Call + Immediate Permit Release"]

    ProviderIO -->|"Post-Commit Only"| AsyncHub["Bounded Async Event Hub (1,000 Slots; 1 Server / 10 CLI Workers)"]
    AsyncHub -->|"Panic-Isolated Dispatch"| AuditSub["Buffered Audit Subscriber (256 Slots)"]
    AsyncHub -->|"Non-Blocking Push"| WSSub["Per-Socket Queue (256 Slots; Cancel Only That Lagging Tab on Full)"]
```

### Important Elements & Responsibilities
- **Tier 1 — Workflow Admission Lease Pool (Cap `64`):** Guarantees at most one active run, update, or deletion per workflow identifier and caps simultaneous active workflows system-wide at `64`.
- **Sequential Stage Wave Barrier:** Synchronizes parallel tasks cleanly between Stage `k` and Stage `k+1`, guaranteeing deterministic frozen stage artifact snapshots.
- **Tier 2 — Bounded Stage Worker Pool (Cap `100` workers/stage):** Pulls runnable stage tasks concurrently via a lock-free shared counter rather than spawning unbounded goroutines across a `1,000`-task stage.
- **Intentional Sequential Per-Item Loop:** Processes up to `100` loop elements sequentially inside one worker rather than fanning loops out concurrently—limiting sudden bursts from a single looping task.
- **Tier 3 — Global Attempt Counting Semaphore (Default `100` permits):** Bounds active outbound provider HTTP requests globally across all 64 concurrent workflows.
- **Zero-Permit Pause Zones:** Both human approval waits and retry backoff sleeps occur cleanly *outside* the global semaphore closure.
- **Bounded Async Event Hub (`1,000` slots -> `256`-slot bulkheads):** Runs `1` sequential dispatch worker in server deployments (`10` in standalone CLI runs) to keep server emission strictly ordered while dropping/disconnecting only stalled browser WebSockets on overflow.

### Connections & Directions
- **Downward Capacity Funnel:** `64` workflows -> `<= 100` workers/stage -> `100` global HTTP permits -> isolated outbound vendor sockets.
- **Asymmetric Release Rule:** Wait zones (Approval pause + Retry backoff sleep) explicitly loop *outside* the Global Semaphore box before re-entering active attempts.
- **Bulkhead Fan-Out:** Event Hub sends to `256`-slot subscriber queues non-blockingly so a lagging WebSocket tab disconnects silently without stalling the Event Bus or execution workers.

### How the Represented System Works
Traffic shapes through three nested shock absorbers. Admission caps total simultaneous runs at `64` (`503` backpressure beyond `64`). Within each wave, up to `100` workers evaluate gating and run sequential loop iterations concurrently. Whenever an item enters human approval or backoff sleep, it releases—or never touches—global concurrency capacity. Only during the actual active HTTPS vendor call does an attempt borrow `1` permit from the shared `100`-permit semaphore, freeing it via guaranteed cleanup right when the HTTP exchange ends. Committed telemetry and state events then stream onto a `1,000`-slot event bus protected from slow WebSockets via `256`-slot per-tab buffers.

### How to Reconstruct on Paper
1. Draw three shrinking protective funnels top-to-bottom: **Cap 64 Workflows -> Max 100 Stage Workers -> 100 Global Attempt Permits**.
2. Off to the side of the 100-Permit Semaphore, draw two clear **Bypass / Release Boxes**: *Human Approval Pause (0 Permits)* and *Retry Backoff Sleep (0 Permits)*.
3. Below Execution, draw **Commit -> 1,000-Slot Async Bus (1 Dispatch Worker)** branching cleanly to **256-Slot Audit Queue** and **256-Slot Per-Socket Queues (Drop/Close Lagging Tab)**.

### Natural Spoken Explanation (Technical Interview)
> "Concurrency is controlled across three layers with one critical deadlock-avoidance invariant. At entry, Admission limits the server to 64 active workflow reservations; inside each stage wave, up to 100 workers execute tasks concurrently while keeping per-task loops sequential; and across the entire server, a 100-permit global semaphore caps simultaneous outbound AI calls. The key invariant is wrapping *only* the individual HTTP attempt closure in that global permit—releasing it before retry sleeps and never holding it during human approvals—so a 4-hour review never blocks healthy pipelines. Downstream, isolated 256-slot WebSocket buffers shed slow browser tabs cleanly without backpressuring workers."

---

## 9. Network Communication, Wire Protocols & Dual-Path Sync Diagram

### What This Diagram Represents
Details all physical network protocols, proxy forwarding requirements, explicit connection/read/write timeout budgets across every hop, and the browser's self-healing stream-plus-polling synchronization loop.

### When This Diagram Is Useful
Indispensable when configuring reverse proxies, debugging `30s` external vendor aborts or `5s` database write deadlines, tuning load-balancer probes, or explaining lossless browser reconnection.

### Complete Diagram

```mermaid
flowchart LR
    Tab["Browser SPA (500-Item Poll Buffer + 200-Item WS Buffer, Deduplicated by ID)"]
    CLI["CLI Inspector / CI Automation"]

    Proxy["Reverse Proxy / Load Balancer (HTTP/1.1, WebSocket Upgrade, Host + Forwarded-Proto)"]

    subgraph EdgeNet["Server Network Sockets"]
        Inbound["HTTP Server (15s Read, 60s Write, 120s Idle, 1 MiB Body Cap)"]
        WS["WebSocket Stream (5s Upgrade, 25s Ping + Auth Check, 60s Pong, 5s Write)"]
        Probes["Health (Immediate 200) vs Readiness (2s Storage Ping)"]
    end

    subgraph OutNet["External Egress Pools"]
        Providers["AI Provider HTTPS (30s Generate; 3s Model List + 1m Single-Flight Cache; No Streaming)"]
        DBPool["PostgreSQL TCP Pool (15s Boot/Migrate, 5s Tx/Query, 5s Detached Cancel Write)"]
    end

    Tab <-->|"HTTPS REST JSON + 5s Sequential Cursor Poll"| Proxy
    Tab <-->|"Full-Duplex WebSocket Frames (Drops Tab on >256 Backlog)"| Proxy
    CLI -->|"REST JSON Polling + Duplicate-Safe Launch"| Proxy
    Proxy --> Inbound
    Proxy <--> WS
    Proxy --> Probes

    Inbound --> DBPool
    Inbound --> Providers
    WS -.->|"Post-Commit Fan-Out Only"| Inbound
```

### Important Elements & Responsibilities
- **Reverse Proxy / Load Balancer Edge:** Optional layer (such as Nginx in split deployments) terminating **Transport Layer Security (TLS)** and relaying **Hypertext Transfer Protocol (HTTP) Version 1.1** WebSocket upgrade headers alongside forwarded protocol schemes and hostnames so same-origin guards match client URLs (**Uniform Resource Locators**).
- **Inbound HTTP & Readiness Endpoints:** Bounds slow clients strictly (`15s` read, `60s` write, `120s` idle keep-alive, `1 MiB` write bodies) and separates unconditional process liveness from active `2s`-timed PostgreSQL readiness checks (`503` when unreachable).
- **WebSocket Live Channel:** Upgrades within `5s`, bounds read frames (`1 MiB`), pings every `25s` (dropping tabs missing pongs past `60s` OR whose `12h` session / API key expired), enforces `5s` JSON frame writes, and aborts sluggish sockets exceeding `256` queued events.
- **Browser Dual-Path Reconciliation:** Combines fast WebSocket pushes (`<= 200` UI frames) with resilient `5s` cursor polling (`<= 500` items), merging by unique event identifier and flushing automatically if an in-memory server restarts with a reset sequence flag.
- **Outbound AI HTTPS Clients:** Issue non-streaming JSON calls with explicit `30s` total request timeouts and `3s` model-catalog discovery calls backed by a `1m` single-flight cache (`5s` error cooldown). *(Verified limitation: streaming adapters are inactive—responses > `30s` time out—and outbound JSON responses lack an explicit response byte ceiling unlike inbound `1 MiB` requests.)*
- **PostgreSQL Connection Pool:** Uses `15s` timeouts for startup/migrations/reconciliation, `5s` bounds for routine operations, and detached `5s` cancellation-immune contexts so final canceled state still commits cleanly.

### Connections & Directions
- Inbound REST links request/respond synchronously (`GET` polls, `POST`/`PUT`/`DELETE` mutations); WebSockets push server events asynchronously while accepting control Pong heartbeats back.
- Outbound HTTPS provider calls and SQL TCP queries flow strictly rightward from server to external networks under deterministic client deadlines.

### How the Represented System Works
Traffic crosses the network with layered timeout protection at both ends. Inbound connections terminate through `1 MiB`-capped HTTP sockets or heartbeat-monitored WebSockets (`25s` ping / `60s` pong). Because live push frames can drop if a laptop suspends, the browser pairs real-time WebSockets with a `5s` cursor poll against committed audit sequences, reconciling both channels by unique event ID. Server-to-AI requests run purely non-streaming with `30s` caps, while database saves during active cancellations unwrap caller cancellation to execute inside a fresh `5s` persistence budget.

### How to Reconstruct on Paper
1. Draw three columns left-to-right: **Clients (Browser + CLI)** -> **Optional Proxy + Orchestrator Network Edge** -> **External Targets (4 AI Providers + PostgreSQL)**.
2. Between Client and Server draw **two parallel sync pipes**: *REST JSON + 5s Cursor Poll* and *WebSocket (25s Ping / 60s Pong / 256 Queue)*.
3. Annotate every link with its exact clock ceiling: Inbound `15s/60s/120s`, AI Outbound `30s Generate / 3s List`, DB `15s Boot / 5s Query / 5s Detached Cancel`.

### Natural Spoken Explanation (Technical Interview)
> "Network reliability spans both inbound dashboards and outbound integrations. Inbound HTTP applies 15s read, 60s write, and 1 MiB body bounds, while WebSockets upgrade over HTTP/1.1 proxies, run 25-second ping heartbeats that also re-check session expiry, and disconnect tabs falling 256 frames behind. To survive dropped Wi-Fi cleanly, the browser runs a dual-path strategy merging instant WebSockets with 5-second durable cursor polls deduplicated by event ID. Outbound AI HTTP calls enforce strict 30-second client timeouts—without token streaming yet—while database cancellations detach onto fresh 5-second save contexts so terminal states still persist."

---

## 10. Failure-Handling, Recovery & Shutdown Diagrams

### Diagram 10A: In-Flight Error Classification, Shared Fallback Budgets & Two-Level Policies

#### What This Diagram Represents
Explains every runtime decision branch once a task attempt runs: how faults classify, when backup models try immediately inside the shared call budget, why schema validation errors retry without switching vendors, and how task-level failure policies diverge from workflow-level policies.

#### When This Diagram Is Useful
Critical when diagnosing why a task aborted on Attempt 1 (bad key / config error) versus retried 3 times, why paid tokens appear for schema failures, or why a `continue-on-failure` workflow still finished `FAILED`.

#### Complete Diagram

```mermaid
flowchart TB
    StartItem["Start Attempt (Shared Budget = MaxRetries + 1 + Up to 2 Fallbacks)"] --> EnterMW["Enter Wrappers: Panic Recovery -> Schema Output Check -> Borrow Global Permit"]
    EnterMW --> CallModel["Call Primary Model (Or Active Fallback While Budget > 0)"]

    CallModel -->|"HTTP Reply Received"| RecordTok["Commit & Broadcast Token Usage IMMEDIATELY"]
    RecordTok --> ParseCheck["Strip Code Fences + Decode Output"]

    CallModel -->|"Error Returned"| FaultKind{"Classify Provider / Runtime Fault"}
    FaultKind -->|"Throttled 429 OR Transient 408/5xx/Network"| HasFB{"More Routed Fallbacks (<=2) AND Budget > 0?"}
    HasFB -->|"Yes"| CallModel
    HasFB -->|"No"| FreePerm["Release Global Semaphore Permit"]

    ParseCheck --> FreePerm
    FaultKind -->|"Config 400/401/403 OR Empty Reply OR Canceled"| FreePerm

    FreePerm --> SchemaEval{"Middleware Schema Validation Check"}
    SchemaEval -->|"Passed"| Success["Atomic Commit COMPLETED + Output Artifact"]
    SchemaEval -->|"Missing/Invalid Required Field"| RetryGate{"Attempt <= MaxRetries AND Budget > 0 AND Fault Retryable or Untyped?"}
    FaultKind -.->|"Fatal Config / Canceled / Empty"| RetryGate

    RetryGate -->|"No (Config / Canceled / Empty / Exhausted)"| FailTask["Commit Task FAILED or CANCELED -> Apply Policy"]
    RetryGate -->|"Yes (Transient / Throttled / Schema Mismatch)"| Backoff["Sleep OUTSIDE Permit: Max(Clamped Backoff <= 60s + 10% Jitter, Clamped Retry-After <= 60s)"]
    Backoff --> EnterMW

    FailTask --> SibRule{"Fail-Fast (Unless Task OR Workflow Overrides Continue)?"}
    SibRule -->|"Yes"| CancelWave["Cancel Siblings Immediately"]
    SibRule -->|"No"| RunRule{"Does THIS Failing Task Itself Specify Continue?"}
    RunRule -->|"Yes"| ContinueOK["Finish Independent Branches; Overall Run May Still COMPLETE"]
    RunRule -->|"No"| MarkFailed["Finish Independent Branches; Mark Overall Run FAILED"]
```

#### Important Elements & Responsibilities
- **Two-Layer Task Wrappers:** Outer panic containment turns unexpected runtime crashes cleanly into ordinary failure errors; inner schema checks validate response fields *after* the global permit releases and *after* paid tokens log.
- **Fault Taxonomy Switch:** Splits faults into `Throttled`/`Transient` (fallback + retry eligible), `Schema / Untyped` (retryable on same primary provider without switching models), and `Config / Response Contract / Canceled` (abort immediately with zero retries). *(Operational limitation: there is no cross-workflow persistent circuit-breaker blacklisting a down vendor across parallel workflows.)*
- **Clamped Jittered Backoff:** Bounds configured delays to `[0, 60s]`, adds `0–10%` random jitter when positive to stop synchronized traffic storms ("thundering herd"), floors against clamped server `Retry-After <= 60s` hints, and executes **completely outside semaphore permits**.
- **Two-Level Failure Verdict Split:** Separates *sibling cancellation* (prevented by either workflow-wide or task-level continuation) from *overall run success* (excused *only* by an explicit continuation override on the failing task itself!).

#### Connections & Directions
- **Shared Budget Inner Loop:** Transient/rate-limit faults loop back within the single active permit across up to 2 fallback candidates until fallback routes exhaust or budget hits 0.
- **Outer Retry Loop:** Always drops the semaphore permit first, validates schema, logs attempt failure, sleeps permit-free if retryable, and re-enters wrapper cleanly.
- **Terminal Policy Fork:** Diverges cleanly at bottom depending on whether workflow policy vs task-level policy set continuation.

#### How the Represented System Works
Each item shares one ceiling of `MaxRetries + 3` provider calls across retries and fallback hops. Within Attempt 1, `429` or `5xx` errors can failover immediately across routed backups while holding 1 permit; `401`/`400`/cancellations fail fast immediately. Right when bytes return from any vendor, real token totals persist before JSON validation checks run. If schema validation fails, it bypasses fallback switching yet retries the primary model after sleeping outside the semaphore. Finally, failure policies let workflow-wide continuation keep parallel sibling branches executing while still guarding overall run success unless the specific failing task itself overrides failure.

#### How to Reconstruct on Paper
1. Draw **Nested Concentric Loops**: inner fast loop (**Call Primary -> Switch `<=2` Fallbacks inside Global Semaphore**), middle step (**Capture Tokens -> Release Permit -> Output Schema Validation**), outer slow loop (**If Retryable: Jittered Backoff Floored by `Retry-After` Holding Zero Permits -> Retry**).
2. At bottom draw the **Two-Question Policy Diamond**: *Should siblings abort now?* (checked against both workflow and task policy) vs *Should overall run fail?* (excused ONLY by explicit task-level override).

#### Natural Spoken Explanation (Technical Interview)
> "Error handling balances resilience with strict spend protection. Every item gets a single shared call budget of `MaxRetries + 1 + 2` across retries and fallbacks. Transient HTTP 408/5xx and 429 throttles trigger immediate fallbacks and jittered exponential retries up to 60 seconds—always after releasing the global semaphore permit—while 400/401 configuration errors fail fast with zero retries. Crucially, token telemetry commits right after provider bytes arrive, schema failures retry on the same model without failing permanently on the first format glitch, and task-level failure overrides sit independently below workflow-level continue-on-failure rules."

---

### Diagram 10B: Boot Lock, Startup Crash Sweep, Overdue Watchdog & Shutdown Drain

#### What This Diagram Represents
Traces how the server safeguards system consistency across process restarts, deadlocks/wall-clock hangs, and graceful container upgrades—including the verified limitation of the periodic watchdog on unprojected resumes.

#### When This Diagram Is Useful
Essential when explaining startup crash guarantees, proving why active containers won't split-brain one PostgreSQL database, auditing watchdog deadlines, or tracing ordered container termination.

#### Complete Diagram

```mermaid
flowchart TB
    Boot["Process Startup: Validate Trigger Config -> Connect DB Pool + Apply SQL Migrations 1..36 (15s)"]
    Boot --> LockCheck{"Acquire Exclusive PostgreSQL Session Advisory Lock on (Database, Schema)?"}
    LockCheck -->|"Busy (Another Replica Running)"| AbortBoot["Abort Startup Immediately (Fail Closed)"]
    LockCheck -->|"Lock Claimed"| Sweep["Atomic Crash Sweep (Runs Before Serving HTTP): QUEUED -> Startup Recovery; RUNNING -> INTERRUPTED, Tasks/Attempts -> CANCELED, Pending Approvals -> EXPIRED, Blueprint -> FAILED"]

    Sweep --> Ready["Serve Traffic + Start 30s Overdue Watchdog"]

    subgraph WatchdogAndRuntime["Runtime Watchdog (Every 30s)"]
        WDTick["30s Timer Sweep: Query Active Projected Tasks Passed Deadline + 5s Grace"] -->|"Overdue Match"| WDCancel["Signal In-Memory Run / Workflow Cancel Hook"]
        WDGap["Verified Caveat: Unprojected Historical Resumes Excluded from Watchdog SQL Query (Rely on In-Process Context Timers)"]
    end

    Ready --> WatchdogAndRuntime
    Ready -->|"Interrupt / Terminate Signal"| Shut1["1. Reject New Admissions & Cancel Server Request Context (503 New Traffic)"]
    Shut1 --> Shut2["2. Stop 30s Watchdog Loop"]
    Shut2 --> Shut3["3. Close HTTP Listener & Wait In-Flight HTTP (30s Window)"]
    Shut3 --> Shut4["4. Wait Active Runs Commit Cancel State (Detached 5s Write Timeout) & WebSockets Unregister"]
    Shut4 --> Shut5["5. Drain 1,000-Slot Event Bus & Buffered Subscribers"]
    Shut5 --> Shut6["6. Release Session Advisory Lock & Close DB Pool -> Exit Cleanly"]
```

#### Important Elements & Responsibilities
- **Startup Schema Ownership Lock:** Dedicated database session holding a cooperative advisory lock keyed to `(database, schema)`, aborting conflicting second processes before any mutation occurs.
- **Conservative Atomic Crash Sweep:** Runs strictly prior to listening for HTTP calls; sweeps orphaned runs to `INTERRUPTED`, incomplete tasks/attempts to `CANCELED`, and dangling approvals to `EXPIRED`, refusing unattended automatic re-billing.
- **Overdue Execution Watchdog (`30s` sweep, `5s` grace):** Polls storage asynchronously to cancel overdue runs whose in-process timers might lag. *(Verified caveat: queries projected live workflow/task tables, so unprojected resumed child runs rely on their in-process context deadlines rather than this periodic SQL sweep.)*
- **Reverse-Dependency Graceful Drain (`30s` ceiling):** Sequences shutdown from outer edge inward to Event Bus drain and database lock release so active cancellations finish persistence cleanly.

#### Connections & Directions
- Boot proceeds linearly down a failure-aborting ladder before traffic starts.
- Shutdown marches deterministically across 6 reverse-ordered drain stages ending in schema lock release.

#### How the Represented System Works
On boot, migrations update schema first; a dedicated connection takes the PostgreSQL session advisory lock; crash recovery sweeps interrupted remnants atomically inside storage; only then do endpoints and the `30s` watchdog start. During runtime, the watchdog backs up in-process deadline timers on projected runs. Upon termination signal, Admission locks shut immediately, active handlers unwind using `5s` cancellation-immune DB write contexts, buffered audit events flush, and the schema ownership lock closes last so replacement containers start cleanly without conflict.

#### How to Reconstruct on Paper
1. Draw a vertical **Startup Gate Column** on the left: `Validate Keys -> Migrate 1..14 -> Schema Session Lock (Conflict -> Abort) -> Atomic Crash Sweep (Active -> Interrupted, Approvals -> Expired) -> Open Endpoints`.
2. Draw a small side loop in the center for the **30s Watchdog** (flagging its *projected-only query* caveat!).
3. Draw a numbered 6-step **Reverse Shutdown Cascade** on the right: `Stop Admission -> Stop Watchdog -> Drain HTTP -> Wait Runs (5s DB Save) + Sockets -> Drain Event Bus -> Drop Lock & Pool`.

#### Natural Spoken Explanation (Technical Interview)
> "Recovery spans startup, runtime watchdogs, and graceful teardown. At boot, after running migrations, a dedicated connection acquires a PostgreSQL session advisory lock so two active replicas never split-brain one schema; startup then conservatively sweeps stale runs into `INTERRUPTED` and expires approvals rather than blindly re-spending model credits. During runtime, a 30-second watchdog cancels overdue workflows—though notably its SQL query scans projected tables, so unprojected resumes rely on in-process timeout contexts. Finally, shutdown drains strictly in reverse dependency order over 30 seconds, using detached 5-second database timeouts to commit cancellation states cleanly before releasing the startup lock."

---

## 11. Deployment & Infrastructure Diagram

### What This Diagram Represents
Illustrates all verified physical packaging and runtime host setups—from zero-infrastructure CLI laptops to two container production topologies—highlighting container security and single-replica operational boundaries accurately.

### When This Diagram Is Useful
Essential when deploying to cloud **Virtual Machines (VMs)** or containers, troubleshooting same-origin proxy headers, configuring persistent volumes, or auditing default network exposure in containers.

### Complete Diagram

```mermaid
flowchart TB
    subgraph ModeCLI["1. Standalone Terminal Run (Ephemeral Workstation)"]
        CLIProc["Terminal CLI Process (Compiler + Engine + In-Memory RAM Store)"] -->|"Direct HTTPS"| CLIProviders["AI Providers"]
    end

    subgraph ModeDev["2. Local Two-Process Development"]
        DevBrowser["Browser (Hot Reload)"] --> DevVite["Frontend Dev Server"]
        DevVite -->|"Proxy API and WS Upgrade"| DevGo["Local Orchestrator Server (Loopback 127.0.0.1:8080)"]
        DevGo -.->|"Optional"| DevPG[("Local PostgreSQL or RAM")]
    end

    subgraph ModeUnified["3. Unified Multi-Stage Production Container (Primary Example Stack)"]
        UCaller["External Load Balancer / HTTPS Client"] -->|"Port 8080 (Binds 0.0.0.0 in Docker!)"| UCont["Non-Root Alpine Container (Compiled Go Binary + Static UI Bundle + SQL Migrations)"]
        UCont <-->|"Internal Docker Network + Healthcheck"| UPG[("PostgreSQL 16 Container + Persistent Volume")]
        UCaveat["Verified Caveat: Docker sets bind host 0.0.0.0 while Admin Key defaults optional; Single Schema Lock blocks >1 Active Replica"]
    end

    subgraph ModeSplit["4. Split Nginx Static + Backend Container Mode"]
        SCaller["Browser / External HTTPS Proxy"] --> SNginx["Nginx UI Container (Port 80 Static UI + /api/ Reverse Proxy)"]
        SNginx -->|"HTTP/1.1 + WS Upgrade + Host + Forwarded-Proto"| SBack["Orchestrator Backend Container"]
        SBack <--> SPG[("PostgreSQL 16 Container")]
    end
```

### Important Elements & Responsibilities
- **Standalone Terminal Process:** Short-lived single executable embedding its own In-Memory Store (`10` event-bus workers), requiring zero database setup or persistent background server.
- **Local Development Split:** Frontend bundler handles live code reloads while forwarding web API/WebSocket routes to loopback `127.0.0.1:8080` so origin matches seamlessly.
- **Unified Multi-Stage Production Container:** Compiles static Go binary (with zero external C libraries) in stage 1, bundles React UI assets in stage 2, and ships both alongside the 14 SQL migration scripts and **Transport Layer Security (TLS)** certificate roots inside a minimal **Alpine Linux** runtime running under an unprivileged non-root `app` user.
- **PostgreSQL 16 Container:** Health-checked relational store backed by a named persistent host volume.
- **Split Nginx Reverse-Proxy Container:** Alternative packaging serving static HTML/JavaScript directly via Nginx while relaying `/api/` over HTTP/1.1 with WebSocket upgrade and forwarded host/scheme headers to an orchestrator container.

### Connections & Directions
- Unified mode eliminates cross-container static-file hops by having the Go HTTP server host static SPA fallback routes when the compiled static frontend bundle sits beside it.
- Split Nginx mode relies strictly on explicit `Upgrade`, `Connection`, `Host`, and `Forwarded-Proto` header forwarding so backend strict same-origin validation inspects the browser's true scheme/host.

### How the Represented System Works
Operators choose deployment footprint without changing workflow logic. Local workstation binaries default strictly to `127.0.0.1` loopback for safety and silently fall back to RAM when no database address is passed; **conversely, the Docker container image explicitly sets bind host `0.0.0.0` so container port mapping works, which creates an unauthenticated network exposure hazard if an operator deploys the container while omitting a master access key**. Across PostgreSQL deployments, the schema advisory lock intentionally pins production execution to **one active orchestrator container per database schema**.

### How to Reconstruct on Paper
1. Draw 4 compact boxes top-to-bottom or in a 2×2 grid: **(1) CLI Standalone (RAM)**, **(2) Local Dev (Dev Proxy -> `127.0.0.1`)**, **(3) Unified Alpine Container (Binary + UI Bundle + Migrations -> Postgres 16 Volume)**, and **(4) Split Nginx Proxy (`/api/` + WS Upgrade + `Forwarded-Proto` -> Backend -> Postgres 16)**.
2. Underline the two operational cautions inside Unified/Split setups: *`0.0.0.0` container bind demands configuring Master Admin Key* and *Session Schema Lock permits strictly 1 active server replica per schema*.

### Natural Spoken Explanation (Technical Interview)
> "The system ships across four deployment shapes without modifying application code. Developers run either a self-contained in-memory CLI binary or a local dev proxy forwarding to `127.0.0.1`. In containers, a three-stage Alpine build packages the statically compiled Go executable, SQL migrations, and static React assets as a non-root user alongside PostgreSQL 16—either standalone or behind an Nginx container configured specifically for HTTP/1.1 WebSocket upgrades and `Forwarded-Proto` origin preservation. Two key operational boundaries apply: operators must set an admin key in containers since the image binds `0.0.0.0`, and PostgreSQL's session advisory lock enforces strictly one active orchestrator replica per schema."

---

## 12. Algorithm-Specific Diagrams

### Diagram 12A: Pre-Run Three-State Cycle Validation & Kahn Sorted Stage Planner

#### What This Diagram Represents
Walks through the exact graph validation guarantees (**Directed Acyclic Graph** (**DAG**) acyclicity + aggregate work-unit bounding) and linear-time deterministic wave construction using forward adjacency lists and alphabetical stage sorting.

#### When This Diagram Is Useful
Read when implementing graph checks from scratch, explaining why cycle checking preserves `visited` flags after backtracking, or demonstrating how nested loops are accounted for before calling external models.

#### Complete Diagram

```mermaid
flowchart TB
    InputG["Raw Workflow Tasks & Edges"] --> CheckB["Pass 1 — Structural & Workload Bounds: <=1,000 Tasks, <=20 Retries, <=24h Timeout, URL-Safe IDs, Zero Reserved Input Keys, <=2,000 Work Units (Normal=1, Loop=Limit), Validated PNG/JPEG Images"]
    CheckB -->|"Any Violation"| Reject["Fail Upfront Before Execution or Persistence"]
    CheckB -->|"Bounds Clean"| DFS["Pass 2 — 3-State Depth-First Search Across Every Task: Unvisited (White) -> Active Trail (Gray) -> Verified Safe (Black)"]

    DFS -->|"Edge Hits Missing ID or Self"| Reject
    DFS -->|"Edge Hits Active Gray Node (Cycle)"| Reject
    DFS -->|"Edge Hits Safe Black Node"| SkipSub["Skip Re-Scan in O(1) -> Total O(|V| + |E|)"]
    SkipSub --> BuildMap

    DFS -->|"All Nodes Black (Proven DAG)"| BuildMap["Pass 3a — Compute Initial In-Degree Counts + Forward Dependents Map"]
    BuildMap --> InitF["Collect All Nodes with In-Degree == 0 into Current Frontier"]
    InitF --> HasF{"Frontier Non-Empty?"}
    HasF -->|"No"| DonePlan["Return Deterministic Ordered Stage Plan"]
    HasF -->|"Yes"| SortF["Sort Current Frontier Alphabetically by Task ID -> Emit Stage k"]
    SortF --> Dec["For Each Task in Stage k -> Decrement Outgoing Dependents In-Degree"]
    Dec -->|"Dependent Hits In-Degree == 0"| NextF["Append to Next Frontier"]
    NextF --> HasF
```

#### Important Elements & Responsibilities
- **Pass 1 (Structural & Work-Unit Guard):** Stops hidden loop cost bombs upfront (for example, 25 branches each running a 100-item bounded loop = 2,500 work units -> blocked cleanly against the `2,000`-unit ceiling) and validates image dimensions (`1..1,024` px) and size (`<= 256` **kibibytes** (**KiB**)).
- **Pass 2 (Three-State DFS):** Uses *Unvisited*, *Active Trail*, and *Verified Safe* states to catch any cycle on back-edges while preventing exponential blowup on diamond-shaped graphs by skipping already-verified *Black* subgraphs cleanly.
- **Pass 3 (Alphabetical Kahn Stage Builder):** Converts backward task dependency arrays into a forward `prerequisite -> dependents` map, maintaining exact unmet-dependency counters so planning scales in $O(|V|\log|V| + |E|)$ time with reproducible alphabetical stage waves (`~2.6 ms` verified for 2,000-task graphs). *(At runtime, stage workers complement these static waves using 3-valued gating logic plus exact arbitrary-precision rational equality so numeric JSON conversions like `10` vs `10.0` evaluate consistently.)*

#### Connections & Directions
- Strictly sequential three-stage gate: Pass 1 rejects cheap structural violations -> Pass 2 proves loop freedom -> Pass 3 iterates frontier contraction cleanly until empty.

#### How the Represented System Works
First, validation rejects invalid identifiers, oversized definitions, broken edges, and excessive nested loop work units. Second, DFS walks dependency paths keeping a separate `active` stack map alongside permanent `visited` memoization so hitting an active ancestor fails immediately while revisiting safe nodes terminates in constant time. Third, Kahn's planner extracts zero-in-degree frontiers, sorts task IDs alphabetically at each level so previews and runs never depend on arbitrary hash-map key order, decrements downstream dependents, and emits crisp parallel stage waves.

#### How to Reconstruct on Paper
1. Draw three ordered steps top-down: **(1) Structural & `2,000`-Unit Bounds**, **(2) Three-State White/Gray/Black DFS Loop Check**, and **(3) Alphabetical Kahn Frontier Loop**.
2. Alongside Kahn's loop draw a tiny 4-node diamond (`t0 -> {t1, t2} -> t3`) computing `indegree: [0,1,1,2]` -> `Stage 0 [t0]` -> decrement -> `Stage 1 [t1, t2]` -> decrement -> `Stage 2 [t3]`.

#### Natural Spoken Explanation (Technical Interview)
> "Graph preparation uses a three-pass linear pipeline. Pass 1 validates structural bounds—including up to 1,000 tasks and a strict 2,000 aggregate work-unit cap accounting for loop multipliers. Pass 2 checks references and proves acyclicity with three-state Depth-First Search so shared diamond nodes never trigger exponential scans. Pass 3 runs Kahn's topological sort using forward adjacency lists and alphabetical frontier sorting—producing deterministic parallel waves in linearithmic time so previews, retries, and executions always agree on task ordering."

---

### Diagram 12B: Byte-Upper-Bound Budgeting, Single-Pass Placeholder Binding & UTF-8 Clipping

#### What This Diagram Represents
Demonstrates how the Prompt Assembler sizes prompts safely without external tokenizers, protects user task instructions, blocks recursive placeholder injection or duplicate display-name ambiguity, and preserves valid Unicode strings during truncation.

#### When This Diagram Is Useful
Consult when debugging unexpected prompt truncation (`8,192` default model window), tracing why an ambiguous `{{Draft}}` alias stayed unreplaced, or explaining multi-byte **UTF-8** slicing invariants.

#### Complete Diagram

```mermaid
flowchart LR
    Config["Inputs: Model Context Window (128k Wide / 8,192 Default), MaxOutput, Image Count (<=2), Base System & User Templates"] --> Calc["Compute Byte Budget: Min(128 KiB, Window - MaxOutput - 32 Framing - 2,048*Images)"]
    Calc --> CheckBase{"Base System > Budget OR Images on Non-Vision?"}
    CheckBase -->|"Yes"| ConfigErr["Fail Immediately: Configuration Error (No Retries)"]
    CheckBase -->|"No"| Reserve["If Context Exists -> Reserve >= 50% Remaining Budget for User Prompt"]

    Reserve --> BuildSym["Collect Exact Artifact IDs + Non-Colliding Alias Names (Flag & Drop Ambiguous Aliases!)"]
    BuildSym --> Scan["Single Left-to-Right Scan Over User Template: Expand Valid Placeholders Verbatim (Zero Re-Scanning!)"]
    Scan --> Pack["Pack System Context in Priority Order: 1. Loop Item -> 2. Direct Dependencies -> 3. Earlier Stage Artifacts"]

    Pack --> Exceed{"Chunk Exceeds Remaining Byte Space?"}
    Exceed -->|"No"| AppendOK["Append Full Section"]
    Exceed -->|"Yes"| Clip["Step Back Byte Index While Continuation Byte (byte & 0xC0 == 0x80) -> Append Truncation Notice"]

    AppendOK --> Wire["Emit Bounded Messages + Base64 Images to Provider Adapter"]
    Clip --> Wire
```

#### Important Elements & Responsibilities
- **Conservative `1`-Byte-`1`-Token Budgeter:** Reserves `32` framing bytes plus `2,048` per attached **Portable Network Graphics (PNG)** or **Joint Photographic Experts Group (JPEG)** image and configured output headroom, capping prompt input bytes at `min(128 KiB, remaining)` using zero external tokenizer dependencies.
- **Ambiguity-Safe Alias Map:** Binds canonical keys (`item`, `index`, exact task IDs) safely while dropping any trimmed human task-name aliases that collide across multiple tasks so prompts never bind silently to the wrong upstream step.
- **Single-Pass Lexed Template Expander:** Parses `{{...}}` indices once across the raw user template and appends resolved strings verbatim left-to-right—preventing an earlier LLM output emitting `{{otherTask}}` from recursively expanding!
- **UTF-8 Boundary Safe Clipper:** Rewinds any over-budget slice index backwards past binary `10xxxxxx` continuation bytes (`byte & 0xC0 == 0x80`) until landing on a valid leading byte so broken multi-byte characters never cause provider `400` decoding errors.

#### Connections & Directions
- Pure left-to-right transformation: Capacity calculation -> Base guard & 50% User Reserve -> Ambiguity-checked symbol dictionary -> Single-pass template build -> Priority system packing + UTF-8 truncation -> Validated provider messages.

#### How the Represented System Works
Before calling an AI endpoint, the assembler deducts framing, image costs, and output reserve from the model's window ceiling (defaulting to `128,000` for wide-context GPT-4o/4.1 families and `8,192` otherwise unless explicitly overridden). It reserves at least half of remaining room for the user instruction whenever upstream artifacts exist, resolves unambiguous placeholders in one forward pass, packs current loop item, direct dependency JSON, and remaining stage artifacts in strict priority into the system context, and rewinds any truncation point off multi-byte UTF-8 middle bytes cleanly before emitting network requests.

#### How to Reconstruct on Paper
1. Draw 4 sequential processing boxes left-to-right: **(1) Budget Math (`min(128 KiB, Window - Out - 32 - 2048*Img)`)**, **(2) User 50% Reserve + Single-Pass Expansion (Exact ID OK / Colliding Alias Dropped)**, **(3) Priority System Packing (`Item -> Direct Deps -> Stage Artifacts`)**, and **(4) UTF-8 Backtrack Clipper (`skip 10xxxxxx`)**.

#### Natural Spoken Explanation (Technical Interview)
> "To avoid shipping four heavy vendor tokenizers while guaranteeing zero context-overflow `400` rejections, we use a conservative 1-UTF-8-byte-per-token budget capped at 128 KiB after reserving output tokens, framing, and 2,048 tokens per attached image. We protect at least half of remaining capacity for the user instruction, collect placeholders in a single non-recursive pass while dropping colliding human aliases so prompt injections or duplicate names can't corrupt bindings, pack artifacts strictly by dependency priority, and step truncation cuts backward off UTF-8 continuation bytes so multi-byte characters never split mid-run."

---

## 13. Security Boundaries, Authentication Lanes & Trust Zones Diagram

### What This Diagram Represents
Maps the entire server security architecture across untrusted networks, optional proxies, ordered middleware verification layers, four distinct authentication/authorization lanes, host-side deployment controls, and outbound vendor fault sanitization.

### When This Diagram Is Useful
Crucial during security architecture reviews, diagnosing `401` vs `403` vs masked `404` status responses, validating reverse-proxy header requirements, or inspecting defense-in-depth protections against **Cross-Site Scripting (XSS)** and **Cross-Site Request Forgery (CSRF)**.

### Complete Diagram

```mermaid
flowchart LR
    subgraph Zone0["Zone 0: Untrusted Callers & Internet"]
        ExtBrowser["Web Browser / Evil Third-Party Site"]
        ExtCI["Scoped CI Trigger Pipeline"]
        ExtAdmin["Headless Admin Script / CLI Inspector"]
    end

    subgraph Zone1["Zone 1: Network & Proxy Perimeter"]
        RevProxy["Optional Reverse Proxy (Terminates TLS; Passes Host & Forwarded-Proto; Restricts Forged Client Spoofing)"]
    end

    subgraph Zone2["Zone 2: Server Ingress Filter Pipeline (Strict Execution Order)"]
        F1["1. Shutdown Guard (503 if Teardown)"] --> F2["2. Request Logger"]
        F2 --> F3["3. CORS Policy (Allowed Origin Header)"]
        F3 --> F4["4. Multi-Lane Auth + Origin/CSRF Gate"]
        F4 --> F5["5. Body Limit (1 MiB Cap) + Strict JSON"]

        F4 -->|"Health, Readiness, Session Login/Check"| LaneA["Lane A: Public Routes (Login Enforces Same-Origin + SHA-256 Match)"]
        F4 -->|"Header API Key Matches Master Key"| LaneB["Lane B: Admin Full Access (SHA-256 -> 32B Constant-Time Compare)"]
        F4 -->|"Matches Scoped Trigger SHA-256 Map"| LaneC["Lane C: Scoped CI Trigger (ONLY Bound Execute + Idempotency Key OR Run Status; Masks Foreign Workflows as 404; Rejects Else 403)"]
        F4 -->|"Browser HMAC Cookie Valid (12h Ephemeral Secret)"| LaneD["Lane D: Browser Session (Script-Inaccessible Strictly Same-Site Cookie + In-Memory CSRF Header + Exact Same-Origin URL Parser on Writes; Re-Checked Every 25s on WS)"]
    end

    subgraph Zone3["Zone 3: Protected Core, Host Disk & Outbound Sanitization"]
        ComposeGuard["Opt-In Atomic Compose Editor (Requires Flag AND Non-Empty Master Key!)"]
        OutSan["Provider Response Mapper (Never Leaks Raw Vendor Error Bodies; Caveat: No Outbound Response Size Cap)"]
    end

    ExtBrowser --> RevProxy
    ExtCI --> RevProxy
    ExtAdmin --> RevProxy
    RevProxy --> F1
    F5 --> ComposeGuard
    F5 --> OutSan
```

### Important Elements & Responsibilities
- **Zone 1 (Proxy Edge):** Terminates **TLS** externally and passes trustworthy client scheme/host headers downstream (note: standalone servers trust forwarded-protocol headers when supplied, making upstream proxy sanitization important).
- **Ordered 5-Stage Middleware Stack (Zone 2):** Enforces fail-fast shutdown (`503`), request telemetry, CORS framing, authentication routing, and `1 MiB` payload limits *before* any endpoint executes.
- **Lane A (Public & Bootstrap):** Keeps liveness/readiness probes and session checks public, while session login still enforces exact same-origin validation and constant-time key verification before minting cookies.
- **Lane B (Master Key Administration):** Hashes both submitted credentials and master access key through **Secure Hash Algorithm 256-bit (SHA-256)** into fixed 32-byte digests prior to constant-time comparison—closing both byte-content and secret-length timing side channels. *(If the master key is left blank, local dev auth disables intentionally, loopback `127.0.0.1` protects native server runs, and container users must explicitly configure a master key on `0.0.0.0`!)*
- **Lane C (Workflow-Scoped Least Privilege):** Fails server boot cleanly if configured alongside an empty master key or weak/duplicate keys (`32–256` printable **American Standard Code for Information Interchange (ASCII)** characters without spaces/commas). Restricts each token exclusively to launching its single bound workflow (requiring a duplicate-prevention header) and checking run status—intentionally returning **`404 Not Found`** on runs belonging to other workflows so callers cannot probe foreign ID existence.
- **Lane D (Browser Session & Anti-CSRF Triple Barrier):** Uses an ephemeral per-process startup key with **Hash-Based Message Authentication Code (HMAC)** to sign cookies flagged strictly script-inaccessible (`HttpOnly`) and cross-site-withheld (`SameSite=Strict`), storing the matching anti-forgery token purely in SPA memory, and demanding **cookie + custom CSRF header + strict scheme/host/zero-userinfo/zero-path Origin match** on mutations (and `25s` WebSocket heartbeats).
- **Zone 3 (Host File Guard & Egress Redaction):** Host Compose editing stays forcibly off unless *both* toggled on and protected by a master key, writing safely via temp-file rename; provider adapters strip upstream error bodies cleanly from client responses.

### Connections & Directions
- All external HTTP/WebSocket traffic funnels linearly through Zone 2's 5 ordered filters before splitting cleanly across Lanes A–D; only authenticated admin flows reach host Compose edits or management endpoints.

### How the Represented System Works
Security protects three distinct client profiles without weakening any one of them for convenience. Headless scripts authenticate cleanly via hash-first constant-time header checks. Scoped CI triggers pass strict boot validation and operate within single-workflow walls with zero existence leaks (`404` masking). Interactive browsers swap the admin key *once* over exact same-origin into an un-scriptable `HttpOnly; SameSite=Strict` HMAC cookie paired with a memory-resident CSRF header—defeating XSS key theft, timing brute-force, forged cross-site mutations even under wildcard CORS, and WebSocket hijacking (with live heartbeat re-verification).

### How to Reconstruct on Paper
1. Draw three nested concentric trust walls left-to-right: **Untrusted Callers -> Optional TLS Proxy -> Server 5-Stage Filter Chain (`Shutdown -> Log -> CORS -> Auth/Origin -> 1 MiB Cap`)**.
2. Branch Stage 4 (**Auth/Origin Gate**) vertically into **4 Explicit Lanes**: *Public Probes/Login*, *Master Key (`SHA-256` + Constant-Time)*, *Scoped CI Key (`1` Workflow Execute+Idempotency / Masked `404` Status)*, and *Browser (`HMAC` `HttpOnly; SameSite=Strict` Cookie + RAM `CSRF` Header + Strict `Origin` + `25s` WS Check)*.
3. Add **Zone 3 Output Shields**: *Compose Edit Requires Master Key* and *Redacted Vendor Errors*.

### Natural Spoken Explanation (Technical Interview)
> "Our security model supports admin automation, scoped CI runners, and browser sessions concurrently using defense in depth. Every secret hashes via SHA-256 into 32-byte digests before constant-time comparison to defeat timing and length leaks. Scoped CI tokens lock to one workflow's idempotent launch and status checks—returning `404 Not Found` on foreign runs to prevent ID enumeration. Browser logins swap credentials once over an exact same-origin request for an ephemeral HMAC-signed `HttpOnly; SameSite=Strict` cookie plus an in-memory CSRF header, checking cookie, header, and strict proxy-aware Origin on every mutation and every 25-second WebSocket heartbeat."

---

## Quick Verification & Consistency Index

Use this summary table to jump rapidly across complementary visual perspectives when presenting or revising the architecture:

| Primary Question | Best Diagrams to Open | Core Architectural Invariant Shown |
| :--- | :--- | :--- |
| *"What does it integrate with & how many processes run?"* | **Diagrams 1, 2, 11** | Modular single monolith process + dual-mode CLI + external HTTPS providers & optional Postgres 16. |
| *"How are blueprints decoupled from live & historical runs?"* | **Diagrams 3, 4B, 6, 7A** | Optional blueprint -> active run link; `Execution Run` snapshots survive edits/deletions intact. |
| *"How does execution stay fast without deadlocking approvals?"* | **Diagrams 4A, 8, 10A** | `64` runs -> `100` stage workers -> `100` global permits acquired strictly per HTTP attempt (`0` during pauses). |
| *"Why don't flaky browser sockets or retries corrupt data or lose logs?"* | **Diagrams 5, 9, 10B, 12B** | Idempotent `SHA-256` run IDs, commit-before-broadcast sequence locks, `256`-slot drop + `5s` cursor merge. |
| *"What exact rules verify graphs and protect browsers/CI keys?"* | **Diagrams 7B, 12A, 13** | Linear 3-state DFS + alphabetical Kahn stages; 4 auth lanes, strict Origin parsing & `404` trigger masking. |
