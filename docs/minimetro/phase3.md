# Phase 3 — System Architecture & Information Flow (`mini-metro`)

> **How to Read This Document:** This guide explains the *architecture* of the Mini Metro AI system—its big-picture shape, its logical boundaries, how parts communicate, how data flows, and how everything actually runs on a machine. It does **not** teach via directory trees, source code, class names, or function signatures. Every specialized system-design term is explained when it first appears. All file-level evidence used to verify these claims is grouped separately in the **Verification & Repository References** section near the end so the architectural narrative stays uninterrupted.

---

## 1. The Simplest Possible Picture (System Context)

Before looking inside the box, imagine drawing the entire system as a single rectangle surrounded by the people, devices, and files outside it.

```mermaid
flowchart LR
  Player["Human Player\n(uses web browser)"]
  Researcher["ML Researcher / Operator\n(uses terminal & viewer)"]
  System["Mini Metro AI System\n(simulation, live UI,\nAI training & evaluation)"]
  Disk[("Local Filesystem\n(model weights, datasets,\ntraining logs)")]
  Hardware["Host Computer Hardware\n(CPU cores, RAM, optional GPU)"]

  Player -->|"City choice, track edits,\nspeed & AI toggle"| System
  System -->|"Live animated transit map,\nclocks, scores, error alerts"| Player
  Researcher -->|"Build, launch, train,\nevaluate commands"| System
  System -->|"Progress metrics, reports,\nbenchmark summaries"| Researcher
  System <-->|"Read/write checkpoints,\ndatasets, event logs"| Disk
  System -->|"Runs physics, rendering\n& neural math"| Hardware
```

At this widest zoom level, notice what is **missing** just as clearly as what is **present**. There is no remote cloud service, no third-party authentication provider, no payment gateway, no database server, and no external web API. Everything runs on a single local computer, reading and writing plain files on local disk. Two human roles interact with it:

- A **human player** supplies gameplay intentions (pick a city, draw or adjust tracks, add vehicles, pause or fast-forward, pick weekly upgrades, or hand control to the AI) and receives a continuously animated subway map alongside scores, clocks, resource counts, and brief error alerts when a move is illegal.
- A **machine learning researcher or operator** supplies command-line instructions (compile, run tests, train on selected maps, fine-tune, or evaluate) and receives live console progress, evaluation summaries, and metric logs that can be inspected visually.

---

## 2. Running Processes vs. Logical Components (Deployment Reality)

One of the easiest mistakes when studying software architecture is confusing a *logical module* (a conceptual group of responsibilities inside one program) with an *independently running service* (a separate operating-system **process** with its own private memory space, lifecycle, and crash boundary). This system is **not** a microservice architecture; it uses a small set of local processes that change depending on *which mode* you launch.

### 2.1 Mode A — Live Interactive Play (3 Local Processes + Browser)

When launched for watching or playing live, the system runs as three cooperating background processes on one machine, plus the user's web browser:

```mermaid
flowchart TB
  subgraph Machine["Single Local Workstation"]
    Browser["Web Browser Tab\n(user interface & 2D drawing)\n[Separate process owned by OS/browser]"]
    DevSrv["Frontend Asset Server\n(listens on port 3000)\n[Process 1]"]
    Backend["Simulation Backend Server\n(listens on port 6969)\n[Process 2 — single source of truth]"]
    LiveAgent["Live Autonomous Agent\n(optional AI player)\n[Process 3]"]
    Disk[("Saved Model Weights\non Local Disk")]

    DevSrv -->|"Serves webpage assets\nover HTTP (:3000)"| Browser
    Browser <-->|"JSON snapshots & actions\nover WebSocket (:6969/ws)"| Backend
    LiveAgent <-->|"JSON snapshots & actions\nover WebSocket (:6969/ws)"| Backend
    LiveAgent -->|"Polls graph tensor & legality mask\nover HTTP GET (:6969/api/obs)"| Backend
    Disk -->|"Loads checkpoint\nat startup"| LiveAgent
  end
```

Notice the critical architectural choice here: the browser does **not** run a copy of the city rules, and the live AI agent does **not** load the simulation library directly. Both are external **clients** talking to one authoritative backend server over local network ports. The frontend asset server exists purely to deliver the webpage code to the browser; once loaded, gameplay traffic flows directly between the browser and port `6969`.

### 2.2 Mode B — Headless AI Training (1 Coordinator + N Parallel Worker Processes)

When training a neural network, the browser, the frontend asset server, and the backend network server are all **turned off**. Instead, the training runtime runs a **fan-out / gather** topology on the same machine:

```mermaid
flowchart TB
  subgraph Machine["Single Local Workstation (or GPU Node)"]
    Coord["Training Coordinator Process\n(neural network, optimizer, memory buffers,\ncurriculum manager, metrics writer)"]
    subgraph Workers["N Parallel Worker Processes (e.g., 4 to 16)"]
      W1["Worker Process 1\n[Environment Adapter\n+ In-Process Simulation Core]"]
      W2["Worker Process 2\n[Environment Adapter\n+ In-Process Simulation Core]"]
      WN["Worker Process N\n[Environment Adapter\n+ In-Process Simulation Core]"]
    end
    GPU["Optional GPU\n(batched neural math)"]
    Disk[("Local Disk\nCheckpoints & TensorBoard Logs")]

    Coord <-->|"Batched action IDs down /\nobservations, rewards, done flags up\n(OS inter-process pipes)"| W1
    Coord <-->|"Actions / obs & rewards"| W2
    Coord <-->|"Actions / obs & rewards"| WN
    Coord <-->|"Batch forward & backward passes"| GPU
    Coord -->|"Periodic & best weights,\nscalar telemetry"| Disk
  end
```

In this mode, each worker holds its **own private, compiled copy** of the simulation engine loaded directly inside the worker's memory as a native shared library. There is no network server and no text serialization between the worker and the simulation rules—only fast raw-memory exchanges inside each worker, paired with OS **inter-process pipes** connecting the workers back to the single coordinator process. (Shared-memory ring buffers are explicitly disabled in the full training launcher to avoid operating-system resource leaks.)

### 2.3 Mode C — Single-Process Evaluation, Cloning Search, and Offline Scripts

Evaluation benchmarks, ablation studies, counterfactual lookahead tests, and expert dataset generation run inside a **single operating-system process**. That process loads the compiled simulation library directly into memory and optionally reads a saved model checkpoint from disk. Even counterfactual lookahead (testing six candidate moves ahead in parallel mental sandboxes) does not spawn new processes; it simply allocates temporary cloned city states inside the same process memory and frees them immediately after scoring.

### 2.4 Distinguishing Logical Components from Running Processes

| Entity | Logical Component or Separate Process? | Where It Lives at Runtime |
|---|---|---|
| Simulation rules (physics, routing, maps, timers, scoring) | **Logical component** (internal library) | Inside Backend Server (Mode A), *each* Worker (Mode B), or Single Script (Mode C) |
| Native C-compatibility bridge | **Logical component** (thin adapter layer) | Loaded inside each Python Worker (Mode B) or Script (Mode C) |
| WebSocket hub, message parser, HTTP endpoints | **Logical components** inside one server | All share Backend Server memory (Mode A) |
| Rendering, input handling, interpolation, HUD modals | **Logical components** inside one browser app | All share one Browser Tab (Mode A) |
| Policy network, optimizer, curriculum, reward shaping | **Logical components** | Coordinator Process (Mode B) or Live Agent (Mode A, inference only) |
| TensorBoard viewer | **Optional external local tool** (separate process started manually by user) | Reads event log files written to disk; never talks to running training code |

---

## 3. Overall Architectural Style and Patterns Used

Rather than following a single textbook label, the system combines five classic architectural patterns—each chosen to solve a concrete pressure of running both an interactive game and high-speed AI training:

1. **Decoupled Core with Multiple Adapters (Core-and-Shell):** The city simulation core owns every rule of the world and knows nothing about browsers, WebSockets, Python, or neural networks. Two interchangeable **adapters** sit around it: a *network server adapter* (translating JSON messages for humans and the live AI) and a *native binary adapter* (exposing raw memory buffers for high-throughput training). Because both adapters drive the exact same core, the rules never drift between what the AI learns and what a human sees.
2. **Authoritative Server (Single Source of Truth) with Real-Time Push:** In live mode, the backend server holds the sole authoritative state of the city. Clients are *thin*: the browser renders whatever snapshot arrives and submits requests; it never decides whether a tunnel is affordable or whether a passenger reached their destination. This prevents inconsistent views when a human and an AI watch or act on the same city simultaneously.
3. **Hub-and-Spoke Broadcast & Channel-Based Dispatch:** Inside the backend server, incoming client actions funnel through a single bounded queue into one dispatcher loop, while outgoing world snapshots fan out through a central broadcast hub to all connected clients. Separating network I/O from simulation ticking ensures a slow browser tab does not freeze the physics loop.
4. **Master–Worker Parallelism (Fan-Out / Gather):** During training, one coordinator process manages the shared neural network and aggregates experience from many independent worker processes running separate cities. This keeps expensive learning hardware saturated while isolating simulator crashes or memory resets per worker.
5. **Layered Policy with Safety Overrides (Hybrid Wrapper):** In live interactive mode, the autonomous agent does not blindly send every raw neural network prediction straight to the server. It wraps the learned policy inside a deterministic priority pipeline that intercepts reward selections, prevents locomotive starvation, handles emergencies, and keeps lines compact. In evaluation scripts, a separate *counterfactual arbiter* wraps the policy with simulated lookahead checks.

---

## 4. Major Logical Subsystems and Their Responsibilities

Now let us zoom inside the system to inspect every major logical component across all three subsystems: the **Simulation Platform**, the **Browser Visualization Client**, and the **Autonomous Learning & Control Stack**.

```mermaid
flowchart TB
  subgraph CoreSub["Subsystem 1: Simulation Core (Authoritative Rules)"]
    World["World & State Container\n(stations, lines, trains, maps,\nresources, clock, score)"]
    Physics["Kinematics & Demand Engine\n(train motion, boarding,\nspawners, overcrowding)"]
    Router["Topology & Routing Engine\n(cached graph, A* pathfinder,\nwater geometry checks)"]
    RLView["ML Interface Projection\n(4,087 action decoder, legality mask,\nvectorized obs, reward breakdown)"]
    Clone["Deep State Cloner\n(isolated copies for lookahead)"]
    World <--> Physics
    World <--> Router
    World <--> RLView
    World --> Clone
  end

  subgraph ServerSub["Subsystem 2: Live Server Adapter"]
    Ingest["Network Endpoints & Action Parser\n(WebSocket upgrade, JSON decode,\nHTTP health & observation API)"]
    Loop["Live Tick Loop & Broadcast Hub\n(paced ticking, snapshot builder,\nclient fan-out & error routing)"]
    Ingest -->|"Parsed commands & actions"| Loop
    Loop -->|"Authoritative state read/write"| World
    Ingest -->|"Observation reads"| RLView
  end

  subgraph BridgeSub["Subsystem 3: Native In-Memory Bridge"]
    HandleReg["Handle Registry & C ABI Adapter\n(integer handles, flat buffers,\nraw reward/mask transfer)"]
    HandleReg -->|"Direct calls"| World
    HandleReg -->|"Direct calls"| RLView
    HandleReg -->|"Direct calls"| Clone
  end

  subgraph UISub["Subsystem 4: Browser Client"]
    NetUI["WS Sync Client\n(auto-reconnect, error relay)"]
    Interp["Train Interpolator\n(smooth motion between snapshots)"]
    Canvas["2D Map & Track Renderer\n(water, octilinear lines, glyphs)"]
    Input["Gesture & HUD Controllers\n(drag-drop edits, modals, clock)"]
    NetUI --> Interp
    NetUI --> Canvas
    NetUI --> Input
    Input -->|"Action envelopes"| NetUI
  end

  subgraph MLSub["Subsystem 5: AI Training, Inference & Analysis"]
    EnvWrap["RL Environment Adapter\n(sub-stepping, PBRS shaping,\nline-reversal augmentation)"]
    Net["Graph-Recurrent Actor-Critic\n(GATv2, DiffPool, LSTM,\nhierarchical & cross-attn heads)"]
    Trainer["PPO Trainer & Curriculum\n(GAE, clipped updates,\n4-stage expanding map pool)"]
    LiveWrap["Hybrid Live Agent\n(checkpoint selector, RL pass,\nrule-based override tiers)"]
    EvalTools["Evaluation, Arbiter, Lookahead\n& Behavioral Cloning Pipeline"]
    Trainer --> EnvWrap
    Trainer --> Net
    LiveWrap --> Net
    EvalTools --> EnvWrap
    EvalTools --> Net
  end

  Loop <-->|"WebSocket JSON"| NetUI
  Loop <-->|"WebSocket + HTTP /api/obs"| LiveWrap
  EnvWrap <-->|"In-process C calls"| HandleReg
```

Below is the complete responsibility breakdown for every major logical component.

### 4.1 Simulation Core (Subsystem 1)

#### World & State Container
- **What it is:** The structured in-memory ledger holding everything that exists in one city at a given instant.
- **Why it exists:** Centralizing all mutable facts in one place makes the simulation easy to snapshot, reset, inspect, and clone without hunting down scattered global variables.
- **Responsibilities owned:** Storing city metadata, stations and waiting queues, rail lines and loop flags, active and reusable train slots, rivers and water polygons, resource counts (lines, trains, tunnels, carriages, interchanges), pending weekly upgrade choices, cumulative score, tick counter, elapsed simulated time, alive/game-over flag, and future scheduled events.
- **Receives:** Initial city preset configuration, random seed, and mutation requests from physics and action handlers.
- **Produces or changes:** Updated authoritative city state; increments a topology version marker whenever tracks change so derived views know to refresh.
- **Interacts with:** Physics & Demand Engine, Topology & Routing Engine, ML Interface Projection, Deep State Cloner, Live Server Adapter, and Native Bridge.
- **If removed:** Nothing has a coherent world to update, render, route over, or clone—the entire system ceases to exist.

#### Kinematics, Demand & Lifecycle Engine
- **What it is:** The rule processor that advances time inside the city in fixed increments.
- **Why it exists:** Separating dynamic progression from data storage and networking guarantees identical gameplay rules in both live and headless runs.
- **Responsibilities owned:** Spawning new stations on a progressive shape schedule, generating passengers at an accelerating rate, accelerating/decelerating trains smoothly along segments with corner slowdowns, skipping stops with no service work, boarding/alighting passengers one by one after dwell finishes, triggering weekly reward freezes, advancing/pausing/recovering overcrowding timers, and flagging game over.
- **Receives:** Fixed time step ($\frac{1}{30}$ second), current world state, routed path answers, and validated player/AI actions.
- **Produces or changes:** Updated train positions, queue contents, delivery score, resource inventories, newly spawned stations, pending reward offers, or game-over transition.
- **Interacts with:** World & State Container, Topology & Routing Engine, and the event scheduler.
- **If removed:** The city becomes a frozen diagram—tracks could be drawn, but no trains would move, no passengers would travel, and no game could ever be won or lost.

#### Topology & Routing Engine
- **What it is:** The graph builder, pathfinder, and geometric constraint checker.
- **Why it exists:** Spatial intersection checks and multi-transfer shortest-path searches are mathematically distinct from train motion; isolating them allows the graph to be cached and rebuilt lazily only when tracks actually change.
- **Responsibilities owned:** Building the cached undirected adjacency graph (including closed loops), answering optimal transfer-minimizing routes via heuristic search, filtering which waiting passengers may board a given train, and testing whether proposed segments cross thick rivers or water polygons or whether proposed station sites fall too close to water.
- **Receives:** Track layout snapshots, station coordinates and shapes, water geometry, and origin-to-destination queries.
- **Produces or changes:** Cached routing graph, route decisions (reachability, transfer count, next line, direction), and boolean water-crossing verdicts.
- **Interacts with:** World & State Container, Kinematics Engine (boarding/alighting), Action Validator (tunnel checks), and ML Interface Projection (station degree and legality masks).
- **If removed:** Trains would carry passengers blindly or refuse to board anyone, tracks would cross rivers without spending tunnels, and stations could spawn underwater.

#### ML Interface Projection (Observation, Action Mask & Reward Breakdown)
- **What it is:** The translator that converts an arbitrary growing city into fixed-size numerical arrays and translates flat integer action codes back into structured city edits.
- **Why it exists:** Neural networks cannot consume variable-length lists of structs or guess which edits are legal; keeping this projection inside the simulation core ensures legality checks always reflect exact engine rules.
- **Responsibilities owned:** Decoding flat action indices (across 4,087 slots in 12 categories) into typed edits, computing the boolean legality mask (blocking unaffordable tunnels, duplicate direct links, unavailable resources, and non-reward moves during a weekly freeze), serializing station/edge/global tensors, and calculating an 8-channel step reward breakdown normalized by elapsed simulated time.
- **Receives:** Current world state, cached graph, water tests, configurable scoring weights, and flat integer action IDs.
- **Produces or changes:** Fixed-shape float/integer arrays, boolean legality masks, decoded action structs, and multi-channel reward numbers.
- **Interacts with:** World & State Container, Topology & Routing Engine, Live Server Adapter (observation endpoint), and Native Bridge.
- **If removed:** The Python reinforcement learning stack loses its eyes, hands, and score signal and cannot train or run inference.

#### Deep State Cloner
- **What it is:** An in-memory duplicator that produces an independent snapshot copy of a live simulator.
- **Why it exists:** Counterfactual testing ("what happens if I remove Line 2?") must never mutate the real game being played or evaluated.
- **Responsibilities owned:** Copying stations and queues, lines and tunnel flags, trains and onboard passengers, water geometry, scheduled events, pending rewards, custom weights, and the cached graph into fresh memory—while re-seeding the copy's random generator.
- **Receives:** A live simulator instance.
- **Produces or changes:** A brand-new isolated simulator handle with identical current state (note: future randomness diverges from the parent because the generator is re-seeded from a tick/score hash rather than copying exact internal RNG state).
- **Interacts with:** Native Bridge and Python lookahead/arbitration modules.
- **If removed:** The strategic intervention arbiter and crisis lookahead searcher lose their ability to simulate candidate actions forward safely.

---

### 4.2 Live Server Adapter (Subsystem 2)

#### Network Endpoints & Action Parser
- **What it is:** The front door of the backend server process, exposing two HTTP routes (`/health` and `/api/obs`) and one WebSocket upgrade endpoint (`/ws`).
- **Why it exists:** Translates messy external text messages into typed internal commands while isolating network I/O timeouts, message-size limits, and heartbeat keep-alives away from simulation physics.
- **Responsibilities owned:** Upgrading browser/agent connections, maintaining per-client read/write pumps with ping/pong heartbeats, decoding JSON action envelopes, distinguishing server-control commands (pause, resume, restart, map selection, speed change, AI toggle) from city mutations, and returning vectorized observation JSON payloads on demand.
- **Receives:** Incoming WebSocket JSON text frames and HTTP GET requests.
- **Produces or changes:** Queued raw action bundles tagged with their originating client, health confirmations, and observation JSON responses.
- **Interacts with:** External clients (Browser UI, Live Agent), Live Tick Loop & Broadcast Hub, and ML Interface Projection.
- **If removed:** Neither the browser nor the live AI agent could connect, observe, or send commands to the simulation server.

#### Live Tick Loop, Action Dispatcher & Broadcast Hub
- **What it is:** The orchestrator inside the backend server process that keeps time, applies queued actions, and fans out live world snapshots to every connected listener.
- **Why it exists:** Decoupling the tick timer from individual network sockets keeps game speed steady regardless of how many clients watch or how quickly they send commands.
- **Responsibilities owned:** Advancing the city at the selected speed (30 to 300 ticks per wall-clock second, or pausing cleanly while paused/game-over), building full JSON snapshots (converting internal state into client-friendly objects), managing the active client registry, broadcasting snapshots non-blockingly, applying parsed actions, handling restarts and map switches (atomically swapping the simulator reference), and routing error messages back to the originating client.
- **Receives:** Action bundles from client read pumps, server-control flags, and clock intervals.
- **Produces or changes:** Mutated city state, periodic JSON state snapshots sent to all connected clients, and targeted error notifications.
- **Interacts with:** World & State Container, Kinematics Engine, Action Parser, and connected WebSocket clients.
- **If removed:** The server would accept connections but never advance the game, process actions, or broadcast state updates.

---

### 4.3 Native In-Memory Bridge (Subsystem 3)

#### Handle Registry & C ABI Adapter
- **What it is:** A thin cross-language gateway compiled into a native shared library so Python can drive Go simulators directly in memory.
- **Why it exists:** Eliminates network serialization overhead during high-speed RL training and evaluation while keeping Go's garbage-collected memory safely shielded behind integer tokens.
- **Responsibilities owned:** Mapping opaque integer handles to live simulator pointers (protected by a read–write lock), creating/freeing/cloning simulators on demand, stepping physics for macro durations with optional 8-channel reward breakdowns, copying observations and legality masks straight into caller-allocated memory buffers, toggling line orientation for data augmentation, and exposing test hooks (custom reward cards, scoring weights, spawn weights).
- **Receives:** Integer handles, scalar configuration flags, action IDs, durations, and pointers to caller-owned flat memory arrays.
- **Produces or changes:** Allocated/freed simulator instances and in-place filled observation, mask, reward, done, and track-length outputs.
- **Interacts with:** Simulation Core (World, RL Projection, Cloner) and Python RL Environment Adapter.
- **If removed:** High-throughput RL training, evaluation, cloning search, and dataset generation could not run in memory (they would have to fall back to orders-of-magnitude slower HTTP/WebSocket loops).

---

### 4.4 Browser Visualization Client (Subsystem 4)

#### WebSocket Sync Client
- **What it is:** The browser's persistent communication manager.
- **Why it exists:** Keeps networking details (reconnection timers, message parsing, error fan-out) out of canvas rendering and button logic.
- **Responsibilities owned:** Connecting to port `6969`, automatically retrying every 2 seconds after disconnects, separating error alerts from state snapshots, caching the latest snapshot, and notifying subscribed UI/renderer listeners.
- **Receives:** Outgoing action envelopes from user interactions; incoming JSON snapshots and error frames from the backend server.
- **Produces or changes:** Updated latest snapshot delivered to rendering and HUD components; connection status and error toast triggers.
- **Interacts with:** Backend Server (`/ws`), Train Interpolator, Renderer, HUD Controller, and Drag-and-Drop Controller.
- **If removed:** The browser UI stays stuck on its "Connecting to simulator..." screen with no live data or ability to send moves.

#### 2D Map, Track, Station & Train Renderer (+ Interpolator)
- **What it is:** The visual presentation layer painting the city onto an HTML5 Canvas on every animation frame.
- **Why it exists:** Translates abstract `[0, 100]` numeric state into an immediately legible, smooth *Mini Metro*-style diagram independent of monitor size or resolution.
- **Responsibilities owned:** Scaling coordinates to fit the window at native pixel sharpness, drawing water polygons and thick river channels, computing parallel offsets so shared tracks sit side by side, shaping tracks into 45-degree rounded octilinear paths with terminal end-caps and river crossing markers, rendering all 10 station glyphs, interchange rings, overcrowding arcs, and waiting queues, and smoothly interpolating train/carriage positions between discrete snapshots (resetting when train IDs recycle or reverse direction).
- **Receives:** Latest world snapshot, previous snapshot timing (for interpolation), active drag-preview geometry, and currently hovered station ID.
- **Produces or changes:** Pixels drawn on the browser canvas at monitor refresh rate.
- **Interacts with:** WebSocket Sync Client and Drag-and-Drop Controller (for hover highlights and live preview lines).
- **If removed:** Players have no visual representation of the city, tracks, queues, or moving trains.

#### Drag-and-Drop Gesture & HUD Controllers
- **What it is:** The interactive control surface translating mouse clicks, touch drags, and modal selections into backend action commands.
- **Why it exists:** Separates human ergonomics (hit-box tolerances, visual drag previews, toast notifications, weekly upgrade modals, city selection overlay, clock formatting) from painting the map.
- **Responsibilities owned:** Detecting hits on stations, terminal T-caps, track segments, trains, and carriages; distinguishing gestures (new line, extend, insert intermediate stop, shorten, close loop, remove line, add/reposition train or carriage, upgrade interchange); driving top/side HUD bars (map selector, restart, score, day/clock, speed controls, AI toggle, resource counts, line inventory stack); displaying reward/game-over modals and transient error toasts.
- **Receives:** Pointer/touch events, button clicks, latest state snapshots, and error notifications.
- **Produces or changes:** Drag-preview state for the renderer and JSON action envelopes sent to the WebSocket Sync Client. (Notably, a verified payload mismatch causes carriage drag-drops to send a train identifier where the server expects a line identifier, and there is no UI gesture to reopen a closed loop.)
- **Interacts with:** WebSocket Sync Client, Renderer, and Viewport coordinate mapper.
- **If removed:** The webpage becomes a read-only broadcast screen where humans cannot build, edit, pause, restart, or toggle the AI.

---

### 4.5 AI Training, Inference & Analysis Stack (Subsystem 5)

#### RL Environment Adapter
- **What it is:** The Python-side wrapper exposing the native simulation library as a standard reinforcement learning environment.
- **Why it exists:** Bridges low-level C memory buffers to the standardized reset/step interface expected by RL training loops, evaluation harnesses, and planners—while layering training-time shaping on top of raw simulator rewards.
- **Responsibilities owned:** Managing simulator lifecycle (create, reset, clone, close), grouping each decision into up to 4 one-second sub-steps (breaking early on game over or active overcrowding), applying optional Potential-Based Reward Shaping (PBRS), applying optional random line-orientation reversal augmentation (to eliminate front/back index bias), tracking per-episode reward breakdowns across channels, and falling back defensively on errors.
- **Receives:** Map pool/weights, random seeds, discrete action IDs, scoring configs, and raw C buffers from the Native Bridge.
- **Produces or changes:** Structured observation dictionaries (nodes, edges, edge attributes, globals, boolean mask, exact node/edge counts), scalar shaped rewards, done flags, and episode metadata.
- **Interacts with:** Native Bridge, Training Coordinator, Evaluation Harness, Counterfactual Arbiter, Lookahead Searcher, and Dataset Generator.
- **If removed:** No Python training, evaluation, lookahead, or dataset tool can talk to the simulator.

#### Graph-Recurrent Actor-Critic Model
- **What it is:** The neural network brain that maps a city observation (and short-term memory) to both action probabilities and a predicted long-term state value.
- **Why it exists:** Captures variable-size transit topology, spatial distance, passenger demand, and temporal trends in one differentiable model capable of acting across 4,087 masked actions.
- **Responsibilities owned:** Processing stations, edges, and globals through 3 message-passing graph attention layers (with backward-compatible fallback to an older simpler graph trunk when loading legacy checkpoints), pooling active stations into 4 learned regional clusters via differentiable pooling, updating a single-layer recurrent memory cell, scoring 12 action categories first and then conditionally scoring valid parameters (using spatial cross-attention with geometric distance bias for line creation/extension, bilinear scoring for insertion, line-pooled sub-networks for fleet/line management, and symmetric card scoring for weekly rewards), masking illegal actions, and outputting a scalar value estimate.
- **Receives:** Observation tensor batch, optional previous recurrent memory state, legality mask, and decoding mode (stochastic sampling vs. deterministic selection).
- **Produces or changes:** Chosen action, log-probability, entropy, value estimate, and updated recurrent memory state.
- **Interacts with:** PPO Trainer, Live Hybrid Agent, Evaluation Harness, Lookahead Searcher, Behavioral Cloning Trainer, and Checkpoint Migrator.
- **If removed:** The system has no learned policy or value estimator—only hand-written rules remain.

#### PPO Trainer & Curriculum Manager
- **What it is:** The optimization engine and staged difficulty controller that turn batches of collected experience into improved neural network weights.
- **Why it exists:** Raw RL gradients are noisy and unstable; PPO stabilizes updates, while the curriculum prevents early collapse on constrained river maps and catastrophic forgetting across cities.
- **Responsibilities owned:** Orchestrating rollout collection across parallel workers, computing Generalized Advantage Estimation (GAE), normalizing advantages, slicing rollouts into contiguous 16-step memory chunks, running clipped surrogate + value + entropy updates with optional mixed precision and KL early stopping, linearly decaying learning rate and entropy, advancing the 4-stage expanding map pool (Berlin → +London → +Tokyo → +New York), writing TensorBoard scalars, and saving/pruning/resuming checkpoints (including emergency saves on interruption).
- **Receives:** Parallel environment transitions, initial or resumed checkpoints, hyperparameters (CLI flags or environment variables), and rolling episode scores.
- **Produces or changes:** Updated model weights, optimizer state, curriculum stage state, saved `.pt` checkpoint files, and TensorBoard event logs on disk.
- **Interacts with:** RL Environment Adapters (across workers), Graph-Recurrent Actor-Critic Model, and Local Filesystem.
- **If removed:** Existing checkpoints could still be loaded for inference, but the system could never learn or improve new models.

#### Hybrid Live Agent
- **What it is:** The standalone process that plays live games against the backend server when the user toggles **AI** on in the browser.
- **Why it exists:** Connects saved neural checkpoints to the live WebSocket world while insulating gameplay from blind spots in the current trained models via deterministic operational guardrails.
- **Responsibilities owned:** Auto-selecting the highest-priority local checkpoint (by capacity, run tier, best/final rank, and modification time), maintaining persistent WebSocket connection and polling the HTTP observation API every 120 ticks (4 simulated seconds), resetting recurrent memory on pause/game-over, running a forward neural pass, and applying a prioritized stack of rule-based overrides (reward card priority, locomotive reservation, emergency interchange upgrades, unconnected station rescue, proactive multi-line deployment, surplus train/carriage dispatch, and loop closing) before transmitting an action ID.
- **Receives:** Live JSON snapshots (for tick timing, pause/alive/AI flags), HTTP observation JSON, and saved `.pt` weights.
- **Produces or changes:** Action commands sent back to the backend server over WebSocket and console dispatch logs.
- **Interacts with:** Backend Server (`/ws` and `/api/obs`), Graph-Recurrent Actor-Critic Model, and Local Filesystem.
- **If removed:** Human interactive play works normally, but toggling the AI button in the UI produces no automated moves.

#### Evaluation, Counterfactual Arbiter, Lookahead Searcher & BC Pipeline
- **What it is:** The suite of offline research and experimentation tools surrounding the core trainer.
- **Why it exists:** Supports fair benchmarking, ablation studies, tactical crisis testing, disruption control, checkpoint migration, and supervised pre-training from heuristic experts without cluttering the live server.
- **Responsibilities owned:** Multi-seed/multi-map evaluation with Markdown reports (across deterministic, stochastic, hybrid, lookahead, greedy, and random policies); multi-horizon counterfactual portfolio arbitration comparing keep/dispatch/local-edit/expansion/rebuild options with churn penalties; 1-step crisis lookahead reranking via cloned environments; diagnostic ROI/regret tracking; offline demonstration generation and behavioral cloning pre-training; legacy checkpoint schema migration; and action-distribution probing.
- **Receives:** Saved checkpoints, offline `.npz` datasets, seeds, map lists, and scoring configurations.
- **Produces or changes:** Console/Markdown benchmark tables, behavioral cloning checkpoints, migrated checkpoints, and `.npz` demonstration files. (Several of these scripts contain verified bugs documented in Phase 1 and are not wired into the live agent.)
- **Interacts with:** RL Environment Adapter, Deep State Cloner (via Native Bridge), Actor-Critic Model, and Local Filesystem.
- **If removed:** Live gameplay and core PPO training continue operating, but researchers lose offline benchmarking, ablations, lookahead comparison, and imitation pre-training.

---

## 5. Communication Protocols & Information Flow

Every boundary in the architecture uses a deliberate communication contract matched to its latency and interoperability needs:

| Boundary | Transport & Format | Direction & Cadence | What Travels Across It |
|---|---|---|---|
| Frontend Asset Server → Browser | HTTP static/module assets (`:3000`) | Once at page load (+ live dev reloads) | HTML shell, compiled scripts, stylesheets, icons |
| Browser ↔ Backend Server | WebSocket JSON (`:6969/ws`) | Server→Client every tick (or 100 ms when paused/dead); Client→Server on user gesture | Server pushes full city snapshot or targeted `action_error`; client sends typed command/action envelope |
| Live Agent ↔ Backend Server | WebSocket JSON (`:6969/ws`) | Agent listens every tick; sends action at most once per 120 ticks | Same snapshot stream; agent sends `action_by_id` envelopes |
| Live Agent → Backend Server | HTTP GET JSON (`:6969/api/obs`) | On demand (every 120 ticks when active) | Flat `nodes`, `edges`, `edge_attrs`, `globals`, `action_mask`, exact node/edge counts |
| Coordinator ↔ Worker Processes | OS inter-process pipes (Python object serialization) | Every macro-step across all workers | Action IDs down; observation dicts, rewards, termination flags, episode stats up |
| Python Worker ↔ Go Core | In-process C ABI (raw pointers & scalars) | Up to 4 sub-calls per macro-step | Integer handles, floats, contiguous caller-owned float/int/byte buffers (zero JSON parsing) |
| Trainer / Tools ↔ Local Disk | File I/O (`.pt` zip archives, `.npz`, event logs) | Periodic saves, best-score updates, end-of-run | Model weights, optimizer states, curriculum progress, RNG states, scalar metrics, expert datasets |

### End-to-End Trace: Where Data Enters, Moves Through, and Leaves

To make information flow concrete, trace **two representative data journeys**:

1. **Human Action Journey (Browser Drag to Screen Update):**
   Data *enters* as pointer coordinates inside the browser canvas. The drag controller maps screen pixels back to station/track hits and emits a JSON action envelope over WebSocket. The backend's read pump drops the raw bytes into a bounded internal action channel. The dispatcher parses JSON, calls the action handler on the authoritative simulator (which validates resources/water crossings, mutates state, and bumps the topology version), or routes an error frame back to just that client. On the next tick, the simulation loop advances physics, lazily rebuilds the routing graph, packs a fresh JSON snapshot, and broadcasts it through the hub. Back in the browser, the sync client updates the HUD (score, clock, resource badges, modals), hands train progress to the interpolator, and the next animation frame repaints the updated metro line.
2. **RL Experience Journey (City State to Weight Update):**
   Data *enters* as a map ID and random seed inside a worker process. The Go engine fills flat pre-allocated memory buffers with station, track, and global numbers plus a 4,087-bit legality mask. The environment wrapper reshapes those bytes into arrays and returns them through an inter-process pipe to the coordinator. The coordinator batches all workers, moves tensors to CPU or GPU, passes them through graph attention, regional pooling, recurrent memory, and masked hierarchical heads to sample actions. Actions flow back down the pipes into each worker's native bridge call, advancing physics up to 4 seconds, computing the 8-channel Go reward plus optional Python shaping and PBRS deltas, and writing finished transitions into rollout buffers. Once full, the trainer computes advantages, runs clipped PPO gradient updates, writes TensorBoard scalars and checkpoint files to local disk, and starts the next rollout.

---

## 6. External Services, Databases, and Infrastructure

A critical architectural insight for anyone approaching this repository expecting a typical web stack is **what is intentionally absent**:

- **No database or schema migrations:** There is no relational database (like PostgreSQL or SQLite), no document store, and no cache server (like Redis). Authoritative live state exists solely in RAM inside the running simulation process. Restarting the backend discards the city immediately.
- **No external network services:** No remote APIs, cloud storage buckets, telemetry SaaS endpoints, authentication servers, or LLM providers are contacted at runtime. All traffic stays on `localhost` (or the host's LAN interface when Vite binds with `--host`).
- **Local filesystem as the only persistence tier:** Long-lived artifacts are plain files—model weight archives (best, final, numbered snapshots, emergency dumps), compressed demonstration arrays, and TensorBoard event files. Note that writes are direct overwrites rather than atomic rename-based commits, so a hard power loss mid-save could truncate a checkpoint.
- **Container & orchestration posture:** There are no Dockerfiles, Compose stacks, Kubernetes manifests, reverse proxies, TLS termination, or CI/CD pipelines. All builds and launches rely on local workstation toolchains coordinated by simple Makefile recipes.
- **Security boundary:** Because the system is built strictly for local experimentation, it accepts all WebSocket origins, sets wildcard cross-origin HTTP headers, uses unencrypted local protocols, performs zero authentication, and relies on basic message-size/queue caps as its only input guards. Model loading deserializes pickle-backed archives, which assumes checkpoint files come from trusted local sources.

---

## 7. Startup Sequences: How the System Becomes Operational

### 7.1 Live Interactive Startup

When an operator triggers the unified live launch command:

1. **Port cleanup:** Any leftover processes listening on ports `6969` or `3000` are forcefully terminated.
2. **Three concurrent launches inside one terminal trap group** (so stopping the terminal kills all three together):
   - The **frontend asset server** boots on port `3000` and begins serving the web client.
   - The **Go backend server** parses its address and default map flags (`:6969`, `london`), instantiates a seeded simulator with randomized starter stations, schedules the first station spawn and weekly reward, starts the WebSocket hub and action dispatcher goroutines, begins the tick loop, and opens the HTTP/WebSocket listener.
   - The **live AI agent** inspects checkpoint directories, picks the highest-priority saved model (introspecting its hidden width from weight tensor shapes), falls back to fresh random weights if none exist, and enters a retry loop connecting to `ws://localhost:6969/ws` every 2 seconds until the backend is ready.
3. **Browser open:** After a fixed 3-second delay, the system launches the default browser to `http://localhost:3000`. The browser downloads the client, opens its own WebSocket to `:6969/ws`, receives the initial state snapshot (displaying the city-selection modal), and is ready for play. Toggling the **AI** button flips an authoritative flag inside the backend snapshot, causing the already-connected live agent to begin polling `/api/obs` and dispatching moves every 120 ticks.

### 7.2 Headless Training Startup

1. **Native library compilation:** A build script compiles the Go simulation core and C-bridge into the platform shared library (`.so`).
2. **Python launcher initialization:** If invoked outside the project's virtual environment and one exists locally, the full training script re-executes itself inside that environment. It parses CLI flags and environment overrides, sets up the TensorBoard log directory, initializes the 4-stage curriculum manager, and constructs the map pool. (By default, the curriculum flag is enabled and overrides fixed map/stratified flags to start in Stage 1 on Berlin.)
3. **Parallel worker spin-up:** The coordinator spawns `N` worker processes. Each worker imports the environment wrapper, loads the compiled shared library into its own memory, creates its assigned Go simulator instance, and returns an initial observation.
4. **Device & checkpoint resolution:** The coordinator selects GPU (if compatible compute capability exists), Apple/Intel accelerator, or CPU; locates and introspects any existing checkpoint (loading weights and optionally optimizer/curriculum state); allocates CPU or device rollout buffers; resets all workers; and enters its rollout-collect → advantage-compute → PPO-update → log/checkpoint loop.

---

## 8. Architectural Fragilities & Trade-Offs Worth Knowing

A principal architect evaluates not just *how* a system is drawn, but *where the seams leak*. Five real boundaries deserve attention:

1. **Shared mutable simulator inside the live server:** The backend uses an atomic pointer for map restarts, but does *not* guard the simulator's internal slices and maps with a mutual exclusion lock across the tick loop, action dispatcher, and HTTP observation handler. Likewise, targeted error sending does not coordinate with client disconnect channel closing. Under concurrent load, this creates data-race and panic hazards.
2. **Contract drift between browser and server:** Because the backend evolves alongside RL action changes without a shared schema file or automated contract tests, carriage drag-and-drop in the browser still sends a train ID while the server reads a line ID (silently defaulting to Line 0).
3. **Asymmetric observation & geometry fidelity:** Closed-loop wrap edges exist in routing and rendering, but are omitted from the exported neural graph edge list and from the browser's segment hit-testing for insertions/drops.
4. **Incomplete wiring of research components:** The counterfactual arbiter and crisis lookahead searcher live cleanly beside the engine's cloning capability, yet are disconnected from the live browser agent—which instead relies on hardcoded rule overrides that partially ignore rare station shapes (`Gem` through `Oval`).
5. **Bypassed multi-GPU wrapper & fragile artifact writes:** The training launcher wraps the model for multi-GPU parallelism when multiple GPUs are present, yet invokes the unwrapped model directly; checkpoints overwrite target files non-atomically.

---

## 9. Verification & Repository References

To keep the architectural narrative free of code noise, concrete source locations backing the claims above are consolidated here (consistent with Phase 1 dossier verification at commit `4b4fa3d`):

- **Live launch & port cleanup:** `Makefile` (`gpu-game`, `cpu-game`, `back`, `front`, `clean`, `build-lib`, `train`, `train-local`).
- **Simulation core & rules:** `simulator/engine/gameState.go`, `simulator.go` (`Step`, `offerReward`, `ApplyAction`, `ReverseLine`, `StepMacroBreakdown`, `Clone`), `map.go`, `spawner.go`, `passenger.go`, `train.go`, `gameover.go`, `topology.go`, `routing.go`, `utils.go`, `resources.go`, `scheduler.go`, `scoring.go`.
- **ML projection inside engine:** `simulator/engine/action_space.go` (4,087 slots, `GetActionMask`), `simulator/engine/observation.go` (`32/10/23` layout; loop edge omission at lines 254–322).
- **Live server adapter & races:** `simulator/cmd/server/main.go` (`-addr`, `-map`, CORS), `simulator/server/server.go` (`simPtr`, `gameLoop`, `actionDispatcher`, `handleGetObs`, `sendError`), `simulator/server/actions.go` (`add_carriage` expects `line_id` at lines 107–115; `action_by_id` passes `nil` for `NoOp`), `simulator/server/handler.go`, `simulator/server/hub.go`.
- **Native CGO bridge:** `ml/build_lib.sh`, `simulator/c_api/main.go` (13 exports, `registryMu`, `maxEdges = 200`), `ml/libminimetro.h` (current); note `simulator/libminimetro.h` is stale (5 exports).
- **Browser client & contract drift:** `ui/src/main.ts`, `ui/src/ws/client.ts` (port `6969`, 2s reconnect), `ui/src/ui/hud.ts` (no `open_loop` button), `ui/src/interaction/dragHandler.ts` (`add_carriage`/`reposition_carriage` send `train_id` at lines 831–868; `findSegmentToInsert` omits loop wrap edge), `ui/src/renderer/` (`viewport.ts`, `map.ts`, `lines.ts`, `shapes.ts`, `stations.ts`, `trains.ts`).
- **ML stack & orchestration:** `ml/env.py` (4 sub-steps, PBRS, overlapping `sub_py_crowd`), `ml/model.py` (3× GATv2/GCN, DiffPool, LSTM, cross-attention), `ml/ppo.py`, `ml/curriculum.py`, `ml/train.py` (`AsyncVectorEnv` `spawn`, `shared_memory=False`, `DataParallel` bypass, `best_avg_score` curriculum arg), `ml/train_local.py`, `ml/agent.py` (120-tick poll, hybrid overrides, `2:7` shape slice bug), `ml/eval.py`, `ml/intervention.py`, `ml/mcts.py`, `ml/generate_expert_dataset.py`, `ml/train_bc.py`, `ml/migrate_checkpoint.py`.
- **Local runtime status:** Confirmed `go build` succeeds for server, CLI, and C-shared library; `27/27` Go tests pass in `simulator/cmd/`. `ml/libminimetro.so`, `ml/venv/`, and `ui/node_modules/` are absent locally, so Python and browser runtime behavior remain verified statically only.

---

## 10. How to Reconstruct This Architecture Diagram from Memory

Use this five-step sketching exercise on a blank sheet of paper to lock the entire architecture in place:

1. **Draw the outer context box and the 2 users:** Place *Human Player* on the left and *ML Researcher* on the right, plus *Local Filesystem* underneath. Remind yourself: **no cloud, no database, no auth**.
2. **Place the single Simulation Core in the center:** Label its four inner responsibilities—*World State*, *Kinematics/Demand/Timers*, *Graph/Routing/Water Geometry*, and *RL Projection (4,087 mask + obs + rewards)*—plus a small *Cloner* tab on the side.
3. **Wrap the Core with its two adapters:**
   - On top, draw the **Live Server Adapter** (WebSocket `:6969/ws` + HTTP `/api/obs` + `/health`) with its internal tick loop, dispatcher queue, and broadcast hub.
   - Underneath, draw the **Native C-Bridge** (shared library loaded *in-process* with raw memory buffers and a handle registry).
4. **Attach the two live clients to port `6969` (Mode A):** Connect the **Browser Client** (served initially from `:3000`; holds *Sync Client*, *Renderer + Interpolator*, and *Drag/HUD Controls*) and the **Live Hybrid Agent** (loads `.pt` weights from disk; polls `/api/obs` every 120 ticks and wraps neural predictions with rule overrides). Draw dashed boundaries around the 3 separate processes + browser.
5. **Attach the training topology to the C-Bridge (Mode B):** Draw **1 Coordinator Process** (holding *Graph-Recurrent Actor-Critic*, *PPO*, *Curriculum*, and *TensorBoard Logger → Disk*) connected via **OS pipes** to **N Worker Processes**, each enclosing an *RL Environment Adapter + In-Process Simulation Core*. Finally, draw a small side box for *Single-Process Offline Tools* (evaluation, arbiter, 1-step lookahead, BC) touching both the C-Bridge and Disk.

---

## 11. Architecture Understanding Checklist

Before moving to the next phase, verify that you can answer each question clearly without looking back:

- [ ] What are the exact three runtime modes, and how many OS processes run in each?
- [ ] Why is this system **not** a microservice architecture, and which boxes are internal logical modules rather than separate services?
- [ ] Why does the Simulation Core have *two* different adapters (network server vs. native shared library) instead of just one?
- [ ] Which single component owns the authoritative truth of a live game, and how does the browser stay smooth between 30 Hz updates?
- [ ] In live mode, what happens step by step from dragging a line on the screen to seeing the updated colored track painted back?
- [ ] In training mode, how does one city observation travel from Go physics into a GPU/CPU gradient update and back as a chosen action?
- [ ] Where do databases, external APIs, authentication, containers, and cloud infrastructure fit in this system?
- [ ] How does the Live Hybrid Agent differ conceptually from a pure neural network agent, and why do both WebSocket and HTTP exist on the backend server?
- [ ] Which five verified architectural seams or contract bugs exist between components (concurrency, `add_carriage`, loop edges, research wiring, checkpoint/GPU handling)?
- [ ] If you removed the Deep State Cloner, the Broadcast Hub, or the Curriculum Manager, which exact capabilities would break and which would keep working?
