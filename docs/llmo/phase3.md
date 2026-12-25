# Phase 3 — System Architecture Guide

> **How to Read This Guide:** This document teaches the complete architecture of LLM Orchestrator from the outside in—starting with a single box showing users, inputs, and outputs, and gradually opening the box until every logical component, runtime process, communication channel, data flow, startup step, and deployment option is clear. Explanations focus strictly on responsibilities, boundaries, and information flow rather than source code or file layouts. All repository references are gathered together at the end in a dedicated **Verification Reference** section.

---

## 1. The Simplest Possible View (System Context)

Before looking inside the machine, step all the way back and treat the entire platform as a single black box.

```mermaid
flowchart LR
    Users["People (Builders, Operators, Approvers, Owners, App End Users)"] -->|"Workflows, goals, approvals, settings, app requests"| Sys["LLM Orchestrator Platform"]
    Auto["Automated Callers (CI Pipelines, Webhooks, Other Agents, Schedules)"] -->|"Trigger events, start commands, task delegations"| Sys
    Sys -->|"Live status, traces, reports, artifacts, approval previews, app results"| Users
    Sys -->|"Status updates, receipts, delegated replies"| Auto
    Sys <-->|"Prompts, images, audio, tool calls, embeddings"| AI["AI Model & Classifier Providers (Cloud or Local)"]
    Sys <-->|"Messages, files, mail, calendars, sheets, web reads, MCP/A2A"| Ext["External Tools, SaaS Connectors & Remote Workers"]
    Sys <-->|"Durable state, run history, files, secrets, knowledge"| DB[("PostgreSQL Database (Optional in Dev)")]
```

At this highest level, the system accepts work from two broad sources: **people** interacting through a web browser or command-line tool, and **automated callers** such as continuous-integration pipelines, incoming webhooks from chat platforms, scheduled clocks, or other agent services. It produces **visible outcomes** (live progress streams, structured outputs, downloadable files, audit trails, cost estimates, approval requests, and end-user application responses) and **external effects** (AI prompts sent to model providers, messages or edits dispatched to connected services, and leased tasks handed to remote worker machines). Behind the scenes, it optionally persists all state in a relational database so nothing vanishes when the server restarts.

---

## 2. Logical Components vs. Independent Processes

One of the most common architectural mistakes when studying a large codebase is assuming that every subsystem is an independently deployed server (a *microservice*). **LLM Orchestrator is not a microservice system.**

It is a **modular monolith**: a single compiled server program whose internal responsibilities are divided cleanly into separate logical components that communicate mostly through direct in-memory calls and a shared persistence layer. Running the platform in production normally requires only **two operating-system processes** (plus optional external helpers):

1. **The Orchestrator Server Process** — one long-running program that handles web requests, WebSocket streams, authentication, workflow execution, background scheduling, crash recovery, event delivery, and (in single-container deployments) serving the compiled web interface files.
2. **The PostgreSQL Database Process** — the separate durable storage server holding tables, transactions, locks, files, and histories (omitted only in volatile development mode).
3. **Optional Companion Processes** — only when explicitly chosen:
   - *A browser running the web interface* (client-side code downloaded from the server or a separate static web server).
   - *The command-line tool* (a short-lived local program used by developers or automation scripts to validate, run locally, or inspect traces).
   - *External worker processes* (separate trusted machines that poll the server over HTTP to claim and execute isolated remote tasks).
   - *Local media helper utilities* (short-lived subprocesses launched temporarily on the server machine for PDF text extraction, optical character recognition, and audio/video processing).
   - *Optional local external tool servers* (launched temporarily as subprocesses when configured for local standard input/output tool integration).

Everything else described below—the execution engine, DAG planner, approval manager, scheduler, event bus, model router, knowledge engine, vault, audit logger, and protocol gateways—lives **inside the single orchestrator server process** as distinct logical components.

---

## 3. Overall Architecture & Architectural Patterns

Seven architectural patterns shape the entire system:

- **Modular Monolith with Layered Boundaries:** Code is organized into clear responsibility layers—transport edge (HTTP and WebSockets), configuration and secrets, orchestration engine, core domain rules, provider adapters, observability, and persistence—so domain logic never depends directly on web protocols or specific databases.
- **Ports and Adapters (Hexagonal Style):** External dependencies sit behind narrow internal contracts. Storage can be backed by either PostgreSQL or an in-memory implementation. Artificial intelligence calls sit behind a unified provider contract supporting multiple cloud and local vendors. Secrets sit behind a vault/environment contract. This keeps business rules independent of vendor specifics.
- **Event-Driven Publish/Subscribe:** Rather than having every execution step directly notify web dashboards, audit loggers, and alert trackers, components publish lifecycle events onto an internal message bus. Independent subscribers react asynchronously without slowing down core execution.
- **Graph / Pipeline Execution (Staged DAG):** Work is modeled as a directed graph without loops, compiled into deterministic parallel stages, and executed wave by wave against frozen snapshots of earlier outputs.
- **Multi-Tenant Shared-Host Runtime Isolation:** Even though everything runs in one operating-system process, the server can host up to 100 completely separate customer *workspaces* simultaneously. Instead of mixing rows inside shared tables with error-prone filter clauses, each workspace receives its own isolated runtime bundle (its own database schema, its own execution engine, its own event bus, its own scheduler, and its own HTTP handler), selected strictly by the incoming web domain name (host header).
- **Command/Query Separation via Projections (lightweight CQRS):** While authoritative execution state lives in normalized run and task tables, frequently read views—such as active queue listings, cumulative model token totals, and commit-ordered event feeds—are maintained as specialized indexed projections so dashboard reads stay fast without locking active executions.
- **Fail-Closed Governance:** Whenever safety cannot be proven—an unknown external side effect, a missing credential, a downgraded privacy route, an unverified webhook signature, a revoked token, or an exceeded budget—the system refuses to proceed automatically and surfaces an explicit error or human review gate instead of guessing.

```mermaid
flowchart TB
    subgraph Process["Single Orchestrator Server Process"]
        HostRouter["Host Router (Routes by Domain Name)"]
        subgraph WS1["Workspace Runtime A (Isolated In-Memory Bundle)"]
            API1["API & Security Edge"]
            Exec1["Orchestration Engine & Background Workers"]
            Bus1["Event Bus & Observability"]
            StoreA["Persistence Adapter"]
        end
        subgraph WS2["Workspace Runtime B (Isolated In-Memory Bundle)"]
            API2["API & Security Edge"]
            Exec2["Orchestration Engine & Background Workers"]
            Bus2["Event Bus & Observability"]
            StoreB["Persistence Adapter"]
        end
    end
    PG[("PostgreSQL Server")]
    HostRouter -->|"app-a.example.com"| API1
    HostRouter -->|"app-b.example.com"| API2
    StoreA -->|"Dedicated Schema A + Owner Lock"| PG
    StoreB -->|"Dedicated Schema B + Owner Lock"| PG
```

---

## 4. Major Logical Subsystems & Component Deep-Dive

Opening the inside of a single workspace runtime reveals **ten major logical subsystems**, arranged from the outer network edge down to durable storage and external adapters.

```mermaid
flowchart TB
    Client["Browsers, CLI, Webhooks, CI, Apps, Remote Workers"] --> Edge["1. Access, Security & Transport Edge"]
    Edge -->|"Validated commands & queries"| Orch["3. Workflow & Goal Orchestration Engine"]
    Edge -->|"Reads & admin writes"| Store["8. Persistence & Projection Layer"]
    Edge -->|"Live stream subscription"| Obs["9. Event Bus & Observability"]
    Boot["2. Startup, Configuration & Multi-Workspace Host"] -.->|"Wires, configures & shuts down"| Edge
    Boot -.-> Orch
    Boot -.-> Store
    Boot -.-> Obs
    Orch -->|"Graph validation & stage plans"| Graph["4. Domain Model, Graph & Compilation Core"]
    Orch -->|"Prompts, budgets, tool loops"| Agent["5. Agent Context, Policy Routing & Decision Subsystem"]
    Orch -->|"Governed side effects, tools, connectors, media"| Cap["6. Capabilities, Connectors & Protocol Bridge"]
    Orch -->|"Secrets & decryption"| Sec["7. Cryptographic Vault & Credential Manager"]
    Agent --> Sec
    Cap --> Sec
    Agent -->|"Unified model & embedding calls"| Prov["10. External Provider Adapter Layer"]
    Cap -->|"Media, HTTP, MCP, A2A, SaaS, mail"| Ext["External World"]
    Prov -->|"HTTPS / local HTTP"| ExtAI["LLM & Embedding APIs"]
    Orch -->|"Transactional state, checkpoints, effects"| Store
    Orch -->|"Lifecycle events"| Obs
    Obs -->|"Audit records & token totals"| Store
    Obs -->|"Real-time push"| Client
```

Below is the exact contract for each of the ten logical components.

---

### 4.1 Access, Security, and Transport Edge
- **What it is:** The front door of each workspace runtime, encompassing HTTP routing, request middleware, session and identity management, role checks, webhook signature verification, static web app delivery, and the live WebSocket hub.
- **Why it exists:** External callers arrive over untrusted networks with very different levels of trust—anonymous health probes, end users holding single-app tokens, external worker machines, continuous-integration jobs, third-party chat webhooks, and authenticated human operators. A single enforced edge prevents internal components from having to re-implement authentication or request parsing.
- **Responsibilities it owns:** Terminating shutdown checks (rejecting new work cleanly during shutdown); logging request metadata; enforcing cross-origin browser rules and body-size limits; verifying operator keys, signed session cookies (with cross-site forgery protection), single sign-on callbacks, scoped CI trigger keys, external worker keys, published-app tokens, and incoming webhook signatures; checking role permissions before executing handlers; serving compiled browser files; maintaining live WebSocket connections; and translating internal errors into safe HTTP status codes without leaking raw secrets.
- **Information it receives:** Incoming HTTP requests, JSON payloads, uploaded binary files, authentication headers/cookies, signed webhooks, and WebSocket upgrade handshakes.
- **Information it produces or changes:** Validated commands forwarded to the orchestration engine; direct reads/writes for configuration records; HTTP JSON, file download, or Prometheus-format text responses; live pushed WebSocket events; and signed login/OAuth cookies.
- **Other components it interacts with:** Orchestration Engine, Persistence Layer, Event Bus & Observability, Cryptographic Vault, and External Provider Layer (for model catalog metadata and connection verification).
- **What would happen if it were removed:** No human browser, command-line tool, webhook, external worker, or published app could communicate with the platform over the network, and there would be no authentication, role isolation, or request validation boundary protecting execution.

---

### 4.2 Startup, Configuration, and Multi-Workspace Host
- **What it is:** The bootstrapping and lifecycle coordinator that reads environment configuration, validates deployment safety rules, constructs one or more isolated workspace runtimes, routes incoming requests by domain name in shared hosting mode, and orchestrates orderly startup and shutdown.
- **Why it exists:** Misconfigured production servers (such as running without a database, with weak keys, or with conflicting workspace IDs) must fail *immediately* before accepting traffic or mutating data. Similarly, multi-workspace hosting needs one neutral traffic switchboard above individual runtimes.
- **Responsibilities it owns:** Reading and validating environment settings and workspace manifests; registering global model adapters (only in single-workspace mode); binding the network listener before activating background recovery; ensuring every workspace completes recovery preparation before *any* queued jobs start; forwarding loopback health checks while aggregating readiness across all workspaces; and sequencing graceful shutdown (canceling requests, stopping schedulers and supervisors, draining HTTP and event buffers, releasing ownership locks, and closing database pools).
- **Information it receives:** Environment variables, optional configuration files, operating-system termination signals, and incoming HTTP host headers (in shared mode).
- **Information it produces or changes:** Active, configured runtime instances; initialized provider registrations; process exit codes; and aggregated readiness responses.
- **Other components it interacts with:** Every other logical subsystem inside the server process during startup and teardown.
- **What would happen if it were removed:** Nothing could assemble the subsystems, validate production invariants, isolate hosted tenants by domain name, or recover and shut down cleanly without leaving half-finished runs or leaked locks.

---

### 4.3 Workflow and Goal Orchestration Engine
- **What it is:** The central brain of the platform, combining the stage-by-stage DAG executor, admission queue, crash recovery coordinator, human approval manager, recurring schedule runner, stuck-run supervisor, side-effect governance ledger, and autonomous goal coordinator.
- **Why it exists:** Multi-step artificial intelligence work outlives individual web requests and faces partial failures, concurrent overlaps, human waiting periods, and irreversible external side effects. Someone must own the full lifecycle from admission to completion.
- **Responsibilities it owns:** Snapshotting workflow definitions, agents, and skills at run admission so later edits cannot mutate active or resumed runs; enforcing per-workflow overlap rules (reject or bounded first-in, first-out queue); claiming run ownership; executing parallel stages against frozen artifact views; evaluating conditional branches, join rules, and bounded iterations; running shared retry/fallback call budgets; pausing for human approvals and re-verifying parameter digests on wake-up; recording side effects before external dispatch and halting on uncertain outcomes; reconciling interrupted runs at startup; dispatching recurring cron/interval schedules safely across daylight-saving changes; monitoring and canceling overdue runs; and decomposing high-level goals into validated waves of specialist subtasks with handoff records.
- **Information it receives:** Admitted run requests, resume requests, goal requests, human approval decisions, effect resolution decisions, cancellation signals, stored schedules, and outputs returned by agents, tools, connectors, and workers.
- **Information it produces or changes:** Run, task, attempt, checkpoint, approval, handoff, and side-effect state transitions; budget reservations and settlements; dispatched work items; and lifecycle events published onto the event bus.
- **Other components it interacts with:** Domain & Graph Core, Agent & Routing Subsystem, Capabilities & Protocol Bridge, Cryptographic Vault, Persistence Layer, and Event Bus & Observability.
- **What would happen if it were removed:** The platform would shrink to a passive database and HTTP wrapper—able to store workflow definitions, but unable to schedule, execute, retry, pause, recover, or coordinate any work.

---

### 4.4 Domain Model, Graph, and Compilation Core
- **What it is:** The pure, dependency-free heart of the business domain defining workflows, tasks, artifacts, checkpoints, cataloged agents and skills, reusable templates, files, memories, tool policies, retry policies, execution options, the DAG validator/planner, and (for the command-line tool) the text workflow parser and compiler.
- **Why it exists:** Keeping core rules free of network code, database drivers, and AI vendor libraries guarantees that validation, cycle detection, stage planning, and checkpoint verification behave identically everywhere—inside the web server, the command-line tool, template validators, and automated tests.
- **Responsibilities it owns:** Enforcing structural invariants (ID patterns, size caps, forbidden inline secret keys, valid schemas, image format/dimension bounds); detecting missing dependencies, self-loops, and cycles via depth-first search; computing deterministic parallel stages using Kahn's topological sort; computing canonical definition hashes for checkpoint compatibility; evaluating branch conditions accurately; and compiling strict YAML or JSON workflow files into internal workflow structures.
- **Information it receives:** Raw workflow definitions, task execution options, template bundles, catalog entries, checkpoint payloads, and runtime outputs.
- **Information it produces or changes:** Validated domain objects, deterministic stage execution plans, checkpoint compatibility verdicts, and structured validation errors.
- **Other components it interacts with:** Consumed by almost every internal subsystem (API edge, orchestration engine, agent layer, persistence layer, command-line tool), while depending on none of them.
- **What would happen if it were removed:** There would be no shared vocabulary of workflows, tasks, graphs, checkpoints, or invariants—every subsystem would invent incompatible rules and risk cycles, corrupt snapshots, or inconsistent validation.

---

### 4.5 Agent Context, Policy Routing, and Decision Subsystem
- **What it is:** The intelligence mediation layer sitting between raw orchestration steps and model providers. It includes the agent prompt assembler, context-window budgeter, prompt-injection fencer, bounded tool-calling loop, policy-based model connection pool, cost estimator, and strict binary/enum decision evaluator (including optional non-generative classifier integration).
- **Why it exists:** Raw language models have finite context windows, inconsistent formatting, variable latency and pricing, outage spikes, privacy sensitivity, and vulnerability to misleading instructions inside external text. This subsystem turns erratic model calls into disciplined, budgeted, privacy-respecting steps.
- **Responsibilities it owns:** Interpolating values from prior tasks using safe unambiguous references; wrapping untrusted inputs, memories, knowledge passages, and artifacts in escaped boundary fences; allocating remaining context-window space fairly across competing context buckets; running bounded tool-calling loops (re-checking credentials on each turn); selecting eligible model connections by privacy ceiling, required capability, cost, latency, rate limits, and 30-second outage cooldowns; tracking per-goal and workspace-wide token/cost reservations; parsing structured outputs; and evaluating strict classification decisions with abstention, multi-reviewer consensus, or external non-generative classifier fallback.
- **Information it receives:** Agent definitions, task inputs, prior artifacts, domain memories, retrieved knowledge passages, inline images, policy constraints, available tool schemas, model connection catalogs, and model responses.
- **Information it produces or changes:** Fenced, budget-fitted provider requests; parsed structured task outputs; token-usage and decision records; connection health updates; and classification verdicts.
- **Other components it interacts with:** Domain Core, Persistence Layer (for memories, knowledge, model connections, and budgets), Capabilities & Protocol Bridge (to execute requested tools), Cryptographic Vault, Event Bus & Observability, and External Provider Layer.
- **What would happen if it were removed:** Tasks could only send raw unfenced text to hardcoded model names with no context-overflow protection, no privacy enforcement, no fallback routing, no tool-calling loop, no spending guardrails, and no structured decision validation.

---

### 4.6 Capabilities, Connectors, and Protocol Bridge
- **What it is:** The broad family of built-in workers and adapters allowing workflows to interact with the real world beyond plain text generation. It covers declarative HTTP tools, external tool-server clients (Model Context Protocol over HTTP, streamable HTTP, SSE, and local subprocess stdio), agent-to-agent delegation, remote leased worker dispatch, Google Workspace connectors (Gmail, Calendar, Docs, Drive, Sheets), raw email (IMAP/SMTP), messaging platforms (Slack, Discord, WhatsApp), social gateway adapters, generic CRM/report aggregation, research collection, webhook automation bridges, versioned file operations, domain memory and hybrid knowledge workers, and document/image/audio/video processing.
- **Why it exists:** An orchestration engine becomes useful only when it can read inputs from real sources, write approved outputs to real destinations, offload specialized jobs to external machines, and process real documents and media safely.
- **Responsibilities it owns:** Validating parameters, destination allowlists, and granted scopes; enforcing optimistic concurrency (such as document revisions or ETags) where supported; isolating local subprocesses for PDF/OCR/video tools (and sanitizing stdio tool environments); applying zip-bomb, magic-byte, and formula-injection guards; narrowing access-control lists on derived knowledge chunks; sanitizing inputs sent to external workers; and surfacing explicit "not applied" versus "uncertain" outcomes back to the side-effect ledger.
- **Information it receives:** Task inputs, resolved credential grants, file handles, remote worker responses, external API replies, and local media binary outputs.
- **Information it produces or changes:** External actions (sent emails/messages, updated sheets/docs, remote tasks), newly stored versioned files, indexed knowledge chunks, updated domain memories, normalized research rows, extracted text/frames/audio, and standardized action receipts.
- **Other components it interacts with:** Orchestration Engine (which invokes workers and governs side effects), Cryptographic Vault, Persistence Layer, External Provider Layer (for image, speech, and embedding operations), and external services/utilities.
- **What would happen if it were removed:** Workflows could perform pure text reasoning in isolation, with no ability to read files, search private documents, send notifications, call tools, delegate to other agents, process PDFs/audio/video, or offload jobs to remote machines.

---

### 4.7 Cryptographic Vault and Credential Manager
- **What it is:** The secret-protection boundary responsible for encrypting, decrypting, scoping, binding, and redacting credentials before they ever reach storage or external adapters.
- **Why it exists:** Workflow definitions, logs, error messages, and database backups must never contain readable API keys or OAuth tokens, and a key intended for one specific workspace, origin, or tool action must never be repurposed for a different one.
- **Responsibilities it owns:** Encrypting and decrypting secret blobs using authenticated encryption bound cryptographically to workspace and record identity; issuing narrowly scoped credential grants (for model generation, tool invocation bound to origin and action revision, connector clients, and connector OAuth tokens); blocking published-app executions from accessing unauthorized connector grants; wrapping provider adapters so secrets are stripped from returned errors and blocked from leaking inside responses; and (in single-workspace mode) reading environment-supplied fallback secrets.
- **Information it receives:** Master workspace encryption keys, plaintext secrets during enrollment, scoped resolution requests specifying intended purpose and origin, and provider responses/errors.
- **Information it produces or changes:** Authenticated encrypted blobs stored in the persistence layer, short-lived in-memory decrypted secrets handed strictly to the authorized caller, and redacted error/response wrappers.
- **Other components it interacts with:** Access & Security Edge (enrollment and deletion), Orchestration Engine, Agent & Routing Subsystem, Capabilities & Protocol Bridge, Persistence Layer, and External Provider Layer.
- **What would happen if it were removed:** External API keys and user OAuth tokens would either be unusable or stored in plaintext with no cross-workspace or cross-action cryptographic isolation and no leak-prevention wrappers.

---

### 4.8 Persistence and Projection Layer
- **What it is:** The storage abstraction layer exposing one unified contract (composed of 21 domain sub-contracts) backed by two interchangeable implementations: a durable **PostgreSQL** store and a volatile **in-memory** store.
- **Why it exists:** Separating domain and execution code from SQL queries allows fast, self-contained local runs and tests while giving production deployments strict ACID transactions, schema isolation, advisory-lock fencing, indexed keyset pagination, and atomic run admissions.
- **Responsibilities it owns:** Binding each PostgreSQL schema permanently to one workspace identifier; running numbered schema migrations with strict timeouts; holding the session-level execution-owner lock and validating owner epochs on fenced writes; committing multi-table updates atomically (task completion + artifact, event commit-ordering + token totals, run admission + trigger/schedule/app/voice checks); enforcing concurrent budget locks and `skip locked` worker claiming; storing versioned binary files and encrypted credential blobs; executing provenance/access-control verification and hybrid keyword/vector scoring for knowledge search; and maintaining specialized indexes for fast queue, workflow, trace, and event cursor paging.
- **Information it receives:** State updates, snapshots, binary files, encrypted blobs, query filters, pagination cursors, and optimistic concurrency versions.
- **Information it produces or changes:** Persisted database rows (or in-memory maps), committed sequence numbers, filtered/paginated read projections, ownership conflict errors, and authoritative run/task/effect/budget records.
- **Other components it interacts with:** Called by the API Edge, Orchestration Engine, Agent Subsystem, Capabilities Bridge, Vault, and Audit Logger. Talks exclusively to PostgreSQL (when configured).
- **What would happen if it were removed:** The system could not remember workflows, active runs, checkpoints, approvals, budgets, files, knowledge, templates, credentials, or audit history—neither across restarts nor across requests.

---

### 4.9 Event Bus and Observability Subsystem
- **What it is:** The internal asynchronous notification backbone paired with audit logging, redaction, usage/cost analytics, alert tracking, custom trace-span recording, and in-memory metrics collection.
- **Why it exists:** Execution steps should emit facts once without tightly coupling themselves to every consumer that cares—browser dashboards, audit records, alert detectors, or command-line output—and operators need safe, redacted visibility into failures, latency, and spend.
- **Responsibilities it owns:** Fanning out 24 defined lifecycle event types across bounded queues (non-blocking, with panic isolation and dropped-delivery counters); scrubbing sensitive keys and secret patterns from payloads and previews; emitting structured audit records (persisting non-run events while run-scoped events persist transactionally); tracking six operational alert conditions in memory; computing per-run duration, latency percentiles (median and p95), and estimated USD costs from pricing tables; recording bounded in-memory execution spans; and exposing aggregate counts for JSON and Prometheus export.
- **Information it receives:** Lifecycle events emitted by the engine, agents, and API; pricing tables; and recorded execution traces.
- **Information it produces or changes:** Redacted structured log entries on standard output, persisted audit events, real-time events forwarded to WebSocket clients, active alert snapshots, trace span trees, and usage/cost summaries.
- **Other components it interacts with:** Orchestration Engine and Agents (producers), API Edge / WebSocket hub (consumers and metric exporters), Persistence Layer (audit storage and token aggregates), and external log collectors / Prometheus scrapers (indirectly).
- **What would happen if it were removed:** Dashboards would lose live updates, operators would have no redacted audit trail, cost or latency analytics, dropped-event counts, or operational alerts, and execution would become a silent black box.

---

### 4.10 External Provider Adapter Layer
- **What it is:** The vendor-translation boundary converting internal unified generation, model-listing, media, and embedding requests into the exact HTTP payloads and headers expected by OpenAI, Anthropic, Google Gemini, Groq, OpenAI-compatible local/Ollama servers, OpenRouter, and embedding endpoints.
- **Why it exists:** Every AI vendor uses slightly different endpoint URLs, authentication headers, message formats, image encodings, and error responses. Concentrating those quirks in one layer shields the rest of the system from vendor lock-in.
- **Responsibilities it owns:** Translating unified requests/messages/images/tools into vendor wire formats and normalizing responses back; classifying vendor failures into retryable (throttled, transient) versus non-retryable (configuration, response, canceled) categories while honoring retry-after headers and stripping raw error bodies; caching discovered model lists with background refresh and short timeouts; restricting local-only adapters to loopback/private hosts with redirects blocked; and redacting secrets/personal identifiers before non-local embedding requests.
- **Information it receives:** Normalized generation, image, audio, embedding, or model-list requests plus decrypted API keys and endpoint settings.
- **Information it produces or changes:** Normalized text/tool-call/media/vector responses with token usage counts, cached model catalogs, and typed failure classifications.
- **Other components it interacts with:** Called by the Agent & Routing Subsystem, Capabilities Bridge (audio/image/embeddings), Cryptographic Vault (redacted wrappers), and API Edge (catalog inspection/verification). Talks directly over HTTP/HTTPS to external AI providers.
- **What would happen if it were removed:** The platform could still manage workflow graphs and non-AI connectors, but could not generate text, classify with language models, generate images, transcribe/synthesize speech, or compute embeddings.

---

## 5. How Data Enters, Moves Through, and Leaves the System

Tracing a single piece of information end-to-end clarifies how the boundaries collaborate without leaking responsibilities:

```mermaid
flowchart LR
    subgraph In["Entry Points"]
        I1["REST API / Builder UI / CLI"]
        I2["Signed Webhooks (Slack, Discord, WhatsApp, Voice, Triggers)"]
        I3["Clock Schedules (Cron / Interval)"]
        I4["Published App Form / Chat"]
        I5["External MCP / A2A Calls"]
    end

    subgraph Core["Processing Pipeline inside Server"]
        G["1. Validate Auth, Role, Body Limit & Signature"]
        A["2. Snapshot Definition & Admit Durable Run"]
        E["3. Plan Parallel Stages & Freeze Artifact Views"]
        X["4. Gate Approvals, Fence Untrusted Context & Budget Tokens"]
        W["5. Execute Agent / Tool / Connector / Media / Remote Worker"]
        P["6. Commit Output, Artifact, Effect Receipt & Checkpoint"]
    end

    subgraph Out["Exit Points"]
        O1["Live WebSocket Stream + Cursor Event Feed"]
        O2["REST Responses, Traces, Cost Reports & Prometheus Export"]
        O3["File / Artifact Downloads (Sandboxed Headers)"]
        O4["Outbound Calls (AI APIs, Mail, Chat, Docs, Webhooks, A2A)"]
        O5["Durable PostgreSQL Rows"]
    end

    I1 & I2 & I3 & I4 & I5 --> G --> A --> E --> X --> W --> P
    P -->|"Next stage"| E
    P --> O5
    P -->|"Lifecycle events"| O1
    P --> O2 & O3
    W --> O4
```

Every major category of data obeys a strict lifecycle rule:
- **Workflow definitions and templates** enter via builder UI, REST API, or CLI, are validated structurally, and remain mutable drafts until snapshotted into an immutable run (or published into a pinned template release for apps).
- **Secrets** enter only through owner-authenticated enrollment or environment variables, are immediately encrypted inside the vault with workspace+record binding, are decrypted only in memory at the exact instant of an authorized outbound call, and are scrubbed before entering logs, previews, or error messages.
- **Untrusted external content** (uploaded files, scraped web pages, emails, memories, knowledge passages, run inputs) is validated for size/format/provenance, fenced inside escaped boundary markers before entering language-model prompts, and narrowed so derived summaries never widen original access permissions.
- **Run outputs and side-effect receipts** are committed atomically to persistence before advancing to dependent stages or pushing completion events to browsers.

---

## 6. How Components Communicate

The architecture intentionally mixes **six distinct communication styles**, choosing each one to match reliability and latency needs:

| Channel | Between Whom | Mechanism & Guarantee |
|---|---|---|
| **Direct in-memory calls** | Internal subsystems inside one workspace runtime | Fast, synchronous function calls guarded by typed errors and locks where state is shared. |
| **Transactional persistence** | Engine / API / Audit ↔ Persistence Layer ↔ PostgreSQL | Atomic, isolated database transactions with row locks, advisory locks, and owner-epoch fencing—the source of truth for durability. |
| **Internal async event bus** | Engine / Agents → Observability, Audit & WebSocket Hub | Non-blocking publish onto bounded memory queues (`1,000` bus, `256` per buffered listener). Drops rather than stalling execution; live gaps recovered via cursor polling. |
| **Browser HTTP & WebSocket** | Web SPA ↔ Access & Security Edge | Request/response REST JSON for commands and queries (`202 Accepted` for async starts); persistent WebSocket for live push (slow clients disconnected cleanly). |
| **Polling loops inside process** | Scheduler (`15s`), Supervisor (`30s`), Remote Worker wait (`25ms`), UI fallbacks | Periodic checks turning time-based triggers, overdue timeouts, or leased remote job completions into state transitions. |
| **External wire protocols** | Adapters / Bridge ↔ AI APIs, SaaS, Tool Servers, Workers | HTTPS REST, JSON-RPC 2.0 (HTTP, streamable HTTP, SSE, or local stdio), A2A `0.2.0`, raw TCP/TLS IMAP & SMTP, and signed webhooks. |

---

## 7. Startup, Operational Readiness, and Shutdown Lifecycle

The server follows a careful **fail-fast, two-phase activation** sequence so traffic never hits a half-initialized workspace and two overlapping processes never fight over the same database schema:

```mermaid
flowchart TD
    S1["1. Load & validate environment config and workspace manifest"] --> S2["2. Configure structured JSON logging"]
    S2 --> S3["3. Bind TCP network listener early (fail fast if port unavailable)"]
    S3 --> S4["4. Register global AI providers (single-workspace mode only)"]
    S4 --> S5["5. For each workspace: open store, run migrations & bind schema ID"]
    S5 --> S6["6. Acquire PostgreSQL advisory lock & increment owner epoch"]
    S6 --> S7["7. Reconcile state: prune expired files/voice, mark old RUNNING runs INTERRUPTED"]
    S7 --> S8["8. Wire event bus, engine, middleware, vault, SSO, API routes, scheduler & supervisor"]
    S8 --> S9["9. Phase-1 recovery: prepare all queued runs across every workspace"]
    S9 --> S10["10. Phase-2 activate: launch recovered runs, start schedulers & supervisors"]
    S10 --> S11["11. Begin serving HTTP/WS traffic (readiness probe turns healthy)"]
```

Two subtleties make this sequence resilient:
- **Reconciliation before accepting work:** Any run left marked *running* from a crashed prior process is marked *interrupted* (never silently re-executed, because it might contain non-idempotent side effects). Pending approvals from that crashed process expire. Eligible *queued* ordinary workflows resume automatically after activation, whereas queued autonomous goals and unowned app runs are safely marked interrupted for explicit operator review.
- **Two-phase activation in shared hosting:** If Workspace B fails validation during startup, Workspace A has **not** yet launched any queued jobs or background schedulers—preventing partial activation.
- **Orderly shutdown:** On termination signal, the server immediately marks itself shutting down (new requests receive `503`, in-flight request contexts cancel, WebSockets close), stops supervisors and schedulers, drains active HTTP requests with a 30-second budget, drains buffered audit event delivery, releases the advisory ownership lock, and closes database connections.

---

## 8. Deployment Topologies & Runtime Infrastructure

Depending on environment needs, the same codebase supports four concrete deployment shapes:

### 8.1 Single-Container All-in-One Production (Embedded UI)
A multi-stage container build compiles the Go backend binary, compiles the React web interface into static files, and packages both inside a minimal non-root Alpine Linux container alongside the required media utilities (`poppler-utils`, `tesseract-ocr` with English data, `ffmpeg`/`ffprobe`, and `font-dejavu`) and migration scripts. The Go server runs on port `8080`, serves both `/api/v1/*` and the static interface files, connects to a PostgreSQL 16/17 container (optionally hardened with a read-only root filesystem, `/tmp` temporary filesystem, and `no-new-privileges`), and exposes `/api/v1/ready` for container health checks.

```mermaid
flowchart LR
    Internet["HTTPS Reverse Proxy / Load Balancer (TLS, HSTS, Rate Limit)"] --> App["Orchestrator Container (Non-Root, Port 8080)\nGo Server + Built UI + Media Binaries"]
    App --> DB[("PostgreSQL 16/17 Container\n(Dedicated Volume; Optional pgvector Image)")]
    App --> External["External AI APIs, OAuth SaaS, Mail, Webhooks"]
```

### 8.2 Split Web Proxy + Backend Containers
An optional separate UI container runs Nginx (`port 80`), serving the static React build with security headers (`nosniff`, `X-Frame-Options: DENY`, `Referrer-Policy`) and forwarding `/api/*` (including HTTP/1.1 WebSocket upgrades and a `300s` read timeout) to the backend container. Its default upload body cap (`9m`) aligns with the backend's default `8 MiB` file limit and must be raised together if operators increase the file limit.

### 8.3 Local Developer Mode
Developers run the backend bound to loopback (`127.0.0.1:8080`, often with in-memory storage when no database URL is set) alongside the Vite development server, which proxies `/api` and WebSocket traffic transparently back to port `8080` so cookies and cross-origin rules match production same-origin behavior.

### 8.4 Headless CLI & Distributed External Workers
- The **command-line binary** runs entirely on a developer workstation or CI runner: either executing a workflow locally in memory with interactive approval prompts, linting/scaffolding offline, managing template bundles, or reading traces/replays from a remote server.
- **External workers** run as separate processes on separate machines or sandboxes, authenticated by worker-only keys. They initiate outbound polling calls to the server to claim leased assignments and return bounded results—meaning the server never needs direct shell/network access into those remote machines.

**Important scaling boundary:** Because execution ownership is locked to one process per PostgreSQL schema (and approvals/schedulers hold active wait state in memory), vertical scaling (bigger machine) or **multi-workspace sharding** (different schemas per tenant) works today, whereas running *two active executor replicas against the same single workspace schema* is intentionally blocked by the ownership lock.

---

## 9. How to Reconstruct the Architecture Diagram from Memory

Follow these five steps with a blank sheet of paper to reproduce the entire architecture without looking anything up:

1. **Draw the Outer Box and Actors (1 minute):** One big box in the center ("Orchestrator Server"). Put *People* and *Automated Callers* on the left; put *AI Providers*, *External Tools/Connectors/Workers*, and *PostgreSQL* on the right.
2. **Split the Server into Processes vs. Workspaces (1 minute):** Mark that everything inside the big box is **one process**. Draw a *Host Router* at the top left, and draw 1–N identical *Workspace Runtimes* inside—each owning its own isolated database schema.
3. **Draw the 4 Horizontal Layers inside one Workspace (2 minutes):**
   - Top edge: **Access & Security Edge** (HTTP/REST, Auth/RBAC/CSRF/SSO, Webhooks, WebSocket Hub, Static UI).
   - Middle control: **Orchestration Engine** (Admit/Queue, Stage Executor, Approvals, Side-Effect Ledger, Scheduler, Supervisor, Goal Coordinator).
   - Middle intelligence & actions: split into three side-by-side boxes — **Domain & Graph Core**, **Agent/Routing/Decisions**, and **Capabilities/Connectors/Media/Protocols** — backed by a small side box for the **Cryptographic Vault**.
   - Bottom backbone: **Persistence Layer** (dual PostgreSQL/Memory contract) alongside **Event Bus & Observability** (async bus → audit, alerts, traces, Prometheus export, WebSocket push).
4. **Add the Adapter Strip to the Right (1 minute):** Connect *Agent/Routing* through the **Provider Adapter Layer** to AI/embedding APIs, and *Capabilities* outward to SaaS/Mail/MCP/A2A/Media binaries/Remote Workers.
5. **Draw the Two Core Arrows (1 minute):** Trace one solid line downward (*Request → Auth → Snapshot/Admit → Plan Stages → Budget/Fence/Approve → Call Provider/Tool → Atomic Commit*) and one dashed feedback line upward (*Commit/Lifecycle → Event Bus → Audit Log + Live WebSocket → Browser*).

---

## 10. Architecture Self-Check Checklist

Before moving to the next phase, verify that you can clearly answer each question without consulting the repo:

- [ ] Is this system a set of microservices or a modular monolith, and how many processes run in a standard production deployment?
- [ ] How does one server process safely host multiple customer workspaces without leaking data between them?
- [ ] Why does the server bind its network port before activating recovery, and why does it reconcile run state in two phases across workspaces?
- [ ] What happens to a previously `RUNNING` run versus a previously `QUEUED` ordinary run versus a `QUEUED` goal run when the server restarts?
- [ ] Why is the Persistence Layer placed behind a single contract with two implementations, and what major capability differs between them (durability, fencing, minor parity gaps)?
- [ ] Why are live WebSocket streams treated as best-effort push channels paired with cursor-based HTTP recovery rather than guaranteed delivery?
- [ ] Where does the Cryptographic Vault sit in the request path, and how does it prevent cross-workspace or cross-action secret reuse?
- [ ] How do the Orchestration Engine, Agent Context Subsystem, and External Provider Adapters divide responsibility when calling an AI model?
- [ ] Why can external workers run on separate machines safely without giving the central server inbound access to them?
- [ ] What prevents running two active orchestrator replicas against the exact same PostgreSQL workspace schema today?
- [ ] What are the two UI deployment options (embedded single container vs. Nginx proxy), and what body-size setting must stay synchronized when `MAX_FILE_BYTES` increases?

---

## 11. Verification Reference (Source-to-Concept Map)

For independent verification against commit `2013642`:

| Architectural Concept | Repository Verification Paths |
|---|---|
| Process entry, listener binding, timeouts, graceful shutdown | `cmd/server/main.go`, `cmd/server/workspaces.go`, `cmd/server/runtime.go` |
| Shared-host domain routing & two-phase activation | `cmd/server/workspaces.go:56-123` |
| CLI entry point & subcommands | `cmd/orch/main.go`, `cmd/orch/commands.go`, `cmd/orch/templates.go` |
| Middleware chain (shutdown → logging → CORS → auth → body limit) & static UI | `internal/api/server.go:313-342`, `internal/api/session.go:24-130` |
| Live WebSocket hub (23 events, 256 buffer, disconnect on overflow) | `internal/api/websocket.go:14-140` |
| Event bus (24 `EventType` constants, 1000/256 bounded queues) | `internal/events/types.go`, `internal/events/bus.go` |
| Core domain, DAG validation, Kahn planner, DSL compiler | `internal/core/`, `internal/dag/`, `internal/dsl/dsl.go` |
| Agent prompt fencing, context budget, bounded tool loop | `internal/agents/agents.go`, `internal/agents/request.go` |
| Execution engine, admission queues, scheduler, supervisor, approvals, side-effect ledger, coordinator, planner | `internal/executor/{executor,graph_options,admission,runs,scheduler,recover,approval,actions,coordinator,planner}.go` |
| Model routing pool, decisions, non-generative backend | `internal/executor/{model_policy,decisions,decision_backend,goal_budget,telemetry}.go` |
| MCP server/client, A2A, remote workers, connectors, media/docs/video | `internal/api/{mcp,mcp_servers,a2a,workers}.go`, `internal/executor/{interop,mcp_client,remote_worker,tools,gmail,google_*,mail,slack,discord,whatsapp,social,business,automation,research,knowledge,memory,files,audio,media,media_process,documents,video}.go` |
| AES-256-GCM vault with AAD & redacted provider wrappers | `internal/secrets/vault.go`, `internal/secrets/manager.go` |
| Composite Store (21 sub-interfaces), fencing, advisory locks, migrations `000001`–`000045` | `internal/store/store.go`, `internal/store/owner.go`, `internal/store/postgres_runs.go`, `migrations/*.up.sql` |
| Observability, redaction, analytics, alerts, Prometheus text export | `internal/observer/*.go`, `internal/api/telemetry.go:93-138` |
| Provider adapters, error classification, embedding provider | `internal/providers/{provider,types,errors,registry,embeddings}.go`, `internal/providers/{openai,anthropic,gemini,groq}/`, `internal/config/providers.go` |
| Deployment images, Compose, Nginx proxy & CI matrix | `Dockerfile`, `docker-compose.yaml.example`, `ui/Dockerfile`, `ui/nginx.conf`, `ui/vite.config.ts`, `.github/workflows/ci.yml` |
