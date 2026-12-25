# Phase 1 — Architectural Investigation & Repository Dossier (`mini-metro`)

> **Purpose & Durability Note:** This document is a self-contained, code-verified architectural baseline of the `mini-metro` repository at commit `4b4fa3d`. It is written to serve as durable context for subsequent learning phases, including in a completely new AI conversation with zero prior context. Every factual claim below was verified directly against the source code, build scripts, or executed verification commands unless explicitly tagged otherwise.

---

## Status Classification Legend

Throughout this document, capabilities and findings are explicitly classified using four statuses:

- **`[IMPLEMENTED]`** — Fully implemented in active source code and reachable from an entry point (note: static verification vs runtime verification is noted in §12–§13).
- **`[PARTIAL]`** — Exists in source code but is incomplete, buggy, inconsistent across boundaries, bypassed by defaults, or only wired into secondary scripts.
- **`[PLANNED/UNIMPLEMENTED]`** — Documented in `readme.md`, `prd.md`, `resrc/*.md`, or comments, or stubbed/referenced, without corresponding working implementation in the codebase.
- **`[INFERRED/UNCERTAIN]`** — Cannot be definitively proven from static source inspection or read-only checks performed in this environment (e.g., contents of binary `.pt` checkpoints, runtime UI/ML behavior without installed dependencies).

---

## 1. Snapshot Metadata & Executive Summary

| Attribute | Verified Value |
|---|---|
| **Repository Root** | `/home/leomarshall/mini-metro` |
| **Git HEAD** | `4b4fa3d` (`master`, `origin/master`, `origin/HEAD`) — `"update readme"` (modifies `readme.md` only, ahead of `1d94e8a` PR #8) |
| **Untracked Paths** | `docs/` (9 Markdown files, internal links refer to `mds/`), plus this newly created `learn/phase1.md` |
| **Toolchain Observed** | `go1.27.3-X:nodwarf5 linux/amd64`, Node `v26.12.0`, npm `12.2.1`, Python `3.14.8` (system; no `torch` installed) |
| **Missing Local Artifacts** | `ml/libminimetro.so` (not built), `ml/venv/` (absent), `ui/node_modules/` (absent) |
| **Total Investigated Source** | 18,758 LOC across 67 source/test/markup/style files (`simulator/`, `ml/`, `ui/`) |

### What This Repository Actually Is

`mini-metro` is a **three-tier simulation, visualization, and reinforcement learning (RL) testbed** inspired by *Mini Metro*:

1. **Go Simulation Engine, CGO Library & WebSocket/HTTP Server (`simulator/`)** — Deterministic 30 Hz transit simulation (4 city maps, 10 station shapes, thick river & polygon water geometry, A\* passenger routing, acceleration/corner train physics, weekly reward freeze cycle, overcrowding game-over, 13 `ApplyAction` mutations, 4,087 discrete RL actions, vectorized graph observations, deep cloning). Exposed via:
   - Live HTTP/WebSocket server on `:6969` (`simulator/cmd/server/main.go`, `simulator/server/`).
   - CGO C-shared library (`simulator/c_api/main.go`, 13 exported C functions → `ml/libminimetro.so`).
   - Standalone (stale) CLI integration runner (`simulator/cmd/main.go`).
2. **TypeScript + HTML5 Canvas Web Frontend (`ui/`)** — Vanilla TypeScript + Vite client connecting to `ws://<host>:6969/ws`. Renders water, octilinear parallel-offset metro lines, 10 station glyphs with radial overcrowding timers, interpolated trains/carriages, and interactive mouse/touch drag controls (`DragHandler`) plus modal HUD controls (`HUD`).
3. **Python / PyTorch RL & Tooling Stack (`ml/`)** — Wraps `libminimetro.so` via `ctypes` in a Gymnasium env (`MiniMetroEnv`) with optional PBRS shaping. Defines a 3-layer GATv2 (or legacy 3-layer GCN) + DiffPool + LSTM actor-critic (`MiniMetroActorCritic`) with hierarchical 12-way action factorization and Transformer spatial cross-attention scorers, trained via sequence-based masked PPO (`PPO`) and a 4-stage expanding map curriculum (`CurriculumManager`). Also ships a **hybrid** (RL + rule-based override) live WebSocket agent (`agent.py`), multi-seed evaluator (`eval.py`), counterfactual arbiter (`intervention.py`), 1-step PUCT lookahead reranker (`mcts.py`), behavioral cloning pipeline (`generate_expert_dataset.py`, `train_bc.py`), diagnostics, probing, ablation scripts, and checkpoint migration utility.

> **Important Negative Findings:** There is **no database** (SQL/NoSQL), **no ORM or migrations**, **no user authentication/authorization**, **no React/Vue/router framework**, **no Docker/containerization/Kubernetes**, **no CI/CD workflow files** (`.github/` absent), and **no external cloud/LLM integrations**. All game state lives in process memory; the only on-disk persistence is local PyTorch `.pt` checkpoints, `.npz` datasets, and TensorBoard event logs.

---

## 2. Project Inventory

### 2.1 Root & Configuration Files

| Path | Role | Notes |
|---|---|---|
| `Makefile` | Root task runner (88 lines) | Targets: `build-lib`, `test`, `train`, `train-local`, `finetune`, `finetune-berlin`, `back`, `front`, `clean`, `fnlist`, `game`/`gpu-game`/`cpu-game` |
| `.gitignore` | Ignore rules | Ignores `node_modules/`, `*.so`, `ml/venv/`, `resrc/`, `events.out.tfevents.*`, `ml/runs/**/*.pt` (except `!ml/runs/**/model_best.pt` and `!ml/runs/**/model_final.pt`) |
| `readme.md` | Project README (650 lines) | **Significant drift** from code (see §11.2) |
| `prd.md` | Product requirements statement (1 line) | High-level research vision; describes global pause-and-rebuild optimization loop |
| `resrc/todo.md` | Historical audit & remediation log (389 lines) | Gitignored; marks several fixes `[x]` that remain broken or reverted in code (see §11.2) |
| `resrc/improvements.md` | Historical RL roadmap (178 lines) | Gitignored; partially implemented (BC, hierarchical heads, GATv2, PBRS, curriculum, 1-step lookahead) |
| `docs/*.md` | Untracked offline knowledge base (9 files, 144 KB) | Describes commit `1d94e8a` (calls itself `mds/`). Mostly accurate, with minor verified errors noted in §11.2 |

### 2.2 Go Subsystem (`simulator/`)

| File | LOC | Responsibility |
|---|---:|---|
| `simulator/go.mod` / `go.sum` | 5 | Module `github.com/AniruthKarthik/mini-metro/simulator`, `go 1.26.5`, single dep `gorilla/websocket v1.5.3` |
| `simulator/Makefile` | 13 | Package-local targets: `test`, `build`, `run`, `clean` (targets `cmd/main.go`) |
| `simulator/libminimetro.h` | 99 | **STALE** generated CGO header (5 exports, 5-arg `GetObservation`) |
| `simulator/cmd/main.go` | 530 | **STALE** standalone 17-check integration runner (fails against current constants/contracts) |
| `simulator/cmd/server/main.go` | 58 | **Server entry point**: CLI flags `-addr` (`:6969`), `-map` (`london\|nyc\|tokyo\|berlin`), permissive CORS middleware |
| `simulator/cmd/*_test.go` (8 files) | 865 | Unit/integration test suite (27 `func Test*` tests; only tested Go package) |
| `simulator/c_api/main.go` | 289 | **CGO entry point**: thread-safe handle registry + 13 `//export` C ABI functions |
| `simulator/server/server.go` | 429 | `Server`, `StateSnapshot`/DTOs, `/ws`, `/health`, `/api/obs`, `gameLoop`, `actionDispatcher`, `handleServerCommand` |
| `simulator/server/actions.go` | 194 | `ParseAction` JSON envelope decoder (6 server commands + 14 engine action types including `action_by_id`) |
| `simulator/server/handler.go` | 118 | WebSocket upgrader (`CheckOrigin: true`), `Client`, `readPump`, `writePump` |
| `simulator/server/hub.go` | 54 | `Hub` client registry & non-blocking broadcast loop |
| `simulator/engine/gameState.go` | 22 | `GameState` container |
| `simulator/engine/simulator.go` | 1,234 | `Simulator`, `Step`, `offerReward`, `ApplyAction` + 13 handlers, `ReverseLine`, `StepMacroBreakdown`, `StepMacro`, `Clone` |
| `simulator/engine/actions.go` | 95 | `Action` marker interface & 13 action structs |
| `simulator/engine/action_space.go` | 430 | 4,087-action flat layout, `ActionFromIndex`, `GetActionMask` |
| `simulator/engine/observation.go` | 435 | `Observation` struct, `WriteVectorizedObservation` (`32/10/23`), `VectorizedObservation` |
| `simulator/engine/map.go` | 232 | `MapConfig`, `LondonMap`, `NYCMap`, `TokyoMap`, `BerlinMap`, `RandomizeInitialStations`, `NewSimulatorWithMap` |
| `simulator/engine/line.go` | 14 | `Line` struct |
| `simulator/engine/station.go` | 59 | `StationKind` (10 enum values), `Station` struct, `defaultStationCapacity = 6` |
| `simulator/engine/train.go` | 402 | `Train` struct, velocity profile, corner slowdown, `moveTrains`, `boardAndAlight`, `serviceOnePassenger` |
| `simulator/engine/passenger.go` | 118 | `CurrentSpawnRate`, equal-weight `sampleDestinationKind`, `spawnPassengers` |
| `simulator/engine/passenger_types.go` | 7 | `Passenger` struct (`ID`, `Destination`, `SpawnTick`) |
| `simulator/engine/resources.go` | 78 | `ResourcePool`, `RewardType` (5 enums), `Grant`/`CanSpend`/`Spend` |
| `simulator/engine/routing.go` | 521 | `RouteInfo`, A\* `FindOptimalRoute`, `CanTrainServeDestination`, dead `expectedTrainWaitTime` |
| `simulator/engine/scheduler.go` | 43 | `EventKind` (`EventReward`, `EventSpawnStation`), sorted-slice `EventScheduler` |
| `simulator/engine/scoring.go` | 258 | `ScoringConfig`, `RewardBreakdown`, `StationCrowdPenalty`, `CanReach`, `ComputeStepRewardBreakdown`, `TotalTrackLength` |
| `simulator/engine/spawner.go` | 158 | `spawnInterval` (900 ticks), `progressiveStationWeights`, `spawnStation` |
| `simulator/engine/gameover.go` | 75 | `OvercrowdingProgress`, `trainAtStation`, `checkGameOver` (`45s + 2s = 47s`) |
| `simulator/engine/topology.go` | 83 | `NetworkGraph`, `BuildGraph`, `Neighbours`, `LinesFor` |
| `simulator/engine/utils.go` | 157 | `Pos`, `RiverSegment`, `WaterPolygon`, `SegmentsIntersect`, `PointInPolygon`, `CrossesWater`, `PosInWater`, `rewardInterval` (4200) |

### 2.3 Python / ML Subsystem (`ml/`)

| File | LOC | Responsibility |
|---|---:|---|
| `ml/build_lib.sh` | 8 | Compiles `simulator/c_api` → `ml/libminimetro.so` via `go build -buildmode=c-shared` (resolves `SCRIPT_DIR` correctly) |
| `ml/libminimetro.h` | 107 | Up-to-date CGO header (13 exports matching `simulator/c_api/main.go`) |
| `ml/Makefile` | 21 | `setup` (venv + pip), `train`, `clean` |
| `ml/requirements.txt` | 6 | Unpinned: `torch`, `numpy`, `gymnasium`, `tensorboard`, `websockets`, `requests` |
| `ml/env.py` | 656 | `ctypes` bindings + `MiniMetroEnv` (Gymnasium), PBRS potential, cloning/multi-horizon rollouts, `LineOrientationAugmentation` |
| `ml/model.py` | 1,149 | `GNNLayer`, `GATv2Layer`, `SpatialCrossAttentionScorer`, `MiniMetroActorCritic` (DiffPool + LSTM + 12-head hierarchical factorization) |
| `ml/ppo.py` | 142 | `PPO` (`compute_gae`, sequence-chunked `update`, AMP autocast, KL early stop) |
| `ml/curriculum.py` | 161 | `CurriculumManager` (4-stage expanding pool: Berlin → +London → +Tokyo → +NYC) |
| `ml/train.py` | 570 | Full/GPU multi-map PPO training entry point (auto-reexec into `ml/venv`, AMP, TensorBoard, checkpointing) |
| `ml/train_local.py` | 1,173 | Local CPU PPO training entry point (`hidden_dim=32`, per-update + emergency checkpointing) |
| `ml/agent.py` | 705 | Live WebSocket **hybrid** RL + heuristic agent (`ws://localhost:6969/ws` + `GET /api/obs`) |
| `ml/eval.py` | 755 | Multi-seed, multi-map evaluator (6 policy modes) + Markdown report generator |
| `ml/intervention.py` | 796 | `StrategicInterventionArbiter`, `ChurnTracker`, `LineHealthDiagnosis`, multi-horizon counterfactual portfolio evaluation |
| `ml/mcts.py` | 183 | `GuidedLookaheadSearcher` — 1-step PUCT-style crisis reranker via `env.clone()` (not full tree MCTS) |
| `ml/diagnostics.py` | 227 | `EditRecord`, `InterventionDiagnostics` ROI/regret/churn tracker |
| `ml/probing.py` | 415 | `ActionDistributionDiagnostics`, normalization assertion checks, `compute_expansion_metrics` |
| `ml/generate_expert_dataset.py` | 166 | Offline BC dataset generator (`GreedyHeuristicPolicy` + optional `ModelLiveAgentPolicy`) → `.npz` |
| `ml/train_bc.py` | 238 | Behavioral cloning supervised trainer (`MiniMetroExpertDataset`, AdamW + CosineAnnealingLR) |
| `ml/migrate_checkpoint.py` | 68 | CLI utility upgrading legacy checkpoints to schema `"version": "2.0"` |
| `ml/run_deletion_comparison.py` | 438 | 3-way Modes A/B/C deletion study, latency benchmark, threshold sweep |
| `ml/run_reward_ablations.py` | 246 | 4-config reward ablation runner (**broken**: missing `"disruption"` key) |
| `ml/bench.py` | 26 | Micro-benchmark for `env.step(0)` and `env._get_obs()` |
| `ml/runs/minimetro_ppo/model_best.pt` | binary | 93 MB (97,286,489 bytes) PyTorch zip archive (206 zip entries) |
| `ml/runs/minimetro_ppo_local/model_best.pt` | binary | 4.6 MB (4,814,902 bytes) PyTorch zip archive (619 zip entries) |

### 2.4 TypeScript / Canvas Frontend (`ui/`)

| File | LOC | Responsibility |
|---|---:|---|
| `ui/package.json` | 15 | `typescript ~6.0.2`, `vite ^8.2.0`, scripts `dev`, `build`, `preview` |
| `ui/tsconfig.json` | 24 | Strict TS bundler config (`ES2023`, `noEmit`, `erasableSyntaxOnly`, `verbatimModuleSyntax`) |
| `ui/index.html` | 13 | Single-page HTML shell mounting `/src/main.ts` |
| `ui/src/main.ts` | 138 | `MiniMetroApp` entry point: canvas sizing/DPR, `requestAnimationFrame` loop, WS hookup |
| `ui/src/types.ts` | 134 | DTO types (with dual-case `x/X`, `from/From` for untagged Go structs), `StationKind`, `RewardType`, `DragSource` |
| `ui/src/ws/client.ts` | 133 | `GameWSClient`: auto-reconnecting (2s) WebSocket client to `ws://<host>:6969/ws` |
| `ui/src/ui/hud.ts` | 546 | `HUD` / `HUDManager`: top bar, clock, speed controls, AI toggle, resource dock, line stack, modals, toast |
| `ui/src/interaction/dragHandler.ts` | 923 | `DragHandler`: mouse/touch hit-testing & drag-drop for lines, extend, insert, shorten, close loop, remove, trains, carriages, interchanges |
| `ui/src/renderer/viewport.ts` | 51 | `Viewport`: `[0,100]²` map space ↔ screen pixels with 60px padding |
| `ui/src/renderer/map.ts` | 71 | Renders water polygons and thick river segments |
| `ui/src/renderer/lines.ts` | 455 | Parallel-offset 45° octilinear filleted tracks, loop wrap edges, terminal T-caps, bridge/tunnel markers |
| `ui/src/renderer/shapes.ts` | 165 | 8-color `LINE_COLORS` palette + vector glyphs for all 10 `StationKind` shapes |
| `ui/src/renderer/stations.ts` | 145 | Station glyphs, hover halo, interchange double ring, radial overcrowding timer, waiting queue (≤8 + `+N`) |
| `ui/src/renderer/trains.ts` | 340 | `TrainInterpolator` (snapshot lerping, slot-reuse guard), loco/carriage rendering with onboard passenger shapes |
| `ui/src/style.css` | 563 | HUD/modal styling (not audited line-by-line) |
| `ui/src/counter.ts` | 9 | **Unused** Vite template boilerplate |

---

## 3. Technology Stack

| Layer | Technologies & Exact Specs |
|---|---|
| **Simulation Core** | Go (`go.mod` specifies `go 1.26.5`; local toolchain `go1.27.3`), standard library only (`math`, `math/rand`, `container/heap`, `sync`, `sync/atomic`, `encoding/json`, `net/http`) |
| **Network Transport** | `github.com/gorilla/websocket v1.5.3`, `net/http` (`ServeMux`) |
| **Native Interop** | CGO (`-buildmode=c-shared`) + Python `ctypes` (`libminimetro.so`) |
| **Web Frontend** | TypeScript `~6.0.2`, Vite `^8.2.0`, HTML5 Canvas 2D API, vanilla DOM (zero runtime npm dependencies) |
| **ML / RL** | Python 3 (unpinned `ml/requirements.txt`): PyTorch (`torch`), NumPy, Gymnasium, TensorBoard, `websockets`, `requests`; optional `intel_extension_for_pytorch` (IPEX, silently ignored if missing) |
| **Build Automation** | GNU `make` (root, `simulator/`, `ml/`), Bash (`ml/build_lib.sh`) |
| **Absent Stack Items** | No database/ORM, no Redis/message broker, no auth/JWT/TLS, no Docker/Compose, no CI/CD, no JS/Python test framework |

---

## 4. Architectural Components & Dependencies

```mermaid
flowchart TB
  subgraph Browser["Browser UI (ui/ — TypeScript + Canvas)"]
    Main["MiniMetroApp (main.ts)"]
    WSClient["GameWSClient (ws/client.ts)"]
    HUD["HUDManager (ui/hud.ts)"]
    Drag["DragHandler (interaction/dragHandler.ts)"]
    Render["Renderers (map, lines, stations, trains, shapes, viewport)"]
    Main --> WSClient
    Main --> HUD
    Main --> Drag
    Main --> Render
    HUD --> WSClient
    Drag --> WSClient
  end

  subgraph GoServer["Go Backend (simulator/cmd/server + server/)"]
    SrvMain["cmd/server/main.go"]
    Srv["Server (gameLoop + actionDispatcher + /api/obs)"]
    Hub["Hub (broadcast + client set)"]
    Handler["ServeWs (readPump / writePump)"]
    ActParse["ParseAction (actions.go)"]
    SrvMain --> Srv
    Srv --> Hub
    Srv --> Handler
    Srv --> ActParse
  end

  subgraph GoEngine["Go Simulation Engine (simulator/engine/)"]
    Sim["Simulator + GameState"]
    Sub["map, spawner, passenger, train, routing, topology, utils, resources, scheduler, gameover, scoring"]
    RLInt["action_space.go + observation.go"]
    Sim --> Sub
    RLInt --> Sim
  end

  subgraph CGO["CGO Bridge (simulator/c_api/)"]
    CApi["libminimetro.so (13 C exports + registryMu map)"]
    CApi --> Sim
    CApi --> RLInt
  end

  subgraph ML["Python RL Stack (ml/)"]
    Env["MiniMetroEnv (env.py — ctypes + PBRS)"]
    Model["MiniMetroActorCritic (model.py)"]
    PPO["PPO (ppo.py)"]
    Curr["CurriculumManager (curriculum.py)"]
    Train["train.py / train_local.py"]
    Agent["agent.py (Live Hybrid RL + Rules)"]
    Tools["eval.py / intervention.py / mcts.py / train_bc.py / generate_expert_dataset.py"]
    Disk[("ml/runs/*.pt, *.npz, tfevents")]
    Train --> Env
    Train --> Model
    Train --> PPO
    Train --> Curr
    Train --> Disk
    Env -->|"ctypes ABI"| CApi
    Agent --> Model
    Agent -->|"Disk load"| Disk
    Tools --> Env
    Tools --> Model
  end

  WSClient <-->|"JSON over WS :6969/ws"| Handler
  Agent <-->|"JSON over WS :6969/ws"| Handler
  Agent -->|"HTTP GET :6969/api/obs"| Srv
  Srv --> Sim
  Srv --> RLInt
```

### Subsystem Coupling Summary

| Subsystem | Depends On | Exposes To | Coupling Notes |
|---|---|---|---|
| `simulator/engine` | Go stdlib only | `server`, `c_api`, `cmd`, `cmd/*_test.go` | Pure in-memory engine; no network/OS dependencies |
| `simulator/c_api` | `simulator/engine`, `C` | `ml/env.py` via `libminimetro.so` | Global `registryMu` map; individual `*Simulator` handles are unsynchronized |
| `simulator/server` | `simulator/engine`, `gorilla/websocket` | `ui/` & `ml/agent.py` | Shares `*engine.Simulator` via `atomic.Pointer` (no mutex on simulator fields!) |
| `ui/src` | Browser DOM/Canvas/WS APIs | End user | Hardcoded port `:6969`; expects Go DTO JSON (including dual-case untagged river/pos fields) |
| `ml/env.py` | `ml/libminimetro.so`, `gymnasium`, `numpy` | `train*.py`, `eval.py`, `mcts.py`, `intervention.py`, ablations | Hardcodes `max_nodes=30`, `max_edges=200`, `node_dim=32`, `edge_dim=10`, `global_dim=23`, `action_space_size=4087` |
| `ml/agent.py` | `model.py`, `requests`, `websockets` | Live backend (`:6969`) | Polls HTTP `/api/obs` every 120 ticks, sends `action_by_id` over WS |

---

## 5. Data Models, Contracts, Configuration & Environment Variables

### 5.1 Core Domain State (`simulator/engine/`)

- **`GameState`** (`gameState.go:3-22`): `MapName`, `Stations []Station`, `Lines []Line`, `Trains []Train`, `Rivers []RiverSegment`, `WaterPolygons []WaterPolygon`, `Resources ResourcePool`, `Graph NetworkGraph`, `Scheduler EventScheduler`, `PendingRewardChoices []RewardType`, `TopologyVersion uint64`, `NextPassengerID int`, `Score int`, `Tick uint64`, `GameTimeSeconds float64`, `Alive bool`, `MaxTrainsPerLine int` (default 4), `StationWeights map[StationKind]int`.
- **`Station`** (`station.go:46-56`): `ID`, `Kind` (0–9: `Circle`, `Triangle`, `Square`, `Star`, `Pentagon`, `Gem`, `Sector`, `Cross`, `Drop`, `Oval`), `Pos{X, Y}` in `[0,100]²`, `Queue []Passenger`, `Capacity` (`6` base, `18` interchange), `Alive`, `IsInterchange`, `OvercrowdingTimer` (`-1` inactive, starts at `47.0s`), `PrevQueueLen`, `QueueGrowthRate` (computed every 30 ticks, **never exported in vectorized obs**).
- **`Line`** (`line.go:3-14`): `ID`, `Stations []int`, `TunnelAt []bool`, `IsLoop`, `LoopTunnel`, `Removed`, `LastLoopToggleTick`, `HasBeenLoopToggled`, `LastModifiedTick`.
- **`Train`** (`train.go:13-26`): `ID`, `LineID`, `Segment` (station index along `line.Stations`), `Progress` (`[0,1)`), `Direction` (`+1`/`-1`), `Capacity` (`6`), `Carriages` (`1` base; each extra carriage adds `+6` seats), `Passengers []Passenger`, `Active`, `JustArrived`, `JustDeparted`, `DwellRemaining`, `ServiceElapsed`.
- **`ResourcePool`** (`resources.go:3-9`): `Lines`, `Trains`, `Tunnels`, `Carriages`, `Interchanges`. `RewardType` enum: `0=Line`, `1=Train`, `2=Tunnel`, `3=Carriage`, `4=Interchange`.

### 5.2 City Map Presets (`simulator/engine/map.go`)

| Map ID (`c_api`) | Server `-map` Flag | Name | `Lines` / `Trains` / `Tunnels` / `Carriages` | Water Geometry | Starter Stations |
|---:|---|---|---|---|---|
| `0` (default) | `london` (default) | `"London"` | `3 / 3 / 3 / 0` | 3 River Thames segments (width `6.0`) | 3 randomized (`Circle`, `Triangle`, `Square`) |
| `1` | `nyc`, `new_york` | `"New York City"` | `3 / 3 / 3 / 0` | 2 river segments (Hudson w=`8.0`, East w=`6.0`) + 1 Bay polygon | 3 randomized |
| `2` | `tokyo` | `"Tokyo"` | `3 / 3 / 3 / 0` | 1 Sumida River segment (w=`5.0`) + 1 Tokyo Bay polygon | 3 randomized |
| `3` | `berlin` | `"Berlin"` | `3 / 3 / 0 / 0` | **None** (0 rivers, 0 polygons) | 3 randomized |

All 4 maps have `MaxLines: 7`, `MaxTrainsPerLine: 4`, `RandomizeInitialStations: true` (placed in `[18, 82]²`, `minDist = 18.0`, water margin `4.0`).

### 5.3 Vectorized Observation Contract (`simulator/engine/observation.go`)

`WriteVectorizedObservation` produces 4 arrays (buffered by `c_api/main.go` and `/api/obs` at `maxNodes = 30`, `maxEdges = 200`; `VectorizedObservation()` allocates `600` edges):

- **`nodes` `[30, 32]` (`NodeFeatureDim = 32`)**:
  - `[0..1]`: normalized `(Pos.X / 100, Pos.Y / 100)`
  - `[2..11]`: 10-dim one-hot `StationKind` (`Circle=0 .. Oval=9`)
  - `[12..21]`: 10-dim raw passenger queue count per destination `StationKind`
  - `[22]`: `OvercrowdingProgress` in `[0, 1]` (`0` if inactive)
  - `[23]`: graph neighbour degree (`len(Graph.Neighbours(id))`)
  - `[24]`: `IsInterchange` (`1.0` or `0.0`)
  - `[25]`: fill ratio `len(Queue) / Capacity`
  - `[26]`: `linesServingStation[i] / 7.0`
  - `[27]`: `1.0 - OvercrowdingTimer / 47.0` (`0` if inactive)
  - `[28]`: `len(Queue) / 6.0` (normalized against default capacity)
  - `[29]`: `min(1.0, incomingOrPresentTrainCount / 4.0)`
  - `[30]`: `min(1.0, incomingOrPresentTrainPax / totalCap)`
  - `[31]`: `maxProximity` (`1.0` at platform / dwelling, else train `Progress`)
- **`edges` `[2, 200]`** (in Python; `[200, 2]` flat pairs in Go/JSON): directed pairs `(u, v)` and `(v, u)` for active line segments. **BUG:** Closed-loop wrap-around edges (`stations[n-1] → stations[0]`) are **omitted**.
- **`edge_attrs` `[200, 10]` (`EdgeFeatureDim = 10`)**: `[0..6]` line ID one-hot, `[7]` Euclidean dist `/ 100.0`, `[8]` direction (`+1.0` / `-1.0`), `[9]` `TunnelAt` (`1.0` / `0.0`).
- **`globals` `[23]` (`GlobalFeatureDim = 23`)**: `[0..4]` resource counts (`Lines, Trains, Carriages, Tunnels, Interchanges`), `[5]` week progress (`(GameTimeSeconds % 140) / 140`), `[6]` `Score / 500.0`, `[7]` active train count, `[8]` `len(Stations) / 30.0`, `[9]` max station fill ratio, `[10]` fraction of stations overcrowding, `[11]` pending reward flag (`0/1`), `[12]` `min(GameTimeSeconds / 3600.0, 1.0)`, `[13..17]` Card 0 5-dim one-hot, `[18..22]` Card 1 5-dim one-hot.

### 5.4 Discrete RL Action Space (`4,087` Actions — `simulator/engine/action_space.go`)

| Type | Slice `[start, end)` | Count | Encoding |
|---:|---|---:|---|
| 0 | `[0, 1)` | 1 | `NoOp` |
| 1 | `[1, 436)` | 435 | `AddLine`: upper-triangular pairs `u < v` (`30×29/2`) |
| 2 | `[436, 856)` | 420 | `ExtendLine`: `(lineID * 30 + stID) * 2 + (0=front, 1=back)` |
| 3 | `[856, 4006)` | 3,150 | `InsertStation`: `(lineID * 30 + stID) * 15 + (segIdx - 1)` |
| 4 | `[4006, 4013)` | 7 | `AddTrain`: `lineID` (`0..6`) |
| 5 | `[4013, 4020)` | 7 | `AddCarriage`: `lineID` (`0..6`, picks first active train on line) |
| 6 | `[4020, 4050)` | 30 | `UpgradeInterchange`: `stationID` (`0..29`) |
| 7 | `[4050, 4052)` | 2 | `ChooseReward`: positional index `0` or `1` |
| 8 | `[4052, 4059)` | 7 | `CloseLoop`: `lineID` |
| 9 | `[4059, 4066)` | 7 | `OpenLoop`: `lineID` |
| 10 | `[4066, 4073)` | 7 | `RemoveLine`: `lineID` |
| 11 | `[4073, 4087)` | 14 | `ShortenLine`: `lineID * 2 + (0=front, 1=back)` |

`RemoveCarriage` and `RepositionTrain` exist in `actions.go` / `simulator.go` / WS `server/actions.go` but are **not** in the 4,087-action RL space.

### 5.5 CGO ABI (`simulator/c_api/main.go` & `ml/libminimetro.h` — 13 Exports)

`CreateSimulator(mapID, seed)`, `FreeSimulator(handle)`, `CloneSimulator(handle)`, `Step(handle, actionID, duration, *outReward, *outDone)`, `StepWithBreakdown(handle, actionID, duration, *outReward, *outDone, *outBreakdown[8])`, `SetScoringConfig(handle, alphaCrowd, betaGameOver, connectivityBonus, trackEfficiency, linearCrowd)`, `GetTotalTrackLength(handle)`, `GetObservation(handle, *nodes, *edges, *edgeAttrs, *globals, *numNodes, *numEdges)`, `GetActionMask(handle, *mask[4087])`, `SetPendingReward(handle, c0, c1)`, `ReverseLine(handle, lineID)`, `SetStationSpawnWeights(handle, c, t, sq, st, p)`, `ResetStationSpawnWeights(handle)`.

### 5.6 HTTP & WebSocket API (`simulator/server/`)

- `GET /health` → `200 OK`, body `"ok"`.
- `GET /api/obs` → JSON `{nodes, edges, edge_attrs, globals, action_mask, num_nodes, num_edges}` (`Access-Control-Allow-Origin: *`).
- `GET /ws` → WebSocket stream:
  - Server → Client: `StateSnapshot` JSON every tick (or every 100ms while paused/dead), or `{"type":"action_error","error":"..."}`.
  - Client → Server: `{"type":"...","payload":{...}}`
    - Server commands: `pause`, `resume`, `restart`, `toggle_ai`, `select_map` (`{map}`), `set_speed` (`{tps}` clamped `1..300`).
    - Engine actions: `add_line`, `extend_line`, `insert_station`, `add_train`, `remove_line`, `choose_reward` (positional `choice`), `add_carriage` (**expects `line_id`**), `remove_carriage` (`train_id`), `upgrade_interchange`, `shorten_line`, `close_loop`, `open_loop`, `reposition_train`, `action_by_id` (`action_id`).

### 5.7 Simulation & RL Constants

- Fixed tick `dt = 1/30 s` (`30 Hz`). Server fast mode sets `tps = 300` (10× wall-clock rate).
- `stationSpawnInterval = 900` ticks (30s). `rewardInterval = 4200` ticks (140s = 7 UI days at `TICKS_PER_DAY = 600`).
- Train speed `trainSpeed = 1.8` (×`10.0` in `segmentTravelTime` = `18.0` map units/s), `dwellTime = 0.4s` (`0.2s` interchange), `passengerServiceTime = 0.5s` (`0.25s` interchange), `minTrainSpeedFactor = 0.30`, `accelDecelDistance = 0.25`, corner slowdown `[0.6, 1.0]`.
- Passenger spawn rate: `min(0.4, 0.04 + GameTimeSeconds * 0.00045)` pax/s/station.
- Overcrowding: `45.0s` visual countdown + `2.0s` grace = `47.0s` failure timer; pauses while train dwells at station; recovers at `+dt` when `len(Queue) <= Capacity`.
- Scoring defaults (`DefaultScoringConfig`): `AlphaCrowdPenalty = 0.30`, `BetaGameOverPenalty = 200.0`, `ConnectivityBonus = 2.0`, `TrackEfficiencyWeight = 0.01`, `LinearCrowdPenalty = false`.
- `LoopToggleCooldownTicks = 900` (30s mask cooldown) vs `1800` ticks (60s `-0.50` penalty window in `simulator.go`).

### 5.8 Environment Variables & CLI Flags

- **Go server (`simulator/cmd/server/main.go`)**: `-addr` (default `:6969`), `-map` (default `london`). No env vars read in Go.
- **Python `ml/train.py`**: `PYTORCH_CUDA_ALLOC_CONF` (hardcoded to `expandable_segments:True` at import time), `NUM_ENVS`, `TOTAL_TIMESTEPS`, `TARGET_ROLLOUT_SIZE`, `NUM_STEPS`, `NUM_MINIBATCHES`, `UPDATE_EPOCHS`, `TARGET_KL`, `HIDDEN_DIM`. CLI flags include `--maps`, `--map-mode`, `--map-weights`, `--curriculum/--no-curriculum`, `--curriculum-thresholds`, `--curriculum-min-steps`, `--pbrs/--no-pbrs`, `--hierarchical/--no-hierarchical`, `--fine-tune`, `--pretrained`, `--lr`, `--total-timesteps`, `--num-envs`, `--target-rollout-size`, `--num-steps`, `--num-minibatches`, `--update-epochs`, `--target-kl`, `--hidden-dim`, `--checkpoint-dir`.
- **Python `ml/train_local.py`**: no env vars; CLI flags `--maps`, `--map-mode`, `--curriculum`, `--pbrs`, `--hierarchical`, `--hidden-dim` (32), `--total-timesteps` (40,000), `--num-envs` (16), `--curriculum-thresholds` (`[35,55,75]`), `--curriculum-min-steps` (`[8000,16000,26000]`), `--fine-tune`, `--pretrained`.
- **Python `ml/agent.py`**: `--model`, `--device`.
- **UI (`ui/`)**: zero `VITE_*` env vars; WS host derives from `window.location.hostname` on hardcoded port `6969`.

### 5.9 On-Disk ML Artifact Formats

- **`.pt` checkpoints**:
  - `train.py` saves `checkpoint_NNNNN.pt` (every 10 updates, keeps last 5) and `model_best.pt` as dict `{update, global_step, model_state_dict, optimizer_state_dict, curriculum_state_dict, best_avg_score}`; saves `model_final.pt` as **raw `state_dict`**.
  - `train_local.py` saves `checkpoint_NNNNN.pt` every update (unpruned!) plus `torch_rng_state`, `cuda_rng_state`, `numpy_rng_state`, and emergency files `checkpoint_interrupted.pt` / `checkpoint_error.pt`; `model_final.pt` is raw `state_dict`.
  - `train_bc.py` saves `{model_state_dict, epoch, val_acc, hidden_dim, best_avg_score: 150.0}` to both `model_bc.pt` **and** `model_best.pt`.
  - `migrate_checkpoint.py` saves `{version: "2.0", migrated_at, source_checkpoint, hidden_dim, is_legacy_source, model_state_dict}`.
- **`.npz` expert dataset** (`generate_expert_dataset.py`): keys `nodes`, `edges`, `edge_attrs`, `globals`, `action_masks`, `num_nodes`, `num_edges`, `actions` (note: `edges` is **corrupted** by `.reshape(200, 2)` — see §11.1).

---

## 6. Implementation Status Matrix

| Capability / Area | Status | Evidence & Notes |
|---|---|---|
| Go simulation loop, 4 maps, water geometry, 10 station shapes, weekly reward freeze, overcrowding | `[IMPLEMENTED]` | Verified via static read + 27 passing Go tests in `simulator/cmd/` |
| A\* passenger routing & express station skip | `[IMPLEMENTED]` | `routing.go`, `train.go`; `expectedTrainWaitTime` is dead code |
| `AddLine`, `ExtendLine`, `InsertStation`, `AddTrain`, `AddCarriage`, `RemoveCarriage`, `RemoveLine`, `ShortenLine`, `CloseLoop`, `OpenLoop`, `UpgradeInterchange`, `ChooseReward`, `RepositionTrain` | `[IMPLEMENTED]` | All 13 handled in `simulator.go` (caveats on `ExtendLine`/`InsertStation` on loops & `ReverseLine` below) |
| `ReverseLine` kinematics | `[PARTIAL]` | Flips slices, `Segment`, `Direction`, **omits `Progress = 1.0 - Progress`** (`simulator.go:882-921`) |
| `GetActionMask` legality invariants | `[PARTIAL]` | Checks duplicate direct `AddLine` and multi-tunnel `InsertStation`, **but omits `!line.IsLoop` for `ExtendLine`/`InsertStation`** |
| Vectorized observation `WriteVectorizedObservation` | `[PARTIAL]` | Omits closed-loop wrap edges; `QueueGrowthRate` computed in `Step` but never exported; `numEdges` not clamped to `len(outEdges)` |
| CGO shared library (`c_api/main.go`, 13 exports) | `[IMPLEMENTED]` | Compiles cleanly via `go build -buildmode=c-shared`; **not built on disk** (`ml/libminimetro.so` missing) |
| Go HTTP/WS server (`simulator/server/`) | `[PARTIAL]` | Works functionally, but **lacks mutex on `*engine.Simulator`** and has `action_by_id` `NoOp` bug and `client.send` close race |
| TypeScript Canvas UI rendering & drag interactions | `[PARTIAL]` | Full rendering & most drag gestures implemented; **`add_carriage`/`reposition_carriage` send `train_id` instead of `line_id`**, no `open_loop` UI, `findSegmentToInsert` ignores loop wrap edge, `ui/node_modules` absent |
| `MiniMetroEnv` Gymnasium wrapper + PBRS | `[PARTIAL]` | Complete wrapper; double-counts crowd penalty (hardcodes cap 6 in Python), PBRS ignores train count & loop edges, `clone()` drops map metadata |
| `MiniMetroActorCritic` (GATv2/GCN + DiffPool + LSTM + 12-head hierarchical + Transformer scorer) | `[IMPLEMENTED]` | `model.py`; still contains hardcoded geometric bias init & logit redundancy penalty despite `resrc/todo.md` claiming removal |
| `PPO` + `train.py` + `train_local.py` + `CurriculumManager` | `[PARTIAL]` | Core loop implemented; **passes `best_avg_score` instead of `current_avg` to curriculum**, `train.py` curriculum overrides `--maps`/`--map-mode`, `DataParallel` wrapped but bypassed, no `GradScaler` for fp16 |
| Live agent (`ml/agent.py`) | `[PARTIAL]` | **Hybrid RL + heavy rule overrides** (not pure ML as docs claim); ignores rare shapes `7:12`; uses stochastic sampling (`deterministic=False`) |
| `StrategicInterventionArbiter` (`ml/intervention.py`) | `[PARTIAL]` | Wired into `eval.py`/`run_deletion_comparison.py` (NOT `agent.py` or training); reads wrong obs feature indices (`0:5`, `28`, `globals[8]`) |
| `GuidedLookaheadSearcher` (`ml/mcts.py`) | `[PARTIAL]` | Actually 1-step PUCT-style crisis reranker, not full tree MCTS; uses flat argmax instead of hierarchical argmax; doesn't advance LSTM state |
| Behavioral cloning (`generate_expert_dataset.py` + `train_bc.py`) | `[PARTIAL]` | **`generate_expert_dataset.py` scrambles `edges` via `.reshape(200,2)`**; `train_bc.py` hardcodes `best_avg_score=150.0` and overwrites `model_best.pt` |
| `run_reward_ablations.py` | `[PARTIAL]` | Crashes with `KeyError: 'disruption'` on episode 1; hardcodes `hidden_dim=256` and missing `model_final.pt` |
| `eval.py` | `[PARTIAL]` | Hardcodes `hidden_dim=256`; `GreedyHeuristicPolicy` reads `edge_attrs[:, 7]` (distance) as queue size; `seconds` undercounts 4× frame skip |
| Full tree-search MCTS / AlphaZero self-play / >500 pax target | `[PLANNED/UNIMPLEMENTED]` | Described in `resrc/improvements.md` |
| Global pause-and-rebuild optimization loop | `[PLANNED/UNIMPLEMENTED]` | Described in `prd.md`; engine supports pause and `RemoveLine`, no global optimizer exists |
| Tokyo Shinkansen high-speed trains & Berlin Spree River | `[PLANNED/UNIMPLEMENTED]` | Claimed in `readme.md`; zero code references anywhere |
| Automated Python ML tests, UI tests, Go engine/server/c_api tests | `[PLANNED/UNIMPLEMENTED]` | Claimed in `resrc/todo.md` (`test_*.py`, `reward_audit_test.go`); none exist on disk |
| Pre-trained `.pt` checkpoint accuracy & provenance | `[INFERRED/UNCERTAIN]` | Binary weights present (`93 MB`, `4.6 MB`); `torch` absent, not loaded or benchmarked |

---

## 7. Implemented Features & Core Algorithms

1. **Deterministic Water Geometry (`utils.go`)**: `CrossesWater` tests segments against thick `RiverSegment` channels (intersection OR endpoint within `Width/2`) and `WaterPolygon` boundaries (ray-casting `PointInPolygon` + edge intersection). `PosInWater` keeps spawned stations clear by `margin = 4.0`. Note: `SegmentsIntersect` uses strict inequalities, so collinear/touching segments return `false`.
2. **Progressive Station Spawning (`spawner.go`)**: `<7` stations → only `Circle(10), Triangle(8), Square(6)`. `7..9` stations → adds unique `Star(2), Pentagon(2)`. `≥10` stations → adds unique `Cross, Gem, Sector, Drop, Oval` (weight `1` each). Spawns unboundedly every 900 ticks (stations `≥30` fall outside RL `MaxStations=30`).
3. **Train Kinematics & Express Skipping (`train.go`)**: Smooth sine-based symmetric acceleration/deceleration over first/last `25%` of segment (`[0.30, 1.0]` speed multiplier) × corner angle multiplier `clamp(0.7 + 0.3·dot, 0.6, 1.0)`. Trains skip intermediate non-terminal stations when `hasServiceWork` is false. Dwell finishes before `ServiceElapsed` accumulates.
4. **Topologically Prioritized A\* Routing (`routing.go`)**: Searches `(stationID, lineID, direction)` with admissible Euclidean travel-time heuristic. Edge cost = `rideTime + dwell + transferPenalty` (`1000.0` line change, `500.0` direction reversal). `CanTrainServeDestination` allows direct 0-transfer boarding on any line, suppresses transfer boarding if a direct line serves the station, and permits equal 1-transfer boarding at hubs to prevent starvation.
5. **Overcrowding & Recovery (`gameover.go`)**: Triggers when `len(Queue) > Capacity`, starts at `47.0s` (`45s + 2s` grace), pauses while any train has `DwellRemaining > 0` at the station, recovers at `+dt` when below capacity until reset to `-1`, ends game at `<= 0`.
6. **Multi-Channel Reward & PBRS (`scoring.go`, `env.py`)**: Go returns 8 channels (`Delivery`, `Connectivity`, `CrowdPenalty`, `GameOver`, `Redundancy`, `LoopReversal`, `TrackEfficiency`, `Disruption`), scaling continuous rates by elapsed `SimulationSeconds`. Python `env.py` adds `survival` (`+0.01/substep`), overlapping `sub_py_crowd`, and optional Ng et al. (1999) PBRS (`γ·Φ(s') - Φ(s)`).
7. **Neural Architecture (`model.py`)**:
   - Trunk: 3× `GATv2Layer` (4 heads, dynamic edge-updated attention, residual `x3 = x3 + x2`) or legacy 3× `GNNLayer`.
   - Pooling: DiffPool (4 learned soft clusters) concatenated with global context → `[B, 5H]`.
   - Memory: 1-layer `LSTM(5H → 5H)`.
   - Policy: 12-way `type_net` + conditional parameter heads: `SpatialCrossAttentionScorer` (4-head geom-biased) for `AddLine` (symmetrized upper triangle) and `ExtendLine`; bilinear for `InsertStation`; linear for `UpgradeInterchange`; line-pooled MLPs for `AddTrain`, `AddCarriage`, `RemoveLine`, `ShortenLine`; symmetric card-conditioned MLP for `ChooseReward`; `non_spatial_head` slice for `NoOp`, `CloseLoop`, `OpenLoop`.
   - Critic: 3-layer MLP → scalar `V(s)`.
8. **Sequence-Based Recurrent PPO (`ppo.py`)**: GAE (`γ=0.995, λ=0.95`), rollout sliced into contiguous chunks of `seq_len=16` preserving initial `(hx, cx)`, clipped surrogate + clipped value loss, entropy coef annealed `0.05 → 0`, grad norm clip `0.5`, `target_kl=0.015` early stop, CUDA AMP (`bfloat16`/`float16`, no `GradScaler`).
9. **4-Stage Expanding Pool Curriculum (`curriculum.py`)**: Stage 1 `[3]` Berlin → Stage 2 `[3, 0]` Berlin+London → Stage 3 `[3, 0, 2]` +Tokyo → Stage 4 `[0, 1, 2, 3]` +NYC. Retains earlier maps to prevent catastrophic forgetting.

---

## 8. Major Execution Flows

### 8.1 Live Interactive Browser Gameplay (`ui/` ↔ `simulator/server/` ↔ `simulator/engine/`)

```mermaid
sequenceDiagram
  participant User
  participant Drag as DragHandler / HUD (ui/)
  participant WSC as GameWSClient
  participant WS as ServeWs readPump/writePump
  participant Disp as actionDispatcher
  participant Loop as gameLoop (30–300 TPS)
  participant Sim as Simulator (engine/)

  User->>Drag: Drag line / drop train / click modal
  Drag->>WSC: sendAction({type, payload})
  WSC->>WS: JSON text frame (:6969/ws)
  WS->>Disp: actionCh <- {raw, client}
  Disp->>Disp: ParseAction(raw)
  alt Server command (pause/resume/restart/select_map/set_speed/toggle_ai)
    Disp->>Srv: handleServerCommand (locks s.mu; atomic simPtr swap on restart/select_map)
  else Engine action
    Disp->>Sim: sim.ApplyAction(action) [UNSYNCHRONIZED!]
    alt err != nil
      Disp->>WS: sendError(client, {type: "action_error", error})
    end
  end
  loop Every 1/tps s (or 100ms if paused/dead)
    Loop->>Sim: sim.Step(1/30)
    Loop->>Sim: buildSnapshot(sim)
    Loop->>WS: hub.Broadcast(StateSnapshot JSON)
    WS->>WSC: JSON frame
    WSC->>Drag: hud.updateState + trainInterpolator.setSnapshot
  end
```

### 8.2 Go Single Physics Tick (`Simulator.Step(dt)`)

1. Return immediately if `!Alive` or `len(PendingRewardChoices) > 0` (simulation freezes during weekly reward selection).
2. `rebuildGraphIfNeeded()` (if `graphVersion != TopologyVersion`).
3. `spawnPassengers(dt)` → `moveTrains(dt)` → `boardAndAlight(dt)` → `updateScore()` (no-op).
4. Increment `GameTimeSeconds += dt`, `Tick++`.
5. Every 30 ticks, update EWMA `QueueGrowthRate`.
6. `Scheduler.Poll(Tick)` → `offerReward()` (grants `+1` train, sets 2 distinct choices, forces `RewardLine` when `<4` unlocked, reschedules `+4200` ticks) and/or `spawnStation()` (reschedules `+900` ticks).
7. `checkGameOver(dt)` (updates overcrowding timers; sets `Alive = false` if any hits `<= 0`).

### 8.3 RL Training Step (`train.py` / `train_local.py` → `env.py` → `c_api` → `engine`)

1. `AsyncVectorEnv` spawns worker processes (`context='spawn'`), each holding a `MiniMetroEnv` backed by an integer `uintptr_t` handle in `c_api`'s `registry`.
2. Policy samples masked action via `raw_model.get_action_and_value(...)` (preserving `lstm_state`, zeroed on `done`).
3. `env.step(action)` loops up to **4** sub-steps (`curr_action` on step 0, `0=NoOp` on steps 1–3):
   - Calls `lib.StepWithBreakdown(handle, curr_action, duration=1.0, ...)`, which calls `ActionFromIndex` → `StepMacroBreakdown` (up to 30 sub-ticks at `dt=1/30`, breaking early on `game_over`, `reward_offered`, or `station_spawned`; silently discards `ApplyAction` error).
   - Calls `lib.GetObservation` + `lib.GetActionMask` (zeros buffers first).
   - Computes overlapping Python `sub_py_crowd` + `survival` (`+0.01`); breaks early on `done` or any `overcrowd_progress > 0`.
4. After 4 sub-steps, adds optional PBRS delta `γ·Φ(s') - Φ(s)`.
5. On episode completion, logs TensorBoard scalars, updates `model_best.pt` on rolling-avg improvement (after ≥5 episodes), and calls `curriculum.update(best_avg_score, global_step)` (**bug:** should be `current_avg`).
6. After `num_steps`, computes GAE, normalizes advantages, decays LR & `ent_coef` linearly, runs `PPO.update(...)`.

### 8.4 Live Hybrid AI Agent (`ml/agent.py`)

1. Loads checkpoint using `(hidden_dim, tier, model_rank, mtime)` priority (or `--model`).
2. Connects to `ws://localhost:6969/ws`; ignores frames unless `ai_enabled && !paused && alive && tick % 120 == 0`.
3. Fetches `GET http://localhost:6969/api/obs`.
4. Applies fixed reward card priority (`Line>Train>Interchange>Carriage>Tunnel`), else runs neural policy (stochastic!) followed by **6 rule-based override tiers**: train reservation guard, emergency interchange, unconnected station extend/insert/add_line, proactive multi-line deployment, surplus train dispatch, surplus carriage dispatch, loop closing.
5. Sends `{"type":"action_by_id","payload":{"action_id": id}}` over WS (if `id != 0`).

---

## 9. Concurrency, Persistence, Security, Error Handling & Determinism

- **Concurrency & Data Races**:
  - `simulator/c_api/main.go`: `registryMu sync.RWMutex` protects handle lookup/insert/delete; `boolMaskMu` protects shared `boolMaskBuf`. **Individual `*engine.Simulator` handles are not mutex-protected** (safe only because each Gymnasium worker owns distinct handles).
  - `simulator/server/server.go`: **`simPtr atomic.Pointer` only protects pointer swap on `restart`/`select_map`**. `gameLoop` (`Step`, `buildSnapshot`), `actionDispatcher` (`ApplyAction`), and HTTP `handleGetObs` (`WriteVectorizedObservation`, `GetActionMask`) concurrently mutate/read the same `*engine.Simulator` (`map`, slices) with **no mutex** — Go data race hazard. `buildSnapshot` also reads `s.tps` without `s.mu`.
  - `simulator/server/hub.go` & `server.go:sendError`: `Hub.Run` closes `c.send` on unregister while `sendError` can send to `client.send` without synchronization → potential `send on closed channel` panic.
  - `ml/train.py`: Uses `AsyncVectorEnv(..., context='spawn', shared_memory=False)` specifically to avoid POSIX semaphore/buffer leaks.
- **Persistence**: Zero database. Checkpoints written via `torch.save` (non-atomic overwrite directly to destination path). `train_local.py` wraps training in `try/except KeyboardInterrupt/Exception/finally` to write emergency checkpoints.
- **Security**: Local dev posture only — `CheckOrigin: return true` on WS, `Access-Control-Allow-Origin: *` on HTTP, unencrypted `ws://`/`http://`, no authentication, no rate limiting beyond channel capacity (`actionCh` cap 512, `client.send` cap 256, `maxMessageSize = 4096`). `torch.load(..., weights_only=False)` is used across ML scripts (arbitrary pickle execution risk if loading untrusted `.pt` files).
- **Error Handling**:
  - Go server returns JSON `action_error` to originating client (falls back to broadcast if buffer full).
  - `StepMacroBreakdown` and `c_api` `Step`/`StepWithBreakdown` silently discard errors from `ActionFromIndex` and `ApplyAction`.
  - `server/actions.go` `action_by_id` passes `action_id=0` (`nil`) to `ApplyAction`, producing `"unknown action type"`.
  - `ml/env.py` catches broad `Exception` in `_get_obs()` (returns zero obs + NoOp mask) and `step()` (resets env silently, returns `done=True`).
- **Determinism**:
  - Go simulation is seeded via `math/rand.NewSource` (`SetSeed` / `NewSimulatorWithMap`). Note: `cmd/server/main.go` seeds with `time.Now().UnixNano()`.
  - `Simulator.Clone()` **re-seeds** RNG to `Tick*10007 + Score + 42` instead of copying RNG state, so parent and clone diverge identically if cloned at the same `(Tick, Score)` and diverge from the parent's live RNG stream.

---

## 10. Build, Infrastructure & Deployment Configurations

- **Root `Makefile`**:
  - `make build-lib` → `bash ml/build_lib.sh` → `ml/libminimetro.so` (works from any cwd via `SCRIPT_DIR`).
  - `make test` → builds lib, then `cd simulator && go test -v ./...`.
  - `make game` / `gpu-game` / `cpu-game` → kills ports `6969`/`3000` (`fuser`/`lsof`), starts Vite (`:3000`), Go server (`:6969 -map london`), and `ml/agent.py` in parallel subshells with `trap "kill 0" EXIT`, opens browser after `sleep 3`.
  - `make train` / `finetune` / `finetune-berlin` / `train-local` → invoke `ml/venv/bin/python` with `--maps 0 1 2 3`.
- **Deployment / Infra**: None. Purely local workstation / notebook execution (comments in `train_local.py` mention Kaggle; `train.py` supports CUDA/MPS/XPU/CPU).

---

## 11. Known Bugs, Drift & Architectural Limitations

### 11.1 Verified Code Bugs & Contract Mismatches

1. **UI ↔ Server `add_carriage` payload mismatch** (`ui/src/interaction/dragHandler.ts:831-834, 865-868` vs `simulator/server/actions.go:107-115`): UI sends `{"train_id": ...}`, server parses `{"line_id": ...}` → defaults to `0`, silently attaching carriages to Line 0 (or failing if Line 0 has no active train).
2. **`ReverseLine` missing progress inversion — active on every default training step** (`simulator/engine/simulator.go:882-921`, `ml/train.py:36,227,231`, `ml/train_local.py:41,384,388`): updates `Segment = (n-1)-Segment` and `Direction = -Direction` without `Progress = 1.0 - Progress`, teleporting mid-segment trains. Because `LineOrientationAugmentation(flip_prob=0.5)` is enabled by default in both `train.py` and `train_local.py`, this bug triggers continuously during normal training.
3. **Unmasked/unguarded `ExtendLine` & `InsertStation` on closed loops; engine `addLine` lacks duplicate-direct-edge check** (`action_space.go`, `simulator.go`): unlike `shortenLine`, neither `ExtendLine` nor `InsertStation` checks `line.IsLoop`. Also, duplicate direct `(u, v)` line prevention exists only in `GetActionMask` (`action_space.go:196-221`), not in `simulator.go:addLine`, so raw WebSocket `add_line` calls can create parallel lines.
4. **Unused `debias_extension_embeddings()` & stateless BC training** (`ml/model.py:537`, `ml/train_bc.py`): `debias_extension_embeddings()` is defined but never called anywhere in the repository, and `train_bc.py` invokes the model without carrying recurrent LSTM state across episode steps.
4. **Loop wrap-around edges omitted from ML obs & UI hit-testing**: `observation.go:254-322` omits closing edges (`n-1 → 0`), and `dragHandler.ts:417` (`findSegmentToInsert`) omits closing edges.
5. **Observation buffer count mismatch** (`c_api/main.go:173`, `server.go:398`, `observation.go:254-322`): `WriteVectorizedObservation` keeps incrementing `edgeCount` even after hitting `len(outEdges)` (`200`), returning `numEdges > 200` if a dense network exceeds 100 bidirectional segments.
6. **Go server data races** (`server.go`, `hub.go`): unsynchronized `*engine.Simulator` access across goroutines, unlocked `s.tps` read, `client.send` close race.
7. **`generate_expert_dataset.py:93`** calls `.reshape(200, 2)` on `(2, 200)` `obs["edges"]` instead of `.T`, corrupting BC graph edges.
8. **`train_bc.py:191-204`** hardcodes `"best_avg_score": 150.0` and unconditionally overwrites `model_best.pt`.
9. **`train.py:428` / `train_local.py:623`** pass `best_avg_score` (monotone max) instead of `current_avg` into `curriculum.update(...)`.
10. **`train.py:236-247`** default `--curriculum=True` silently overrides `--maps` and `--map-mode stratified` (used by `make train`) into Berlin-only `mixed` mode.
11. **`train.py:310-315`** wraps `base_model` in `DataParallel` (`model`), then calls `raw_model` directly, bypassing multi-GPU parallelism.
12. **`train.py:320`** `find_latest_checkpoint(..., prefer_best=True)` resumes from `model_best.pt` instead of latest `checkpoint_NNNNN.pt`.
13. **`agent.py:183, 250-260, 323, 336`** slices `nodes[:, 2:7]` instead of `2:12`, treating rare shapes (`Gem`–`Oval`) as dead.
14. **`intervention.py:318-319, 329, 342, 369-370`** reads wrong obs indices: shapes from `0:5` (coords!), growth rate from `28` (queue/6!), train occupancy from `globals[8]` (station count/30!).
15. **`eval.py:581`** hardcodes `hidden_dim=256`; `GreedyHeuristicPolicy:255` sums `edge_attrs[:, 7]` (distance) instead of queue size; `run_single_episode:433` reports `step * 1.0` seconds (up to 4× undercount).
16. **`run_reward_ablations.py:121`** omits `"disruption"` from `ep_breakdowns` → `KeyError` crash. Both ablation scripts hardcode `hidden_dim=256` and non-existent `model_final.pt`.
17. **Hardcoded `ui/src/types.ts` gap**: `DragSource` omits `insert_station`, `reposition_carriage`, `upgrade_interchange`, and `firstStationId`, bypassed with `as any`. No `open_loop` control exists in `hud.ts`.
18. **Double-counted crowd penalty** in `ml/env.py:555-566` (adds `sub_py_crowd` using hardcoded cap `6` on top of Go `go_crowd`).

### 11.2 Documentation & Stale Artifact Drift

| Document / Artifact | Claimed | Actual Code Reality |
|---|---|---|
| `readme.md` | Obs features `[2:7]` shape, `[7:12]` queue, `[12:19]` lines | `[2:12]` 10-shape one-hot, `[12:22]` 10-shape queue, `[22..31]` metrics |
| `readme.md` | 13 RL action types incl. `RepositionTrain`, `RemoveCarriage` | 12 types (`4,087` actions); neither is in `action_space.go` |
| `readme.md` | 2-layer GATv2 + Mean/Max pooling; `γ=0.99`; `agent.py` is pure ML | 3-layer GATv2 + DiffPool + LSTM; `γ=0.995`; `agent.py` is heavy hybrid RL + rules |
| `readme.md` | London=1 / NYC=2 tunnels; Tokyo Shinkansen; Berlin Spree River | London/NYC/Tokyo=3 tunnels; no Shinkansen; Berlin has zero water |
| `readme.md` | `train.py` CLI `--total-steps 10000000`, `--learning-rate` | Actual flags: `--total-timesteps` (5M), `--lr` (`3e-4`) |
| `readme.md` | `model_best.pt` stores raw `state_dict` | `train.py`/`train_local.py`/`train_bc.py` save full checkpoint dict (`model_final.pt` is raw) |
| `resrc/todo.md` | Marks `ReverseLine`, hardcoded weights, `debias_extension_embeddings`, `agent.py` pure ML, `test_*.py` as fixed/done | `ReverseLine` unfixed; `_init_geom_bias` & `-0.75` redundancy penalty remain; `agent.py` still hybrid; no `test_*.py` exist |
| `simulator/libminimetro.h` | 5 C exports, 5-arg `GetObservation` | Stale (`simulator/c_api/main.go` & `ml/libminimetro.h` have 13 exports, 7-arg `GetObservation`) |
| `simulator/cmd/main.go` | Expects spawn@200, reward@500, rate=0.20, London=1/NYC=2 tunnels, enum `ChooseReward` | Stale (actual: 900, 4200, 0.04, 3/3, positional 0/1) |
| `docs/` (untracked) | Snapshot `1d94e8a`, `22` Go tests, calls itself `mds/`, claims `InsertStation` remaps train `Progress` proportionally | HEAD is `4b4fa3d`; `27` Go tests; folder is `docs/`; `insertStation` only runs `tr.Segment++` when `tr.Segment >= a.Index` |

---

## 12. Test Suite Inventory & Verification Evidence

### Executed in This Investigation (Read-Only)

- **`cd simulator && go test -count=1 ./...`**: **PASS** (`0.022s`) — `27/27` tests in `simulator/cmd` (`map_test.go`: 3, `passenger_test.go`: 3, `physics_test.go`: 4, `resource_test.go`: 6, `routing_test.go`: 3, `station_test.go`: 2, `topology_test.go`: 4, `water_test.go`: 2). All other Go packages (`engine`, `server`, `c_api`, `cmd/server`) report `[no test files]`.
  - *Note:* `passenger_test.go:39` passes `PendingRewardChoices[0]` (enum) as positional index; passes only because `RewardLine == 0` / `RewardTrain == 1`.
- **Go build verification** (`go build` to `/tmp` then removed): `cmd/server`, `cmd`, and `c_api` (`-buildmode=c-shared`) all **compiled cleanly** (`GO BUILDS OK`).
- **Missing automated test coverage**: Zero tests in `simulator/engine/`, `simulator/server/`, `simulator/c_api/`, `ui/`, and `ml/`.

---

## 13. Areas That Could Not Be Confidently Verified

1. **Trained Model Checkpoints (`ml/runs/minimetro_ppo/model_best.pt`, `ml/runs/minimetro_ppo_local/model_best.pt`)**: Confirmed as PyTorch zip archives (`93 MB` / 206 entries, `4.6 MB` / 619 entries), but `torch` is not installed in the system Python environment and `ml/venv/` is absent. Their exact `hidden_dim`, architecture generation (GATv2 vs legacy GCN), training step count, stored metadata, and actual gameplay scores could **not** be independently verified.
2. **Python Runtime Behavior**: `ml/libminimetro.so` is not built in the workspace and `ml/venv/` is absent, so `env.py`, `train.py`, `train_local.py`, `eval.py`, `agent.py`, `mcts.py`, `intervention.py`, and BC/ablation scripts were verified statically only.
3. **Frontend Type-Check & Visual/Interactive Runtime**: `ui/node_modules/` is absent, so `npx tsc --noEmit` and `vite build` were not executed; browser rendering, canvas layout, drag hit-testing feel, and live WebSocket interaction were not runtime-tested.
4. **Go Race Detector Under Load**: `go test -race` was not run, and `simulator/server/` has no tests exercising concurrent WS/HTTP traffic, so the server data races identified statically in §9 were not reproduced dynamically.
5. **CSS Visual Rules (`ui/src/style.css`)**: Skimmed by size/role only; exact layout/responsive breakpoints and visual overlap were not audited.
6. **Historical Benchmarks**: No TensorBoard event logs (`*tfevents*`) or committed evaluation reports exist in the repository; all score claims in `readme.md` and `resrc/*.md` remain unverified.
7. **Unreferenced `simulator/cmd/main.go` Runtime Output**: Confirmed statically stale (fails assumptions on spawn/reward ticks, tunnels, spawn rate), not executed.
