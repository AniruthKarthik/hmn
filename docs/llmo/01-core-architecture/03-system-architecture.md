# Phase 3: Software Architecture of the Large Language Model Orchestrator

> **Core Architecture** (3/10) · [Home](../README.md) · ← [Foundational Concepts](02-foundational-concepts.md) · [Execution Flows](04-execution-flows.md) →

## Current implementation reference

Shared hosting selects a workspace runtime by public host. Each runtime has its own store, executor and event bus. The current integration and extension boundaries are in the checkpoint map. [Checkpoint and reading order](../README.md).


## Real files and current foundation reference

F05 adds versioned binary files, workspace-bound handles, upload/download APIs, immutable revisions, expiry and revocation. The compiled file.create, file.read and file.write workers pass handles between tasks and runs. See [01-foundations-phase-f.md](../02-enterprise-platform/01-foundations-phase-f.md) for the full current contracts, call traces, limits and verification evidence. Earlier descriptions of JSON task outputs still apply to those existing artifacts.


 
## Durable execution admission and recovery

F04 preserves QUEUED admissions across a process crash. After the listener binds and all workspaces initialize, the owning runtime loads their immutable definitions and inherited artifacts and starts them once. Previously RUNNING work becomes INTERRUPTED. Committed task results remain available, and incomplete or uncertain work requires explicit continuation subject to the F06 effect ledger and reconciliation rules. Migration 18 stores owner_epoch. Database execution writes compare the active generation while holding a shared row lock, so results from an old runtime cannot commit after ownership transfer.

Overlap defaults to reject. WORKFLOW_OVERLAP_JSON in a self-hosted deployment or workflowOverlap in a shared workspace manifest can select queue for individual workflow IDs. Queued executions wait FIFO. Admission is capped at 64 reservations per workspace and eight waiting runs per workflow. Definition edits retain exclusive admission. Waiting runs can be canceled before they start. Graceful shutdown cancels admitted work. Forced process loss leaves unclaimed work available for startup recovery. Each tenant has an independent task limiter. F08 adds remote worker claims and result leases.



## Shared startup and deployment choices

Self-hosted mode still reads WORKSPACE_ID, DATABASE_URL, API_KEY, VAULT_KEY and optional OIDC_ISSUER, OIDC_CLIENT_ID and OIDC_CLIENT_SECRET. WORKSPACES_JSON activates shared hosting with independent settings for each configured workspace. Production validates PostgreSQL, owner-key length and HTTPS origins. Unknown hosts cannot choose a default workspace. Configure a trusted HTTPS reverse proxy preserving the public Host header. An SSO callback is the workspace origin followed by /api/v1/sso/callback. Session signing keys are process-local, so restart requires sign-in.


## Workspace access (F02)

Membership is scoped to the bound store. REST checks the current role on every authenticated request. Browser sessions use the same authority. Service credentials work with headers, including CLI trace and replay, and cannot open browser sessions.

## Workspace ownership (F01)

Self-hosted mode serves one workspace. Shared mode routes configured hosts to separate workspace runtimes inside one server process. The PostgreSQL migration driver and pool both use a single pinned schema. The same binding therefore covers current projections, history, event cursors and usage without changing the shape of workflow payloads.

This guide teaches the complete software architecture of the **Large Language Model (LLM) Orchestrator** from first principles. It is written for someone who has never opened the codebase and has no formal background in system design. Rather than walking through source folders, classes, or code syntax, every explanation builds a mental model around **system boundaries, component responsibilities, runtime processes, communication protocols, and information flow**. Wherever specialized architectural terms or acronyms appear, they are explained in plain language first. Supporting file references used to verify every architectural claim sit separately in the Verification & Repository References section at the end.

---

## 1. The Simplest Possible View: System Context (Level 0)

Before looking inside the system, step back and treat the entire platform as a single black box. At this altitude, only four things matter: who uses the system, what enters it, what leaves it, and which external systems it depends on to function.

```mermaid
flowchart LR
    Operator["Human Operators and Engineers (Web Browser or Terminal)"]
    Automation["External Scripts and Continuous Integration Pipelines"]
    CoreSystem[["LLM Orchestrator Platform"]]
    Providers["External AI Model Providers (OpenAI, Anthropic, Google Gemini, Groq)"]
    Database[("PostgreSQL Relational Database (Optional for Local Mode)")]

    Operator -->|"Workflow designs, start/resume triggers, human approvals"| CoreSystem
    Automation -->|"Programmatic triggers with duplicate-safe keys"| CoreSystem
    CoreSystem -->|"Live progress updates, artifacts, traces, cost and token analytics"| Operator
    CoreSystem -->|"Run status, execution identifiers, audit events"| Automation
    CoreSystem -->|"Structured prompts, small images, retryable model requests"| Providers
    Providers -->|"Generated replies, token counts, throttling and error signals"| CoreSystem
    CoreSystem <-->|"Atomic state saves, snapshots, audit logs, ownership lock"| Database
```

**Users** arrive in two primary forms. **Human operators and engineers** either interact visually inside a web browser—drawing task graphs, watching runs unfold live, approving sensitive steps, and inspecting outputs—or run a terminal program (**Command-Line Interface (CLI)**) on a workstation to validate, execute, or audit workflows locally. **Automated external callers**, such as build servers inside a **Continuous Integration (CI)** pipeline or backend services, talk to the platform strictly through network requests over an **Application Programming Interface (API)**—a formalized boundary through which one program invokes another.

**Inputs** entering the system fall into two families. First come **configuration inputs** supplied by administrators at startup: provider credentials, optional server access keys, database connection addresses, and optional per-model pricing tables. Second come **operational inputs** supplied by callers at runtime: task workflow definitions containing dependency links, prompts, retry rules, and optional small images; duplicate-prevention tokens; human approve or reject decisions; and run cancellation or continuation requests.

**Outputs** leaving the system consist of structured task results called **artifacts**, cumulative model token counts and latency or cost statistics, real-time execution event streams pushed to connected browsers, and formatted execution traces and status payloads returned to terminal users and external scripts.

**External dependencies** sit strictly outside the platform's control: up to four hosted **Artificial Intelligence (AI)** inference services (OpenAI, Anthropic, Google Gemini, and Groq) reached over the public internet, plus an optional external **PostgreSQL** relational database system—software that stores structured tables on disk with reliability guarantees—when durability across process restarts is required.

---

## 2. Distinguishing Physical Processes from Logical Components (Level 1)

A common mistake when reading architecture diagrams is assuming every named box runs as its own independent network service (a "microservice"). In reality, this platform follows a **modular monolith** architecture: almost all backend intelligence, validation, scheduling, execution, and event distribution live inside **one operating system process**, organized internally into clean logical subsystems rather than network-separated services.

Why choose one coordinated server process instead of multiple networked backend services? Running orchestration inside a single memory space makes graph validation, parallel wave scheduling, shared concurrency permits, and database-to-event handoffs instantaneous without network serialization delays or multi-service distributed failure recovery. At the same time, the architecture places true **process boundaries** where physical isolation, client devices, or persistent storage requires them.

```mermaid
flowchart TB
    subgraph ClientMachines["Client Machines (Separate Processes)"]
        Browser["Web Browser Process (Interactive Visual Studio and Monitor)"]
        CLI["Terminal CLI Process (Standalone Local Runner or Remote Inspector)"]
    end

    subgraph RuntimeHost["Server Host / Deployment Network"]
        Proxy["Optional Reverse Proxy Process (Nginx in Split Mode or Vite in Local Dev)"]
        subgraph ServerProcess["Primary Orchestrator Server Process (Single Modular Monolith)"]
            MonolithCore["Web Gateway + Validator/Planner + Execution Core + Agent Layer + Event Hub"]
        end
        DBProcess[("Optional PostgreSQL Database Process (Dedicated Persistence Engine)")]
    end

    subgraph ExternalClouds["External Internet Cloud Services"]
        LLMClouds["AI Provider APIs (OpenAI, Anthropic, Google Gemini, Groq)"]
    end

    Browser -->|"Encrypted or local web requests and WebSockets"| Proxy
    Proxy -->|"Forwarded requests, WebSocket upgrades, and origin metadata"| MonolithCore
    Browser -.->|"Direct connection when proxy is absent"| MonolithCore
    CLI -->|"Remote trace and replay requests"| MonolithCore
    MonolithCore <-->|"Pooled connections, transactions, and ownership lock"| DBProcess
    MonolithCore -->|"Encrypted model inference and catalog queries"| LLMClouds
    CLI -.->|"Direct model calls during standalone local runs"| LLMClouds
```

At runtime, **at most five distinct kinds of operating system processes** participate:

1. **The Web Browser Process:** Runs on the user's workstation, executing a **Single-Page Application (SPA)**—a self-contained browser application built with JavaScript and TypeScript that renders screens locally inside the browser and talks back to the server through network APIs rather than fetching full server-rendered documents on every click.
2. **The Optional Reverse Proxy Process:** Either a lightweight web server (Nginx) in split container deployments or a local development server (Vite) on an engineer's laptop. It serves static browser files and forwards backend API requests under a single shared web address. In unified single-container deployments or pure API usage, this separate proxy disappears because the orchestrator server serves the static browser bundle itself.
3. **The Primary Orchestrator Server Process:** One compiled backend executable housing the web gateway, access-control guards, graph validator and planner, workflow admission coordinator, concurrent stage execution engine, agent prompt assembler, external provider adapters, internal event bus, audit logger, and storage abstraction layer.
4. **The Command-Line Tool Process:** A short-lived terminal executable invoked manually by a developer or build script. Crucially, it operates in **two distinct modes**: in *local execution mode*, it embeds an internal copy of the graph compiler, execution engine, in-memory store, and provider adapters inside its own terminal process without touching any server or database; in *trace or replay inspection mode*, it acts purely as an authenticated web client querying a running orchestrator server.
5. **The PostgreSQL Database Process:** An independent relational database server storing active workflow templates, immutable run histories, progress checkpoints, task outputs, audit trails, and cumulative token rollups. When omitted during lightweight local runs, the server swaps internally to a temporary storage engine living in its own **Random-Access Memory (RAM)**.

---

## 3. Overall Architecture & Architectural Patterns Used

Viewed cleanly from top to bottom, the system combines **six complementary architectural patterns**, each solving a concrete operational requirement:

1. **Modular Monolith with Strict Internal Layering:** Inside the primary server binary, graph rules, run scheduling, model communication, and storage belong to distinct logical subsystems with clean boundaries. None of these internal modules is deployed as a separate network microservice; instead, they collaborate via fast in-process calls, explicit memory snapshots, and synchronization channels.
2. **Ports-and-Adapters (Hexagonal) Persistence & Vendor Isolation:** Both storage persistence and external AI provider integrations define narrow internal contracts ("ports"). Concrete implementations—either a fast deep-copying in-memory store or a transactional PostgreSQL store on the persistence side, and adapters for OpenAI, Anthropic, Google Gemini, or Groq on the provider side—plug behind those contracts without changing a single scheduling rule inside the engine.
3. **Plan-Then-Execute Directed Acyclic Graph (DAG) Pipeline:** Before any AI model is contacted, workflow steps and prerequisites are validated as a **Directed Acyclic Graph (DAG)**—a one-way dependency network free of circular loops—and grouped statically into ordered parallel execution waves (stages). Execution marches through stages sequentially while launching tasks inside each wave concurrently.
4. **Command Query Responsibility Segregation (CQRS)-Inspired Split Between Editable Blueprints and Immutable Run History:** Current editable workflow definitions (used when browsing templates or editing nodes visually) are structurally separated from frozen execution snapshots captured at the moment a run is admitted. Editing or deleting a template later cannot corrupt historical or paused runs or alter the instructions mid-resume.
5. **Middleware Pipelines & Multi-Layer Backpressure:** Both the network edge and the task runner wrap execution in nested intercepting layers (**middleware**) handling panic recovery, schema checks, payload size ceilings, origin validation, and access control uniformly. Simultaneously, dual capacity caps—per-workflow admission locks plus a shared active-attempt permit pool—prevent resource exhaustion without deadlocking paused human approvals.
6. **Commit-Before-Broadcast Event Streaming:** Every durable state change commits inside an all-or-nothing database transaction alongside an ordered audit entry *first*, and only afterward publishes a notification onto a bounded asynchronous internal stream feeding browser connections. Live dashboards never see uncommitted phantom updates, and stalled browser tabs never slow backend execution workers.

---

## 4. Zooming In: Logical Subsystems and Modular Boundaries (Level 2)

Inside the primary orchestrator process, responsibilities organize cleanly into **seven logical layers** where outer user-facing layers depend inward on core coordination, model, and storage abstractions without cyclic module dependencies.

```mermaid
flowchart TB
    subgraph L1["1. Client Interfaces (Separate Processes)"]
        WebUI["Browser Visual Studio and Monitor"]
        CLITool["Command-Line Runner and Trace Client"]
    end

    subgraph L2["2. Network Edge and Security Gateway"]
        Gateway["Web API, Auth, Browser Sessions, Origin/CSRF Guards, WebSockets, Static SPA Host"]
    end

    subgraph L3["3. Graph Definition and Planning Layer"]
        CompilerValidator["Text Workflow Compiler, Structural Validator, and Stage Planner"]
    end

    subgraph L4["4. Execution and Coordination Core"]
        Admission["Admission Controller and Snapshot/Resume Preparer"]
        ExecCore["Stage Wave Runner, Retries, Fallbacks, Approval Gate, and Semaphore"]
        Watchdog["Overdue Run Watchdog (30s Periodic Check)"]
    end

    subgraph L5["5. Intelligence and External Integration Layer"]
        AgentLayer["Prompt Assembler, Byte Budgeter, Telemetry Emitter, and Reply Parser"]
        ProviderLayer["Provider Registry, Model Catalog Cache, and 4 Vendor HTTP Adapters"]
    end

    subgraph L6["6. Durability and Persistence Layer"]
        StorePort["Unified Storage Contract (Projections, Run History, Audit)"]
        MemBackend["In-Memory Deep-Copy Backend"]
        PGBackend["PostgreSQL Transactional Backend and Migrations"]
    end

    subgraph L7["7. Asynchronous Observability Hub"]
        EventHub["Bounded Event Bus, Buffered Audit Logger, and Trace Analytics"]
    end

    WebUI -->|"Web API requests, session cookies, and WebSockets"| Gateway
    CLITool -->|"Remote trace and replay API calls"| Gateway
    CLITool -.->|"In-process local compilation"| CompilerValidator
    CLITool -.->|"In-process local execution"| Admission

    Gateway --> CompilerValidator
    Gateway --> Admission
    Gateway --> StorePort
    Gateway --> ProviderLayer
    Gateway --> EventHub

    Admission --> CompilerValidator
    Admission --> StorePort
    Admission --> ExecCore

    ExecCore --> CompilerValidator
    ExecCore --> AgentLayer
    ExecCore --> StorePort
    ExecCore --> EventHub
    Watchdog --> StorePort
    Watchdog --> ExecCore

    AgentLayer --> ProviderLayer
    AgentLayer --> EventHub

    StorePort --> MemBackend
    StorePort --> PGBackend

    EventHub --> StorePort
    EventHub --> Gateway
```

Three architectural reasons govern where these subsystem boundaries lie:

1. **Zero side effects inside graph validation and planning:** Isolating text parsing, cycle detection, and parallel wave planning away from databases and network clients guarantees that linting a 1,000-task workflow or previewing an execution plan can never trigger accidental mutations or billable AI requests.
2. **Exclusive concurrency control at admission:** Placing per-workflow reservations cleanly between the HTTP edge and execution workers guarantees that simultaneous start attempts, blueprint replacements, and workflow deletions targeting the same workflow never interleave corruptly.
3. **Storage backend interchangeability:** Hiding relational locking, transaction management, and keyset queries behind one abstract persistence boundary lets identical planning, gating, retry, approval, and observability logic run unchanged in ephemeral local terminal pipelines and crash-safe server deployments alike.

---

## 5. Deep Dive: Major Components (Responsibilities, Contracts & Failure Impact)

To understand how every piece earns its place, all eleven major components are examined across seven consistent dimensions: what it is, why it exists, what responsibilities it owns, what information it receives, what it produces or mutates, which peers it collaborates with, and what breaks if it were removed.

---

### 5.1 Browser Visual Studio & Execution Monitor

- **What it is:** An interactive client-side **User Interface (UI)** application running inside the operator's web browser, loaded from static compiled assets rather than executing on the server.
- **Why it exists:** Multi-branch dependency graphs, live stage progress, human review queues, and nested JSON task outputs are tedious to inspect using raw terminal commands or plain text files alone. Engineers need a visual graph canvas alongside real-time run monitoring and click-to-approve controls.
- **Responsibilities owned:** Managing the in-memory login handshake screen (collecting the access key once without storing raw secrets on the client); rendering the interactive node-and-edge graph builder; submitting workflow create, replace, launch, cancel, resume, and approval requests accompanied by anti-forgery request tokens; maintaining a self-reconnecting bidirectional live event socket paired with periodic 5-second history polling; merging and deduplicating live versus historical events by unique identifier; and showing a visual banner whenever the server runs in non-persistent memory mode. *(Honest UI boundary: the visual builder concentrates on graph wiring, task system prompts, timeouts, providers, and models—preserving any loaded per-task user prompt structures, output schemas, and failure policies silently on save rather than providing dedicated form fields for them.)*
- **Information received:** User graph/form interactions, typed login credentials, server authentication status, workflow/run/queue/agent/provider/artifact/metric query responses, real-time live event messages, and paged history snapshots.
- **Information produced or changed:** Saved workflow blueprint payloads, run launch/cancel/resume triggers, task approval or rejection submissions, optional container Compose edits (when enabled by administrators), and deduplicated client display state.
- **Interactions:** Communicates solely with the **Network Edge & Security Gateway** (either directly or via an optional reverse proxy). Never touches PostgreSQL or external AI providers directly.
- **If removed:** Operators lose visual graph authoring, live event dashboards, and point-and-click approvals; all system interactions fall back to HTTP scripts and the command-line tool.

---

### 5.2 Command-Line Runner & Inspector

- **What it is:** A standalone compiled terminal program supporting both self-contained local workflow execution/validation and remote server audit inspection.
- **Why it exists:** Developers iterating locally on prompts, running automated repository checks in CI pipelines, or inspecting completed runs in headless environments need zero-infrastructure execution, offline graph validation, and scripted trace retrieval without launching a full server or browser.
- **Responsibilities owned:** Switching cleanly between specialized commands (*lint*, *scaffold*, *trace*, *replay*) and direct local workflow execution; reading declarative workflow text files up to a 1 **mebibyte** (1,048,576 bytes) ceiling in **YAML Ain't Markup Language (YAML)** or **JavaScript Object Notation (JSON)** while strictly rejecting unrecognized fields; compiling sequential step lists into chained task graphs; generating starter template files; assembling an isolated in-process runtime (memory store, async event bus, execution core, watchdog, interactive standard-input approval loop, and model usage/cost printout) for standalone runs; and stepping cleanly across cursor-paginated remote trace APIs when auditing live servers.
- **Information received:** Terminal subcommands and flags, YAML or JSON workflow files from disk, terminal confirmation inputs (or an explicit auto-approve flag), local provider environment keys for standalone execution, and paginated trace responses over HTTP from a live server.
- **Information produced or changed:** Validation pass/fail summaries, deterministic stage plans in JSON, starter workflow files written locally, live terminal status lines, final task output dumps alongside latency/token/cost analytics, or consolidated audit trace exports.
- **Interactions:** In offline or standalone run modes, directly invokes the **Workflow Compiler & Validator**, **Admission/Execution Core**, **Agent/Provider Layer**, **In-Memory Store**, and **Observability Hub** inside its own terminal process. In remote inspection mode, communicates exclusively with the **Network Edge & Security Gateway** over web requests.
- **If removed:** Engineers lose offline linting, starter workflow scaffolding, serverless terminal runs, and scripted CLI trace/replay inspection; every check would require running and calling an HTTP server.

---

### 5.3 Network Edge & Security Gateway

- **What it is:** The server's external network perimeter serving programmatic endpoints styled using **Hypertext Transfer Protocol (HTTP)** and **Representational State Transfer (REST)** resource conventions, upgraded two-way **WebSockets**, health probes, and optionally compiled static frontend files, guarded by concentric request middleware.
- **Why it exists:** Exposing core engine memory or database pools directly to browsers and external pipelines is unsafe. One central ingress gateway must standardize JSON parsing, payload limits, cross-client authentication, browser anti-forgery protection, error translation, shutdown draining, and origin rules consistently.
- **Responsibilities owned:**
  - Propagating graceful shutdown cancellation signals and immediately rejecting new traffic during teardown (`503 Service Unavailable`).
  - Logging every web request cleanly (method, path, response status, latency, client address) while preserving underlying socket control for WebSocket upgrades.
  - Attaching **Cross-Origin Resource Sharing (CORS)** headers governing browser cross-origin reads (explicitly answering HTTP `OPTIONS` preflight probes with `200 OK` prior to authentication checks) and truncating incoming write bodies exceeding **1 mebibyte** alongside strict unknown-field JSON rejection.
  - Enforcing multi-tier access control: leaving liveness checks, database readiness checks, session status checks, and static frontend routes public; verifying administrator API keys via **Secure Hash Algorithm 256-bit (SHA-256)** cryptographic hashing and constant-time equality checks; exchanging same-origin login credentials for temporary random-key-signed `HttpOnly` and `SameSite=Strict` cookies stamped with a **Hash-based Message Authentication Code (HMAC)** alongside matching **Cross-Site Request Forgery (CSRF)** tokens; confining workflow-scoped CI credentials strictly to launching their single authorized workflow (requiring a duplicate-prevention header) and reading its run status (disguising foreign runs as missing resources rather than revealing existence); and validating exact request origins and periodic credential validity on open WebSocket connections.
  - Translating domain failures into exact HTTP response codes, hashing optional duplicate-prevention headers deterministically for idempotent start/resume requests, exposing paged traces/events/metrics, optionally saving container Compose files atomically when enabled, and serving compiled static SPA assets with fallback routing.
- **Information received:** Raw HTTP and encrypted **HTTP Secure (HTTPS)** requests, JSON bodies, request headers (credentials, CSRF tokens, duplicate-prevention keys, origins, reverse-proxy forwarded protocol schemes), WebSocket upgrade handshakes, and live events pushed from the internal bus.
- **Information produced or changed:** Validated workflow definitions, idempotent launch/resume instructions, approval/rejection signals, cancellation triggers, signed browser cookies, JSON API responses, WebSocket event frames, and optional Compose file updates.
- **Interactions:** Serves traffic to **Web Browsers**, **CLI Inspectors**, and **Automation Scripts**; delegates structural checks to the **Compiler/Validator**, locking/snapshotting to **Admission**, state reads to **Storage**, model discovery to the **Provider Registry**, and receives live events via **Observability Subscriptions**.
- **If removed:** No browser, CI pipeline, or remote CLI inspector could interact with the server safely; only isolated local terminal executions would remain possible.

---

### 5.4 Text Workflow Compiler, Structural Validator & Stage Planner

- **What it is:** A pure computation subsystem containing two logical units: a strict declarative parser/compiler for text-authored workflows and a graph validator paired with a topological wave planner.
- **Why it exists:** Allowing circular loops, missing prerequisite references, invalid option bounds, or unsafe template keys into active execution wastes real AI API budget and causes infinite hangs. Similarly, launching tasks before prerequisites finish breaks data dependencies, while running independent branches sequentially wastes time.
- **Responsibilities owned:** Decoding strict YAML and JSON definitions into normalized task networks; enforcing workflow and task structural boundaries (up to 1,000 tasks, up to 20 retries per task, maximum 24-hour workflow or task deadlines, reserved runtime key protection, maximum 2,000 aggregate work units across bounded per-task iteration loops capped at 100 items, at most 2 validated inline **Portable Network Graphics (PNG)** or **Joint Photographic Experts Group (JPEG)** images capped at 256 **kibibytes**—units of 1,024 bytes—and 1,024 pixels per side, and valid branch/join/context configurations); checking prerequisite existence and proving acyclicity via linear-time three-state **Depth-First Search (DFS)**; and organizing valid DAGs into deterministic ordered parallel waves by tracking unmet prerequisite counts (in-degree progression).
- **Information received:** Draft or persisted workflow definitions, task dependencies, retry/timeout caps, branch predicates, loop sources, inline image payloads, and context window settings.
- **Information produced or changed:** Proven loop-free workflow definitions or crisp upfront validation failures, plus deterministic ordered stage lists (`Stage 0`, `Stage 1`, …) grouping concurrently runnable tasks.
- **Interactions:** Called synchronously by the **CLI Runner**, the **Network Gateway** (before saving definitions, previewing execution plans, or launching runs), and the **Execution Core** right before scheduling stages. Operates completely statelessly with zero database or network calls.
- **If removed:** Circular dependencies would hang workers indefinitely, typos in prerequisite references would fail mid-run after paid calls already ran, invalid images/options would crash late at runtime, and multi-branch parallelism could not be planned safely.

---

### 5.5 Workflow Admission & Run Preparation Coordinator

- **What it is:** The exclusive per-workflow lease manager and immutable snapshot preparer shielding active workflow runs from concurrent interference and template edits.
- **Why it exists:** Multiple simultaneous requests targeting one workflow create severe consistency hazards: overwriting a template while a run is starting mixes definitions, double-clicks spawn duplicate paid runs, and resuming a failed run after editing its workflow template corrupts partial results unless history stays frozen.
- **Responsibilities owned:** Granting exclusive single-process **reservations** keyed by workflow identifier (bounded globally at 64 concurrent active reservations, returning conflict errors if a workflow is already busy with an edit, deletion, or execution); coordinating graceful admission shutdown draining so new runs stop while active runs finish cleanup; creating **immutable run snapshots** (freezing workflow policies, reset baseline task states, explicitly bound agents, and routing catalogs) into newly saved queued runs *before* the gateway confirms acceptance (`202 Accepted`); and orchestrating **parent-to-child run resumption** (checking progress checkpoints, loading the parent run's frozen definition copy, retaining completed tasks cleanly while resetting unfinished ones, cloning parent artifacts onto a new child run, and flagging whether live projection listings should follow the resumed child).
- **Information received:** Validated workflow definitions or terminal parent runs (failed, interrupted, or canceled), optional deterministic run identifiers hashed from caller duplicate-prevention keys, configured agent catalogs from storage/memory, and server shutdown signals.
- **Information produced or changed:** Exclusive active reservation leases, newly persisted queued run records carrying frozen JSON definition snapshots and pre-created task rows, linked child continuation records inheriting completed outputs, and explicit run cancellation handles.
- **Interactions:** Invokes the **Structural Validator** prior to snapshotting, writes queued runs atomically into the **Storage Layer**, registers active cancellation hooks queried by the **Gateway** and **Overdue Watchdog**, and launches reserved runs into the **Stage Execution Engine**.
- **If removed:** Concurrent edits or duplicate execution requests would corrupt running workflows, accepted runs could vanish if crashes struck immediately after network response, duplicate-prevention keys would fail, and resuming failed runs would break historical reproducibility.

---

### 5.6 Stage Execution Engine & Resilience Coordinator

- **What it is:** The core multi-stage workflow runtime orchestrating parallel task waves, conditional control flow, bounded per-item loops, human approval pauses, global attempt concurrency throttling, retry/fallback budgets, and incremental checkpoints.
- **Why it exists:** Validating stages statically is only half of orchestration; executing real workloads demands coordinating dynamic branch skips, isolated stage outputs, unpredictable third-party rate limits, long human approvals without exhausting capacity permits, panic isolation, and durable recovery checkpoints.
- **Responsibilities owned:**
  - Moving queued runs into the running state and emitting run-start notifications.
  - Marching through planned stages sequentially while taking a frozen read-only snapshot of completed artifacts at each stage start so concurrent tasks never observe half-finished sibling work.
  - Running bounded worker pools inside each stage (up to 100 workers pulling tasks atomically).
  - Evaluating **task gating**: skipping tasks downstream of failed or canceled prerequisites, resolving strict *all-prerequisite* versus permissive *any-unskipped-prerequisite* merge rules after conditional branch skips, evaluating scalar equality/inequality conditions against upstream outputs, and verifying iteration list sources.
  - Executing bounded sequential per-item loops (iterating up to 100 upstream list items sequentially and aggregating outputs) and building isolated read-only prerequisite maps for prompts.
  - Managing **human approval gates**: saving waiting-for-approval state and unique one-time approval records inside storage, broadcasting pending approval notifications, suspending on an in-memory signal channel *without holding scarce attempt concurrency permits*, resuming cleanly on decision, or expiring pending records on timeout or cancellation.
  - Enforcing **global attempt concurrency & retry resilience**: acquiring one permit from a shared counting **semaphore** (default 100 active permits) *strictly around each active attempt execution*—immediately releasing it before backoff sleeps or approval pauses—wrapped cleanly inside outer panic-recovery and inner output-validation middleware; sharing one attempt budget across configured retries and up to 2 backup fallback models; honoring clamped server retry delays (up to 60 seconds) plus 10% random jitter on transient failures; and saving failed/iterative attempt records. *(Extension hooks for observer interceptors exist around active attempts, while stock binaries register no external plugins.)*
  - Enforcing workflow-level and task-level failure policies (**fail-fast** canceling siblings promptly vs. **continue-on-failure** letting independent branches finish), persisting task completion + artifacts atomically, recording lightweight stage progress checkpoints, and finalizing terminal run states safely even during context cancellation.
- **Information received:** Validated execution plans, frozen run snapshots, inherited parent artifacts on resume, stage artifact views, agent/worker routing options, human approval/rejection commands, and cancellation/deadline signals.
- **Information produced or changed:** Task state transitions, individual attempt failure/iteration histories, persistent JSON output artifacts, stage progress checkpoints, terminal run outcomes, and domain lifecycle events.
- **Interactions:** Invokes the **Validator/Planner** at execution entry, delegates prompt assembly and model execution to the **Agent Executor** (or programmatic worker hooks), commits durable state transitions via the **Storage Layer**, emits events to the **Observability Hub**, and answers cancellation or approval triggers arriving via the **Gateway** or **Overdue Watchdog**.
- **If removed:** Saved workflows could never run—no task scheduling, branching, looping, approvals, retries, concurrency limits, or durable artifacts would exist.

---

### 5.7 Overdue Execution Supervisor

- **What it is:** A lightweight background watchdog running continuously on a 30-second interval inside both server and CLI runtimes.
- **Why it exists:** In-memory timeouts protect normal execution paths, yet unexpected handler hangs or timing edge cases could theoretically leave a workflow stuck past its maximum wall-clock deadline. An independent periodic storage check acts as a clean fail-safe backstop.
- **Responsibilities owned:** Querying storage every 30 seconds for active workflows whose configured deadline passed beyond a 5-second safety margin and firing cancellation signals targeting any overdue run or workflow handle.
- **Information received:** Current wall-clock time, workflow deadline records queried from storage, and active cancellation hooks.
- **Information produced or changed:** Cancellation signals unwinding overdue runs cleanly through normal executor teardown paths.
- **Interactions:** Reads overdue lists from the **Storage Layer** and triggers cancellations on the **Admission/Execution Core**. Runs asynchronously on its own background loop.
- **If removed:** Any run experiencing an unusual cancellation-timer hang past its deadline would remain permanently stuck occupying an active reservation slot until server restart.

---

### 5.8 Prompt Assembler & Agent Executor

- **What it is:** The translation and payload-protection layer connecting abstract workflow tasks and upstream outputs to external language model request wires, extracting structured JSON results and capturing token telemetry.
- **Why it exists:** Workflow tasks use abstract variable placeholders, optional inline images, and flexible prompt sizes, whereas AI providers demand tightly formatted message payloads bounded strictly inside token context windows and return raw text (often wrapped in markdown formatting) that must be parsed cleanly back into structured workflow outputs.
- **Responsibilities owned:** Resolving model/provider parameters from snapshotted agents or task overrides; substituting declarative prompt placeholders against current loop items, direct prerequisite outputs, and prior-stage artifacts in strict priority order; enforcing **conservative byte-based prompt budgeting** (estimating 1 **Unicode Transformation Format – 8-bit (UTF-8)** byte per token, reserving headroom for system framing, output tokens, and attached images—2,048 tokens each—capped at 128 kibibytes against model ceilings defaulting to 128,000 for GPT-4o/4.1 families and 8,192 otherwise unless overridden) with clean character-boundary clipping; passing up to 2 validated PNG/JPEG Base64-encoded (binary-to-text) images; recording real token usage and millisecond latency events *immediately* upon model reply before schema checks; and extracting JSON objects from replies (stripping markdown code blocks and coercing string types if required, or falling back to plain text maps). *(Architectural boundary check: while core structures carry placeholders for tools and conversational memory, stock runtime execution sends purely single-turn requests without emitting tool schemas or persisting cross-turn chat memory.)*
- **Information received:** Individual task payloads, read-only prerequisite maps, frozen stage artifact snapshots, snapshotted agent configurations, and provider capability flags.
- **Information produced or changed:** Provider-neutral generation payloads, token usage telemetry events, and structured task output dictionaries.
- **Interactions:** Called directly by the **Stage Execution Engine**; reads from frozen artifact views; delegates network inference to the **Provider Registry & Adapters**; writes token usage directly through the durable event store and **Observability Hub**.
- **If removed:** Tasks could not pass upstream results downstream, oversized prompts would crash remotely with wasted charges, replies would stay unparsed strings, and per-model token consumption tracking would disappear.

---

### 5.9 Model Provider Registry & Vendor HTTP Adapters

- **What it is:** A unified external-service adapter facade behind one common generation and model-listing contract, implementing native HTTP translation for OpenAI, Anthropic, Google Gemini, and Groq alongside a concurrent model catalog cache.
- **Why it exists:** Each AI vendor uses incompatible URL structures, authentication header conventions, vision image formats, and error responses, while querying remote model lists on every browser page load would add seconds of latency and hit rate limits.
- **Responsibilities owned:** Registering configured vendor adapters from startup secrets; managing a thread-safe per-provider model catalog cache using single-flight concurrent refreshes (3-second timeout, 1-minute fresh cache lifetime—**Time to Live (TTL)**—and 5-second failure cooldown) plus instant network-free cached snapshots for metrics dashboards; converting unified prompt/vision payloads directly into vendor-specific JSON wires over a bounded HTTP client without third-party provider SDKs; verifying non-empty text generation; and mapping HTTP/transport faults into precise retry/fallback classifications (`canceled`, `configuration error`, `throttled`, `transient`, `invalid response`) with clamped server retry-delay hints (at most 60 seconds).
- **Information received:** Secret provider API keys at startup, normalized generation requests from the **Agent Executor**, catalog refresh triggers from the **Gateway**, and remote HTTPS JSON or error responses from external AI clouds.
- **Information produced or changed:** Outbound HTTPS vendor calls, normalized reply text and token metrics, cached model inventories, and typed retry/fallback decision flags.
- **Interactions:** Configured at process boot via environment/secret loaders, queried by the **Gateway** (model discovery and pre-execution checks) and **Agent Executor** (model inference), and talks directly over encrypted internet links to external provider endpoints.
- **If removed:** The orchestrator could neither inspect live model catalogs nor communicate with any hosted AI model; transient throttling (`429`) and permanent bad-key faults (`401`) could no longer be distinguished for safe retries.

---

### 5.10 Storage Abstraction Layer & Persistence Backends

- **What it is:** A unified repository contract separating core orchestration logic from data persistence, backed by two interchangeable engines: a mutex-guarded deep-copying **In-Memory Store** and a transactional **PostgreSQL Store** governed by 14 sequential SQL migration scripts.
- **Why it exists:** Tying scheduling, gating, and HTTP logic directly to relational SQL syntax would prevent fast zero-dependency CLI workflows and isolated testing; conversely, keeping production state solely in process memory loses all workflows and active runs on crash and invites concurrent read anomalies.
- **Responsibilities owned:**
  - Separating **editable template tables** (workflows, draft tasks, agents, latest artifacts) from **immutable execution history** (frozen run snapshots, run-scoped tasks, failed/loop attempts, immutable artifacts, progress checkpoints, approval records).
  - Enforcing **Atomicity, Consistency, Isolation, Durability (ACID)** guarantees via **Structured Query Language (SQL)** transactions in PostgreSQL (and mutex-guarded deep-copied snapshots in memory so callers cannot accidentally mutate saved data).
  - Reading consistent multi-table run details and paged audit histories using **repeatable-read isolation** so concurrent workers mid-transition never cause torn UI states.
  - Acquiring an exclusive **session-level PostgreSQL advisory lock** hashed to the active database workspace (**schema**) at server startup—immediately failing a second orchestrator instance attempting to operate concurrently against the same schema.
  - Running **startup crash reconciliation**: atomically marking unfinished runs interrupted, canceling incomplete tasks/attempts, expiring open approvals, and writing interruption audit events.
  - Committing audit rows atomically using **transaction-level advisory locks** to guarantee strict commit-order sequence progression, paired in one SQL operation with conflict-deduplicated cumulative **model token totals**.
  - Delivering fast cursor/keyset pagination powered by multi-column **balanced search tree (B-tree)** indexes and translating low-level storage errors uniformly into typed domain outcomes (*not found*, *conflict*, *invalid input*, *unavailable*).
- **Information received:** Validated workflow graphs, frozen run snapshots, task state transitions, JSON artifacts, binary progress checkpoints, approval decisions, audit events, pagination cursors, and readiness ping checks.
- **Information produced or changed:** Durable relational records or in-memory snapshots, monotonically ordered audit sequence positions, updated token rollup totals, keyset-paginated slices, readiness probe verdicts, and single-owner schema lock leases.
- **Interactions:** Initialized at boot; invoked by the **Gateway**, **Admission Coordinator**, **Execution Engine**, **Overdue Watchdog**, and **Audit Logger**. The PostgreSQL backend talks over **Transmission Control Protocol (TCP)** connection pools to the external **PostgreSQL Server Process**.
- **If removed:** Workflows, snapshots, artifacts, checkpoints, audit trails, and usage statistics could not persist or be queried; without PostgreSQL, restarts wipe everything clean and multi-process corruption protection disappears.

---

### 5.11 Asynchronous Event Bus & Observability Subscribers

- **What it is:** An in-process asynchronous publish-subscribe event hub (1,000-slot queue) feeding isolated buffered subscribers, paired with a structured audit logger and a run analytics calculator.
- **Why it exists:** Executing workflows generate rapid bursts of stage, task, approval, retry, and token usage events. Blocking task workers while writing non-run stage logs or pushing messages across slow browser connections would degrade overall execution throughput.
- **Responsibilities owned:** Buffering published events onto a 1,000-slot async queue drained cleanly during shutdown (serviced by 1 ordered dispatch worker in server mode, or 10 in local CLI runs) with panic isolation around every listener; protecting fast paths with 256-slot isolated per-sink buffers while incrementing dropped-delivery counters if slow subscribers fall behind; operating the **Audit Logger** (emitting structured JSON console logs for every event while persisting to storage under 2-second timeouts strictly as a fallback when an event lacks a run identifier—since run transitions and reserved stage events already carry a run identifier and commit to storage ahead of broadcast); and calculating **Model Usage Analytics** (aggregating call counts, prompt/completion/total tokens, average and median/tail—50th and 95th percentile (`p50`/`p95`)—latencies, plus optional **United States Dollar (USD)** cost estimates from configured pricing maps).
- **Information received:** Post-commit lifecycle events from execution workers and admission handlers, token telemetry from agents, trace event queries from storage, and pricing tables.
- **Information produced or changed:** Asynchronous fan-out pushes to live WebSocket handlers and console progress displays, persisted stage audit entries, structured JSON standard-output logs, dropped-event counters, and trace analytics summaries.
- **Interactions:** Accepts published events from the **Stage Execution Engine**, **Admission Coordinator**, and **Agent Executor**; persists unscoped events back through the **Storage Layer**; streams real-time frames to **WebSocket Connections** inside the **Gateway**; and computes trace analytics returned to **Gateway** and **CLI** consumers.
- **If removed:** Live browser monitoring and console progress lines would stop updating immediately, stage-level audit records and structured terminal logs would vanish, and trace summaries would lose latency percentiles and cost estimates.

---

## 6. How Components Communicate & Where Data Moves End-to-End

Understanding component boundaries becomes concrete when tracing how information crosses layers during execution and monitoring.

### 6.1 Internal & External Communication Channels

Inside the server binary, subsystems avoid heavy internal network queues for control flow. The **Gateway**, **Validator/Planner**, **Admission Coordinator**, **Execution Engine**, **Agent Executor**, **Provider Adapters**, and **Storage Interface** communicate via **direct synchronous function calls** returning explicit typed errors (*conflict*, *missing*, *invalid*, *throttled*, *transient*, *unavailable*) so errors map accurately without guesswork. Three deliberate asynchronous mechanisms complement those calls: (1) launching an admitted run onto a background goroutine *only after* the queued run and immutable snapshot commit to storage, (2) signaling blocked human-approval tasks over direct in-memory Go synchronization channels without holding concurrency permits, and (3) streaming post-commit events asynchronously onto the **Event Bus** for fan-out.

Across separate processes and machines, five communication paths carry data:
1. **Browser <-> Gateway (or Proxy):** HTTP/HTTPS REST JSON requests for mutations/queries paired with persistent two-way WebSocket JSON frames guarded by 25-second pings (and 60-second response deadlines).
2. **CLI <-> Gateway:** HTTPS/HTTP REST JSON requests for remote trace/replay pagination authenticated via API key headers.
3. **Orchestrator <-> PostgreSQL:** Pooled TCP SQL traffic carrying parameterized statements, **binary JSON (`JSONB`)** fields, repeatable-read transactions, and session/transaction advisory locks.
4. **Orchestrator <-> AI Providers:** Outbound HTTPS REST JSON requests carrying provider-specific auth headers, prompt arrays, and Base64-encoded images.
5. **Host Environment -> Binary:** Environment configuration variables (plus optional local environment files loaded at boot) and operating system termination signals.

### 6.2 End-to-End Data Flow (Creation -> Execution -> Audit -> Live Dashboard)

Follow one branching workflow from creation through completion and live inspection:

```mermaid
sequenceDiagram
    autonumber
    actor User as Operator or CI Script
    participant GW as Network Edge Gateway
    participant Val as Validator and Planner
    participant Adm as Admission and Snapshot
    participant Store as Storage (Postgres or RAM)
    participant Exec as Stage Executor and Agents
    participant LLM as External AI Provider
    participant Bus as Event Bus and WS Hub

    User->>GW: Save Workflow Definition (JSON or YAML)
    GW->>Val: Validate limits, references, and loop-free graph
    Val-->>GW: Validated DAG
    GW->>Store: Save editable definition transactionally
    Store-->>GW: Committed

    User->>GW: Request Execution (+ optional duplicate-prevention key)
    GW->>GW: Hash deterministic identifier if key supplied
    GW->>Store: Check for prior existing run with same identifier
    GW->>Adm: Acquire exclusive workflow reservation
    Adm->>Store: Persist queued run and frozen snapshot BEFORE 202
    Store-->>Adm: Committed
    GW-->>User: 202 Accepted (run identifier and status location)

    Adm->>Exec: Start reserved background execution
    Exec->>Val: Build deterministic parallel stage waves
    Exec->>Store: Transition queued to running + atomic audit row
    Exec->>Bus: Broadcast workflow-started event

    loop Each Planned Stage
        Exec->>Exec: Freeze stage artifacts and gate branch/join/loop rules
        opt Task Requires Human Approval
            Exec->>Store: Commit waiting-for-approval + unique approval record
            Exec->>Bus: Broadcast pending approval (holding zero permits)
            User->>GW: Submit Approve or Reject decision
            GW->>Store: Update pending approval conditionally
            GW->>Exec: Wake suspended task channel
        end
        Exec->>Exec: Borrow 1 permit from Global Semaphore (default 100 max)
        Exec->>Exec: Assemble and byte-budget prompt + inline images
        Exec->>LLM: Send HTTPS generation request (shared retry + fallback budget)
        LLM-->>Exec: Return reply + token usage counters
        Exec->>Store: Commit token-usage audit row (+ serialized sequence and totals)
        Exec->>Bus: Broadcast token-usage event
        Exec->>Exec: Return Global Semaphore permit (before any retry sleep)
        Exec->>Store: Commit task completion + JSON artifact atomically
        Exec->>Bus: Broadcast task-completed event
        Exec->>Store: Write stage progress checkpoint
    end

    Exec->>Store: Commit terminal run status + final audit event
    Exec->>Bus: Broadcast terminal workflow event
    Bus-->>User: Push live WebSocket frame (merged with 5s cursor poll by event identifier)
```

Three core reliability invariants emerge directly from this flow:
1. **Durable Commit Before Acknowledgment:** Callers never receive `202 Accepted` until the queued run and its frozen workflow definition snapshot reside safely in storage. Even an abrupt crash milliseconds later preserves an interrupted run record cleanly for operator inspection.
2. **Commit-Before-Broadcast with Client Deduplication:** Storage writes state changes, numbered audit rows (serialized in PostgreSQL using transaction advisory locks to prevent commit-order sequence holes), and cumulative token totals *inside* one durable commit before handing the exact same event identifier to the bounded async bus. Meanwhile, the browser monitor pairs instant WebSocket frames with 5-second cursor history polls, merging both streams in memory by unique event identifier so neither slow sockets nor temporary drops lose or duplicate visible events.
3. **Strict Semaphore Hygiene:** Global attempt permits wrap *only* active attempt execution—never human approval waits or exponential backoff retry sleeps—guaranteeing blocked workflows cannot starve healthy concurrent pipelines.

---

## 7. System Startup, Readiness, and Graceful Shutdown

### 7.1 Server Boot Sequence (Fail-Fast Safety Order)

When the orchestrator server binary starts, it executes **nine strict sequential gates** before serving traffic:

1. **Configuration & Secret Consistency Check:** Loads environment variables (and optional local environment file), then validates any configured workflow-scoped CI trigger keys against the master API key. Malformed trigger JSON or scoped triggers configured without a master key fail boot immediately.
2. **Structured Logging Setup:** Initializes JSON standard-output operational logging (`info` or `debug`).
3. **Storage Connection & Schema Migration:** When a database connection URL is supplied, connects to PostgreSQL under a 15-second timeout, runs all pending SQL migrations sequentially (schema steps 1 through 36), opens the connection pool, and pings storage. If initialization fails and explicit memory fallback is disabled (`false` by default), boot aborts loudly so durability never fails silently. When no database URL is given, selects volatile in-memory storage.
4. **Exclusive Schema Ownership Lock:** In PostgreSQL mode, establishes a dedicated session connection and attempts a non-blocking session advisory lock keyed to `(current database, current schema)`. If another orchestrator server already owns that schema, boot fails immediately—preventing multi-instance split-brain execution corruption.
5. **Conservative Crash Reconciliation:** Scans persistent storage for runs left running from an earlier crash, transitions them atomically to **interrupted**, marks unfinished tasks/attempts canceled, expires pending approvals, updates live workflow views, and writes interruption audit entries. Durably queued work is prepared separately and launched after all runtimes initialize.
6. **External Provider Registration:** Reads secret provider keys from the environment and registers configured OpenAI, Anthropic, Google Gemini, and Groq adapters into the global registry.
7. **Engine, Watchdog & Audit Assembly:** Constructs the 1-worker Event Bus, initializes extension registries, constructs the Executor wrapped in outer panic-recovery and inner output-validation middleware, starts the 30-second Overdue Supervisor loop, and attaches the buffered Audit Logger subscriber.
8. **HTTP/WebSocket Server Binding:** Generates a fresh per-process ephemeral session signing secret (invalidating older browser cookies cleanly across restarts), applies CORS, CSRF, optional Compose editing, and model pricing config, mounts static browser files if compiled nearby, and listens on loopback by default for workstation safety (`127.0.0.1`, port `8080`) or all container interfaces when configured.
9. **Health vs. Readiness Advertising:** Reports healthy liveness (`200 OK`) immediately once listening, while the separate **readiness** probe actively pings PostgreSQL within a 2-second deadline and returns `503 Service Unavailable` if storage drops.

### 7.2 Graceful Shutdown Order (30-Second Bounded Drain)

Receiving an operating-system stop signal initiates reverse-order teardown within a 30-second timeout budget:

1. **Halt New Admission & Wake Handlers:** Stops new workflow reservations immediately, cancels the server shutdown context (rejecting incoming requests as unavailable, canceling active run reservations, and signaling open WebSocket streams to close cleanly).
2. **Stop Background Watchdog:** Stops the 30-second Overdue Supervisor ticker cleanly.
3. **Close Listener & Drain HTTP Requests:** Stops accepting new TCP connections and waits for short HTTP requests to finish.
4. **Drain Active Runs & Live Sockets:** Waits for executing workflow reservations to persist canceled terminal records (using uncanceled 5-second database write budgets so final saves commit safely despite context cancellation!) and waits for all WebSocket connections to unregister.
5. **Flush Event Bus & Release Database Ownership:** Drains remaining buffered audit logs before stopping the Event Bus, then executes deferred cleanup releasing the PostgreSQL schema ownership lock and closing connection pools.

---

## 8. Deployment Topologies, Containers & Machines

Depending on whether an engineer is iterating locally, automating tests in CI, or hosting for a team, the architecture supports **four clean deployment topologies**:

```mermaid
flowchart LR
    subgraph Dev["Topology 1: Local Two-Process Development"]
        D_Vite["Vite Dev Proxy Process"] -->|"Forwards API and WebSockets"| D_Srv["Local Server Process (Loopback Only)"]
        D_Srv -->|"Optional"| D_DB[("Local PostgreSQL or RAM")]
    end

    subgraph Unified["Topology 2: Unified Single-Image Container Stack"]
        U_Client["User Browsers and CI"] -->|"Encrypted HTTPS via Load Balancer"| U_App["Orchestrator Container (Non-Root Alpine: Binary + UI Bundle + Migrations)"]
        U_App -->|"Health-Checked Internal Network"| U_PG[("PostgreSQL 16 Container + Persistent Volume")]
    end

    subgraph Split["Topology 3: Split Reverse-Proxy Container Stack"]
        S_Client["User Browsers"] -->|"HTTP Ingress"| S_Nginx["Nginx Static and Reverse Proxy Container"]
        S_Nginx -->|"Proxy API, WebSocket Upgrade, Host and Scheme Headers"| S_API["Orchestrator Backend Container"]
        S_API --> S_PG[("PostgreSQL 16 Container")]
    end
```

1. **Standalone Ephemeral CLI Mode:** A single short-lived terminal process compiling a local YAML/JSON workflow into its built-in in-memory store and talking directly to configured AI providers—requiring zero running servers, browsers, or databases.
2. **Local Two-Process Development:** The backend server listens locally on loopback (`127.0.0.1`), while a Node frontend dev server provides instant UI hot reloading and proxies API calls and WebSocket upgrades transparently so browsers experience a single origin.
3. **Unified Single-Image Container Stack (Primary Production Build):** A three-stage container recipe builds (1) a standalone static Go backend executable, (2) compiled static React UI assets, and (3) a tiny **Transport Layer Security (TLS)** certificate-equipped Alpine Linux runtime running strictly as a non-root user containing only the server binary, SQL migration scripts, and static UI bundle. Deployed alongside a health-checked PostgreSQL 16 container backed by persistent volume storage, the server hosts both UI and API cleanly under one origin.
4. **Split Nginx Static + Reverse-Proxy Mode:** An optional dedicated web container built around Nginx serves static browser assets directly and proxies backend API traffic over HTTP/1.1—explicitly forwarding WebSocket connection upgrades alongside original host and **TLS**-forwarded scheme metadata so the orchestrator's exact same-origin security checks evaluate against the user's true browser origin behind external load balancers.

*(Architectural Scaling Boundary: Running multiple active orchestrator containers simultaneously against the same PostgreSQL schema is blocked automatically at boot by the schema ownership lock—protecting state integrity on a single host until distributed multi-node lease fencing is introduced later.)*

---

## 9. How to Reconstruct This Architecture from Memory

When sketching this system from memory on a whiteboard, follow five ordered drawing steps from outer boundaries inward:

1. **Draw External Context First (Level 0):** Put **Browsers & CLI** on the left, **4 Hosted AI Clouds** (OpenAI, Anthropic, Gemini, Groq) on the right, and **PostgreSQL** below—framing one central **Server Process** box between them (noting the CLI's side path when running standalone in RAM).
2. **Partition the Single Server Monolith into Four Vertical Zones (Level 1/2):** Inside that server box draw: (1) **Edge Gateway** (layered auth, CSRF/origin validation, 1 MiB body limit, REST/WebSocket handlers, static UI serving), (2) **Validator/Planner & Admission** (loop/reference validation, stage planning, 64-run exclusive workflow locks, frozen run snapshots), (3) **Core Execution Engine + 30s Watchdog** (stage waves, gating, bounded loops, approvals, retries/fallbacks, 100-permit global semaphore), and (4) **Prompt Assembler + 4 Vendor HTTP Adapters** (UTF-8 byte budgets, token capture, single-flight catalog cache).
3. **Place Storage & Event Hubs Beneath Execution:** Connect Gateway and Execution down into one **Storage Interface** choosing between **In-Memory Deep Copy** or **PostgreSQL (34 migrations + schema lock)**—highlighting separate **editable templates** vs. **immutable run history**. Next to Storage, draw the **1,000-slot Async Event Bus** feeding both the **Buffered Audit Logger** and **256-slot WebSocket Streams**.
4. **Trace the Three Core Invariant Flows:** Draw **(A) Safe Admission:** `Idempotency Hash -> Reserve -> Snapshot & Commit QUEUED -> 202 Accepted`. Draw **(B) Permit Discipline:** `Approval Wait / Retry Sleep = 0 Semaphore Permits -> Acquire Permit ONLY Around Active AI Attempt`. Draw **(C) Consistent Live Updates:** `Commit State + Sequence-Locked Audit Row -> Push Async Bus -> Merge WebSocket + 5s Cursor Poll by Event Identifier`.
5. **Annotate Boot Order & Container Topology:** List the boot chain (*Validate Keys -> Migrate -> Schema Lock -> Interrupt Unfinished Runs -> Register Providers -> Open Sockets*) and contrast **Unified Container (Server + UI + Postgres)** against **Split Nginx Reverse Proxy (carrying HTTP upgrade + host + forwarded-scheme headers)**.

---

## 10. Architecture Mastery Checklist

Confirm your understanding by checking whether you can answer every item below cleanly in your own words without referring back:

- [ ] **Process Boundaries:** Can I name every distinct operating system process in production, and explain why the web gateway, validator, planner, execution engine, agent assembler, provider adapters, and event bus run together inside one monolith process rather than as separate microservices?
- [ ] **Projection vs. History Split:** Why does storage separate editable workflow templates from immutable execution snapshots, and what fails on run resumption if templates and active runs shared one mutable record?
- [ ] **Admission & Ownership Locks:** How does an in-memory workflow reservation stop an overlapping template replacement or double launch from racing, and how does the PostgreSQL schema advisory lock prevent split-brain corruption across server replicas?
- [ ] **Conservative Crash Recovery:** Why does startup reconciliation mark unfinished active runs interrupted and expire pending approvals instead of silently restarting incomplete AI requests upon reboot?
- [ ] **Deadlock-Free Backpressure:** How do the 64-workflow reservation limit, 100-worker stage cap, and 100-permit global attempt semaphore layer together—and why does releasing the global permit before approval pauses or retry sleeps prevent global starvation?
- [ ] **Audit & Live Stream Consistency:** Why must PostgreSQL serialize event log sequence assignment alongside transaction commit, why does event publication happen only *after* storage commit, and how does the browser guarantee zero dropped or duplicate rows across reconnects?
- [ ] **Conditional Control & Prompt Guardrails:** How do merge rules distinguish an intentional conditional branch skip from an unexpected task failure, and how does prompt assembly protect context windows without external vendor tokenizers?
- [ ] **Browser & Pipeline Security:** How does the browser authenticate humans cleanly without exposing raw master keys inside frontend scripts, why do mutations enforce both origin equality and explicit CSRF tokens alongside protected cookies, and how do scoped CI tokens enforce least privilege?
- [ ] **Stock Boundaries vs. Extension Hooks:** Which internal abstractions exist structurally inside the engine (tool registries, agent memory, observer plugins, provider streaming, cost-aware routing) yet remain inactive inside stock compiled binaries?

---

## 11. Verification & Repository References

Every architectural claim above was verified directly against both [01-repository-overview.md](01-repository-overview.md), [02-foundational-concepts.md](02-foundational-concepts.md), and the live repository source files:

- **Entry Points, Monolith Assembly, Startup & Shutdown Ordering:** Verified directly in `cmd/server/main.go` (lines 34–185: `.env` load, `WORKFLOW_TRIGGER_KEYS_JSON` pre-check, PostgreSQL 15s connect/migrate, `AcquireExecutionOwner` 5s lock, `InterruptRuns` reconciliation, `RegisterProviders`, `EventBus(1)`, `Executor` + middlewares, `Supervisor(30s)`, buffered `AuditLogger`, `api.Server`, and reverse-order 30s drain) alongside `cmd/orch/main.go` (lines 27–175: `MemoryStore`, `EventBus(10)`, legacy agent registration, stdin/auto-approve loop, `ModelUsage` printout) and `cmd/orch/commands.go` (lines 27–150: `lint`, `scaffold`, `trace`, `replay`).
- **HTTP/WebSocket Gateway, Auth, Sessions & SPA Hosting:** Verified directly in `internal/api/server.go` (lines 26–335: `maxBodyBytes = 1 MiB`, random `sessionKey`, `BeginShutdown`/`Shutdown`, `Routes` + static `ui/dist` SPA fallback, outer shutdown/logging/CORS/auth/bodyLimit middleware chain, `/api/v1/health`, `/api/v1/ready`, optional atomic Compose editor), `internal/api/session.go` (lines 19–156: SHA-256 `ConstantTimeCompare`, HMAC-SHA256 `orch_session` `HttpOnly; SameSite=Strict` 12h cookie, `sameOrigin` supporting `X-Forwarded-Proto`), `internal/api/workflows.go` (lines 24–456: `makeDefinition`, `Reserve` conflict guards on `PUT`/`DELETE`/`execute`, trigger scope checks, execution-time validation, approvals, `/plan`), `internal/api/executions.go` (lines 16–160: deterministic `sha256` `Idempotency-Key`, `PrepareRun` pre-`202` persistence, status masking, `CancelRun`, `PrepareResume`), `internal/api/analytics.go` (lines 15–52: cursor-paged `/trace`), `internal/api/resources.go` (lines 12–80), and `internal/api/websocket.go` (lines 13–144: strict `CheckOrigin`, 256-slot buffer + overflow drop disconnect, 25s ping / 60s pong, heartbeat credential checks).
- **Admission, Stage Execution, Gating, Approvals & Watchdog:** Verified directly in `internal/executor/admission.go` (lines 18–138: `maxWorkflowReservations = 64`, exclusive `Reservation`), `internal/executor/runs.go` (lines 17–178: `PrepareRun`, `PrepareResume` snapshot + artifact cloning), `internal/executor/executor.go` (lines 24–728: `maxStageWorkers = 100`, `ConcurrencyLimiter(100)`, `CapabilityAwareRouter`, `executeWithRetry` `agentCallBudget` with `maxFallbackCalls = 2`, frozen `ArtifactView` stages, Version-2 checkpoints, `runAttempt` semaphore placement, atomic `CompleteTask`), `internal/executor/graph_options.go` (lines 10–87: `taskGate` conditional/join logic and sequential `executeTaskBody` iteration), `internal/executor/approval.go` (lines 24–123: permit-free `waitForApproval`, conditional `DecideRunApproval`, expiration cleanup), `internal/executor/recover.go` (lines 17–80: 30s `Supervisor` polling `now - 5s`), `internal/executor/worker.go` (lines 12–74), and `internal/executor/middleware.go` (lines 9–51).
- **Agents, Prompt Assembly, Providers & Observability:** Verified directly in `internal/agents/agents.go` (lines 28–219: `AgentExecutor` pre-validation `TASK_TOKEN_USAGE` emission, markdown JSON unwrapping, unwired `Tools`/`Memory`), `internal/agents/request.go` (lines 16–95: conservative 1-byte-per-token UTF-8 budget capped at 128 KiB with image/framing reserves and direct-dependency priority), `internal/dag/definition.go` (lines 14–75: `MaxTasks = 1000`, `MaxRetries = 20`, `MaxTimeout = 24h`, `MaxWorkflowIterations = 2000`, reserved input key guards), `internal/dag/validator.go` (lines 15–80: reference, self-dependency, and three-state DFS cycle checks), `internal/config/providers.go` (lines 15–37), `internal/config/config.go` (lines 30–65: `127.0.0.1` loopback + `:8080` port defaults), `internal/providers/registry.go` (lines 12–90: single-flight 3s refresh, 1m TTL, 5s cooldown), `internal/events/bus.go` (lines 22–150: 1,000-slot `eventChan`, 256-slot `SubscribeBuffered`, panic recovery), and `internal/observer/audit.go` (lines 14–46: persists `event.RunID == ""` events + structured stdout audit).
- **Storage, Advisory Locks, Rollups & Frontend Integration:** Verified directly in `internal/store/store.go` (lines 11–140), `internal/store/postgres.go` (lines 24–140, 770–820: `migratePostgres`, `pgxpool`, `saveEvent` CTE with `pg_advisory_xact_lock` + `model_token_totals`), `internal/store/postgres_execution.go` (lines 13–140), `internal/store/postgres_runs.go` (lines 13–140, 245–305, 450–482: `CreateRun`, `RepeatableRead` `GetRun`, `InterruptRuns`, `AcquireExecutionOwner` using `pg_try_advisory_lock`), `ui/src/main.tsx`, `ui/src/App.tsx`, `ui/src/components/layout/SessionGate.tsx`, `ui/src/api/client.ts`, `ui/src/hooks/useWebSocket.ts`, and `ui/src/pages/ExecutionsPage.tsx` (lines 1–90).
- **Build, Containerization, Proxy & CI Topology:** Verified directly in `Dockerfile`, `docker-compose.yaml.example`, `.env.example`, `Makefile`, `ui/Dockerfile`, `ui/nginx.conf`, `ui/vite.config.ts`, and `.github/workflows/ci.yml`.
