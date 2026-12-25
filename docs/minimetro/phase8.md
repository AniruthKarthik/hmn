# Phase 8 — Architectural Review, Trade-Offs & Prioritized Redesign (`mini-metro`)

> **How to Read This Document:** This capstone chapter puts on the hat of a principal software architect reviewing the implemented `mini-metro` system honestly—praising what earns its keep, flagging what leaks or overreaches, and weighing alternatives from first principles. Every design choice explicitly labels whether its motivation is **Documented** (stated directly in project docs or developer notes) or **Inferred** (deduced from the implementation, not claimed as an explicit author quote). No code snippets are used, and every alternative technology or pattern is explained before comparing it.

---

## Part 1 — Significant Design Decisions & Trade-Off Analysis

### Decision 1 — Decoupled Simulation Core with Dual Adapters (Server + Native Bridge)

- **Choice & Motivation:** One Go simulation core serves *two* separate adapters—a network server for live play and a native shared library for Python training. **Documented:** supports fast, deterministic rule evaluation decoupled from visualization so RL and UI share identical physics.
- **Problem Addressed:** Avoiding rule drift ("training on physics A, watching physics B") while simultaneously meeting 30 Hz interactive display needs and high-throughput AI training needs.
- **How It Works:** Core domain rules have zero network or UI dependencies. A thin HTTP/WebSocket server exposes live JSON; a thin C-compatibility bridge exposes raw memory buffers.
- **Alternatives Explained:**
  - *Single Browser-Only App:* Run both physics and rendering directly in JavaScript inside one webpage (no backend server).
  - *Two Separate Implementations:* Keep a sleek JavaScript simulator for the browser and a fast C++/Python simulator for ML.
  - *Microservices Architecture:* Split routing, physics, spawning, scoring, and WebSockets into independently deployed network services talking over Remote Procedure Calls (RPC).

| Approach | Key Advantages | Key Disadvantages | Best When |
|---|---|---|---|
| **Decoupled Core + Dual Adapters (Chosen)** | Single source of truth; blazing fast FFI training; live multi-client viewing | Requires maintaining a C bridge + cross-language schemas | Both live interactive UI and heavy ML training must share exact rules |
| Browser-Only Monolith | Zero server setup; instant static hosting | Far too slow for millions of RL steps; hard to share across workers | Pure human-playable web game with no heavy AI training |
| Dual Implementations | Each language optimized independently | Subtle rule divergence bugs guarantee invalid AI transfer | Prototypes where UI and research evolve separately |
| Microservices | Independent scaling & deployment per subsystem | Massive network latency kills 30 Hz / million-step training; huge ops burden | Large multi-team platforms with independent scaling domains |

- **Verdict:** Strongest architectural decision in the repository. Alternatives like microservices would actively sabotage throughput; a browser-only monolith would break RL training.

---

### Decision 2 — Polyglot Stack: Go + Python + Vanilla TypeScript/Canvas

- **Choice & Motivation:** Go for simulation & server, Python/PyTorch for RL, and vanilla TypeScript + HTML5 Canvas 2D with Vite (zero runtime UI packages) for the frontend. **Inferred** (standard ecosystem alignment rather than explicitly justified in project docs).
- **Problem Addressed:** Balancing raw physics speed, easy concurrent I/O, rich ML library access, and crisp custom 2D vector drawing.
- **Alternatives Explained:**
  - *All-Python Stack:* Write simulator, server, and ML all in Python (using a Python web framework).
  - *All-Rust / C++ Core + WASM:* Compile the engine to *WebAssembly (WASM)* to run inside browsers as well as Python bindings.
  - *React / Full UI Framework:* Build the HUD and overlays with a component framework (virtual DOM, reactive state stores).

| Approach | Key Advantages | Key Disadvantages | Best When |
|---|---|---|---|
| **Go + Python + Vanilla TS (Chosen)** | Fast Go loops, simple goroutines, PyTorch ecosystem, zero UI framework bloat | Three toolchains/compilers (`go`, `python`, `node`); manual cross-language contracts | Small research system valuing speed and ecosystem fit |
| All-Python | One language, zero FFI/build scripts | 10×–100× slower simulation loop unless heavily C-extended | Early proof-of-concept before scale matters |
| Rust/C++ + PyO3/Cython | Maximum peak speed, zero GC pauses, memory safety (Rust) | Steeper learning curve, longer compile times | Ultra-high-throughput production simulators |
| React + Canvas Hybrid | Cleaner declarative UI state for complex menus/panels | Extra bundle/dependency churn for just 3 modals and a sidebar | Complex multi-page web apps or rich dashboards |

- **Verdict:** Pragmatic and well-suited to the team's goals. Adding React for three modals and a HUD dock would be unnecessary weight. The main real cost is **cross-language contract drift** (no shared schema generator across Go, Python, and TS).

---

### Decision 3 — Communication Protocols: WebSocket Full Snapshots + HTTP `/api/obs` + C ABI

- **Choice & Motivation:** Live UI uses persistent WebSocket pushing **full** JSON state snapshots; the Live Agent mixes WebSocket snapshots with HTTP `GET /api/obs` for tensors; training uses an in-process C ABI. **Documented:** full snapshots simplify reconnects; C ABI removes training serialization overhead. **Inferred:** HTTP `/api/obs` lets the agent pull heavy arrays only once per 120 ticks instead of broadcasting them to browsers 30 times per second.
- **Alternatives Explained:**
  - *HTTP Polling Only:* Browser repeatedly requests `GET /state` 30 times/second.
  - *Delta (Incremental) Binary Protocol (e.g., Protocol Buffers / MessagePack):* Send only *what changed* since the previous tick as compact binary bytes.
  - *gRPC (HTTP/2 Binary RPC) for Training:* Keep the Go engine in a separate server process and let Python call it over strongly typed binary network streams.

| Approach | Key Advantages | Key Disadvantages | Best When |
|---|---|---|---|
| **Full WS JSON + HTTP `/api/obs` + C ABI (Chosen)** | Trivial debugging; instant reconnect sync; keeps heavy tensors off browser stream; zero-parse training | High JSON bandwidth at 300 TPS with many viewers; no schema enforcement | Local/small-audience interactive play + fast local RL |
| HTTP Polling Only | Simplest server model; cache-friendly | High header overhead, poor latency, awkward server error push | Low-frequency dashboards (e.g., every 10s) |
| Delta Binary Streaming | Tiny bandwidth; supports hundreds of spectators at high tick rates | Complex catch-up/version-mismatch logic; harder to debug raw frames | Public multiplayer games or large spectator streams |
| gRPC Training Bridge | Typed schemas; engine runs remotely across machines | Serialization + loopback latency slower than in-memory pointers | Distributed multi-node training clusters |

- **Verdict:** Well-calibrated at local scale. The weak spot is **untyped hand-maintained JSON** (dual-case river fields, `add_carriage` payload mismatch), not the choice of WebSocket itself.

---

### Decision 4 — In-Memory RAM State + Plain Local Files (No Database)

- **Choice & Motivation:** Zero database/ORM/cache server. Live cities live exclusively in RAM; trained models and datasets persist as `.pt` (PyTorch pickle-backed zip) and `.npz` (NumPy compressed) files on local disk. **Inferred:** matches disposable RL episodes and local research workflows.
- **Alternatives Explained:**
  - *Embedded Relational DB (e.g., SQLite):* Single-file ACID database inside the server storing game replays, high scores, and metadata.
  - *Client–Server Relational DB (e.g., PostgreSQL):* Dedicated database server for multi-user accounts, match histories, and queries.
  - *Safe Tensor Serialization (e.g., SafeTensors) + MLflow/W&B:* Store pure weight tensors without executable pickle code, paired with a structured experiment tracker.

| Approach | Key Advantages | Key Disadvantages | Best When |
|---|---|---|---|
| **RAM + `.pt`/`.npz` Files (Chosen)** | Microsecond state access; zero ops overhead; native PyTorch tooling | No live-game crash recovery; no queryable history; unsafe pickle load; non-atomic overwrites | Single-researcher RL sandbox with disposable games |
| Embedded SQLite (for metadata/replays) | Zero external server; ACID durability; queryable match logs & leaderboards | Too slow for per-tick physics; adds schema work | Wanting persistent high scores or replay archives locally |
| PostgreSQL | Multi-user ACID transactions, rich indexing & backups | Heavy ops overhead; completely unnecessary for single-city RAM simulation | SaaS platforms with accounts, tournaments, analytics |
| SafeTensors + Atomic Writes | Eliminates arbitrary code execution on load; prevents truncated weights | Separate metadata file needed for optimizer/RNG state | Sharing checkpoints publicly or running long unattended training |

- **Verdict:** Avoiding PostgreSQL is **100% right**. However, keeping non-atomic pickle `.pt` overwrites and lacking a tiny replay/score log is a real reliability/security trade-off once training runs span hours or checkpoints are shared.

---

### Decision 5 — Core Algorithms: Transfer-First A\*, Hierarchical Masked Space, GATv2 + DiffPool + LSTM, PPO + PBRS

- **Choice & Motivation:**
  - *Transfer-priority A\*:* **Documented** — matches authentic *Mini Metro* passenger rules (fewest transfers first, distance second) instead of live wait-time detours.
  - *4,087-action masked hierarchical space:* **Documented** — eliminates illegal moves and counters `76.7%` `InsertStation` slot dominance; `AddCarriage` indexed by line (7) instead of train (28).
  - *3-layer GATv2 + DiffPool + LSTM + Cross-Attention:* **Documented** — handles variable graph sizes, dynamic edge-weighted attention, temporal trends, and pairwise spatial geometry.
  - *PPO + GAE + PBRS + 4-stage expanding curriculum:* **Documented** — stabilizes policy updates, solves delayed credit assignment without altering optimal policy, and prevents catastrophic forgetting across maps.
- **Alternatives Explained:**
  - *Off-Policy Value RL (e.g., DQN — Deep Q-Network):* Stores past transitions in a giant *replay buffer* and reuses them repeatedly to estimate each action's Q-value. (Far more sample-efficient, but notoriously fragile with recurrent memory, giant masked action spaces, and non-stationarity.)
  - *Pure Rule-Based / Combinatorial Optimization (e.g., Simulated Annealing, Genetic Search, Integer Linear Programming):* Searches graph layouts directly with explicit cost formulas—no neural network training required.
  - *Full Autoregressive Pointer Policy:* Generates variable-length multi-step network edits sequentially (pick station → pick neighbor → stop) instead of a fixed 4,087-slot grid.
  - *Flat Vector MLP or Grid CNN:* Simpler neural networks that ignore graph permutation symmetry.

| Design Area | Chosen Approach | Stronger Alternative | Trade-Off Summary |
|---|---|---|---|
| **Routing** | Transfer-penalty A\* | Queue/congestion-aware dynamic routing | Chosen faithfully mirrors *Mini Metro*; dynamic routing could improve throughput but diverges from authentic game rules |
| **Action Space** | 4,087 masked 2-stage hierarchy | Pure autoregressive pointer network | Chosen integrates cleanly with flat PPO buffers; pointer nets handle >30 stations naturally but add sequence-decoding complexity |
| **Backbone** | 3× GATv2 + DiffPool + LSTM | Simpler GNN / Global Attention Graph Transformer | GATv2+DiffPool fits sparse 30-node graphs well; full Graph Transformer captures long-range global links directly (no 3-hop cap) at higher cost |
| **Learning Algo** | On-policy PPO + PBRS | Off-policy RL (DQN/SAC) or pure heuristic search | PPO is far more stable with recurrence & massive masking; heuristics currently beat early RL easily (`resrc/improvements.md`) |
| **Lookahead** | 1-step crisis rerank / 4-horizon arbiter | Full multi-depth MCTS (tree expansion + backprop) | 1-step is fast and simple; full MCTS finds multi-move rebuilds (`remove → redraw → assign train`) but multiplies simulation cost dramatically |

- **Verdict:** The conceptual ML design is **surprisingly mature and research-grade**. Its weaknesses lie in **implementation quality & consistency** (wrong obs indices, scrambled BC edges, hardcoded logit biases mixed with learning, unexecuted/unverified checkpoints) rather than flawed algorithmic selection.

---

### Decision 6 — Concurrency & Execution: Goroutines + Single Dispatcher (Live) / Spawned Processes (RL)

- **Choice & Motivation:** Live server mixes goroutines, channels, a playback mutex, and an atomic pointer swap; training uses asynchronous spawned worker processes with shared memory disabled (**Documented:** avoids Python buffer and POSIX semaphore leaks).
- **Alternatives Explained:**
  - *Single Actor-Owned Event Loop (Server):* Keep *all* live simulator reads, ticks, HTTP `/api/obs` snapshots, and action executions inside **one** goroutine reading from a select loop (no locks needed on the simulator at all!).
  - *Full Mutex Guard (Server):* Protect every access to the simulator with a read–write lock.
  - *Distributed RL Framework (e.g., Ray / RLlib):* Orchestrate worker actors across multiple networked servers.

| Approach | Key Advantages | Key Disadvantages | Best When |
|---|---|---|---|
| **Current Server Model (partial lock)** | Simple initial code | **Actual data races** on simulator slices/maps & closed-channel panic | Never ideal once HTTP + WS run concurrently |
| Single Actor Loop or Mutex (Server) | **Eliminates all data races** cleanly; tiny change | Minor serialization latency per `/api/obs` call (sub-millisecond) | Any Go game server serving concurrent WS + HTTP |
| Spawned `AsyncVectorEnv` (Chosen for RL) | Strong crash/memory isolation; zero semaphore leaks; stdlib Gymnasium | Slightly higher IPC pipe serialization overhead than shared memory | Single-machine RL training up to ~32 CPU cores |
| Distributed Ray Cluster | Scales to hundreds of workers across many machines | Major ops/debugging overhead; overkill for small graphs | Industrial multi-node RL training |

- **Verdict:** Training's spawned-process choice is **sound and well-justified**. The live server's partial locking is **objectively incomplete** and should be replaced by a single-owner event loop or explicit simulator mutex.

---

### Decision 7 — Security, Reliability & Deployment Posture

- **Choice & Motivation:** Open local ports (`0.0.0.0`), zero auth/TLS/rate-limiting, permissive CORS, fixed `2s` retries, pickle-backed checkpoints, and local `Makefile` scripts with zero Docker or CI. **Inferred:** built as a rapid local research prototype, not a hardened web service.
- **Alternatives Explained:**
  - *Loopback-Only Binding (`127.0.0.1`) + Origin Check:* Restrict server access to the local machine only with zero user accounts required.
  - *Containerization (Docker Compose):* Package exact Go, Python, Node, and compiled `.so` versions so anyone runs the stack identically with one command.
  - *Automated CI Workflow:* Automatically build, run Go/Python/TS checks, and verify contracts on every commit.

- **Verdict:** Zero auth/TLS is defensible *strictly on loopback for solo local research*, **but** binding all interfaces (`:6969`, `--host`) with `CheckOrigin: true` creates unnecessary exposure on shared networks. Lack of CI and reproducible builds directly allowed broken scripts and missing local artifacts (`libminimetro.so`, `venv`, `node_modules`) to accumulate.

---

## Part 2 — Honest Evaluation of the System

| Category | Finding | Underlying Cause | Concrete Consequence | Realistic Conceptual Improvement |
|---|---|---|---|---|
| **Correctness** | `add_carriage` UI↔Server payload mismatch | Phase-4 RL refactor changed server to `line_id` without updating UI (`train_id`) or contract tests | Dragging a carriage attaches it to **Line 0** (or fails) instead of the chosen train | Align contract (add `train_id` support or resolve line on UI) + add shared schema/contract tests |
| **Correctness** | `ReverseLine` omits `Progress = 1 - Progress` | Incomplete coordinate inversion math | Mid-segment trains teleport instantly during line-reversal augmentation | Invert `Progress` alongside `Segment` & `Direction` + add spatial-continuity unit test |
| **Correctness** | `ExtendLine` / `InsertStation` unguarded on closed loops; loop wrap edges omitted from ML obs & UI hit-test | Incremental edits added loop support inconsistently across files | Corrupt/unexpected loop edits; GNN is blind to loop closures; users cannot click loop closing segments | Guard loops cleanly + emit wrap edges in observation/hit-test |
| **Correctness** | `generate_expert_dataset.py` scrambles edges; `train_bc.py` overwrites `model_best.pt`; `run_reward_ablations.py` crashes (`KeyError: 'disruption'`); `eval.py` hardcodes `hidden_dim=256` | Zero automated Python tests; manual edits across disconnected scripts | Corrupted BC training data; clobbered RL best checkpoint; broken ablation & 32-dim eval runs | Transpose instead of reshape; write BC to separate filename; track all 8 channels; introspect `hidden_dim`; add smoke tests |
| **Correctness** | Curriculum checks `best_avg_score` instead of `current_avg`; default `--curriculum=True` overrides `--maps` | Subtle trainer wiring bug & CLI precedence | One lucky spike advances stage permanently; `make train` silently starts Berlin-only | Pass current rolling average; make CLI flags explicit & mutually consistent |
| **Correctness** | `agent.py` checks shapes `2:7` instead of `2:12`; `intervention.py` reads stale obs indices (`0:5`, `28`, `globals[8]`) | Observation expanded `5→10` shapes & `29→32` dims without updating downstream readers | Live agent treats rare shapes (`Gem..Oval`) as dead; arbiter misdiagnoses line health | Centralize obs index constants in one shared module/contract |
| **Failure Handling** | Unsynchronized live server simulator & `client.send` close race | Added HTTP `/api/obs` + `atomic.Pointer` without locking interior state or channel close | Data races / fatal server panics under concurrent load or rapid disconnect | Route `/api/obs` & actions through single owner loop or mutex; guard channel closes |
| **Failure Handling** | Silent error swallowing in `StepMacroBreakdown`, C bridge, and `env.py`; no GPU-trainer `Ctrl+C` save | Defensive coding hiding errors instead of surfacing metrics | Invalid RL actions & exceptions vanish silently; interrupted GPU runs lose up to 9 updates | Return/log error counts; add atomic checkpointing + interrupt handler to GPU trainer |
| **Scalability & Perf** | `MaxStations = 30` & `200`-edge buffer mismatch (`numEdges` keeps counting); full-JSON broadcast at 300 TPS | Hardcoded tensor/buffer caps; no delta encoding | AI blind past station 29; risk of >200 edge mismatch; high CPU serialization with many viewers | Clamp `numEdges` cleanly; throttle broadcast FPS (e.g., 30 Hz max even at 300 TPS sim!) |
| **Security & Reliability** | Open network binding, wildcard CORS/WS origin, `weights_only=False` pickle loads, non-atomic saves | Local prototype shortcuts | Hijackable on shared Wi-Fi; arbitrary code exec via untrusted `.pt`; truncated checkpoint on crash | Bind `127.0.0.1` by default, verify `Origin`, use temp-file atomic rename, adopt SafeTensors for weights |
| **Unnecessary Complexity / Coupling** | Both legacy GCN **and** GATv2 trunks live inside one 1,149-line model class; unused `non_spatial_head` slots; hardcoded `-0.75` & `_init_geom_bias` mixed into learned weights; bypassed `DataParallel`; 6-tier rule overrides masking what the neural model actually achieves | Rapid iterative experiments layered in place without pruning old paths | Hard to read, verify, or attribute whether live play performance comes from RL or rules; **double-counted** crowd penalty across Go & Python | Separate legacy model adapter or migrate offline; remove dead slots/bypasses; clearly separate pure RL vs. hybrid evaluation |
| **Incomplete / Drift** | `readme.md`, `resrc/todo.md`, `simulator/libminimetro.h`, `simulator/cmd/main.go`, and untracked `docs/` contradict code | Documentation updated inconsistently with code changes | Misleads new engineers and AI collaborators alike | Generate/verify docs from single source; delete or update stale headers and CLI runner |

---

## Part 3 — Prioritized Redesign Roadmap (Earned by Necessity, Not Hype)

If this project needed to support **substantially higher reliability, larger teams, public demos, or stronger ML rigor**, here is the disciplined order of upgrades—starting with cheap high-impact fixes and delaying heavy infrastructure until actually demanded:

### Priority 0 — Immediate Correctness, Safety & Truthfulness (Hours, Zero New Infra)
1. **Eliminate live server concurrency races:** Wrap simulator access cleanly (or route ticks, actions, and `/api/obs` through one single-owner goroutine) and synchronize client channel closes.
2. **Fix verified cross-boundary & ML bugs:** Align `add_carriage` (`train_id` vs. `line_id`), invert `Progress` in `ReverseLine`, fix loop guards & wrap edges, clamp `numEdges`, fix `generate_expert_dataset.py` transpose, fix `run_reward_ablations.py` `"disruption"` key, fix `agent.py` `2:12` shape slice, fix `intervention.py` obs indices, fix `curriculum.update(current_avg)`, and make `train.py` respect `--maps`/`--map-mode`.
3. **Default to loopback & safe file saves:** Bind `127.0.0.1` by default, add origin validation, and write checkpoints via temp-file + atomic rename.

### Priority 1 — Contract Integrity, Reproducibility & Automated Tests (Days)
4. **Single shared schema / constants:** Generate or validate action offsets, observation feature indices, and JSON DTO definitions from one canonical contract so Go, Python, and TypeScript can never silently drift again.
5. **Real test pyramid + lightweight CI:** Add Go tests for `engine` (`ReverseLine`, `action_space`, `observation`, `Clone`, `gameover`), Go `-race` tests for `server`, Python smoke tests for `env`/`model`/`ppo`/BC/ablations, and TS type-check + contract tests—run automatically on every commit.
6. **Reproducible packaging:** Add a clean Docker/Devcontainer recipe (or pinned lockfile) building `libminimetro.so`, Python deps, and UI deterministically. Remove dead/stale artifacts (`simulator/libminimetro.h`, stale `cmd/main.go`, bypassed `DataParallel` wrapper, unused `counter.ts`).

### Priority 2 — Honest ML Rigor & Performance (Weeks)
7. **Separate pure neural policy from rule overrides & hardcoded priors:** Evaluate pure RL checkpoints transparently against honest baselines, remove undocumented hardcoded penalties when benchmarking learning claims, and add `GradScaler` (for `float16`) or default to `bfloat16`.
8. **Decouple simulation TPS from broadcast FPS:** At `300 TPS` fast-forward, run 10 physics ticks per frame but broadcast to browsers at a smooth `30 Hz`—eliminating 90% of JSON serialization waste immediately without inventing a complex delta protocol.
9. **Safe weight format + structured experiment tracking:** Save pure model weights in SafeTensors (keeping training metadata separately in JSON), commit reproducible eval outputs, and verify actual checkpoint contents.

### Priority 3 — Scale & Multi-User / Distributed Hosting (Only If Usage Demands It)
- **Public multi-player / spectator web demo:** *Now* introduce per-session simulator isolation (or rooms with idle eviction), TLS reverse proxy, auth/rate limiting, and optional delta binary framing—still no microservices needed unless you outgrow one machine.
- **Multi-node distributed RL training:** *Now* replace single-machine `AsyncVectorEnv` with a distributed actor-learner framework (such as Ray/Impala-style learners) streaming batched trajectories across servers.
- **Persistent replays & leaderboards:** *Now* add embedded SQLite (not PostgreSQL until multi-instance horizontally scaled writes exist!).

**What NOT to Add:** Do *not* introduce Kubernetes, Kafka, Redis clusters, microservices, or PostgreSQL to fix problems that are really single-process contract bugs, missing locks, and missing tests.

---

## Architecture-Defense Questions & Hypothetical Redesign Scenarios

Practice defending—and honestly critiquing—the system out loud before checking the guides.

1. **Defense Question — Why Not Microservices?** *"Your system has simulation, routing, WebSockets, UI, and RL. Wouldn't splitting each into its own microservice make the architecture cleaner?"*
   <details><summary>Reasoning Guide</summary>No. Simulation, routing, and RL stepping communicate thousands to millions of times per second over tiny in-memory objects. Splitting them across network hops would destroy throughput, multiply failure modes, and add serialization/ops complexity—with zero multi-team or independent-scaling benefit. Decoupled internal modules behind two thin adapters achieve clean separation at microsecond speed.</details>

2. **Defense Question — Why Keep Both Python and Go?** *"Maintaining two languages caused contract drift. Would rewriting everything in Python be better?"*
   <details><summary>Reasoning Guide</summary>Pure Python would sacrifice massive simulation speed required for RL rollouts and multi-agent lookahead, while Go lacks PyTorch's mature GPU/autodiff ecosystem. The real mistake wasn't choosing Go + Python—it was skipping a single canonical schema/constant test suite across the C and JSON boundaries.</details>

3. **Defense Question — Is the Live AI Really Deep RL?** *"If a reviewer asks whether your live browser agent proves deep RL works well, what is the honest answer?"*
   <details><summary>Reasoning Guide</summary>No—not on its own. The live agent wraps stochastic neural predictions inside 6 deterministic rule-based override tiers (plus fixed reward priorities and hardcoded model logit priors). Honest scientific reporting requires evaluating the *pure* neural policy separately from the hybrid rule wrapper and verifying committed checkpoints directly.</details>

4. **Redesign Scenario A — Public Demo for 5,000 Simultaneous Users:** A university features this game on its homepage; 5,000 visitors open the browser to play their own cities at once. What breaks first, and what minimal redesign handles it?
   <details><summary>Reasoning Guide</summary>Today's single shared backend city crashes/collides immediately (every user fights over one map, no auth/rate-limiting, exposed restarts). Minimal redesign: either (1) compile the pure Go simulation engine to WebAssembly so each browser runs its own local city at zero server cost (serving static assets over a CDN), or (2) allocate isolated per-session rooms behind a TLS reverse proxy with idle timeouts, origin checks, and rate limits.</details>

5. **Redesign Scenario B — 100× Faster Research Training Across 8 Servers:** Your lab wants to train a 10× larger Graph Transformer across 8 GPU/CPU machines overnight. Which three architectural assumptions in today's design must change?
   <details><summary>Reasoning Guide</summary>(1) Single-machine `AsyncVectorEnv` pipes must become a distributed actor–learner transport spanning machines. (2) Bypassed `DataParallel` must be replaced with real Distributed Data Parallel (DDP) / proper mixed-precision scaling. (3) Non-atomic local `.pt` writes must move to atomic, versioned, SafeTensors + shared object storage with worker supervision and automatic respawn on crashes.</details>

6. **Redesign Scenario C — Guaranteeing Zero Rule Drift Between UI, Server & AI:** How would you eliminate bugs like `add_carriage` (`train_id` vs. `line_id`), `agent.py` slicing `2:7` instead of `2:12`, and `intervention.py` reading stale obs indices permanently?
   <details><summary>Reasoning Guide</summary>Define one machine-readable specification (e.g., JSON Schema / code-generated constants) for WS action envelopes, observation column indices, and action slice bounds—generate Go, TypeScript, and Python constants from it, and run cross-language round-trip contract tests in CI on every commit.</details>

