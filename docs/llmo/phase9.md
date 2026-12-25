# Phase 9 — Complete Diagram-Based Architecture Atlas

> **How to Use This Guide:** Every diagram below is self-contained and represents the **implemented** system (commit `2013642`), using conceptual component names rather than files, classes, or functions. Where a future architectural change is shown for contrast, it is explicitly labeled *Proposed Future*. All Mermaid syntax uses plain quoted labels so every diagram renders cleanly in standard Markdown viewers.

---

## Diagram Index

1. System Context (Level 0)
2. Simplified Process & Workspace Architecture (Level 1)
3. Detailed Internal Component Architecture (Level 2)
4. Sequence A — Asynchronous Multi-Stage Workflow Execution
5. Sequence B — Human Approval & Uncertain Side-Effect Handling
6. Data-Flow & Secret Lifecycle
7. Entity Relationship Diagrams (Core Execution & Enterprise Platform)
8. State Machines (Execution Run, Task, Side-Effect, Worker Assignment)
9. Concurrency, Backpressure & Asynchronous Boundaries
10. Network Communication & Wire Protocols
11. Failure Classification, Retries & Crash Recovery
12. Deployment & Infrastructure Topologies *(Current + Proposed Future)*
13. Algorithm Visualizations (Kahn Wave Layering & Hybrid Retrieval Scoring)
14. Security Boundaries & Trust Zones *(including verified gaps)*

---

## Diagram 1 — System Context (Level 0)

- **Represents:** The entire platform as a single black box interacting with people, automated callers, AI providers, external tools, and durable storage.
- **When useful:** Opening a design review, onboarding a new stakeholder, or starting a system-design interview with the big picture.

```mermaid
flowchart LR
    People["People (Builders, Operators, Approvers, Owners, App Users)"] -->|"Workflows, goals, approvals, app inputs"| Platform["LLM Orchestrator Platform"]
    Auto["Automated Callers (CI Pipelines, Webhooks, Other Agents, Clocks)"] -->|"Trigger events, start commands, delegated tasks"| Platform
    Platform -->|"Live status, traces, costs, previews, app answers"| People
    Platform -->|"Receipts, statuses, delegated replies"| Auto
    Platform <-->|"Prompts, images, audio, tool calls, embeddings"| AI["AI Model & Classifier Providers (Cloud or Local)"]
    Platform <-->|"Mail, chat, docs, sheets, web reads, MCP, A2A"| Tools["External Tools, SaaS & Remote Workers"]
    Platform <-->|"Runs, checkpoints, files, secrets, knowledge"| DB[("PostgreSQL Database (Optional in Dev)")]
```

- **Elements & Responsibilities:** *People* author, supervise, approve, administer, and consume published apps; *Automated Callers* trigger work without browsers; *AI Providers* supply generative, multimodal, classification, and embedding intelligence; *External Tools* execute real-world actions and sandboxed jobs; *PostgreSQL* persists durable state.
- **Connections:** Solid one-way arrows show commands or visible outputs; bidirectional arrows show request/reply exchanges with external dependencies.
- **Step-by-step:** Work enters on the left → orchestrates intelligence and tools on the right → persists truth in PostgreSQL → streams status and results back left.
- **Blank-sheet reconstruction:** Draw one center box. Put *People* and *Automation* on the left, *AI*, *Tools/Workers*, and *Database* on the right. Add input arrows from the left and two-way arrows to the right.
- **Spoken interview script:** *"LLM Orchestrator sits between human operators, end users, and automated triggers on one side, and multiple AI providers, external tools, and durable storage on the other. It turns multi-step AI jobs into safe, recoverable, governed pipelines."*

---

## Diagram 2 — Simplified Process & Workspace Architecture (Level 1)

- **Represents:** Actual operating-system processes and multi-workspace isolation (clarifying this is a **modular monolith**, not microservices).
- **When useful:** Explaining runtime footprint, operational simplicity, and how multi-tenancy works inside one binary.

```mermaid
flowchart TB
    Browser["Web Browser (React SPA)"] -->|"HTTPS JSON & WebSocket"| Proc
    CLI["Command-Line Tool (Short-Lived)"] -->|"HTTP JSON"| Proc
    Worker["External Worker Machine (Optional)"] -->|"Outbound HTTP Polling"| Proc

    subgraph Proc["Single Orchestrator Server Process"]
        Router["Domain Host Router"]
        subgraph WSA["Workspace Runtime A"]
            A["API + Engine + Event Bus + Storage Adapter"]
        end
        subgraph WSB["Workspace Runtime B"]
            B["API + Engine + Event Bus + Storage Adapter"]
        end
        Router -->|"tenant-a host"| A
        Router -->|"tenant-b host"| B
    end

    A -->|"Pinned Schema A + Owner Lock"| PG[("PostgreSQL Server")]
    B -->|"Pinned Schema B + Owner Lock"| PG
```

- **Elements:** One long-running server process hosts 1 to 100 isolated workspace runtimes behind a domain host router. External workers, CLI runs, and browsers are separate processes. *(Simplification: inside each workspace, internal subsystems are collapsed into one box and expanded in Diagram 3.)*
- **Connections:** Browser and CLI push requests inward; external workers **pull** work outward-to-inward; each workspace connects strictly to its own pinned database schema.
- **Step-by-step:** Incoming request arrives → host router matches exact domain name → dispatches exclusively to that tenant's isolated runtime → reads/writes only that tenant's schema.
- **Blank-sheet reconstruction:** Draw two big boxes (*Server Process*, *PostgreSQL*). Put a router bar at the top of the server, two vertical tenant boxes inside, and draw separate schema lines straight down to PostgreSQL. Add browser, CLI, and pulling worker outside.
- **Spoken interview script:** *"In production there are normally just two server processes: one modular-monolith Go binary and PostgreSQL. Even in shared hosting mode, each customer workspace runs as an isolated runtime bundle mapped by hostname to its own dedicated PostgreSQL schema."*

---

## Diagram 3 — Detailed Internal Component Architecture (Level 2)

- **Represents:** All ten logical subsystems inside **one** workspace runtime and how they depend on one another.
- **When useful:** Deep architectural walkthroughs, planning where a new feature belongs, or reasoning about change impact.

```mermaid
flowchart TB
    Client["Callers (Browser, CLI, Webhooks, CI, Apps, Workers)"] --> Edge["Access, Security & Transport Edge"]
    Boot["Startup, Config & Host Lifecycle"] -.->|"Assembles, validates & drains"| Edge
    Boot -.-> Orch
    Boot -.-> Store
    Boot -.-> Obs
    Edge -->|"Commands"| Orch["Workflow & Goal Orchestration Engine"]
    Edge -->|"CRUD & queries"| Store["Persistence & Projection Layer"]
    Edge -->|"Live push"| Obs["Event Bus & Observability"]
    Orch -->|"Validation & stages"| Graph["Domain, Graph & Compiler Core"]
    Orch -->|"Prompts, budgets, routing"| Agent["Agent Context, Routing & Decisions"]
    Orch -->|"Tools, connectors, media, RAG"| Cap["Capabilities & Protocol Bridge"]
    Orch -->|"Secrets"| Vault["Cryptographic Vault"]
    Agent --> Vault
    Cap --> Vault
    Agent -->|"Unified requests"| Prov["External Provider Adapters"]
    Cap -->|"Media, embeddings"| Prov
    Cap -->|"HTTP, MCP, A2A, SaaS, mail"| Ext["External World"]
    Prov -->|"HTTPS / local HTTP"| ExtAI["AI & Embedding APIs"]
    Orch -->|"Atomic state & checkpoints"| Store
    Orch -->|"Lifecycle events"| Obs
    Obs -->|"Audit & token totals"| Store
    Obs -->|"WebSocket events"| Client
```

- **Elements:** *Boot* wires and shuts down everything; *Edge* authenticates and routes; *Orchestration Engine* owns runs, stages, approvals, side effects, schedules, supervisor, and goal coordination; *Domain Core* holds pure graph/checkpoint rules; *Agent Subsystem* handles fencing, budgets, tool loops, routing, and decisions; *Capabilities Bridge* handles connectors, MCP/A2A, files, knowledge, and media; *Vault* encrypts/scopes secrets; *Persistence* abstracts PostgreSQL vs. memory; *Event Bus & Observability* fans out logs/alerts/traces/WS; *Provider Adapters* translate vendor APIs.
- **Connections:** Solid arrows are runtime calls/data; dashed arrows from *Boot* represent lifecycle orchestration.
- **Step-by-step:** Commands cross *Edge* → *Orchestration* consults *Graph* → executes steps through *Agent* or *Capabilities* (pulling secrets from *Vault*, talking outward through *Providers* or *Bridge*) → commits to *Persistence* → publishes facts to *Event Bus* → updates dashboards and audit records.
- **Blank-sheet reconstruction:** Arrange four layers top-to-bottom: Edge → Orchestration → three sibling boxes (Graph Core, Agent/Routing, Capabilities) plus Vault beside them → Persistence and Event/Observability at the bottom. Add Provider Adapters to the right.
- **Spoken interview script:** *"Inside each workspace runtime, responsibilities split cleanly: the edge handles auth and transport, the orchestration engine owns lifecycle and governance, pure domain rules stay dependency-free, specialized subsystems handle prompting, routing, tools, and secrets, and everything commits through one storage contract before emitting live events."*

---

## Diagram 4 — End-to-End Sequence A: Workflow Execution

- **Represents:** Synchronous admission followed by asynchronous parallel stage execution, checkpointing, and live delivery.
- **When useful:** Explaining why execution returns `202 Accepted` and how idempotency, frozen views, and checkpoints interact.

```mermaid
sequenceDiagram
    participant C as Operator / CI
    participant E as Request Edge
    participant A as Admission Controller
    participant DB as Database
    participant X as Stage Executor
    participant R as Agent & Model Router
    participant AI as AI Provider
    participant B as Event Bus / WS

    C->>E: Execute workflow (Idempotency-Key)
    E->>E: Auth, RBAC, body check
    E->>A: Prepare run
    A->>DB: Snapshot graph, agents, skills (QUEUED)
    DB-->>A: runId (or existing ID if duplicate key)
    A-->>E: runId
    E-->>C: 202 Accepted (runId, Location)
    A->>X: Acquire slot (reject or FIFO queue)
    X->>DB: Claim RUNNING + check run quota
    X->>B: WORKFLOW_STARTED
    loop Each Kahn Stage
        X->>X: Freeze artifact view
        X->>R: Ready task (fenced context + budget reserve)
        R->>AI: Generate (shared retry/fallback budget)
        AI-->>R: Output + token usage
        R->>DB: Settle token & cost reservation
        X->>DB: Atomic commit (task + artifact)
        X->>DB: Save v2 stage checkpoint
        X->>B: TASK_COMPLETED + STAGE_COMPLETED
    end
    X->>DB: FinishRun (COMPLETED)
    X->>B: WORKFLOW_COMPLETED
    B-->>C: Live WS updates
```

- **Step-by-step:** Caller receives `202` as soon as the immutable `QUEUED` snapshot persists. Background execution acquires its workflow slot, checks quota, runs each stage against a frozen artifact snapshot, settles budgets, commits task+artifact atomically, checkpoints each stage, and notifies observers.
- **Blank-sheet reconstruction:** Put 8 lifelines left-to-right (Caller, Edge, Admission, DB, Executor, Router, AI, Bus). Draw a fast return at `202 Accepted`, then one `loop` box covering freeze → reserve → call → settle → commit → checkpoint → emit.
- **Spoken interview script:** *"Execution is split at the `202 Accepted` line: admission persists an immutable snapshot and deduplicates by idempotency key synchronously, then the stage executor runs Kahn layers asynchronously with frozen artifact views and atomic per-task commits."*

---

## Diagram 5 — End-to-End Sequence B: Human Approval & Uncertain Side Effect

- **Represents:** Parameter-digest-verified human approval combined with the idempotency ledger guarding an irreversible external write.
- **When useful:** Explaining how the platform prevents both tampering (*TOCTOU*) and duplicate real-world side effects.

```mermaid
sequenceDiagram
    participant X as Stage Executor
    participant L as Side-Effect Ledger
    participant M as Approval Manager
    participant DB as Database
    participant H as Human Approver
    participant S as External Service (e.g. Slack)

    X->>L: Compute SHA-256 digest & redacted preview
    X->>M: Persist PENDING approval
    M->>DB: Save approval record
    Note over X: Releases worker concurrency permit while waiting
    H->>M: Inspect preview & Approve (approvalId)
    M->>DB: Verify ID, expiry & digest match
    M-->>X: Wake waiter
    X->>L: Begin effect (PENDING, act-sha256)
    L->>DB: Insert effect row
    X->>S: Dispatch external request
    alt Confirmed success
        S-->>X: 200 OK receipt
        X->>L: Mark SUCCEEDED
    else Timeout AFTER sending bytes
        S--xX: Network drop
        X->>L: Mark UNCERTAIN (halt stage, NO auto-retry)
        H->>L: Verify externally & resolve (applied / not_applied)
        L->>DB: Record RESOLVED decision
    end
```

- **Blank-sheet reconstruction:** Center the *Executor*, *Ledger*, *Approval Manager*, and *DB*; put *Human* and *External Service* on the right. Show two gates: approval digest verification *before* dispatch, and `PENDING -> UNCERTAIN -> RESOLVED` *around* dispatch.
- **Spoken interview script:** *"Before any sensitive external call runs, the engine freezes a digest and preview, releases its worker permit while waiting for human approval, re-verifies the digest on wake-up, logs a pending effect row, and halts in `UNCERTAIN` rather than blindly retrying a timeout."*

---

## Diagram 6 — Data-Flow & Secret Lifecycle

- **Represents:** How authoring drafts, untrusted inputs, secrets, and run outputs move through transformation stages to storage and exits.
- **When useful:** Tracing data provenance, privacy guarantees, and where redaction/encryption happen.

```mermaid
flowchart LR
    subgraph Entry["Inbound Data"]
        D1["Workflow Drafts & Templates"]
        D2["Untrusted Inputs (Files, Web, Email, Webhook, Corpus)"]
        D3["Plaintext Secrets (Enrollment / Env)"]
    end

    subgraph Transform["Core Processing"]
        V["Validate Schemas, Size & Magic Bytes"]
        Enc["Encrypt with AES-256-GCM + Workspace/ID AAD"]
        Snap["Snapshot Immutable Run / Pinned App Release"]
        Fence["Escape & Fence + Narrow ACLs + Redact PII"]
        Exec["Execute AI / Tools / Media"]
        Scrub["Redact Previews, Errors & Audit Logs"]
    end

    subgraph Exit["Resting & Outbound"]
        R1[("Durable DB Rows & Binary Blobs")]
        R2["API / App Filtered Outputs & Sandboxed Files"]
        R3["Outbound AI / SaaS Calls (Decrypted In-Memory Only)"]
    end

    D1 --> V --> Snap --> R1
    D2 --> V --> Fence --> Exec --> Scrub --> R1
    D3 --> Enc --> R1
    R1 -->|"Just-in-time decrypt"| Exec
    Exec --> R2
    Exec --> R3
```

- **Key invariant:** Plaintext secrets never sit in run snapshots, workflow definitions, logs, or databases; untrusted data always crosses validation and fencing before entering prompts; published app outputs are filtered through allowlists.
- **Blank-sheet reconstruction:** Three columns (*Inbound*, *Processing*, *Resting/Outbound*) with three horizontal lanes: *Definitions*, *Untrusted Content*, and *Secrets*.
- **Spoken interview script:** *"Three data classes follow strict lanes: drafts snapshot into immutable runs, untrusted content passes validation, ACL narrowing, and fencing, and secrets are encrypted at rest and decrypted solely inside memory for the exact scoped outbound call."*

---

## Diagram 7 — Entity Relationship Diagrams

### 7A. Core Execution & Governance ERD

```mermaid
erDiagram
    WORKFLOW ||--o{ TASK : "defines"
    WORKFLOW ||--o{ EXECUTION_RUN : "spawns"
    EXECUTION_RUN ||--o| EXECUTION_RUN : "resumes from"
    EXECUTION_RUN ||--o{ RUN_TASK : "snapshots"
    RUN_TASK ||--o{ TASK_ATTEMPT : "retries"
    RUN_TASK ||--o{ ARTIFACT : "emits"
    EXECUTION_RUN ||--o{ CHECKPOINT : "records stage"
    EXECUTION_RUN ||--o{ APPROVAL : "gates"
    EXECUTION_RUN ||--o{ ACTION_EFFECT : "tracks side effect"
    EXECUTION_RUN ||--o{ USAGE_RESERVATION : "reserves budget"
    EXECUTION_RUN ||--o{ HANDOFF : "delegates goal"
    EXECUTION_RUN ||--o{ EVENT_LOG : "audits"
    EXTERNAL_WORKER ||--o{ WORKER_ASSIGNMENT : "leases"
    EXECUTION_RUN ||--o{ WORKER_ASSIGNMENT : "offloads"
```

### 7B. Enterprise Catalog, Apps, Automation & Knowledge ERD

```mermaid
erDiagram
    WORKSPACE_BINDING ||--o{ MEMBER : "scopes"
    CREDENTIAL ||--o{ MODEL_CONNECTION : "authenticates"
    CREDENTIAL ||--o{ CONNECTOR_GRANT : "seals token"
    CREDENTIAL ||--o{ MCP_SERVER : "authenticates"
    CREDENTIAL ||--o{ TOOL_ACTION : "binds origin"
    TEMPLATE_VERSION ||--o{ TEMPLATE_INSTANCE : "instantiates"
    TEMPLATE_INSTANCE ||--o{ PUBLISHED_APP : "exposes"
    PUBLISHED_APP ||--o{ APP_RELEASE : "pins snapshot"
    PUBLISHED_APP ||--o{ APP_RUN : "tracks"
    SCHEDULE ||--o{ SCHEDULE_DELIVERY : "deduplicates"
    EVENT_TRIGGER ||--o{ TRIGGER_DELIVERY : "deduplicates"
    KNOWLEDGE_DOC ||--o{ KNOWLEDGE_CHUNK : "chunks"
    FILE_RECORD ||--o{ FILE_VERSION : "versions"
    CHANNEL_IDENTITY ||--o{ VOICE_SESSION : "authorizes"
```

- **Blank-sheet reconstruction:** For 7A, place `EXECUTION_RUN` at the dead center and fan spokes outward to snapshots, checkpoints, approvals, effects, budgets, handoffs, events, and worker assignments. For 7B, group into four small clusters: *Credentials/Connections*, *Templates/Apps*, *Schedules/Triggers*, and *Files/Knowledge*.
- **Spoken interview script:** *"Everything durable orbits around two hubs: immutable `EXECUTION_RUN` records for history and governance, and encrypted `CREDENTIAL` / pinned `APP_RELEASE` records keeping external access isolated from mutable drafts."*

---

## Diagram 8 — State Machines (Core Lifecycles)

### 8A. Execution Run Lifecycle

```mermaid
stateDiagram-v2
    [*] --> QUEUED : Admitted
    QUEUED --> RUNNING : Slot + quota claimed
    QUEUED --> FAILED : Quota rejected
    QUEUED --> CANCELED : Canceled while queued
    QUEUED --> INTERRUPTED : Restart on goal / unowned app
    RUNNING --> COMPLETED : All stages finished
    RUNNING --> FAILED : Required failure / fatal error
    RUNNING --> CANCELED : Explicit cancel
    RUNNING --> INTERRUPTED : Process crash / restart
```

### 8B. Task Lifecycle

```mermaid
stateDiagram-v2
    [*] --> PENDING : Run created
    PENDING --> SKIPPED : Unmet branch / blocked dep
    PENDING --> RUNNING : Ready + slot
    PENDING --> CANCELED : Run canceled
    RUNNING --> WAITING_FOR_APPROVAL : Approval gate
    WAITING_FOR_APPROVAL --> RUNNING : Approved + digest valid
    WAITING_FOR_APPROVAL --> FAILED : Rejected / expired / invalidated
    WAITING_FOR_APPROVAL --> CANCELED : Run canceled
    RUNNING --> COMPLETED : Atomic commit
    RUNNING --> FAILED : Retries exhausted / hard error
    RUNNING --> CANCELED : Context canceled
```

### 8C. Action Side-Effect & Worker Assignment

```mermaid
stateDiagram-v2
    [*] --> PENDING
    PENDING --> SUCCEEDED : Receipt confirmed
    PENDING --> FAILED : Proven not applied
    PENDING --> UNCERTAIN : Timeout after dispatch
    UNCERTAIN --> SUCCEEDED : Reconciled applied
    UNCERTAIN --> FAILED : Reconciled not applied
    UNCERTAIN --> RESOLVED : Human resolution
```

```mermaid
stateDiagram-v2
    [*] --> QUEUED
    QUEUED --> CLAIMED : Worker lease (epoch++)
    QUEUED --> EXPIRED : Deadline missed
    QUEUED --> CANCELED : Run canceled / worker revoked
    CLAIMED --> SUCCEEDED : Matching epoch result
    CLAIMED --> FAILED : Matching epoch failure
    CLAIMED --> EXPIRED : Lease timed out
    CLAIMED --> CANCELED : Run canceled / worker revoked
```

- **Blank-sheet reconstruction:** Start every machine with a waiting state (`QUEUED` / `PENDING`), add one active state (`RUNNING` / `CLAIMED`), one pause state (`WAITING_FOR_APPROVAL` / `UNCERTAIN`), and clearly mark terminal outcomes (remember terminal runs resume by creating a *new child run*).
- **Spoken interview script:** *"Explicit state machines prevent impossible transitions: runs never magically rewind after interruption, tasks release permits when paused, uncertain effects block automatic retries, and worker assignments require matching lease epochs to commit."*

---

## Diagram 9 — Concurrency, Backpressure & Asynchronous Boundaries

- **Represents:** Every bounded queue, concurrency cap, background loop, and non-blocking drop point inside one workspace runtime.
- **When useful:** Capacity planning, diagnosing throughput limits, or explaining why slow clients cannot stall workflows.

```mermaid
flowchart LR
    API["Incoming Start Requests"] --> Adm["Workflow Admission (Reject or FIFO <= 8/wf, <= 64/ws)"]
    Sched["Scheduler Loop (15s tick, <= 4 concurrent)"] --> Adm
    Adm --> Stage["Stage Executor (<= 100 workers/stage)"]
    Stage --> Iter["for_each Loop (Sequential, <= 100 items)"]
    Stage --> Bus["Event Bus (Buffer: 1,000)"]
    Bus --> Audit["Audit Consumer (Buffer: 256)"]
    Bus --> WS["WebSocket Client (Buffer: 256 each)"]
    WS -->|"Full buffer"| Drop["Drop + Disconnect (Recover via Cursor API)"]
    Sup["Supervisor Loop (30s tick)"] -.->|"Cancel overdue + prune files/voice"| Stage
```

- **Key guarantee:** Every internal buffer is strictly bounded—there is no unbounded queue that grows forever under burst traffic (exception noted in Phase 7: the in-memory metrics collector slice grows without eviction).
- **Blank-sheet reconstruction:** Draw three funnels feeding *Admission* (API + Scheduler), flowing into *Stage Pool (100)* → *Event Bus (1000)* → split into *Audit (256)* and *WS (256 → Disconnect)*, with *Supervisor (30s)* supervising from below.
- **Spoken interview script:** *"Backpressure is explicit at every boundary: admission caps active and waiting runs, stages cap goroutines at 100, scheduling caps at 4, and event buffers stay fixed—disconnecting slow browsers instead of slowing down execution."*

---

## Diagram 10 — Network Communication & Wire Protocols

- **Represents:** Exact network protocols, directions, and redirect policies crossing the server boundary.
- **When useful:** Reviewing firewall rules, proxy setup, webhook integrations, or protocol interoperability.

```mermaid
flowchart LR
    UI["Browser SPA"] <-->|"HTTP/1.1 REST + WS (25s ping)"| Srv["Orchestrator Server"]
    CI["CI / App / CLI"] -->|"HTTP/HTTPS JSON (Bearer / API Key)"| Srv
    WH["Slack / Discord / WhatsApp / Voice"] -->|"Signed HTTPS POST (<= 256 KiB)"| Srv
    Wkr["External Workers"] -->|"HTTPS Poll + Result Submit"| Srv

    Srv -->|"HTTPS REST (30s / 2m)"| AI["OpenAI / Anthropic / Gemini / Groq / OpenRouter"]
    Srv -->|"Local HTTP (No Redirects)"| Loc["Ollama / Local LLM"]
    Srv -->|"JSON-RPC 2.0 (HTTP / Streamable / SSE / stdio)"| MCP["External MCP Servers"]
    Srv -->|"A2A v0.2.0 (No Redirects when Cred'd)"| A2A["Remote Agents"]
    Srv -->|"Raw TCP/TLS 1.2+ (IMAP / SMTP)"| Mail["Mail Servers"]
    Srv -->|"TCP (pgxpool, pinned search_path)"| PG[("PostgreSQL")]
```

- **Spoken interview script:** *"The server speaks REST and WebSocket inward to users, signed webhooks from chat platforms, outbound-only polling to external workers, unified HTTPS adapters to AI vendors, JSON-RPC 2.0 across four transports to MCP servers, A2A v0.2.0 to remote agents, raw TLS to mail servers, and pooled TCP to PostgreSQL."*

---

## Diagram 11 — Failure Classification, Retries & Crash Recovery

- **Represents:** Both **runtime** provider-failure decisions and **startup** crash reconciliation.
- **When useful:** Answering *"What happens when X fails or crashes?"* in operational runbooks or interviews.

```mermaid
flowchart TD
    Err["Provider Call Fails"] --> Kind{"Failure Kind?"}
    Kind -->|"429 Throttled or 408/5xx Transient"| Bud{"Shared budget left? (MaxRetries+1+2)"}
    Bud -->|"Yes"| Wait["Cooldown (30s if non-429) + Backoff + 10% Jitter + Fallback"]
    Wait --> Retry["Retry Attempt"]
    Bud -->|"No"| FailTask["Mark Task FAILED"]
    Kind -->|"Other 4xx Config / Blank 200 / Canceled"| FailTask

    Boot["Server Restart"] --> Lock["Acquire Advisory Lock + owner_epoch++"]
    Lock --> Old{"Previous State?"}
    Old -->|"RUNNING"| Int["INTERRUPTED + Expire Approvals + Effects UNCERTAIN"]
    Old -->|"QUEUED ordinary"| Auto["Auto-Resume after 2-Phase Activation"]
    Old -->|"QUEUED goal / unowned app"| Int2["INTERRUPTED (Do Not Auto-Run)"]
```

- **Spoken interview script:** *"Runtime failures classify into retryable temporary errors versus stop-immediately configuration errors, drawing from one shared retry-and-fallback budget. Across restarts, previously running work becomes `INTERRUPTED` with effects marked `UNCERTAIN`, while queued ordinary runs resume safely."*

---

## Diagram 12 — Deployment & Infrastructure Topologies

- **Represents:** Current supported deployments alongside the *Proposed Future* multi-executor topology.
- **When useful:** Planning production rollouts, sizing PostgreSQL, or discussing horizontal scaling limits.

```mermaid
flowchart TB
    subgraph Current["Implemented Deployment (Single Container or Split Proxy)"]
        RP["TLS Reverse Proxy (HSTS, Rate Limit)"] --> Ngx["Optional Nginx Container (9m cap, WS upgrade)"]
        Ngx --> App["Orchestrator Container (Non-Root, Port 8080, Media Tools)"]
        App --> DB[("PostgreSQL 16/17 (Optional pgvector Image)")]
        App --> W1["Optional External Worker Processes"]
    end

    subgraph Future["Proposed Future (NOT Implemented Yet)"]
        LB["Load Balancer"] --> N1["Replica 1 (Per-Run Lease)"]
        LB --> N2["Replica 2 (Per-Run Lease)"]
        N1 & N2 <--> PubSub["Shared Pub/Sub Broker"]
        N1 & N2 <--> DB2[("PostgreSQL + Native pgvector HNSW")]
        N1 & N2 --> MediaSvc["Dedicated Media / OCR Workers"]
    end
```

- **Clarification:** Only the top subgraph (*Implemented Deployment*) exists today. The bottom subgraph (*Proposed Future*) summarizes Tier 2/3 evolution from Phase 8.
- **Spoken interview script:** *"Today the platform runs cleanly as one non-root container plus PostgreSQL—optionally fronted by Nginx and supplemented by external workers. Scaling past one executor per schema requires moving from schema-wide advisory locks to per-run leases, a shared pub/sub broker, and dedicated media workers."*

---

## Diagram 13 — Algorithm Visualizations

### 13A. Kahn Parallel Wave Layering

```mermaid
flowchart LR
    subgraph S0["Stage 0 (indegree 0)"]
        A["A"]
        B["B"]
    end
    subgraph S1["Stage 1 (unlocked)"]
        C["C"]
        D["D"]
    end
    subgraph S2["Stage 2 (unlocked)"]
        E["E"]
    end
    A --> C
    A --> D
    B --> D
    C --> E
    D --> E
```

### 13B. Fair-Cap Context Budgeting & Hybrid Knowledge Retrieval

```mermaid
flowchart LR
    Win["Remaining Window (1,200 B, 3 buckets)"] --> B1["1. Iteration (cap 400 -> used 90, left 1,110)"]
    B1 --> B2["2. Direct Dep (cap 555 -> truncated 555, left 555)"]
    B2 --> B3["3. Knowledge (cap 555 -> used 400, left 155)"]

    Query["Authorized Chunks (Paged 128)"] --> BM["BM25 (k1=1.2, b=0.75)"]
    Query --> Cos["Cosine Similarity (clamped >= 0)"]
    BM & Cos --> Blend["0.6 x (BM25 / maxBM25) + 0.4 x Cosine (or BM25 fallback)"]
```

- **Blank-sheet reconstruction:** For 13A, draw left-to-right columns by stage depth. For 13B, draw a diminishing horizontal bucket bar (small bucket donates unused space forward) and a two-branch merge formula into `0.6 / 0.4`.
- **Spoken interview script:** *"Kahn layering sorts zero-indegree frontiers into deterministic parallel stages. Fair-cap context budgeting prevents one verbose dependency from starving citations by dividing leftover bytes dynamically with a 140-byte floor. Hybrid retrieval normalizes BM25 and blends it 60/40 with cosine similarity inside Go, falling back to pure BM25 whenever vectors are absent."*

---

## Diagram 14 — Security Boundaries & Trust Zones

- **Represents:** Concentric trust boundaries protecting internal execution, secrets, and tenant data—plus the exact verified gaps.
- **When useful:** Threat modeling, security audits, and explaining defense-in-depth against prompt injection.

```mermaid
flowchart LR
    subgraph Z0["Zone 0: Untrusted Internet"]
        Ext["Users, Webhooks, Web Pages, Emails, External Agents"]
    end
    subgraph Z1["Zone 1: Transport & Auth Edge"]
        Auth["Constant-Time SHA-256, CSRF, OIDC+PKCE, Webhook Signatures (±5m), Live RBAC"]
    end
    subgraph Z2["Zone 2: Tenant Isolation Boundary"]
        WS["Host-Routed Runtime + Dedicated PG Schema + owner_epoch"]
    end
    subgraph Z3["Zone 3: Deterministic Policy Core"]
        Pol["Default-Deny Tools, Approval Digest, Fenced Prompts, ACL Narrowing, Budgets"]
    end
    subgraph Z4["Zone 4: Secret Boundary"]
        Vlt["AES-256-GCM Vault (Workspace+ID AAD) + Redacted Wrappers"]
    end
    subgraph Z5["Zone 5: Controlled Egress"]
        Out["No-Redirect Cred Clients, Local-Only Ceiling, Subprocess Sandbox"]
    end

    Z0 --> Z1 --> Z2 --> Z3 --> Z5
    Z3 <--> Z4
```

- **Known boundary gaps to disclose honestly in reviews:**
  1. `automation.invoke` misses grant status, expiry, ownership, and scope checks on connector tokens.
  2. Outbound private-IP validation checks literal IPs only (no DNS-resolution dial-time SSRF guard).
  3. Several connectors (Google, Slack, Discord, WhatsApp, CRM) permit up to 3 redirects within allowed hosts instead of blocking redirects on credentialed calls.
  4. Autonomous goal text enters the planner prompt without `<untrusted_data>` fencing.
  5. Global HTTP rate limiting and security headers rely on an external reverse proxy rather than Go middleware.
  6. Local stdio MCP inherits control-plane env vars without scratch-dir isolation or process-group kill.

- **Blank-sheet reconstruction:** Draw 5 nested gates left-to-right (*Untrusted → Auth Edge → Tenant Schema → Deterministic Policy → Controlled Egress*) with the *Encrypted Vault* sitting underneath *Policy*, then annotate the 3 highest-priority gaps in red.
- **Spoken interview script:** *"Security relies on defense in depth across five boundaries: authenticate and verify webhooks before deduplication, isolate each workspace into its own schema, enforce deterministic policy, approvals, fencing, and ACL narrowing outside the AI model, bind encrypted secrets with AEAD associated data, and guard egress with no-redirect and local-only ceilings."*

