# Phase 10 — Revision Guide, Technical Interview Prep & Coverage Audit (`mini-metro`)

> **How to Use This Document:** This capstone guide synthesizes Phases 1–9 into natural explanations, a connected knowledge map, 36 interview questions across all 12 architectural categories, 8 independent reasoning scenarios, a diagram-reconstruction drill list, a final mastery checklist, and an honest learning-coverage audit. Explanations distinguish clearly between *what the project implements* and *what you would personally design or improve*—never claim undocumented motivations or unverified benchmark numbers as personal experience. No source code snippets or low-level implementation identifiers are used.

---

## Section 1 — Project Explanations (Three Lengths)

### 1.1 The 30-Second Explanation (Problem, Purpose & Solution)

This project is a simulation-first testbed for *Mini Metro*, where an agent has to continuously expand and rebalance a growing subway network—lines, trains, carriages, river tunnels, and hubs—before stations overcrowd. Rather than building a browser-only game or running slow experiments through a web UI, it isolates one deterministic Go simulation engine and wraps it twice: a WebSocket server for interactive browser visualization, and an in-memory native shared library so a Python graph neural network trained with reinforcement learning can learn directly against the exact same rules.

### 1.2 The 5-Minute Explanation (Architecture, Components & Primary Flows)

The core problem is dynamic network optimization under scarce resources and delayed consequences: stretching a rail line too far looks fine for minutes, then triggers cascading overcrowding deaths once passenger arrivals accelerate. The system solves this across three decoupled layers built around one authoritative simulation core.

In the **Simulation Core** (written in Go), cities run on a fixed 30-ticks-per-second loop across four maps (London, New York City, Tokyo, and Berlin). It models thick rivers and bay polygons, progressive station spawning up to ten shapes, accelerating passenger demand, transfer-minimizing heuristic routing, smooth train acceleration with corner slowdowns and express skipping, weekly upgrade freezes, and a 47-second overcrowding countdown with a 2-second grace buffer and dwell pause.

Because live viewing and AI training have opposite performance needs, two thin **adapters** wrap that core. For **live interactive play**, a Go HTTP and WebSocket server broadcasts full JSON state snapshots to a vanilla TypeScript HTML5 Canvas frontend that draws parallel-offset 45-degree metro tracks and smoothly interpolates moving trains between snapshots. Players drag to draw, extend, insert, shorten, loop, or delete lines, upgrade hubs, pick weekly reward cards, fast-forward up to ten times speed, or toggle an AI button. When toggled on, a separate Python **live hybrid agent** listens to snapshot timing, polls an HTTP observation endpoint every four simulated seconds, runs a neural network pass, and filters it through six deterministic override tiers before sending an action command back over WebSocket.

For **headless AI training**, a build script compiles the Go engine into a C-compatible shared library. A Python coordinator spawns parallel worker processes—each holding its own private simulator instance directly in memory via raw buffers, eliminating JSON overhead—and trains a graph-attention actor-critic model with recurrent memory and hierarchical action factorization across 4,087 legality-masked actions. It uses sequence-chunked Proximal Policy Optimization with optional Potential-Based Reward Shaping and a four-stage expanding map curriculum, alongside offline tools for evaluation, behavioral cloning, and in-memory counterfactual lookahead.

### 1.3 The Detailed Technical Explanation (Complete System & Honest Trade-Offs)

*(For a deep walkthrough, build directly on the 5-minute framing by layering four engineering dimensions:)*

- **Internal algorithms:** Water crossings combine bounding-box rejection, segment orientation tests, thick-river endpoint distances, and ray-casting point-in-polygon checks. Passenger routing uses A\* over *(station, line, direction)* triples with a 1,000-unit transfer penalty and 500-unit reversal penalty—plus a boarding filter allowing equal 1-transfer hubs so passengers don't starve waiting for a marginally shorter line. Train speed follows a symmetric sinusoidal ramp over the first and last quarter of a segment multiplied by a dot-product corner factor, skipping intermediate stops with no service work and running dwell before one-at-a-time passenger servicing.
- **RL representation & learning:** Cities become fixed-size graph tensors (up to 30 stations × 32 features, 200 directed edges × 10 features over the C interface, 23 global features) plus a 4,087-slot legality mask. Because 3,150 slots (77%) are station insertions, the model factorizes probabilities hierarchically—12 masked action types first, then specialized conditional heads (symmetrized spatial cross-attention with geometric distance bias for line creation/extension, bilinear scoring for insertion, line-pooled MLPs for fleet/line edits, and symmetric card scoring for weekly rewards). Three dynamic multi-head graph-attention layers feed differentiable 4-cluster pooling and an LSTM memory cell. Training runs sequence-chunked PPO (16-step chunks, GAE with discount 0.995 and lambda 0.95, clip 0.2, KL early stop 0.015, annealed entropy 0.05 to 0) on an expanding pool curriculum (Berlin → +London → +Tokyo → +New York) to prevent catastrophic forgetting.
- **Data, storage & runtime modes:** There is **no database**, no cloud service, and no authentication. Live cities exist purely in RAM and vanish on restart; only neural checkpoints (`.pt` zip archives), offline demonstration datasets (`.npz`), and TensorBoard scalar logs hit local disk. Inside the engine, a lazily invalidated graph cache tracks a topology version counter, lines and trains recycle deactivated slots to stay bounded, and passengers are hard-deleted upon delivery.
- **Engineering trade-offs & verified gaps:** While the decoupled dual-adapter design and graph-recurrent RL framing are strong, this implementation is explicitly a local research prototype with verified gaps: the live server lacks a mutex across the tick loop, action dispatcher, and observation endpoint (plus a closed-channel error-send race); browser carriage drops send a train ID where the server expects a line ID; line-reversal augmentation omits progress inversion (firing at 50% probability during default training); closed-loop wrap edges are omitted from exported AI edges and browser segment hit-testing; checkpoint saves overwrite files non-atomically with pickle-enabled loading; live server ports bind all interfaces with no auth or TLS; several offline scripts have wiring bugs; and the live AI agent is a hybrid rule-override wrapper rather than pure neural inference. Pre-trained checkpoints present in the repository were not dynamically executed or benchmarked in the audited environment.

---

## Section 2 — Project Knowledge Map

```mermaid
flowchart TB
  Problem["Dynamic Transit Optimization\n(scarce assets, delayed collapse,\nvariable graph, 4,087 actions)"]
  Core["Single Deterministic Core (Go)\n30 Hz fixed step | event scheduler\nwater geometry | transfer A*\novercrowding FSM | slot reuse"]
  Live["Live Path\nWS full JSON + HTTP /api/obs\nCanvas 2D octilinear + lerp\nHybrid Agent (RL + 6 rule tiers)"]
  ML["Training Path\nC ABI shared lib + OS pipes\n3x GATv2 + DiffPool + LSTM\nHierarchical 12-type policy\nPPO + GAE + PBRS + Curriculum"]
  Data["Data & Persistence\nNo DB: RAM city state\nLazy topology cache\nLocal .pt / .npz / TB logs"]
  Seams["Known Honest Seams\nServer race | add_carriage mismatch\nReverseLine bug | open local ports\nNon-atomic pickle | loop-edge gap"]

  Problem --> Core
  Core --> Live
  Core --> ML
  Core --> Data
  Live & ML & Data --> Seams
```

| Concept / Mechanism | Subsystem | Connected To | Key Trade-Off or Caveat |
|---|---|---|---|
| Fixed timestep (1/30s) + Event list | Simulation Core | Fast-forward (300 TPS), cloning | Reproducible physics; macro-steps vary in duration |
| Water geometry (thick river + polygon) | Topology & Utils | Action mask, tunnel pool, spawning | Straight-line check vs. octilinear display elbow |
| Transfer-first A\* (1000 / 500 penalties) | Routing | Boarding filter, express skip, shorten | Authentic rules; ignores live train wait times |
| 47s Overcrowding (2s grace + dwell pause) | Lifecycle | Visual ring, RL emergency break, reward | Pauses during dwell only, not boarding phase |
| Dual adapters (WS/HTTP vs. C ABI) | Server / Bridge | Browser, live agent, RL workers | Single truth; manual schema drift across 3 langs |
| Full snapshots + train lerp | Server → UI | Reconnect recovery, slot-reuse guard | Simple sync; heavy JSON at 300 TPS × many tabs |
| 4,087 masked hierarchical space | Engine + Model | PPO logprobs, `probing.py` | Removes insertion bias; caps at 30 stations |
| 3× GATv2 + DiffPool + LSTM + Cross-Attn | Neural Model | PPO, hybrid agent, BC, lookahead | Handles variable graphs & trends; misses loop edges |
| 8-ch Go reward + Python PBRS | Env Wrapper | PPO advantages, arbiter | Dense credit; double-counts crowd with cap 6 |
| Spawned parallel workers (no shared mem) | Training | C handle registry, OS pipes | Clean isolation; pipe overhead & no respawn |
| Non-atomic pickle `.pt` files | Disk Persistence | Resume, live agent, migration | Zero ops; truncation & untrusted-load risk |

---

## Section 3 — Technical Interview Questions (12 Categories, 36 Questions)

### A. Project Fundamentals

**Q1. What core problem does this project solve, and why isn't a simple greedy heuristic enough?**
- *Concise answer:* It models dynamic transit-network design under scarce, indivisible resources (lines, trains, carriages, tunnels, hubs) and delayed overcrowding failures. A naive greedy rule like "connect the nearest unserved station" stretches single lines too long, pushing round-trip times past the 45-second overcrowding countdown once arrival rates accelerate.
- *Deeper explanation:* Structure, capacity, and geography couple tightly—every new link reshapes passenger routing across transfer hubs while consuming finite tokens. Brute-force search explodes combinatorially, so the project frames it as a sequential decision testbed combining a fast deterministic simulator with graph-based reinforcement learning and optional lookahead search.
- *Follow-up:* When *would* a well-tuned heuristic outperform early reinforcement learning on this task?

**Q2. What are the three runtime modes of the system, and how do they differ?**
- *Concise answer:* Live interactive mode runs three local background processes (asset server, Go backend, optional live AI agent) plus a browser tab; headless training runs one coordinator process plus many spawned worker processes embedding the compiled simulator in memory; offline evaluation/tooling runs in a single process over the same native library.
- *Deeper explanation:* Separating these modes ensures interactive ergonomics never slow down training, and zero network/UI dependencies sit inside the simulation core.
- *Follow-up:* What happens if you launch the live agent before the backend server binds port 6969?

**Q3. Where does this system intentionally stop (what does it *not* include)?**
- *Concise answer:* It has no database, no user accounts or authentication, no cloud hosting or containerization, no real-world map data, and no CI/CD pipeline—everything runs locally on one workstation with plain files for ML artifacts.
- *Deeper explanation:* Recognizing scope boundaries prevents over-engineering: for a single-researcher simulation testbed with disposable episodes, adding Kubernetes or PostgreSQL would solve problems the project doesn't have.
- *Follow-up:* Which parts of the project's own documentation describe aspirations that aren't actually implemented?

---

### B. Foundational Computer Science Concepts

**Q4. Why use a fixed-timestep simulation loop instead of advancing physics by measured wall-clock frame time?**
- *Concise answer:* Variable frame times cause fast and slow computers to compute different braking curves, boarding times, and countdown expirations. A fixed 1/30-second tick keeps physics identical across machines, fast-forward speeds, and headless RL runs.
- *Deeper explanation:* To fast-forward to 10× speed, the server executes 300 identical 1/30-second ticks per wall-clock second rather than multiplying the timestep by 10, which would let trains overshoot stations and distort timer accuracy.
- *Follow-up:* What changes if an RL macro-step terminates early (e.g., after 0.4s because a reward offered)?

**Q5. How does A\* remain optimal here while prioritizing fewer line transfers over shorter distance?**
- *Concise answer:* The search expands *(station, line, direction)* states and charges a 1,000-unit penalty for changing lines (500 for reversing), guided by straight-line travel time at maximum speed with zero dwell or transfers. Because that heuristic never overestimates true cost, the first goal popped from the priority queue is guaranteed minimal cost.
- *Deeper explanation:* Typical segment rides last only a few seconds, so 1,000 units strictly dominates physical distance—forcing zero-transfer paths ahead of one-transfer paths and using travel time only as a tie-breaker.
- *Follow-up:* Why can't plain BFS on the station graph produce authentic *Mini Metro* routing?

**Q6. What problem does Potential-Based Reward Shaping (PBRS) solve that naive bonus rewards break?**
- *Concise answer:* Naive dense bonuses (like "+10 for building a loop") invite reward hacking—agents farm points without delivering passengers. PBRS adds only the discounted *difference* in state desirability, $\gamma \Phi(s') - \Phi(s)$, which telescopes out across a trajectory so the optimal policy stays mathematically unchanged.
- *Deeper explanation:* In this project, PBRS penalizes squared queue fill, squared overcrowding progress, unconnected stations, and lines longer than 4 segments—giving immediate directional credit when congestion eases or new stations connect.
- *Follow-up:* Why must $\Phi(s')$ be forced to zero on terminal game-over states?

---

### C. Architecture and Component Interactions

**Q7. Why is this architecture *not* a microservice architecture?**
- *Concise answer:* The simulation rules, router, water checks, action validator, and observation projector are internal logical modules inside one compiled binary—not independently deployed networked services. Even in live mode, all gameplay runs in one server process on port 6969.
- *Deeper explanation:* Splitting tightly coupled 30 Hz physics and million-step RL loops across network RPC boundaries would destroy performance and multiply failure modes with no independent scaling benefit.
- *Follow-up:* Which boxes in the diagram *are* separate OS processes?

**Q8. Why does the Simulation Core expose *two* different adapters (HTTP/WebSocket server and C shared library)?**
- *Concise answer:* Browser clients need cross-language real-time push streaming with easy JSON debugging, while RL training needs millions of raw-memory simulation steps per minute without text parsing or socket overhead. Wrapping one core with two adapters keeps rules identical across both worlds.
- *Deeper explanation:* Without the dual-adapter design, teams often duplicate game rules in JavaScript and Python—risking subtle physics divergence where an agent learns to exploit bugs that don't exist in the visual game.
- *Follow-up:* What new maintenance cost does maintaining two adapters introduce?

**Q9. How does the Live Hybrid Agent interact differently with the backend compared to a browser client?**
- *Concise answer:* Both connect to the same WebSocket stream, but the browser renders every snapshot and sends high-level named actions from drag gestures, whereas the agent uses WebSocket snapshots only for cadence (every 120 ticks) and pause/death resets, pulls heavy graph tensors via HTTP `GET /api/obs`, and sends flat integer `action_by_id` envelopes.
- *Deeper explanation:* Pulling `/api/obs` over HTTP on demand keeps large float arrays and 4,087-bit masks off the 30 Hz broadcast sent to every human browser tab.
- *Follow-up:* Is the live agent "pure reinforcement learning"? Explain honestly.

---

### D. End-to-End Execution Flows

**Q10. Trace what happens from the moment a player drags a new line across the River Thames to the moment it appears on screen.**
- *Concise answer:* The browser previews locally, sends `add_line [0, 1]` over WebSocket on release, the server's read pump queues it into the action channel, the dispatcher validates tokens and water crossings before deducting 1 line + 1 tunnel + 1 auto-deployed locomotive, bumps topology version, and the next tick lazily rebuilds the routing graph and broadcasts the updated snapshot to repaint the line and bridge marker.
- *Deeper explanation:* If any precondition fails (zero tunnels, zero trains, duplicate stop), zero resources are deducted and a targeted `action_error` JSON frame returns as a brief browser toast.
- *Follow-up:* What happens if the player releases the drag in empty space?

**Q11. Why can a city suddenly stop moving even when the server is alive and the user never clicked Pause?**
- *Concise answer:* Either a weekly reward offer arrived at tick 4,200 (freezing physics until card 0 or 1 is selected), or a station's overcrowding timer hit zero (setting alive to false). The server intentionally keeps broadcasting snapshots in all frozen states so clients display the correct modal.
- *Deeper explanation:* In headless RL training, the legality mask disables every action except the two reward cards during a weekly freeze, guaranteeing the agent resolves the freeze before making track edits.
- *Follow-up:* What subtle difference exists between card `0`/`1` positional indices and reward-type enum values?

**Q12. Trace one macro-step inside a parallel RL worker process.**
- *Concise answer:* The worker receives one action ID over an OS pipe, executes up to four 1-second sub-steps against its in-process Go simulator (applying the action only on sub-step 0 and `NoOp` afterward), collects the 8-channel reward breakdown plus observation and mask on each sub-step, breaks early if the game ends or any station begins overcrowding, adds PBRS shaping, and returns the batch item up the pipe.
- *Deeper explanation:* Grouping sub-steps prevents the neural network from making redundant 30 Hz decisions while still reacting quickly to emergencies.
- *Follow-up:* How does a weekly reward firing on tick 15 of sub-step 0 affect the remaining sub-steps?

---

### E. Internal Algorithms and Mechanisms

**Q13. Why does the policy factorize 4,087 discrete actions hierarchically instead of using a flat softmax?**
- *Concise answer:* Station insertion occupies 3,150 of 4,087 slots (77%), whereas `NoOp` has 1 slot and `AddTrain` has 7. An untrained flat softmax pours almost all probability mass onto insertion purely by slot count, starving essential actions and inflating gradient variance. Hierarchical factorization selects among 12 valid action types first, then scores parameters inside the chosen slice.
- *Deeper explanation:* Using the chain rule of probability ($\log P(a) = \log P(\text{type}) + \log P(a \mid \text{type})$) lets PPO still store and optimize flat joint log-probabilities while keeping category competition balanced.
- *Follow-up:* Why is `AddCarriage` indexed by line (7 slots) rather than train (28 slots)?

**Q14. Why combine a Graph Attention Network (GATv2), DiffPool, and an LSTM in one model?**
- *Concise answer:* Each solves a distinct problem: GATv2 handles variable numbers of stations and irregular connectivity with dynamic edge-aware attention; DiffPool compresses any city size into 4 fixed regional clusters; and the LSTM tracks temporal trends (such as filling vs. draining queues) that a single snapshot hides.
- *Deeper explanation:* Meanwhile, per-station embeddings bypass pooling to feed spatial cross-attention scorers (with geometric distance bias) so the model can still target exact station pairs for new lines and extensions.
- *Follow-up:* What structural information does the exported edge list currently hide from GATv2?

**Q15. How does the station overcrowding state machine prevent both false-alarm flicker and a `6↔7` infinite-hover exploit?**
- *Concise answer:* It starts a 47-second timer—45 seconds visible plus a 2-second hidden grace buffer—that pauses only while a train dwells at the platform. When the queue drops to capacity or below, the timer recovers *linearly* upward at normal tick speed rather than resetting instantly to full, only resetting once it climbs back to 47 seconds.
- *Deeper explanation:* Brief spikes die quietly inside the 2-second grace window, while a station oscillating between 6 and 7 riders slowly bleeds down its timer and eventually triggers game-over.
- *Follow-up:* Does overcrowding stay paused during the slower boarding phase after dwell finishes?

---

### F. Data Architecture and State Management

**Q16. Why does this system use zero database (no PostgreSQL, SQLite, or Redis)?**
- *Concise answer:* Live game sessions are intentionally ephemeral, tiny (≤30 stations, ≤7 lines), and must step millions of times per minute inside worker RAM during RL training. Disk or network database round-trips would crush training speed while solving a durability problem the project does not have.
- *Deeper explanation:* Only trained model weights, offline expert datasets, and TensorBoard metric logs require persistence across runs, handled simply by local files.
- *Follow-up:* If you later wanted persistent leaderboards and replay histories, which storage choice would fit best *before* jumping to PostgreSQL?

**Q17. How does the project maintain referential integrity and avoid rebuilding the routing graph on every tick?**
- *Concise answer:* Lines and trains are soft-deleted into reusable slots (preventing unbounded ID growth past fixed RL limits), track mutations validate all preconditions before modifying state and remap train segment indices, and every topology change bumps a version counter so the cached adjacency graph rebuilds lazily only when out of date.
- *Deeper explanation:* Passengers, by contrast, are hard-deleted upon delivery (only the scalar score remains) because no other entity references a passenger ID.
- *Follow-up:* Why do CGO simulator handles *never* reuse IDs even though lines and trains do?

**Q18. What is the difference between `ShortenLine` and `RemoveLine` regarding onboard passengers?**
- *Concise answer:* `RemoveLine` dumps every onboard rider onto the closer endpoint of their current segment, refunds all line/tunnel/carriage/train assets, and charges a calibrated disruption penalty. `ShortenLine` rebuilds the routing graph immediately and disembarks *only* passengers whose route can no longer be served by that line and direction.
- *Deeper explanation:* Both prevent permanently trapped passengers consuming train seats forever.
- *Follow-up:* Why does the browser's train interpolator check whether `line_id` changed for the same train ID?

---

### G. Concurrency and Synchronization

**Q19. Why isn't wrapping the simulator in an atomic pointer enough to make the live backend server thread-safe?**
- *Concise answer:* An atomic pointer protects only the *swap of the address itself* during map restarts. Multiple goroutines following that same pointer—the tick loop, action dispatcher, and HTTP `/api/obs` handler—still read and mutate the simulator's internal slices and maps concurrently without a lock.
- *Deeper explanation:* A clean fix routes ticks, actions, and `/api/obs` reads through one single-owner goroutine event loop or guards every simulator access with a read–write mutex.
- *Follow-up:* What other channel-level panic hazard exists when a client disconnects while an error message is in flight?

**Q20. Why do RL training workers use spawned separate processes with shared memory disabled?**
- *Concise answer:* Separate processes guarantee private memory isolation for each Go simulator handle (no mutex needed per simulator), and disabling POSIX shared memory avoids operating-system buffer and semaphore leaks documented in the trainer.
- *Deeper explanation:* The trade-off is slightly higher pipe serialization overhead between coordinator and workers, which is minor compared to neural forward/backward passes.
- *Follow-up:* What happens to the training run if one worker process hits a fatal crash?

**Q21. Why does the live server use a single sequential action dispatcher with a bounded queue instead of spawning a goroutine per incoming action?**
- *Concise answer:* A single dispatcher ensures two incoming WebSocket edits (like two players creating and deleting lines simultaneously) execute one after the other without interleaving, while the bounded 512-slot queue caps memory and prevents unbounded goroutine growth under message bursts.
- *Deeper explanation:* This achieves sequential consistency among queued commands—though not against the tick loop or HTTP observation handler until simulator locking is added.
- *Follow-up:* What happens when that 512-slot queue fills up completely?

---

### H. Security and Reliability

**Q22. What are the real security exposures of running `make game` on shared Wi-Fi?**
- *Concise answer:* Both frontend (port 3000) and backend (port 6969) bind all network interfaces with no authentication, no authorization, no TLS encryption, and unrestricted WebSocket origin checks plus wildcard CORS—so anyone on the LAN or any malicious tab in the user's browser can control or restart the game.
- *Deeper explanation:* Additionally, `.pt` checkpoints load via pickle-enabled deserialization, which executes arbitrary code if an untrusted weight file is loaded.
- *Follow-up:* What is the minimal low-effort change to close most of the network exposure for local play?

**Q23. How do the browser and live agent handle dropped connections, and what's missing compared to production clients?**
- *Concise answer:* The backend uses 54-second pings and 60-second pong timeouts (plus 10-second write deadlines) to clean up ghost clients. Both browser and live agent reconnect forever on a fixed 2-second delay, resyncing instantaneously from the next full snapshot. Missing: exponential backoff, jitter, and max retry caps.
- *Deeper explanation:* Full snapshots eliminate the need for complex delta-replay protocols during recovery.
- *Follow-up:* Why can a silent Wi-Fi drop leave a ghost client sitting on the server for up to 60 seconds?

**Q24. Are live-server actions idempotent? Give a concrete example.**
- *Concise answer:* No—there are no idempotency keys or deduplication caches. Commands like `pause` are naturally idempotent, while `add_train` executes twice if duplicated—and even raw duplicate `add_line [0, 1]` over WebSocket can build two parallel lines because duplicate-direct-edge prevention lives only in the RL mask, not inside the engine's line-creation validator.
- *Deeper explanation:* Idempotency keys matter whenever retries cross unreliable networks.
- *Follow-up:* Which reward/edit commands *do* safely reject a second duplicate call?

---

### I. Performance and Scalability

**Q25. Where are the main performance bottlenecks at high speed or large scale?**
- *Concise answer:* (1) Legality mask generation scanning up to ~4,005 candidate edits with water checks per macro-step; (2) full-snapshot JSON re-serialization broadcast on every tick (even at 300 TPS × many viewers); (3) multi-horizon counterfactual rollouts simulating up to 6 × 1,440 ticks on high-impact edits; and (4) up to 4 Python→C→Go round-trips per macro-step.
- *Deeper explanation:* A very cheap immediate win for live play is decoupling simulation TPS from broadcast FPS—running 10 physics ticks internally while sending browsers a smooth 30 Hz stream.
- *Follow-up:* What happens to the AI when a city survives past 30 stations or 100 bidirectional segments?

**Q26. Why does the full trainer store rollout buffers in CPU RAM instead of GPU VRAM?**
- *Concise answer:* Rollout buffers hold full trajectory batches of 30×32 nodes, 200×10 edges, 4,087-bit masks, and LSTM hidden states across all environments and steps—storing them on GPU wastes limited VRAM needed for model activations and gradients. Only active minibatches move to GPU during updates.
- *Deeper explanation:* Combined with allocator fragmentation hints (`expandable_segments`), this keeps VRAM usage predictable.
- *Follow-up:* Is the multi-GPU `DataParallel` wrapper in the full trainer actually accelerating multi-GPU runs right now?

**Q27. What causes disk exhaustion on long local CPU training runs?**
- *Concise answer:* The GPU trainer saves numbered checkpoints every 10 updates and prunes all but the last 5. The local CPU trainer saves a full checkpoint *on every single update* with **no pruning**, so long runs accumulate files indefinitely.
- *Deeper explanation:* By contrast, `model_best.pt` is never pruned by automated cleanup (though the BC trainer can overwrite it unconditionally!).
- *Follow-up:* How do emergency saves on `Ctrl+C` differ between the GPU and local CPU trainers?

---

### J. Architectural Decisions and Alternatives

**Q28. Why choose Go + Python + vanilla TypeScript instead of all-Python or React?**
- *Concise answer:* Go gives fast deterministic physics, easy goroutine concurrency, and clean C-shared library export; Python gives PyTorch and Gymnasium; vanilla TypeScript + Canvas gives direct pixel-level control with zero framework churn for just three modals and a HUD dock.
- *Deeper explanation:* The real cost isn't the three languages—it's the lack of a single shared schema/contract generator and cross-language CI tests, which let drift bugs slip in.
- *Follow-up:* Under what requirements would compiling the Go core to WebAssembly beat running a backend server?

**Q29. Why PPO over off-policy Deep Q-Networks (DQN), and why an expanding curriculum over sequential stages?**
- *Concise answer:* PPO is far more stable with recurrent memory, large legality-masked action spaces, and sparse cliff-edge failures than off-policy replay-buffer DQN. An expanding-pool curriculum *adds* harder maps (Berlin → +London → +Tokyo → +NYC) while retaining earlier ones to prevent catastrophic forgetting.
- *Deeper explanation:* Note that the trainers currently pass `best_avg_score` instead of `current_avg` into curriculum promotion checks—a subtle bug that promotes stages permanently after one lucky spike.
- *Follow-up:* Why is the project's counterfactual lookahead module *not* true full tree-search MCTS?

**Q30. Why choose in-memory FFI over gRPC for training?**
- *Concise answer:* On a single workstation, direct memory pointers avoid network framing, loopback TCP stacks, and serialization millions of times per run. gRPC would only pay off in a multi-node distributed cluster where workers live on separate machines from the learner.
- *Deeper explanation:* The FFI trade-off is tighter platform compilation (`gcc` + Go `.so` build) and manual lifetime tracking (`Free` calls required to prevent handle leaks).
- *Follow-up:* Why are `simulator/libminimetro.h` and `ml/libminimetro.h` out of sync?

---

### K. Failure Scenarios and Edge Cases

**Q31. What happens when a player inserts an island station that splits one dry track into two river crossings, with only 1 tunnel token left?**
- *Concise answer:* `InsertStation` computes `netTunnels = cross1 + cross2 - origTunnel = 1 + 1 - 0 = 2`. Seeing inventory `1 < 2`, both the RL mask and engine validator reject the move cleanly (`"no tunnel tokens available"`) with zero tokens spent and no slice changes.
- *Deeper explanation:* Conversely, if inserting a station eliminates an existing tunnel crossing (`netTunnels = -1`), the engine *refunds* 1 tunnel token automatically.
- *Follow-up:* How does `InsertStation` update trains already moving on the line?

**Q32. What happens if a GPU training run is killed mid-save of `model_best.pt`?**
- *Concise answer:* Because checkpoints overwrite the destination path directly without writing to a temporary file and renaming atomically, `model_best.pt` can become truncated and unreadable. Recovery falls back to the latest surviving numbered checkpoint (up to 9 updates earlier), because the GPU trainer has no `Ctrl+C` emergency handler.
- *Deeper explanation:* Atomic temp-file-plus-rename (and checksums) eliminates partial-write corruption completely.
- *Follow-up:* Why does the local CPU trainer handle `Ctrl+C` more gracefully?

**Q33. Why do rare station shapes (`Gem`–`Oval`) work smoothly in the Go engine and browser, yet confuse the Live Hybrid Agent?**
- *Concise answer:* The observation expanded from 5 to 10 station-shape one-hot columns (`2..11`), and the Go engine and browser renderer support all 10—but the Live Hybrid Agent's override helpers still inspect only the first 5 columns (`2..6`), treating rare shapes as dead/non-existent stations.
- *Deeper explanation:* This is a textbook example of schema drift without centralized constant sharing or automated cross-layer tests.
- *Follow-up:* What analogous stale-index bug exists inside the counterfactual arbiter?

---

### L. Known Limitations and Potential Improvements

**Q34. Why did almost every verified bug occur outside the Go simulation engine's core rules?**
- *Concise answer:* Because the only automated tests in the entire repository are 27 Go engine tests covering core rules (maps, water, routing, physics, topology, resources). The server, C bridge, UI, and Python ML stack have zero automated tests and no CI pipeline—allowing contract drift, races, and script crashes to persist unnoticed.
- *Deeper explanation:* Test coverage strongly predicts defect location: untested seams accumulate silent regressions during rapid iteration.
- *Follow-up:* What single test suite gives the highest ROI to add first?

**Q35. If you had only one day to harden this codebase, what three fixes would you prioritize—and what would you *skip*?**
- *Concise answer:* First: synchronize live-server simulator access and channel closes (prevents crashes/races). Second: fix the highest-impact correctness bugs (`add_carriage` payload, `ReverseLine` progress inversion active at 50% in training, `generate_expert_dataset.py` transpose, curriculum `current_avg`, `agent.py` `2:12` slice). Third: default to loopback binding and atomic checkpoint writes. Skip: Kubernetes, microservices, Kafka, PostgreSQL, or rewriting in Rust.
- *Deeper explanation:* Engineering discipline fixes proven correctness and safety faults *before* adding distributed infrastructure.
- *Follow-up:* How would you verify that the live-server race fix actually works?

**Q36. What claims in the repository's existing docs/README should you explicitly caveat if discussing this project?**
- *Concise answer:* Flag that: (1) Berlin has zero water (no Spree River) and Tokyo has no Shinkansen speed mechanic; (2) London/NYC/Tokyo all start with 3 tunnels; (3) the observation layout is 10-shape one-hot at `2..11`, not 5-shape at `2..6`; (4) the action space has 12 types (`4,087`), not 13; (5) the model is 3× GATv2 + DiffPool + LSTM, not 2× GATv2 + mean/max; (6) the live agent is hybrid RL + 6 rule tiers, not pure ML; and (7) no evaluation event logs exist locally, and pre-trained `.pt` checkpoints couldn't be executed without `venv`/`.so`.
- *Deeper explanation:* Being transparently accurate about verified reality vs. documentation drift is a strong signal of senior engineering judgment.
- *Follow-up:* Why should you verify binary checkpoint weights before citing any score from a README?

---

## Section 4 — Scenario-Based Assessment

Attempt each scenario independently before expanding its solution.

1. **The Phantom Carriage:** A player drags a carriage token onto a train on **Line 2** (Line 0 was deleted earlier). What happens on screen, and why?
2. **The Frozen Week:** In headless RL training, a weekly reward card fires on tick 15 of sub-step 0. What happens to the action mask on the next coordinator step, and what happens if the trainer hadn't included reward card features in globals?
3. **The Teleporting Train:** A researcher runs `train.py` with default arguments targeting `--maps 0 1 2 3 --map-mode stratified`. Name **two** surprising behaviors that actually occur silently on step 1!
4. **The Overcrowding Close Call:** Station 3 (interchange, capacity 18) holds 10 passengers. How does the Go engine judge its crowding vs. the Python environment wrapper's `sub_py_crowd` penalty?
5. **The Closed-Loop Surprise:** A player closes Line 1 into a 4-station loop. Identify **two** downstream places in the system that silently ignore that wrap-around closing track segment.
6. **The BC Clobber:** A team trains a strong RL model for 10 hours saving `model_best.pt`. Then a teammate runs the behavioral cloning trainer into the same folder achieving 75% validation accuracy. What happens to `model_best.pt`—and why would the BC model likely perform poorly on graphs anyway?
7. **The Shared-Wi-Fi Prank:** You demo `make game` on public Wi-Fi. Someone else opens your laptop's IP on port 6969 and floods invalid JSON messages larger than 10 KB, then rapidly disconnects. How does the server behave?
8. **The 50-Station Marathon:** A skilled human survives 25 minutes on Berlin (53 stations spawned) and switches on the AI button. Explain what the AI can and cannot see or build.

<details><summary>Answers & Explanations (Read Only After Attempting!)</summary>

1. **Phantom Carriage:** The UI sends `add_carriage` with `train_id`, but the server reads `line_id` (defaulting to `0`). Because Line 0 was removed, the server rejects it with `"line is removed"`, shows a toast alert, and leaves Line 2 without the carriage. (If Line 0 were active, the carriage would land silently on Line 0 instead!)
2. **Frozen Week:** The mask disables *all* 4,085 other actions and enables only `4050` and `4051` (positional card 0 and 1). Without global card one-hots (`13..22`), the agent would be forced to pick blindly without knowing which card holds Line, Train, Tunnel, Carriage, or Interchange.
3. **Teleporting Train / Default Training:** (1) Default `--curriculum=True` silently overrides `--maps` and `--map-mode stratified` into **Berlin-only `mixed` mode**. (2) Default `flip_prob = 0.5` enables `LineOrientationAugmentation`, invoking the buggy `ReverseLine` (`Progress` not inverted), which teleports mid-segment trains throughout normal training!
4. **Overcrowding Close Call:** Go sees `10 <= 18` (safe, `0` penalty, no timer). Python's `sub_py_crowd` hardcodes capacity `6` (`10 / 6 = 1.67 > 0.8`), charging an erroneous extra penalty of `-0.1 * (1.67 - 0.8) = -0.087` on every sub-step!
5. **Closed-Loop Surprise:** (1) The exported ML observation edge list omits wrap-around closing edges, so the GNN views the loop as an open chain. (2) The browser drag handler's `findSegmentToInsert` omits closing segments, so users cannot insert stations, drop trains, or right-click delete on that edge. *(Also, no UI control exists to reopen the loop.)*
6. **BC Clobber:** `train_bc.py` unconditionally overwrites `model_best.pt` with hardcoded `best_avg_score = 150.0`—clobbering the RL checkpoint! Worse, `generate_expert_dataset.py` scrambled `edges` with `.reshape(200, 2)` instead of `.T`, and `train_bc.py` trains statelessly without carrying LSTM memory.
7. **Shared-Wi-Fi Prank:** Port `6969` accepts the connection (no auth, all interfaces). Messages over `4,096` bytes hit `SetReadLimit` and close the connection immediately; smaller bad JSON hits `ParseAction`, returns `action_error`. Rapid disconnects concurrent with pending error sends risk triggering the backend's `send on closed channel` panic, killing the entire server.
8. **50-Station Marathon:** Humans can play all 53 stations normally. The AI's observation buffer and action space cap at `30` stations (`0..29`), so Stations `#30..#52` are completely invisible and unreachable to the AI—and if total directed track segments exceed `200`, the observation writer stops filling edges past `200` while still incrementing `numEdges`.

</details>

---

## Section 5 — Diagrams You Must Be Able to Draw From Memory

Practice sketching each of these from [phase9.md](file:///home/leomarshall/mini-metro/learn/phase9.md) on a blank sheet and explaining every arrow aloud:

1. **System Context Diagram** (2 user roles, local disk, hardware—zero cloud/DB/auth).
2. **Core + Dual Adapters High-Level Diagram** (single Go engine → WS/HTTP server adapter vs. in-memory C-shared library).
3. **Three Runtime Modes / Process Deployment Diagram** (Mode A: 3 processes + browser; Mode B: 1 coordinator + N spawned workers; Mode C: 1 offline tool process).
4. **Live `AddLine` Sequence Diagram** (local preview → WS → queue → dispatch → pre-mutation validation → auto-train + bump version → tick rebuild → broadcast).
5. **Headless RL Rollout & PPO Update Sequence** (fan-out/gather over pipes → 4×1s sub-steps + early break → PBRS → GAE → 16-step chunked PPO + KL early stop → disk checkpoint).
6. **Station Overcrowding & Line/Train Slot-Reuse State Machines** (`47s = 45s + 2s` grace, dwell pause, linear recovery; reusable slot cycles).
7. **Live Server Concurrency & Race Diagram** (single dispatcher vs. unlocked simulator accessed by tick loop & `/api/obs`, plus `sendError` vs. `Hub` close race).
8. **GATv2 → DiffPool → LSTM → 12-Type Hierarchical Policy Diagram** (showing dual skip from per-station embeddings to spatial cross-attention heads).

---

## Section 6 — Final Mastery Checklist

Confirm you can explain each item clearly in plain language without opening the repository:

- [ ] Give the 30-second, 5-minute, and detailed technical project explanations naturally.
- [ ] Explain why the Simulation Core uses Go + dual adapters (server & C ABI) rather than browser-only or microservices.
- [ ] Distinguish logical components from OS processes across all three runtime modes.
- [ ] Trace human track edits (`AddLine`, `ExtendLine`, `InsertStation` tunnel delta, `ShortenLine` disembarkation, `RemoveLine` refunds/disruption, `CloseLoop`/`OpenLoop`).
- [ ] Explain the 3 ways a city freezes (manual pause, 4,200-tick reward freeze, overcrowding game-over).
- [ ] Manually trace transfer-first A\* (1,000/500 penalties) and explain the boarding starvation guard.
- [ ] Explain thick-river + ray-casting polygon water checks and sinusoidal train kinematics + express skip.
- [ ] Explain parallel-offset octilinear rendering, arc-length train placement, and snapshot interpolation reset guards.
- [ ] Contrast flat vs. 12-type hierarchical 4,087-action masking, and explain GNN/GATv2, DiffPool, cross-attention, and LSTM roles.
- [ ] Explain GAE, PPO clipping, KL early stopping, PBRS invariance, and expanding-pool curriculum learning.
- [ ] Explain why no database is used, which entities are hard-deleted vs. slot-recycled, and what survives crashes/interrupts.
- [ ] Name and explain every major verified bug/gap honestly (`add_carriage`, `ReverseLine` + `flip_prob=0.5`, server races, closed-channel panic, loop wrap edges, `agent.py` `2:7`, `intervention.py` indices, BC `.reshape` & overwrite, `run_reward_ablations` `KeyError`, curriculum `best_avg_score`, open local ports, pickle loading, `README` drift).
- [ ] Defend trade-offs against alternatives *and* prioritize P0→P3 redesign steps without pitching hype infrastructure.
- [ ] Acknowledge honestly what was **not** dynamically verified locally (`ml/libminimetro.so`, `ml/venv/`, `ui/node_modules/`, binary `.pt` weights, `go test -race`).

---

## Section 7 — Learning Coverage Audit & Applied Corrections

### Audit Method
Every source file across `simulator/`, `ml/`, and `ui/` was cross-checked against `learn/phase1.md`–`learn/phase9.md`, alongside targeted constant, augmentation, UI, and documentation checks.

- **File Inventory Coverage:** **100%** of `.go`, `.py`, `.ts`, and `.sh` files in `simulator/`, `ml/`, and `ui/` are accounted for in `learn/phase1.md` (zero omitted source files).
- **Inaccurate / Stale Claims Caught in External Repo Docs (Already Flagged):** `readme.md`, `resrc/todo.md`, `simulator/libminimetro.h`, `simulator/cmd/main.go`, and untracked `docs/` drift were accurately distinguished from implemented code throughout Phases 1–9.

### Gaps Identified & Corrections Applied to Earlier Learning Docs

| # | Gap / Under-Stated Interaction Found | Root Repo Evidence | Documents Updated |
|---:|---|---|---|
| **1** | **Default training continuously triggers `ReverseLine` teleportation:** Earlier phases described `ReverseLine`'s missing `Progress = 1.0 - Progress` bug and `LineOrientationAugmentation` separately, without explicitly flagging that `flip_prob = 0.5` is **enabled by default** in both training launchers—so mid-segment train teleportation occurs continuously during normal training. | `ml/train.py:36,227,231`, `ml/train_local.py:41,384,388`, `ml/env.py:623-638`, `simulator/engine/simulator.go:882-921` | Updated `learn/phase1.md`, `learn/phase4.md`, `learn/phase5.md` |
| **2** | **Duplicate direct `add_line` gap missing from Phase 1 bug list:** Phase 7 caught that `addLine` lacks the duplicate-direct-edge check present in `GetActionMask` (allowing parallel lines via raw WebSocket calls), but Phase 1 §11.1 hadn't listed it explicitly. | `simulator/engine/action_space.go:196-221`, `simulator/engine/simulator.go:203-295` | Updated `learn/phase1.md` §11.1 |
| **3** | **Unused `debias_extension_embeddings()` & stateless BC training:** Phase 1 mentioned the method and BC pipeline, without explicitly marking `debias_extension_embeddings()` as dead code (never called anywhere) or noting that `train_bc.py` trains without carrying recurrent LSTM state across steps. | `ml/model.py:537`, `ml/train_bc.py` (passes `lstm_state=None` per sample batch) | Updated `learn/phase1.md` §11.1 |

### Remaining Honest Limits (Unchanged / Cannot Be Verified Without Local Setup)
- Binary `.pt` checkpoints (`ml/runs/minimetro_ppo/model_best.pt` 93 MB, `ml/runs/minimetro_ppo_local/model_best.pt` 4.6 MB) remain uninspected at runtime because `ml/venv/` and `torch` are absent locally.
- `ml/libminimetro.so` is unbuilt and `ui/node_modules/` is absent, so Python scripts, browser canvas rendering, `tsc --noEmit`, and `go test -race` under concurrent WS/HTTP traffic remain statically verified only.
- `ui/src/style.css` exact visual layout/responsive rules were not audited line-by-line (intentionally outside architectural scope).
- No TensorBoard event logs or committed evaluation reports exist in the repository; all historical score claims in `readme.md` / `resrc/` remain unverified.

