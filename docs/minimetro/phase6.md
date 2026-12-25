# Phase 6 — Data Architecture, Storage Models & State Lifecycles (`mini-metro`)

> **How to Read This Document:** This guide treats `mini-metro` through the lens of a database systems and software architecture professor. **First, an honest headline:** this system contains **no database server** (no PostgreSQL, SQLite, or Redis), no SQL queries, and no schema-migration tool. Instead, it manages rich, fast-changing state entirely in computer memory alongside plain binary files on local disk. Understanding *why* it makes that choice—and which classical database guarantees it *keeps*, *approximates*, or *gives up*—is the fastest way to grasp how data moves, stays consistent, and survives (or vanishes) here. No prior database knowledge is assumed, and every concept is explained before connecting it to the project.

---

## 1. Foundational Data & State-Management Concepts (Zero Prior DB Background)

Before mapping this project's data, we need eight core ideas from database and state-management theory:

- **Entity & Relationship:** An *entity* is a distinct kind of thing the system tracks (such as a station, a train, or a passenger). A *relationship* describes how many of one entity connect to another—for example, *one* metro line carries *many* trains (*one-to-many*), while *many* stations can be served by *many* lines (*many-to-many*).
- **Referential Integrity & Keys:** Every record usually has a unique identifier (a *key*), and a link pointing to another record's key acts like a *foreign key*. **Referential integrity** is the guarantee that you never hold a dangling reference—for instance, a train never claims to run on a line that no longer exists, and a line never references a deleted station.
- **Authoritative State vs. Derived Views (Projections):** *Authoritative state* is the single true record you mutate when something happens. A *derived view* (or *projection*) is a read-only summary computed from authoritative state—such as a routing graph, a snapshot sent to a screen, or a numerical matrix fed to an AI. If a view gets out of date, you rebuild it from the source of truth rather than editing the view directly.
- **Caching & Cache Invalidation:** Computing a derived view repeatedly can be wasteful, so systems save (*cache*) the result and reuse it. The hardest part is **cache invalidation**: knowing *when* the source data changed so you discard the stale copy and rebuild it.
- **Transactions & Atomicity:** A *transaction* groups several updates into one all-or-nothing unit (*atomicity*). When transferring money, deducting from Account A and crediting Account B must either *both* succeed or *both* fail—never leaving the system halfway updated.
- **Isolation & Locking:** When two tasks access the same data at once, *isolation* stops them from seeing half-finished edits or corrupting shared structures—typically enforced with *locks* (forcing exclusive turn-taking) or single-threaded ownership.
- **Ephemeral vs. Durable Storage & Crash Recovery:** Data in **RAM** (working memory) is blazingly fast but *ephemeral*—it vanishes the moment a process stops or loses power. Data written to **disk** is *durable*. True crash-safe durability writes to a temporary file or log first and swaps it in atomically (*write-ahead / atomic commit*) so a crash mid-write never corrupts the previous good copy.
- **Schema Evolution & Migration:** Over time, the shape of saved records changes (for example, adding a new feature column). *Schema migration* converts old saved files into the new layout so older artifacts remain readable.

---

## 2. The Five Categories of Information Managed by the System

The project handles five conceptually distinct kinds of data, each with its own lifetime, owner, and format:

| Data Category | What It Represents | Where It Lives | Lifetime |
|---|---|---|---|
| **1. Static Reference Presets** | City geographies (4 maps), station shape catalogs (10 shapes), starting resource rules, default physics & scoring constants | Embedded in program memory | Constant across runs (unless overridden per simulator) |
| **2. Live Authoritative City State** | Stations, queues, lines, tunnels, trains, riders, resources, clock, score, pending rewards, scheduled events, randomness generator | Process RAM (Backend Server or each Worker) | One game session; **lost on stop/restart** |
| **3. Derived Caches & Projections** | Cached routing adjacency graph, live JSON state snapshots, vectorized AI tensor arrays, boolean legality masks, browser animation history | RAM (rebuilt on change or every step) | Milliseconds to seconds; safely regenerable |
| **4. Ephemeral Runtime & Coordination State** | Open WebSocket client sets, bounded action/message queues, server playback flags (`paused`, `tps`, `ai_enabled`), LSTM working memory, PPO rollout buffers, handle lookup registry | Process RAM | Active connection, training epoch, or episode |
| **5. Durable Offline Artifacts** | Saved neural-network checkpoints (weights, optimizer, curriculum, RNG state), compressed expert demonstration datasets, TensorBoard metric logs | Local disk (plain files) | Persists across restarts until pruned or deleted |

### Why No Database or Cache Server Is Used

A relational database shines when millions of concurrent users need durable, searchable, multi-table queries that survive server crashes. Here, the opposite trade-off dominates: a reinforcement learning trainer needs to mutate a tiny city (≤30 stations, ≤7 lines, ≤28 trains) **millions of times per minute** inside a single worker's memory with microsecond latency. Routing every train tick through disk writes or database SQL queries would slow training by orders of magnitude while solving a persistence problem the project does not have—completed games are intentionally disposable, and only trained AI artifacts need to outlive a process.

---

## 3. Core Entities, Relationships & Conceptual Records

```mermaid
erDiagram
  CITY_WORLD ||--|{ STATION : contains
  CITY_WORLD ||--o{ WATER_BODY : "constrained by"
  CITY_WORLD ||--|| RESOURCE_POOL : tracks
  CITY_WORLD ||--o{ SCHEDULED_EVENT : queues
  CITY_WORLD ||--o{ REWARD_OFFER : "freezes for"
  CITY_WORLD ||--o{ METRO_LINE : contains
  CITY_WORLD ||--o{ TRAIN : deploys
  METRO_LINE }o--|{ STATION : "stops at (ordered list)"
  METRO_LINE ||--o{ TRAIN : "assigned to"
  STATION ||--o{ PASSENGER : "waits in queue"
  TRAIN ||--o{ PASSENGER : "rides onboard"
  TRAINING_RUN ||--o{ CHECKPOINT : saves
  TRAINING_RUN ||--o{ METRIC_LOG : emits
  EXPERT_DATASET ||--o{ TRANSITION : stores
```

### Why Each Major Entity Exists (With Concrete Example Records)

Instead of code structs or SQL DDL, below are realistic **conceptual example records** showing what each entity actually holds:

- **City World (Session Root):** Owns the simulation clock, score, alive flag, map preset name, topology version counter, active random stream, and all child entities below.
  > *Example:* `Map: "London" | Tick: 4215 | SimTime: 140.5s | Score: 34 | Alive: true | TopologyVersion: 7 | MaxTrainsPerLine: 4`
- **Water Body (Geography Constraint):** Either a thick river segment (two endpoints + width) or a closed polygon (ordered corner points). Exists so tunnel charges and safe station placement enforce city geography.
  > *Example:* `River Thames Seg 1 | From: (0, 40) -> To: (30, 45) | Width: 6.0`
- **Station:** Represents a passenger hub with a fixed shape (one of 10), map coordinates, capacity (`6` normal, `18` interchange), waiting queue, overcrowding timer (`-1` inactive, else `0..47s`), and smoothed queue-growth metric (computed internally, never exported to AI).
  > *Example:* `Station #2 | Shape: Square | Pos: (80, 25) | Interchange: false | Capacity: 6 | Queue: 4 riders | OvercrowdTimer: -1.0s`
- **Metro Line:** An ordered list of station IDs representing a transit corridor, paired with a matching per-segment tunnel flag list, loop toggle flags (open vs. closed circular line + wrap-edge tunnel), a removed/reusable flag, and modification timestamps (for loop cooldowns).
  > *Example:* `Line #0 | Stops: [0, 1, 2] | Tunnels: [true, false] | Loop: false | Removed: false | LastLoopToggleTick: 0`
- **Train (Locomotive + Carriages):** A movable vehicle bound to one line, tracking its current station index (*segment*), fractional progress along that leg (`0.0..1.0`), direction (`+1/-1`), carriage count (each adds `6` seats), dwell/service timers, onboard passengers, and an active/reusable slot flag.
  > *Example:* `Train #0 | Line: 0 | Segment: 1 | Progress: 0.42 | Dir: +1 | Carriages: 2 (12 seats) | Load: 5 riders | Active: true`
- **Passenger:** Exists solely to measure demand and throughput. Stores a unique incrementing ID, target **shape** (not a specific station ID—any station of that shape satisfies them!), and spawn tick.
  > *Example:* `Passenger #184 | Wants: Square | SpawnTick: 3910 | Location: Waiting at Station #0`
- **Resource Pool:** Tracks indivisible unspent budget tokens: lines, locomotives, tunnels, carriages, and interchanges.
  > *Example:* `Lines: 1 | Trains: 2 | Tunnels: 2 | Carriages: 1 | Interchanges: 0`
- **Scheduled Event & Reward Offer:** Ordered future timestamps (`EventSpawnStation`, `EventReward`) and the pair of upgrade cards currently freezing the city until chosen.
  > *Example:* `Next Spawn: Tick 4500 | Next Reward: Tick 8400 | Pending Cards: [Line, Tunnel]`
- **ML Artifacts (Checkpoints, Expert Datasets, Metric Logs):** Store long-lived learning state outside any single city run.
  > *Example Checkpoint:* `Run: minimetro_ppo_local | Update: 18 | GlobalStep: 36,112 | CurriculumStage: 3 | BestRollingScore: 133.7 | Weights + Optimizer + RNG`

*(Notice the interesting relationship modeling choices: **Passenger → Destination** points to a **shape category**, not a station foreign key, because any alive station of that shape counts as delivery. **Metro Line → Station** is stored as an ordered array of integer IDs rather than a separate join table, preserving stop sequence naturally—which is essential for train movement and loop wrapping.)*

---

## 4. Ownership, Control & CRUD Matrix

In healthy data architecture, every piece of data has **one clear owner** allowed to mutate it.

| Information Type | Single Authoritative Owner | Who Can Read It | Who Can Mutate It |
|---|---|---|---|
| Live City World & all child entities | Simulation Core (inside Backend Server or Worker) | Server snapshot builder, Browser (via copy), Live Agent (via API), Python Env (via C copy) | **Only** Simulation Core tick/action handlers *(caveat: server lacks lock across goroutines)* |
| Playback flags (`paused`, `tps`, `ai_enabled`) | Backend Server control state | Tick loop, Broadcast snapshots, Browser, Live Agent | Server command handler (under mutex) |
| Cached routing graph | Simulation Core (derived) | Router, Connectivity scorer, Observation builder | Lazily rebuilt only by Simulation Core when topology version changes |
| Browser snapshot & animation history | Browser Tab (local replica) | Renderer, Interpolator, HUD | Replaced solely on incoming WebSocket snapshots |
| Handle registry (`integer -> simulator`) | Native Bridge (process-global) | C API calls inside that process | Create / Clone / Free (under read–write lock) |
| Training weights, optimizer & curriculum state | Training Coordinator Process | Checkpointer, Rollout actors, TensorBoard | PPO Optimizer & Curriculum Manager |
| Saved `.pt` / `.npz` / event log files | Local Filesystem | Training resume, Live Agent, Eval, BC, TensorBoard | Training/BC/migration scripts |

### Conceptual CRUD (Create, Read, Update, Delete) Summary

| Entity | Create | Read | Update | Delete / Reclaim |
|---|---|---|---|---|
| **Station** | Starter map setup or scheduled spawn every 30s | Renderer, router, obs builder, overcrowding check | Queue appends/pops, timer updates, interchange upgrade | **Never deleted** during a game (discarded only on restart) |
| **Metro Line** | `AddLine` (reuses removed slot if free) | Router, renderer, mask, train mover | Extend, insert, shorten, close/open loop, reverse | Soft-deleted (`Removed = true`), cleared, slot reused |
| **Train** | Auto-spawned with `AddLine` or `AddTrain` (reuses inactive slot) | Renderer, overcrowding pause check, boarding | Position/progress, direction, dwell, carriages, line transfer | Soft-deleted (`Active = false`), cleared, slot reused |
| **Passenger** | Random spawn per tick at alive stations | Queue renderer, boarding filter, obs counts | Moves Station Queue ↔ Train (on board, transfer, disembark) | **Hard-deleted** on delivery (`Score++`) or game reset |
| **Checkpoint** | Saved periodically, on new best score, end of run, or crash | Training resume, live agent, eval, migration | Overwritten in place on same filename (non-atomic!) | Old numbered snapshots pruned by GPU trainer only (keeps last 5) |
| **CGO Handle** | `Create` or `Clone` simulator call | Every `Step`, `Obs`, `Mask` call | Target simulator mutates internally | Explicit `Free` deletes entry from handle registry |

---

## 5. Data Transfer & Format Transformations

As information crosses architectural boundaries, its representation changes purposefully to balance speed, readability, and decoupling:

```mermaid
flowchart LR
  Core["Authoritative City State\n(in-memory Go objects:\nslices, structs, graph maps)"]
  DTO["Live Snapshot JSON\n(camel/snake keys, river dual-case;\nWebSocket text frame)"]
  ObsAPI["Observation JSON\n(flat float/int/bool arrays;\nHTTP /api/obs)"]
  CABI["Flat Raw Memory Buffers\n(float32, int32, uint8 pointers;\nzero-parse C ABI)"]
  Tensors["Batched ML Tensors\n(nodes [B,30,32], edges [B,2,200],\nglobals [B,23], mask [B,4087])"]
  Files[("Disk Files\n(.pt zip, .npz compressed,\nTensorBoard event logs)")]

  Core -->|"Snapshot builder\n(every tick)"| DTO
  Core -->|"Observation projector\n(on poll)"| ObsAPI
  Core -->|"Observation projector\n(in-process copy)"| CABI
  CABI -->|"Worker pipes"| Tensors
  ObsAPI -->|"JSON decode"| Tensors
  Tensors -->|"Checkpoint / save"| Files
  DTO -->|"Browser updates"| Screen["Canvas Pixels + HUD"]
```

Three subtle **data-format contracts** explain real bugs in this system:
1. **Untagged river/position JSON keys:** Internal geometry structs lack explicit lowercase JSON tags, so serialized snapshots emit capitalized keys (`X`, `Y`, `From`, `To`) while other DTOs use lowercase (`x`, `y`). The browser type layer defensively accepts both casings.
2. **Positional vs. enum reward card keys:** Reward choices are encoded as positional indices (`0` = first card, `1` = second card), *not* upgrade type enum values (which also happen to start at `0` and `1`). Confusion between the two caused historical bugs.
3. **Edge-tensor shape orientation:** Inside the simulation wrapper, edges are transposed to `(2, 200)` (two rows: sources and destinations), whereas raw C/JSON buffers are flat `(200, 2)` pairs. The offline expert dataset generator accidentally called `reshape(200, 2)` instead of `transpose`, scrambling edge pairs in recorded `.npz` files!

---

## 6. Caching, Transactions, Consistency & Synchronization

| Database Concept | What It Guarantees in Ideal DBs | Actual Reality in `mini-metro` |
|---|---|---|
| **Caching & Invalidation** | Fast reads; never serves stale data after writes | **Implemented (lazy versioned cache):** Routing graph caches adjacency + edge-to-line maps and rebuilds whenever `graphVersion != TopologyVersion`. *(Every track mutation bumps `TopologyVersion`.)* |
| **Atomicity (Transactions)** | Multi-step updates commit completely or roll back completely | **Approximated manually:** Every action handler validates *all* constraints (alive, unique, trains, tunnels, lines) **before** mutating state. No rollback log is needed because no mutation occurs until checks pass. *(Exception: UI carriage transfer sends two separate WS messages—`remove_carriage` then `add_carriage`—which are NOT atomic together!)* |
| **Consistency (Integrity)** | Foreign keys & invariants never break | **Strong inside engine, weaker across boundaries:** Integer IDs stay valid via soft-delete + slot reuse and train index remapping. **Known gaps:** (1) `ReverseLine` fails to invert train `progress`; (2) `ExtendLine`/`InsertStation` omit loop guards; (3) exported ML edges omit closed-loop wrap segments; (4) `add_carriage` UI sends `train_id` while server reads `line_id` (defaults to `0`). |
| **Isolation & Locking** | Concurrent readers/writers cannot corrupt state | **Split posture:** CGO handle map uses a read–write lock (safe per-worker isolation). Backend server uses a mutex for playback flags and an atomic pointer for map swaps, **but leaves the simulator's internal slices/maps unlocked** across tick loop, action dispatcher, and HTTP `/api/obs`—a real data-race hazard. |
| **Durability & Crash Recovery** | Committed changes survive power loss/crash | **Zero durability for live games** (RAM only). **Partial durability for ML:** periodic/best/emergency `.pt` saves overwrite target files non-atomically (no temp-file rename or checksum). |

### Data Validation & Security Boundaries

Validation happens at two distinct layers:
- **Authoritative domain validation** inside the Simulation Core rejects invalid IDs, dead/duplicate stations, unaffordable tokens, over-limit trains (`>4/line`), shortening loops or 2-station lines, and wrong reward indices—leaving state unchanged on rejection.
- **Transport safety bounds** on the server cap incoming WebSocket messages at `4,096` bytes, action queue at `512`, outbound client queue at `256`, and idle silence at `60` seconds.
- **What is NOT present:** No user authentication, no role/row-level security, no TLS encryption, no origin restrictions (all origins allowed), and **no safe-deserialization sandbox** (model checkpoints load pickle-backed archives with arbitrary code-execution trust assumptions).

---

## 7. Complete Lifecycles of Every Major Stateful Entity

### 7.1 Game Session / City World

```mermaid
stateDiagram-v2
  [*] --> Initialized: "Preset map + seed\n(3 stations, 3 lines, 3 trains,\n0 or 3 tunnels)"
  Initialized --> Running: "First tick (live not paused)"
  Running --> Paused: "Player clicks Pause"
  Paused --> Running: "Player clicks Play / Fast"
  Running --> RewardFrozen: "EventReward fires\n(+1 train, 2 cards offered)"
  RewardFrozen --> Running: "ChooseReward(0 or 1)"
  Running --> GameOver: "Any station timer <= 0\n(Alive = false)"
  GameOver --> [*]
  Running --> [*]: "Restart / Select Map\n(old world discarded)"
  Paused --> [*]: "Restart / Select Map"
```
- **Terminal condition:** Either `Alive` flips to `false` (freezes physics permanently until replaced) or the session is discarded via restart/map switch/process exit. Nothing is archived to disk on game end.

### 7.2 Station
- **Possible states:** *Normal* (`timer = -1`, `queue <= cap`), *Grace* (`45 < timer <= 47`, visually calm), *Overcrowding Countdown* (`0 < timer <= 45`, ring visible, turns red above 70%), *Paused at Platform* (dwelling train freezes timer), *Recovering* (`queue <= cap`, `timer` climbs back toward `47`), and *Upgraded Interchange* (orthogonal permanent flag raising `capacity: 6 → 18` and halving dwell/service times).
- **Triggers:** Spawns on map init or every 900 ticks; transitions driven by `len(Queue)` vs `Capacity` and train dwell state.
- **Terminal condition:** Never individually deleted; lives until the City World ends (triggering `GameOver` if its timer hits `0`). *(See Phase 4 Flow 8 for the full overcrowding state diagram.)*

### 7.3 Metro Line

```mermaid
stateDiagram-v2
  [*] --> AvailableToken: "In Resource Pool"
  AvailableToken --> ActiveLinear: "AddLine (>=2 stops + 1 train)"
  ActiveLinear --> ActiveLinear: "Extend / Insert / Shorten\n(>=2 stops)"
  ActiveLinear --> ActiveLoop: "CloseLoop (>=3 stops)"
  ActiveLoop --> ActiveLinear: "OpenLoop (refund wrap tunnel)"
  ActiveLinear --> RemovedSlot: "RemoveLine (refunds + dump riders)"
  ActiveLoop --> RemovedSlot: "RemoveLine (refunds + dump riders)"
  RemovedSlot --> ActiveLinear: "Slot reused by future AddLine"
```
- **Valid triggers:** `AddLine`, `ExtendLine`, `InsertStation`, `ShortenLine`, `CloseLoop`, `OpenLoop`, `RemoveLine` (with 900-tick RL cooldown and 1,800-tick `-0.50` engine penalty on rapid loop toggles).
- **Terminal condition:** A line slot is never permanently destroyed; `Removed = true` clears stations, tunnels, and flags so future `AddLine` calls reuse the same compact ID (`0..6`).

### 7.4 Train (Locomotive + Carriages)

```mermaid
stateDiagram-v2
  [*] --> AvailableToken: "In Resource Pool"
  AvailableToken --> Running: "AddTrain or auto-spawned\nwith AddLine (1 base carriage)"
  Running --> Dwelling: "Arrives at terminal or\nstop needing service"
  Dwelling --> Servicing: "dwell_remaining == 0\n(0.4s / 0.2s hub)"
  Servicing --> Running: "No more work or train full"
  Running --> Running: "AddCarriage / RemoveCarriage /\nRepositionTrain"
  Running --> InactiveSlot: "Line removed (refunds train\n& extra carriages; riders dumped)"
  Dwelling --> InactiveSlot: "Line removed"
  Servicing --> InactiveSlot: "Line removed"
  InactiveSlot --> Running: "Slot reused by next spawn"
```
- **Note on slot reuse:** Reusing a train ID across different lines forces the browser interpolator to track `line_id` alongside `id` so a freshly reactivated train does not visually streak across the map from its old line.

### 7.5 Passenger

```mermaid
stateDiagram-v2
  [*] --> WaitingAtStation: "Spawns with target shape\n(not origin's shape)"
  WaitingAtStation --> RidingTrain: "FIFO-eligible train\nserves destination/transfer"
  RidingTrain --> WaitingAtStation: "Must transfer OR line\nshortened/removed"
  RidingTrain --> Delivered: "Arrives at matching shape\n(Score++ -> deleted)"
  Delivered --> [*]
```
- **Creation & deletion:** Born with a monotonically increasing ID; permanently deleted from memory the moment they alight at any station matching their desired shape. No historical trip log is retained.

### 7.6 Weekly Reward Offer
- **States:** *Scheduled* (sitting in Event Scheduler for `Tick + 4200`) → *Offered / Frozen* (`PendingRewardChoices` holds 2 distinct cards, halting physics and blocking non-reward RL actions) → *Resolved* (`ChooseReward(0 or 1)` grants tokens, clears list, unfreezes city).
- **Invariant:** A pending offer is never overwritten by a later scheduled event (guard check prevents silent loss).

### 7.7 ML Training Run & Saved Checkpoint

```mermaid
stateDiagram-v2
  [*] --> FreshModel: "Random weights (no ckpt found)"
  FreshModel --> PeriodicSnapshot: "Every 10 updates (GPU) /\nevery update (local CPU)"
  PeriodicSnapshot --> BestCheckpoint: "Rolling avg score beats\nall-time best (>=5 eps)"
  PeriodicSnapshot --> Pruned: "GPU trainer keeps last 5\nnumbered checkpoints only"
  Pruned --> [*]
  FreshModel --> EmergencySave: "Ctrl+C / Exception\n(local CPU trainer only)"
  PeriodicSnapshot --> FinalSave: "Normal run exit\n(raw weights only)"
  BestCheckpoint --> Migrated: "Offline migration script\n(tags version 2.0)"
  BestCheckpoint --> OverwrittenByBC: "BC trainer overwrites\nmodel_best.pt unconditionally!"
```
- **Survival guarantees:**
  - *GPU trainer:* Periodic numbered snapshots every 10 updates (last 5 kept), `model_best.pt` never auto-pruned, `model_final.pt` on normal exit. **No** interrupt/crash emergency save!
  - *Local CPU trainer:* Saves every update (never pruned!), saves `checkpoint_interrupted.pt` / `checkpoint_error.pt` on `Ctrl+C` or crash, and writes `model_final.pt` in cleanup.
  - *BC trainer caveat:* Overwrites `model_best.pt` based on supervised validation accuracy with a hardcoded `best_avg_score = 150.0`—potentially clobbering a stronger RL checkpoint!

### 7.8 Client WebSocket Connection & CGO Simulator Handle
- **WebSocket Connection:** *Connecting* → *Registered & Open* (read/write pumps live, ping every `54s`, read deadline `60s`) → *Closed / Unregistered* (channel closed by Hub) → *Backoff Retry (`2s`)* → *Connecting* (browser & live agent retry indefinitely).
- **CGO Simulator Handle:** *Allocated* (`nextHandle++`, monotonically increasing integer starting at `1`, **never reused**) → *Active* (used across `Step`, `Obs`, `Mask`, `Clone` producing a distinct new handle) → *Freed* (removed from registry map; future lookups see `nil` and safely return `done=1` or no-op). Forgetting to call `Free` leaks RAM permanently!

---

## 8. Actual Guarantees vs. Ideal-System Assumptions

| Question | Ideal Production System | What `mini-metro` Actually Provides |
|---|---|---|
| If the backend crashes mid-game, does my city resume? | Persists events/snapshots to disk | **No.** City is 100% ephemeral RAM; restarts begin a brand-new seeded map. |
| If training crashes mid-save, is the previous checkpoint safe? | Atomic temp-file write + rename + checksum | **No.** Writes overwrite target `.pt` files directly; only older numbered snapshots (if any) remain intact. |
| Can two concurrent requests corrupt the live city? | Serialized or mutex-isolated access | **Possible.** Live server reads/writes the simulator across goroutines without a mutex. |
| Does closing a simulation handle free memory immediately? | Automatic lifetime / explicit RAII | **Yes if freed.** Python `close()` calls `FreeSimulator`; callers that forget `close()` leak handles in Go's registry map. |
| Are older checkpoints cleanly migrated? | Versioned schema migrations | **Partial.** Loader mutates state dicts dynamically (padding/cloning uninitialized heads); separate migration CLI writes `version: "2.0"`. |
| Are offline BC datasets guaranteed structurally valid? | Validated schema & round-trip tests | **No.** Known `.reshape(200, 2)` bug scrambles saved graph edges in `.npz` files. |

---

## Data Lifecycle, Consistency & Recovery Questions

Test your understanding before checking the hints:

1. **Why No Database:** Why would putting stations, queues, and trains inside PostgreSQL actively harm this project's primary AI goal?
   <details><summary>Check</summary>Reinforcement learning executes millions of microsecond-scale city steps inside parallel workers. Disk/network database round-trips would bottleneck training by orders of magnitude while adding unneeded durability for intentionally disposable game episodes.</details>

2. **Soft Delete vs. Hard Delete:** Which entities are *hard-deleted* when finished, which are *soft-deleted and recycled*, and why does the project treat Metro Lines and Trains differently from Passengers?
   <details><summary>Check</summary>Passengers are hard-deleted on delivery (only `Score` remains) because nothing points to a passenger's ID. Metro Lines and Trains are soft-deleted and slot-recycled so their IDs remain bounded within fixed spaces (`MaxLines = 7`, compact IDs for RL masks, colors, and arrays), while CGO handles increment monotonically without reuse to avoid stale-handle aliasing.</details>

3. **Non-Atomic UI Transfers:** Explain why dragging an extra carriage from Train 0 to Train 1 in the browser is **not** an atomic transaction—and what actually happens right now.
   <details><summary>Check</summary>The browser sends two independent WebSocket commands: `remove_carriage` on Train 0, then `add_carriage` on Train 1. First, they are not rolled back together if the second fails; second, because the server reads `line_id` instead of `train_id`, the second command silently targets Line 0 instead of Train 1's line!</details>

4. **Lazy Cache Invalidation:** How does the engine avoid rebuilding the routing graph on every physics tick without ever serving stale routes after a track edit?
   <details><summary>Check</summary>Every track-mutating action increments `TopologyVersion`. Before routing or scoring, the engine compares `graphVersion` with `TopologyVersion` and rebuilds the adjacency graph only when they differ.</details>

5. **Crash Survival Comparison:** Compare what survives if you hit `Ctrl+C` during (a) a live browser game, (b) a GPU training run at update 14, and (c) a local CPU training run at update 14.
   <details><summary>Check</summary>(a) Nothing survives—city state is RAM-only. (b) Update 10 numbered checkpoint and latest `model_best.pt` survive (no emergency interrupt save in GPU trainer). (c) Every update through 13, `checkpoint_interrupted.pt` (with RNG & optimizer state), latest `model_best.pt`, and `model_final.pt` written in cleanup all survive.</details>

6. **Referential Integrity on Removal:** If Station 2 appears in Train 0's path and Line 0 is removed while 4 passengers are onboard, how does the system prevent orphaned passengers and dangling references?
   <details><summary>Check</summary>RemoveLine refunds line/tunnels/carriages/trains, moves every onboard passenger onto the nearer alive station endpoint of the train's segment, resets and deactivates Train 0 (`LineID = -1`), clears Line 0's station/tunnel slices (`Removed = true`), and bumps `TopologyVersion` so the cached routing graph drops all edges immediately.</details>

