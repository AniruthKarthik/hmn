# Phase 9 — Visual Architecture & Diagram Learning Guide (`mini-metro`)

> **How to Read This Document:** This self-contained visual atlas translates everything learned in Phases 1–8 into **16 focused, interview-ready diagrams** spanning all 13 architectural viewpoints. Every diagram uses **meaningful conceptual names** (never file names, class names, or directory layouts), progresses from simple to detailed, and teaches you *how to derive the picture from first principles* instead of memorizing box positions. Conceptual simplifications and proposed future changes are explicitly labeled.

### Master Diagram Index

| # | Category | Diagram | Primary Purpose |
|---:|---|---|---|
| **1** | System Context | External Actors, Inputs & Outputs | Anchor scope (no cloud, DB, or auth) |
| **2** | High-Level Architecture | Core-and-Dual-Adapter Overview | Explain why one engine feeds two worlds |
| **3** | Detailed Components | Five Subsystems & Internal Boundaries | Map every logical responsibility |
| **4A** | End-to-End Sequence | Human Drag-to-Line Trace | Trace live interactive request/broadcast |
| **4B** | End-to-End Sequence | Headless RL Rollout & PPO Update | Trace parallel training iteration |
| **4C** | End-to-End Sequence | Live Hybrid AI Decision Tick | Show WS + HTTP + 6-tier override stack |
| **5** | Data Flow | Format Transformations Across Boundaries | Track structs → JSON / C buffers / tensors / files |
| **6** | Entity Relationship | Domain & ML Persistence Model | Show cardinalities & key design choices |
| **7A** | State Machine | City World & Weekly Reward Freeze | Show session lifecycle & pause/freeze |
| **7B** | State Machine | Station Overcrowding & Line/Train Slot Reuse | Show timer math & ID recycling |
| **8** | Concurrency & Async | Server Goroutines vs. Lock Gaps & RL Workers | Expose real race hazards vs. safe isolation |
| **9** | Network Communication | Live Protocols, Heartbeats & Reconnection | Explain WS/HTTP/ping/pong mechanics |
| **10** | Failure & Recovery | Rejections, Drops, Early Stops & Checkpoints | Trace what happens when things go wrong |
| **11** | Deployment & Processes | Three Runtime Modes on One Workstation | Distinguish OS processes from modules |
| **12A** | Algorithm | Transfer-First A\* & Express Train Profile | Explain routing & kinematics visually |
| **12B** | Algorithm | GATv2–DiffPool–LSTM–Hierarchical Policy & Curriculum | Explain neural dataflow & 4-stage pool |
| **13** | Security & Trust | Current Open Posture vs. Proposed Hardened Boundary | Contrast actual risk vs. safe redesign |

---

## 1. System Context Diagram

**What it represents:** The outermost boundary of the entire system—who interacts with it, what flows in and out, and what sits outside it.

**When it is useful:** The very first slide of an architecture presentation, onboarding talk, or system-design interview to establish scope in 30 seconds.

```mermaid
flowchart LR
  Player["Human Player"]
  Researcher["ML Researcher"]
  Sys["Mini Metro AI System"]
  Disk[("Local Disk\n(Weights, Datasets, Logs)")]
  HW["Host Hardware\n(CPU, RAM, Optional GPU)"]

  Player -->|"City choice, track/fleet edits,\nspeed & AI toggle"| Sys
  Sys -->|"Animated map, score, clock,\nupgrade prompts, error alerts"| Player
  Researcher -->|"Build, test, train,\nevaluate commands"| Sys
  Sys -->|"Training curves, reports,\nbenchmark tables"| Researcher
  Sys <-->|"Read/write artifacts"| Disk
  Sys -->|"Compute execution"| HW
```

- **Elements:** *Human Player* (plays/watches via browser); *ML Researcher* (trains/evaluates via terminal and optional log viewer); *Mini Metro AI System* (the entire simulator, server, UI, and ML stack as one black box); *Local Disk* (plain files only—no database server); *Host Hardware* (single machine).
- **Connections:** Bidirectional human interactions; bidirectional disk reads/writes for checkpoints and datasets; one-way compute usage of local CPU/GPU. Notice **zero** arrows to cloud services, databases, or auth providers.
- **Step-by-step:** Both human roles steer the system using simple intentions and observe rendered feedback or numeric reports. All durable outputs land on local disk; live games never leave RAM.
- **Blank-sheet reconstruction:** Draw one box in the center. Put *two users* on the left (Player, Researcher) and *two local dependencies* on the right/bottom (Disk, Hardware). Draw input/output arrows—and explicitly write *"No cloud / No DB / No auth"* beside the box.
- **Interview soundbite:** *"At the context level, Mini Metro AI is a self-contained single-machine system with two users—players interacting through a browser and researchers running CLI training/evaluation—using only local disk for ML artifacts and host CPU/GPU for compute, with no external services or database."*

---

## 2. Simplified High-Level Architecture Diagram

**What it represents:** The simplest *internal* picture—why the system is split into one shared simulation core wrapped by two different adapters.

**When it is useful:** Explaining the project's #1 architectural design decision without drowning listeners in modules.

```mermaid
flowchart TB
  Core["Deterministic Simulation Core\n(Single Source of Truth for City Rules)"]
  SrvAdapter["Live Server Adapter\n(Network Stream + Observation API)"]
  NativeAdapter["In-Memory Native Adapter\n(Raw Buffers + Fast Cloning)"]
  Browser["Browser Visualization Client"]
  LiveAI["Live Hybrid Agent"]
  RLStack["Headless RL Training\n& Evaluation Tools"]

  Core <-->|"Internal calls"| SrvAdapter
  Core <-->|"Direct in-memory\nC-compatible calls"| NativeAdapter
  SrvAdapter <-->|"WebSocket JSON"| Browser
  SrvAdapter <-->|"WebSocket + HTTP"| LiveAI
  NativeAdapter <-->|"Zero-parse\nbuffer exchange"| RLStack
```

- **Elements:** *Simulation Core* (all physics, routing, water, rewards, game-over); *Live Server Adapter* (speaks JSON over network ports); *In-Memory Native Adapter* (compiled shared library speaking raw pointers); three consumers (*Browser*, *Live Hybrid Agent*, *Headless RL Stack*).
- **Connections:** Two distinct adapter paths keep interactive viewing decoupled from high-throughput training while running the **exact same rules**.
- **Step-by-step:** Instead of rewriting city rules twice (once in JavaScript, once in Python), both adapters drive one core. Live users talk over friendly text streams; training talks directly through raw memory.
- **Blank-sheet reconstruction:** Put *Simulation Core* dead center. Put two thin collars around it: *Network Server* on one side, *Native Shared Library* on the other. Hang *Browser + Live Agent* off the server collar, and *RL Trainer/Eval* off the library collar.
- **Interview soundbite:** *"It's a classic decoupled core with two adapters. The Simulation Core owns every rule with zero network or UI dependencies. Live play attaches a WebSocket/HTTP server adapter, while RL training attaches an in-memory C-compatible shared library—guaranteeing identical physics with zero JSON overhead during training."*

---

## 3. Detailed Component Architecture Diagram

**What it represents:** Every major *logical* subsystem inside the codebase and how internal responsibilities collaborate (these are internal modules, **not** microservices).

**When it is useful:** Guiding engineers who need to know *which logical component owns what* before diving into code.

```mermaid
flowchart TB
  subgraph S1["Subsystem 1: Simulation Core"]
    World["World State Container"]
    Kin["Kinematics, Demand & Timers"]
    Topo["Topology, A* Router & Water Geometry"]
    Proj["RL Projection\n(4,087 Actions, Mask, Obs, Rewards)"]
    Cloner["Deep State Cloner"]
    World <--> Kin
    World <--> Topo
    World <--> Proj
    World --> Cloner
  end

  subgraph S2["Subsystem 2: Live Server Adapter"]
    Parse["Endpoints & Action Parser"]
    Loop["Tick Loop, Dispatcher & Broadcast Hub"]
    Parse -->|"Parsed commands & actions"| Loop
    Loop -->|"Read/write state"| World
    Parse -->|"Read tensors"| Proj
  end

  subgraph S3["Subsystem 3: Native Bridge"]
    Reg["Handle Registry & Flat-Buffer ABI"]
    Reg -->|"Direct handles"| World
    Reg -->|"Step / Obs / Mask"| Proj
    Reg -->|"Copy state"| Cloner
  end

  subgraph S4["Subsystem 4: Browser Client"]
    Sync["WS Sync Client"]
    Interp["Train Interpolator"]
    Draw["Map, Track & Glyph Renderer"]
    Ctrl["Gesture & HUD Controllers"]
    Sync --> Interp
    Sync --> Draw
    Sync --> Ctrl
    Ctrl -->|"Action envelopes"| Sync
  end

  subgraph S5["Subsystem 5: AI & Research Stack"]
    Env["RL Environment Adapter\n(Sub-steps + PBRS)"]
    Net["Graph-Recurrent Actor-Critic"]
    Opt["PPO Trainer & Curriculum"]
    Hybrid["Live Hybrid Agent\n(RL + 6 Rule Tiers)"]
    Tools["Eval, Counterfactual Arbiter,\n1-Step Lookahead & BC Tools"]
    Opt --> Env
    Opt --> Net
    Hybrid --> Net
    Tools --> Env
    Tools --> Net
  end

  Loop <-->|"WebSocket JSON"| Sync
  Loop <-->|"WebSocket + HTTP"| Hybrid
  Env <-->|"In-process C calls"| Reg
```

- **Elements:** Five cohesive logical subsystems spanning 20 internal responsibilities. Notice `Cloner` is read-only from `World`, `Topo` caches derived graphs lazily, and `Tools` sit beside—not inside—the live agent.
- **Connections:** Solid arrows show direct responsibility flow or cross-boundary message exchanges.
- **Step-by-step:** Start from `World` in Subsystem 1; everything in the core either evolves it (`Kin`), computes geometry/routes over it (`Topo`), translates it for AI (`Proj`), or copies it (`Cloner`). Subsystems 2 and 3 adapt that core; Subsystems 4 and 5 consume those adapters.
- **Blank-sheet reconstruction:** Draw five labeled boxes arranged as a cross: Core in the middle, Server on the left/top, Native Bridge on the bottom, Browser next to Server, AI Stack next to Native Bridge (plus one dashed arrow linking Live Agent back to Server). Fill 3–5 bullet responsibilities in each box.
- **Interview soundbite:** *"Internally, five logical subsystems divide cleanly by rate of change and concern: the pure Simulation Core, two thin adapters (network server and native C bridge), the canvas-based Browser Client, and the Python ML stack covering training, the live hybrid agent, and offline analysis tools."*

---

## 4A. End-to-End Sequence Diagram — Human Track Edit (`AddLine` Across a River)

**What it represents:** Chronological flow of a player dragging a new line across the Thames—showing both the success path and validation rejection.

**When it is useful:** Explaining interactive responsiveness, authoritative server validation, and how a single drag becomes an animated track.

```mermaid
sequenceDiagram
  participant User as Human Player
  participant UI as Gesture & HUD
  participant WSC as WS Sync Client
  participant Read as Read Pump
  participant Disp as Action Dispatcher
  participant Core as Simulation Core
  participant Loop as Tick Loop & Hub

  User->>UI: Drag Station 0 -> Station 1
  UI->>UI: Preview dashed octilinear line
  User->>UI: Release on Station 1
  UI->>WSC: Emit add_line [0, 1]
  WSC->>Read: WebSocket JSON frame
  Read->>Disp: Enqueue raw msg + client tag
  Disp->>Core: Validate & apply AddLine
  alt Missing line, train, tunnel, or duplicate stop
    Core-->>Disp: Validation error
    Disp-->>WSC: Targeted action_error JSON
    WSC-->>UI: Show transient error toast
  else Legal edit
    Core->>Core: Spend 1 line, 1 tunnel, 1 train;\nspawn Train 0; bump topology version
    Loop->>Core: Step(1/30s) -> rebuild graph
    Loop-->>WSC: Broadcast full JSON snapshot
    WSC-->>UI: Repaint line, bridge marker, Train 0
  end
```

- **Elements & Connections:** Client prepares previews locally (zero network traffic on drag move/cancel). Server validates authoritatively *before* spending any token—either returning a targeted error or committing the whole edit and letting the next tick broadcast the result.
- **Blank-sheet reconstruction:** Place 6 vertical lifelines left-to-right: *Player → UI → WS Client → Read/Dispatch → Core → Tick Loop/Hub*. Draw one request staircase going right, an `alt` box for reject vs. accept, and one broadcast return coming left.
- **Interview soundbite:** *"Drags preview locally for zero-latency feel, send one compact JSON command on release, and rely entirely on the backend as single source of truth. The core validates every resource and water crossing before mutating state—returning a targeted toast error on failure, or committing atomically and letting the next tick broadcast the updated city."*

---

## 4B. End-to-End Sequence Diagram — Headless RL Rollout & PPO Update

**What it represents:** One complete reinforcement learning update cycle across the coordinator, parallel workers, native bridge, optimizer, and disk.

**When it is useful:** Tracing how millions of simulation steps become neural network weight updates.

```mermaid
sequenceDiagram
  participant Coord as Training Coordinator
  participant Net as Actor-Critic & PPO
  participant Pipe as OS Inter-Process Pipes
  participant W as Worker (Env + C Bridge + Core)
  participant Disk as Local Disk

  loop Rollout (num_steps macro-steps)
    Coord->>Net: Batched masked forward pass (no grad)
    Net-->>Coord: Actions, logprobs, values, next memory
    Coord->>Pipe: Send action batch to N workers
    Pipe->>W: Dispatch 1 action per worker
    loop Up to 4x 1-second sub-steps
      W->>W: Step Core + read obs/mask;\nbreak early on done or overcrowd
    end
    W->>W: Add survival, py crowd & optional PBRS
    W-->>Pipe: Obs, shaped reward, done, stats
    Pipe-->>Coord: Gather batch & zero memory on done
  end
  Coord->>Net: Compute GAE & normalize advantages
  loop Update epochs (16-step contiguous chunks)
    Net->>Net: Clipped PPO + value + entropy loss
    Net->>Net: Stop early if KL > 0.015; clip grad & step
  end
  Coord->>Disk: Save TensorBoard scalars & checkpoints
```

- **Elements & Connections:** Notice the nested loops—outer rollout gathers experience, inner worker sub-step advances 1–4 seconds with emergency early breaks, and update epochs slice contiguous 16-step memory chunks for recurrent PPO.
- **Blank-sheet reconstruction:** Five lifelines: *Coordinator → Network/PPO → Pipes → Worker (with Core inside) → Disk*. Draw three phases stacked vertically: *(1) Rollout loop*, *(2) GAE + Chunked PPO loop*, *(3) Disk checkpoint/log write*.
- **Interview soundbite:** *"Training runs a synchronous fan-out/gather loop: the coordinator batches observations through the GPU model, pushes actions down OS pipes to spawned workers that each step an in-memory Go simulator up to 4 seconds with emergency early-breaks, then runs sequence-chunked PPO with KL early stopping and writes TensorBoard metrics and checkpoints."*

---

## 4C. End-to-End Sequence Diagram — Live Hybrid AI Decision Tick

**What it represents:** How the live autonomous agent combines WebSocket timing, HTTP observation polling, neural inference, and deterministic rule overrides.

**When it is useful:** Explaining honestly why live AI play is *hybrid* rather than pure neural inference.

```mermaid
sequenceDiagram
  participant Srv as Backend Server
  participant Agent as Live Hybrid Agent
  participant Net as Actor-Critic Model
  participant Rules as 6-Tier Override Stack

  Srv-->>Agent: WS Snapshot (tick, ai_enabled, paused, alive)
  alt Inactive, paused, dead, or tick % 120 != 0
    Agent->>Agent: Skip (reset memory if paused/dead)
  else Active decision tick (every 4s)
    Agent->>Srv: HTTP GET /api/obs (1.0s timeout)
    Srv-->>Agent: Flat arrays + 4,087 mask + counts
    alt Weekly reward card pending
      Agent->>Rules: Fixed priority (Line>Train>Hub>Carr>Tunnel)
    else Normal gameplay
      Agent->>Net: Stochastic masked forward pass
      Net-->>Agent: Candidate action ID
      Agent->>Rules: Apply 6 deterministic override tiers
    end
    opt Final action != NoOp
      Agent->>Srv: WS send action_by_id
    end
  end
```

- **Elements & Connections:** Splits responsibilities across two channels: lightweight WS frames drive timing/reset signals, while HTTP `/api/obs` fetches heavy numerical tensors only once every `120` ticks (`4` simulated seconds).
- **Blank-sheet reconstruction:** Four lifelines: *Server → Agent → Neural Net → Override Rules*. Show the `120`-tick gate, HTTP pull, reward branch vs. neural+rules branch, and silent skip if `NoOp`.
- **Interview soundbite:** *"The live agent listens on WebSocket purely for cadence and pause/reset signals, pulls full graph tensors over HTTP once every 4 simulated seconds, runs a stochastic neural pass, and then passes that choice through six deterministic safety and expansion heuristics before emitting an action ID."*

---

## 5. Data-Flow Diagram (Format Transformations)

**What it represents:** How the exact same city state transforms shape as it crosses language, network, and storage boundaries.

**When it is useful:** Diagnosing contract mismatches (like dual-case JSON fields or the `.reshape` bug in dataset generation).

```mermaid
flowchart LR
  Mem["Authoritative City State\n(in-memory structured entities)"]
  WSJ["Snapshot JSON\n(nested DTOs; dual-case\nriver/pos keys)"]
  ObsJ["Observation JSON\n(flat arrays + int mask)"]
  CBUF["Raw C Memory Buffers\n(float32 / int32 / uint8)"]
  Ten["ML Tensor Dict\n(nodes 30x32, edges 2x200,\nedge_attrs 200x10, globals 23,\nmask 4087)"]
  File[("Disk Archives\n(.pt zip, .npz compressed,\nevent logs)")]
  Pix["Canvas 2D Pixels\n(screen coords + DPR)"]

  Mem -->|"Snapshot builder\n(every tick)"| WSJ
  WSJ -->|"Viewport transform"| Pix
  Mem -->|"Obs projector"| ObsJ
  ObsJ -->|"HTTP decode + transpose"| Ten
  Mem -->|"Zero-parse C copy"| CBUF
  CBUF -->|"Wrap + transpose (2,200)"| Ten
  Ten -->|"Save weights / dataset"| File
```

- **Elements & Connections:** One canonical source splits into three outbound encodings: human-readable nested JSON (`WSJ`), flat HTTP JSON (`ObsJ`), and zero-parse native pointers (`CBUF`). Notice **transposing** flat `(200, 2)` edges into `(2, 200)` tensors is the critical step where the offline dataset generator accidentally used `reshape`.
- **Blank-sheet reconstruction:** Start with *In-Memory State* on the left. Fan out three arrows: top = *Nested JSON → Canvas Pixels*, middle = *HTTP Flat JSON*, bottom = *Raw C Buffers*. Merge middle and bottom into *ML Tensors → Disk Files*.
- **Interview soundbite:** *"Authoritative city state never leaves the core unchanged; it projects into three tailored formats—nested JSON for browser rendering, on-demand flat JSON for the live agent, and zero-copy raw C arrays for training—converging into standardized graph tensors and local archive files."*

---

## 6. Entity Relationship Diagram (Conceptual Data Model)

**What it represents:** Core stateful entities, their cardinalities, and where ML artifacts sit outside live city runs.

**When it is useful:** Onboarding onto domain invariants, ownership rules, and why there is no relational join table for lines.

```mermaid
erDiagram
  CITY_WORLD ||--|{ STATION : contains
  CITY_WORLD ||--o{ WATER_BODY : "constrained by"
  CITY_WORLD ||--|| RESOURCE_POOL : owns
  CITY_WORLD ||--o{ SCHEDULED_EVENT : queues
  CITY_WORLD ||--o{ REWARD_OFFER : "freezes on"
  CITY_WORLD ||--o{ METRO_LINE : contains
  CITY_WORLD ||--o{ TRAIN : deploys
  METRO_LINE }o--|{ STATION : "ordered stop list"
  METRO_LINE ||--o{ TRAIN : "assigned to"
  STATION ||--o{ PASSENGER : "queues"
  TRAIN ||--o{ PASSENGER : "carries"
  TRAINING_RUN ||--o{ CHECKPOINT : persists
  TRAINING_RUN ||--o{ METRIC_LOG : writes
  EXPERT_DATASET ||--o{ TRANSITION : stores
```

- **Elements & Connections:** Upper cluster = ephemeral RAM entities owned by one `CITY_WORLD` (note `PASSENGER` targets a **shape category**, not a specific station key!). Lower disconnected cluster = durable offline ML files on disk.
- **Blank-sheet reconstruction:** Put `CITY_WORLD` at top center; hang `STATION`, `WATER_BODY`, `RESOURCE_POOL`, `EVENT/REWARD`, `METRO_LINE`, and `TRAIN` underneath. Link `LINE ↔ STATION` (many-to-many ordered list) and `PASSENGER` to both `STATION` and `TRAIN`. Put `TRAINING_RUN`, `CHECKPOINT`, and `EXPERT_DATASET` as a separate island below.
- **Interview soundbite:** *"Everything in a live city hangs off a single in-memory root—stations, water constraints, lines storing ordered station lists, trains, riders targeting shapes rather than fixed station IDs, and resource pools—completely separated from the disk-only ML artifact island."*

---

## 7A. State Machine Diagram — City World & Weekly Reward Freeze

**What it represents:** Every valid high-level state a game session can occupy and what triggers transitions between them.

**When it is useful:** Explaining why the simulation stops responding even though the server is still alive and broadcasting.

```mermaid
stateDiagram-v2
  [*] --> Initialized: "Preset + seed (3 stations)"
  Initialized --> Running: "Tick loop active"
  Running --> Paused: "Pause command"
  Paused --> Running: "Resume / Play / Fast"
  Running --> RewardFrozen: "4,200 ticks (+1 train, 2 cards)"
  RewardFrozen --> Running: "Choose card (0 or 1)"
  Running --> GameOver: "Any station timer <= 0"
  GameOver --> [*]
  Running --> [*]: "Restart / Select Map"
  Paused --> [*]: "Restart / Select Map"
```

- **Elements & Connections:** Three distinct "frozen" causes exist—user `Paused`, engine `RewardFrozen`, and terminal `GameOver`. Only `Restart / Select Map` escapes `GameOver`.
- **Blank-sheet reconstruction:** Put `Running` in the center with three exit spokes: up to `Paused` (reversible), right to `RewardFrozen` (reversible via card pick), down to `GameOver` (terminal).
- **Interview soundbite:** *"A city session has three separate ways movement stops: manual pause, weekly reward freeze after 4,200 ticks until card 0 or 1 is picked, and terminal game-over—and the server keeps broadcasting snapshots in all three so clients always reflect why the clock stopped."*

---

## 7B. State Machine Diagrams — Station Overcrowding & Slot-Recycled Assets

**What it represents:** (Left) The `47s` overcrowding timer with its hidden `2s` grace buffer and dwell pause; (Right) how removed lines and deactivated trains recycle compact IDs.

**When it is useful:** Explaining the grace/recovery anti-exploit rule and why train interpolation checks `line_id` changes.

```mermaid
stateDiagram-v2
  state "Station Overcrowding" as O {
    [*] --> Normal
    Normal --> Grace: "queue > cap (timer = 47s)"
    Grace --> RingActive: "timer <= 45s"
    RingActive --> DwellPaused: "train dwelling here"
    DwellPaused --> RingActive: "dwell ends"
    RingActive --> Recovering: "queue <= cap (timer += dt)"
    Recovering --> RingActive: "queue > cap (timer -= dt)"
    Recovering --> Normal: "timer >= 47s (reset -1)"
    RingActive --> TerminalFail: "timer <= 0 (Game Over)"
  }
  state "Line / Train Slot Lifecycle" as L {
    [*] --> FreeToken
    FreeToken --> Active: "Create / Auto-spawn"
    Active --> Active: "Edit / Move / Dwell / Service"
    Active --> InactiveSlot: "RemoveLine (refunds + dump riders)"
    InactiveSlot --> Active: "Slot ID reused"
  }
```

- **Blank-sheet reconstruction:** Draw two mini-cycles side by side: a timer descent/pause/recovery loop (`47 → 45 → 0`) with a red terminal exit, and a 3-state asset loop (`Free → Active → InactiveSlot → Active`).
- **Interview soundbite:** *"Stations hold a 47-second timer—45 visible plus a 2-second grace buffer—that pauses during platform dwell and recovers linearly when queues drop to capacity, preventing flicker or 6↔7 exploits. Lines and trains are soft-deleted into reusable slots so IDs stay bounded for fixed RL spaces."*

---

## 8. Concurrency and Asynchronous Execution Diagram

**What it represents:** Concurrent execution lanes inside both Live Server Mode and Training Mode—highlighting *where* synchronization protects state and *where* verified race gaps exist.

**When it is useful:** Pinpointing data-race risks before running load tests or refactoring the server.

```mermaid
flowchart TB
  subgraph Live["Live Backend Server Process (Concurrent Goroutines)"]
    P1["Client 1 Read/Write Pumps"]
    P2["Client N Read/Write Pumps"]
    AC["Action Channel (cap 512)"]
    Disp["Action Dispatcher (sequential)"]
    Tick["Tick Loop (30-300 Hz)"]
    ObsH["HTTP /api/obs Handler"]
    Hub["Broadcast Hub (client map)"]
    Sim["Shared Simulator Instance\n[NO MUTEX ON INTERNALS!]"]
    Flags["Playback Flags (mutex) &\nSwap Pointer (atomic)"]

    P1 & P2 -->|"non-blocking"| AC
    AC --> Disp
    Disp -->|"UNSYNCHRONIZED WRITE"| Sim
    Tick -->|"UNSYNCHRONIZED R/W"| Sim
    ObsH -->|"UNSYNCHRONIZED READ"| Sim
    Disp & Tick --> Flags
    Tick -->|"non-blocking fan-out"| Hub
    Hub --> P1 & P2
    Disp -.->|"RACE: sendError vs Hub close"| P1
  end

  subgraph Train["Training Runtime (Process Isolation)"]
    Coord["Coordinator Process\n(no shared simulator memory)"]
    W1["Worker Process 1\n(Private Simulator)"]
    WN["Worker Process N\n(Private Simulator)"]
    Coord <-->|"OS pipes"| W1 & WN
  end
```

- **Elements & Connections:** Solid arrows inside `Live` show real goroutine interactions; dashed red-flag arrow marks the `sendError` vs. `Hub` channel-close race; three separate arrows hit `Sim` without a mutex. By contrast, `Train` achieves clean isolation via separate OS processes.
- **Blank-sheet reconstruction:** Draw two big boxes side by side. Left box (*Server*): put *Simulator* in center, aim *Dispatcher*, *Tick Loop*, and *HTTP Handler* at it without a lock, attach *Pumps ↔ Hub* via channels. Right box (*Training*): draw isolated worker bubbles talking to one coordinator over pipes.
- **Interview soundbite:** *"Training avoids data races completely through process isolation. The live server serializes incoming commands through one channel-fed dispatcher, but leaves the simulator's internal state unsynchronized across the dispatcher, tick loop, and HTTP observation handler—plus a send-on-closed-channel race on client disconnects."*

---

## 9. Network Communication Diagram (Protocols & Keep-Alives)

**What it represents:** Ports, endpoints, heartbeat timers, timeouts, and fixed-interval reconnection loops connecting local processes.

**When it is useful:** Debugging connection drops, port conflicts (`:3000` / `:6969`), or timeout behavior.

```mermaid
flowchart LR
  Browser["Browser Tab"]
  Asset["Frontend Dev Server\n(:3000)"]
  Agent["Live Hybrid Agent"]
  subgraph Backend["Backend Server (:6969)"]
    WS["WS Endpoint /ws\n(ping 54s, pong wait 60s,\nwrite 10s, max msg 4KB)"]
    Obs["HTTP GET /api/obs"]
    Health["HTTP GET /health"]
  end

  Asset -->|"HTTP static assets\n(initial load + dev reload)"| Browser
  Browser <-->|"WS JSON (2s fixed retry\non close; full snapshots)"| WS
  Agent <-->|"WS JSON (2s fixed retry)"| WS
  Agent -->|"HTTP GET (1.0s timeout,\nevery 120 ticks)"| Obs
```

- **Elements & Connections:** Ports `3000` (static asset serving) and `6969` (authoritative game server). Full snapshots make reconnect recovery stateless (first snapshot after reconnect restores exact state). No exponential backoff or TLS exists.
- **Blank-sheet reconstruction:** Put *Backend (:6969)* on right with 3 slots (`/ws`, `/api/obs`, `/health`). Put *Browser* top-left (fed by *:3000*) and *Agent* bottom-left. Label every arrow with protocol + timeout/retry numbers (`54s/60s/10s/2s/1s`).
- **Interview soundbite:** *"Port 3000 serves frontend assets once; all gameplay runs on port 6969 via persistent WebSockets kept alive by 54-second pings and 60-second timeouts, with 2-second fixed reconnect loops. The agent supplements WS with a 1-second-timeout HTTP GET to `/api/obs` every 120 ticks."*

---

## 10. Failure-Handling and Recovery Diagram

**What it represents:** The primary failure modes across both live and training paths and the *actual* implemented response (including honest dead ends where no recovery exists).

**When it is useful:** Walking through incident-response and resilience reviews.

```mermaid
flowchart TD
  F1["Illegal action or bad JSON"] --> R1["Reject pre-mutation;\naction_error toast (2.8s);\nstate unchanged"]
  F2["Slow client / full queue\n(256 out / 512 in)"] --> R2["Non-blocking DROP\n(protects clock & peers)"]
  F3["Network drop / server down"] --> R3["Browser & Agent retry\nevery 2s forever;\nresync via full snapshot"]
  F4["Unsupported GPU"] --> R4["Auto-fallback to CPU\nexecution on startup"]
  F5["KL spike (>0.015) in PPO"] --> R5["Early-stop remaining\nupdate epochs cleanly"]
  F6["Ctrl+C / crash (Local CPU trainer)"] --> R6["Write emergency .pt +\nfinal weights + close workers"]
  F7["Ctrl+C / crash (GPU trainer)"] --> R7["No interrupt handler!\nLose updates since last\n10-update checkpoint"]
  F8["Backend panic / mid-save crash"] --> R8["No supervisor / no atomic rename!\nLive game lost; .pt may truncate"]
```

- **Elements & Connections:** Top 6 boxes = graceful/partial mitigations actually implemented; bottom 2 boxes = honest unmitigated limits.
- **Blank-sheet reconstruction:** Make a two-column ladder of 8 pairs (*Failure Event → Actual System Response*), separating *Handled* from *Unmitigated Limits* at the bottom.
- **Interview soundbite:** *"The system handles bad gameplay moves atomically before mutation, sheds load with bounded non-blocking queues, recovers network drops via 2-second reconnect plus full snapshots, and guards PPO with KL early stops. Its biggest gaps are unmitigated backend panics, non-atomic checkpoint overwrites, and no interrupt handler on the GPU trainer."*

---

## 11. Deployment and Infrastructure Diagram (3 Modes, 1 Machine)

**What it represents:** Actual operating-system processes and hardware placement for every way the project runs—showing zero containers, cloud servers, or clusters.

**When it is useful:** Explaining how to build, run, and size hardware for the project without misleading anyone into thinking it runs in Kubernetes.

```mermaid
flowchart TB
  subgraph Host["Single Local Workstation (Linux / macOS / Notebook)"]
    subgraph MA["Mode A: Live Interactive"]
      P1["Process 1: Dev Asset Server (:3000)"]
      P2["Process 2: Go Backend Server (:6969)"]
      P3["Process 3: Live Hybrid Agent"]
      PB["Browser Process (Tab)"]
    end
    subgraph MB["Mode B: Headless Training"]
      PC["1 Coordinator Process\n(Rollout Buffer in RAM + Model on GPU/CPU)"]
      PW["N Spawned Worker Processes\n(Each embeds Native Library)"]
      PC <-->|"OS pipes (no shared mem)"| PW
    end
    subgraph MC["Mode C: Offline Single-Process Tools"]
      PT["Eval / Arbiter / Lookahead / BC\n(Embeds Native Library directly)"]
    end
    FS[("Local Filesystem\n(Checkpoints, Datasets, TB Logs)")]
    P3 -->|"Read"| FS
    PC -->|"Read/Write"| FS
    PT <-->|"Read/Write"| FS
  end
```

- **Elements & Connections:** Three mutually exclusive runtime profiles sharing one local filesystem. Only Mode A opens network ports. *(Proposed future containerization or multi-node clusters are NOT drawn here because they do not exist.)*
- **Blank-sheet reconstruction:** Draw one big outer box (*1 Machine*) with *Local Filesystem* at the bottom. Divide inside into 3 columns: *Mode A (4 processes)*, *Mode B (1 + N spawned processes)*, *Mode C (1 process)*.
- **Interview soundbite:** *"Everything runs on one workstation with no containers or cloud infra, in one of three modes: live play runs 3 background processes plus a browser; headless training spawns 1 coordinator and N worker processes embedding the native library; and offline evaluation/lookahead tools run in a single process."*

---

## 12A. Algorithm Diagram — Transfer-First A\* & Train Velocity Profile

**What it represents:** Two core simulation algorithms side by side: (top) why A\* prioritizes fewer transfers over raw ride time; (bottom) the symmetric sinusoidal speed curve with corner slowdown and express skipping.

**When it is useful:** Teaching game/transit domain mechanics visually in under two minutes.

```mermaid
flowchart LR
  subgraph AStar["Transfer-First A* Cost Model"]
    S0["Origin: Circle\n(line=NONE)"] -->|"Ride 1.0s + Dwell 0.4s\n(penalty = 0)"| S1["Hub: Triangle\n(Line 0, fwd)"]
    S1 -->|"Stay Line 0\n(penalty = 0)"| G1["Square via Line 0\nTotal ≈ 3s (PREFERRED)"]
    S1 -->|"Switch to Line 1\n(penalty = +1000!)"| G2["Square via Line 1\nTotal ≈ 1003s (AVOIDED)"]
    S1 -->|"Reverse Line 0\n(penalty = +500)"| S1R["Backtrack\n(last resort)"]
  end

  subgraph Vel["Segment Speed Multiplier (p = 0.0 -> 1.0)"]
    V0["p: 0.00 -> 0.25\nAccel: 0.30 -> 1.0\n(only if just departed)"] --> V1["p: 0.25 -> 0.75\nCruise: 1.00\n(x corner [0.6..1.0])"] --> V2["p: 0.75 -> 1.00\nDecel: 1.0 -> 0.30\n(only if terminal or service)"]
  end
```

- **Elements & Connections:** Huge penalty weights (`1000` line switch, `500` reversal) dominate normal travel seconds (`~1–5s`), turning shortest-path search into strict transfer minimization. On the bottom, accel/decel gates turn off automatically for express pass-through stops.
- **Blank-sheet reconstruction:** Draw a fork showing `0 penalty` vs. `+1000 penalty` vs. `+500 penalty`, then draw a trapezoidal/bell-topped 3-zone speed bar (`0.25 | 0.50 | 0.25`) annotated with `min 0.30` and `corner [0.6..1.0]`.
- **Interview soundbite:** *"A\* searches `(station, line, direction)` triples with a 1,000-unit transfer penalty and 500-unit reversal penalty so direct routes always beat shorter multi-transfer paths. Train speed ramps symmetrically over the first and last quarter of a segment using a sine curve times a dot-product corner factor, skipping empty stops entirely."*

---

## 12B. Algorithm Diagram — Neural Policy Architecture & 4-Stage Expanding Curriculum

**What it represents:** How raw graph arrays become masked hierarchical actions + value estimates, paired with the expanding-pool training schedule.

**When it is useful:** Explaining the ML stack clearly to both software engineers and RL reviewers.

```mermaid
flowchart TB
  subgraph Net["Graph-Recurrent Actor-Critic"]
    In["Nodes (30x32), Edges (2x200),\nEdge Attrs (200x10), Globals (23)"] --> GAT["3x GATv2 Layers (4 heads)\n+ Residual Skip"]
    GAT --> DP["DiffPool (4 Soft Clusters)\n+ Global Context (5H)"]
    DP --> LSTM["1-Layer LSTM Memory\n(5H -> 5H)"]
    LSTM --> Type["12-Way Action Type Head\n(masked to valid types)"]
    LSTM & GAT --> Param["Specialized Parameter Heads\n(Cross-Attn, Bilinear, Line-MLP, Card-MLP)"]
    Type & Param --> Joint["Masked Joint Log-Probs\n(4,087 actions)"]
    LSTM --> Val["Scalar Value Critic V(s)"]
  end

  subgraph Curr["4-Stage Expanding Pool Curriculum"]
    C1["Stage 1: Berlin\n(100%)"] -->|"Score & Min Steps"| C2["Stage 2: Berlin + London\n(50% / 50%)"]
    C2 --> C3["Stage 3: + Tokyo\n(33 / 33 / 34%)"]
    C3 --> C4["Stage 4: + NYC (All 4)\n(25% each)"]
  end
```

- **Elements & Connections:** Notice the dual path leaving `GAT`: pooled regional summaries feed temporal `LSTM`, while **per-station embeddings** feed spatial parameter heads (`AddLine`/`ExtendLine` cross-attention, `UpgradeInterchange`, etc.). Curriculum *adds* maps rather than swapping them to avoid catastrophic forgetting.
- **Blank-sheet reconstruction:** Stack 4 boxes vertically: *Inputs → 3× GATv2 → DiffPool+LSTM → Split (Type + Params → 4,087 | Value)*. Beside it, draw 4 expanding boxes (`[B] → [B,L] → [B,L,T] → [B,L,T,N]`).
- **Interview soundbite:** *"Three dynamic GATv2 layers build station embeddings; DiffPool summarizes variable-size maps into 4 soft clusters for an LSTM memory core. Decisions factorize into 12 masked action types plus specialized spatial scorers so huge insertion slices don't drown out trains or no-ops—trained across an expanding 4-stage city pool to prevent forgetting."*

---

## 13. Security Boundaries and Trust Diagram (Current vs. Proposed)

**What it represents:** Side-by-side view of **(A) Actual Implemented Exposure** and **(B) Proposed Future Hardened Boundary** *(explicitly labeled as NOT yet implemented)*.

**When it is useful:** Conducting honest security reviews or defending local-prototype scope while showing production readiness awareness.

```mermaid
flowchart LR
  subgraph Actual["A. ACTUAL IMPLEMENTED (Open Local Posture)"]
    LAN["Any LAN Peer /\nMalicious Browser Tab"] -->|"Unencrypted WS/HTTP\n0.0.0.0:6969 & :3000\nNO auth, CheckOrigin=true,\nCORS=*"| OpenSrv["Backend Server\n& Dev Server"]
    UntrustPT["Any Local .pt File"] -->|"Pickle load\n(arbitrary code risk)"| OpenML["Agent / Trainer"]
  end

  subgraph Future["B. PROPOSED FUTURE (NOT Implemented)"]
    LocalOnly["Trusted Local User"] -->|"127.0.0.1 loopback\n+ Origin allowlist\n(or TLS + Token if remote)"| HardSrv["Hardened Server\n(mutex + rate limit)"]
    SafeW["SafeTensors Weights\n+ JSON Metadata"] -->|"Zero-exec tensor load"| SafeML["Agent / Trainer"]
  end
```

- **Elements & Connections:** Left = real current exposure (all interfaces, no AuthN/AuthZ/TLS, CSWSH via unrestricted origin, pickle deserialization). Right = minimal necessity-driven hardening (loopback binding, origin check, safe weight format, atomic saves).
- **Blank-sheet reconstruction:** Split page vertically: left labeled *"TODAY (Trusted Lab Only)"* with open gates (`0.0.0.0`, no lock, pickle arrow); right labeled *"PROPOSED (Not Built)"* with three simple shields (`127.0.0.1 + Origin`, `Mutex + Rate Limit`, `SafeTensors`).
- **Interview soundbite:** *"Today's system assumes a trusted local machine—binding all interfaces with no auth, no TLS, open CORS/WS origins, and pickle-backed checkpoints. For shared or public exposure, the minimum sensible boundary shifts to loopback-only (or TLS plus token auth), strict origin checks, server locking, and SafeTensors weights."*

---

## How to Study This Atlas for Mastery

1. **Pick one mode and trace without peeking:** Draw Diagrams **1 → 2 → 3 → 11** in order to move smoothly from business context to internal modules to OS processes.
2. **Trace one failure and one flow aloud:** Use **4A** (human drag), **4B** (RL epoch), and **10** (failure responses) to practice explaining both happy and unhappy paths cleanly in under 90 seconds each.
3. **Never memorize boxes—derive them from constraints:** Ask *"What problem forces this arrow?"* Every boundary in this system exists because of one of four pressures: **single source of truth**, **speed across languages**, **variable graph structure**, or **incomplete prototype hardening**.

