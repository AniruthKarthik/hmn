# Phase 7 — Systems Engineering Principles, Reliability & Behavior Under Stress (`mini-metro`)

> **How to Read This Document:** Previous phases explained *what* the project does, *how* it is organized, *how* operations flow, and *how* data lives. This chapter asks the **senior systems engineer's questions**: what happens when things run in parallel, slow down, crash, retry, duplicate, saturate, or face untrusted access? Every principle is explained from first principles *before* its technical name is introduced. Where the project lacks a safeguard (such as authentication, exponential backoff, atomic checkpointing, or full locking), we state that gap plainly rather than inventing mechanisms that do not exist.

---

## 1. Concurrency and Parallelism

**Fundamental problem:** One program often must make progress on *several independent tasks* at the same time (serving live sockets while ticking physics), or *multiply computation speed* by executing many simulations simultaneously across multiple hardware cores.

**Without it:** A single-threaded game server pauses physics while waiting for a slow client socket to read bytes; a single-threaded AI trainer leaves 15 of 16 processor cores idle, stretching a one-hour training run into sixteen hours.

**First-principles concept:**
- **Concurrency** means *structuring* a program so multiple tasks overlap in time (taking quick turns on one or more cores)—ideal for waiting on network I/O and timers. In Go, lightweight managed tasks (often called green threads or *goroutines*) let a server juggle many connections cheaply.
- **Parallelism** means *actually executing* separate computations at the exact same physical instant on distinct processor cores—ideal for heavy math and independent simulations. Because separate operating-system **processes** each own isolated memory, running one simulator per worker process achieves true parallelism without sharing mutable state.

**How this project addresses it:**
- **Live Server (Concurrency):** Runs a steady simulation tick loop, a central client-broadcast hub, a single sequential action dispatcher, an HTTP observation handler, and *two* dedicated pumps (one reader, one writer) per connected WebSocket client—all overlapping concurrently inside one process.
- **Headless Training (Parallelism):** Launches multiple independent worker processes (typically 4–16), each with its own isolated copy of the Go simulation engine loaded directly in memory, coordinated by one central training process that optionally pushes batched neural network math to a GPU. *(Note: although the full trainer wraps the model for multi-GPU parallelism when multiple GPUs exist, it invokes the unwrapped model directly—so multi-GPU parallelism is currently bypassed.)*
- **Browser Frontend (Single-Threaded Event Loop):** Runs network callbacks, input events, and animation frames cooperatively on the browser's main thread.

**Guarantees & Where They Break:** Worker parallelism cleanly isolates separate training cities from one another. Inside the live server, concurrency allows dozens of clients to stay connected without one slow reader stalling another's reads—**but** guarantees break on shared simulator memory (detailed next).

---

## 2. Synchronization and Coordination

**Fundamental problem:** Whenever two concurrent tasks touch the *same* mutable memory (a list, counter, or map), their read and write steps can interleave unpredictably—leaving half-written structures, lost updates, or fatal runtime panics.

**Without it:** A ticking physics loop updating a list of trains while an incoming message removes a line can read an out-of-bounds index or trigger a fatal concurrent map read/write crash.

**First-principles concepts:**
- **Mutual exclusion lock (*mutex*):** A single-holder baton. Before reading or changing protected state, a task acquires the lock; others wait until it is released. A **read–write lock** refines this by permitting many simultaneous readers *or* one exclusive writer.
- **Atomic pointer operation:** Updating or reading a single memory address in one indivisible hardware step so no reader ever observes a torn half-address. *(Crucial caveat: protecting the **address** does not protect the **contents** living at that address.)*
- **Bounded message channel (queue):** Passing ownership of messages safely through a synchronized pipe between producer and consumer tasks.

**How this project addresses it:**

```mermaid
flowchart LR
  subgraph Safe["Synchronized Boundaries"]
    Reg["CGO Handle Table\n(read-write lock)"]
    Mask["Shared C Mask Scratch Buffer\n(mutex)"]
    Flags["Server Playback Flags\n(paused, tps, ai_enabled — mutex)"]
    Ptr["Simulator Swap on Restart\n(atomic pointer)"]
    Chan["Action Queue (cap 512)\n& Broadcast Queue (cap 256)"]
  end
  subgraph Unsaf["Unsynchronized Gaps (Known Hazards)"]
    Sim["Simulator Internal Slices & Maps\n(NO lock across Tick Loop,\nAction Dispatcher, /api/obs)"]
    TPS["Snapshot Builder reading tps\n(NO mutex held)"]
    Close["Error Sender writing to\nclient send buffer vs. Hub closing it"]
  end
```

**Guarantees & Where They Break:**
- **Guaranteed:** Handle creation/lookup/deletion in the native C bridge will not corrupt the global handle table. Playback flag changes never tear. Swapping to a brand-new simulator on restart will never expose a half-written pointer.
- **Breaks under concurrency:** Two tasks following the *same* active simulator pointer still race on its stations, queues, lines, trains, and routing graph map. Worse, if a client disconnects while an error reply is in flight to that client's buffer, sending onto a closed channel can panic and crash the entire backend process.

### Realistic Scenario — Multiple Users Performing Operations Simultaneously
Suppose two browser tabs **and** the Live Hybrid Agent are all connected to port `6969`, and within the same millisecond:
- Tab A sends `add_line [0, 1]`.
- Tab B sends `remove_line 0`.
- The Live Agent polls `GET /api/obs`.

*Actual behavior:* Tab A and Tab B's messages enter the bounded action queue and execute **sequentially** inside the single Action Dispatcher (so `add_line` and `remove_line` do not interleave with each other!). **However**, the HTTP `/api/obs` request and the background Tick Loop do **not** pass through the Action Dispatcher—they read and mutate the same simulator concurrently with zero lock. Under unfortunate timing, `/api/obs` can observe half-updated line arrays, or the server can suffer a data race or fatal concurrent map access crash.

---

## 3. Reliability and Fault Tolerance

**Fundamental problem:** Real systems encounter malformed inputs, illegal operations, partial failures, and busy bursts. A reliable system isolates faults so one bad request does not bring down the entire application.

**Without it:** One typo in a JSON message or one illegal river crossing crashes the server for every connected player; one stalled browser freezes physics for everyone.

**First-principles concepts:**
- **Fail-fast validation vs. defensive fallback:** Validating preconditions strictly *before* modifying state prevents partial corruption. Defensive fallbacks keep loops alive when non-critical dependencies hiccup.
- **Backpressure & load shedding:** When a producer generates messages faster than a consumer can drain them, a *bounded buffer* prevents unbounded RAM growth. Choosing to **drop** excess messages (shedding load) keeps the producer responsive at the cost of losing stale updates.
- **Fault isolation:** Keeping failures inside a single request, client, or worker rather than letting them cascade globally.

**How this project addresses it:**
- Pre-mutation checks inside the Simulation Core prevent half-applied edits (for example, failing to afford the second river tunnel leaves zero tokens spent).
- Non-blocking sends on the central Broadcast Hub and incoming action channel prevent a frozen browser tab from halting the physics clock.
- The local GPU check detects unsupported compute capabilities and falls back cleanly to CPU execution rather than crashing on startup.
- Training wrappers isolate exceptions defensively (falling back to zeroed observations or resetting broken episodes).

**Guarantees & Where They Break:** One slow client cannot freeze other clients or the simulation clock, and illegal gameplay moves never corrupt resource totals. **Limitations:** The action dispatcher has *no* crash-recovery supervisor (an unhandled panic inside the simulation or closed-channel error send kills the whole server process). Inside the C bridge and macro-step loop, engine errors are silently ignored rather than reported back to Python callers—so invalid RL actions look like silent no-ops.

---

## 4. Error Handling, Retries, and Timeouts

**Fundamental problem:** Operations across networks and subsystems fail unpredictably. Waiting forever hangs programs (*deadlock/freeze*); retrying blindly too quickly overwhelms a struggling service (*retry storm*); retrying non-safe actions duplicates side effects.

**Without it:** A disconnected server leaves the browser spinning forever or causes the live agent to hang indefinitely on one HTTP request.

**First-principles concepts:**
- **Timeout:** A hard deadline after which a caller stops waiting and treats the attempt as failed.
- **Retry with fixed delay vs. exponential backoff:** Retrying after a constant pause (e.g., 2 seconds) is simple; *exponential backoff* doubles the wait each failure (`1s, 2s, 4s, 8s...`) to avoid hammering a recovering server.
- **Idempotency:** An operation is *idempotent* if running it twice produces the exact same end state as running it once (for example, "set paused = true" is idempotent; "add a train" is *not*). Production systems use unique *idempotency keys* to detect duplicate retries.

**How this project addresses it:**
- **Timeouts:** Backend WebSocket writes time out after `10s`; idle client silence times out after `60s` (kept alive by pings every `54s`). The Live Hybrid Agent enforces a `1.0s` timeout on `GET /api/obs`.
- **Retries:** Both the browser sync client and the Live Hybrid Agent reconnect automatically using a **fixed 2-second retry loop** (no exponential backoff, no maximum retry cap, no jitter).
- **Idempotency:** **Not implemented** (no request IDs or deduplication cache). Some commands are naturally idempotent (`pause`, `resume`, `set_speed`), while most city edits are **not**.
- **Error surfacing:** Backend parse/apply errors return targeted `action_error` JSON alerts (displayed as transient ~2.8-second browser toasts). Inside the RL environment wrapper, unexpected errors silently reset the episode.

### Realistic Scenario — A Request Arriving More Than Once
Suppose a player clicks or a buggy script sends the **exact same command twice** back-to-back:
- **Duplicate `pause`:** Harmless (naturally idempotent—stays paused).
- **Duplicate `add_train` on Line 0:** **Executes twice!** If 2 spare locomotives existed and Line 0 has room (`<4`), *both* locomotives are spent and 2 trains spawn—no idempotency key catches the duplicate.
- **Duplicate `choose_reward` (`choice: 0`):** First succeeds and clears the pending reward offer; second fails cleanly with `"no pending reward choice available"` and sends an error toast.
- **Duplicate `add_line [0, 1]`:** First creates Line 0 (spending 1 line + 1 train); second fails cleanly because the duplicate-direct-connection check or train/line check—wait: inside the *engine* `addLine` itself does **not** check whether `(0, 1)` is already directly connected (only the RL legality mask checks that!)—so sending raw duplicate `add_line [0, 1]` over WebSocket **actually builds a second parallel line on top of Line 0** if enough lines/trains/tunnels remain!

### Realistic Scenario — External Dependency Unavailable
The system has no external cloud services, so the equivalent scenario is **the backend server (`:6969`) being down or slow**:
- *Browser opened first:* Renders `"Connecting to simulator..."` and retries opening the WebSocket every 2 seconds forever until port `6969` responds.
- *Live Hybrid Agent started first:* Loads its neural checkpoint into RAM, fails to connect to `:6969`, prints a retry message, sleeps 2 seconds, and repeats forever.
- *HTTP `/api/obs` stalls past `1.0s` while WebSocket stays open:* The agent catches the timeout exception, logs it, skips that decision tick, and tries again 120 ticks later.

---

## 5. Crash Recovery and Persistence Guarantees

**Fundamental problem:** Processes terminate unexpectedly due to power loss, out-of-memory kills, bugs, or a user pressing `Ctrl+C`. Any work held only in volatile memory disappears instantly.

**Without it:** Hours of neural network training vanish on a single accidental interrupt; half-written files leave corrupted unreadable blobs.

**First-principles concepts:**
- **Checkpointing:** Periodically freezing full resumable state (not just final outputs—also optimizer momentum, step counters, curriculum stage, and random-number states) to disk.
- **Atomic file replacement:** Writing a new file to a temporary name, flushing it to disk, and renaming it over the target filename so a crash mid-write leaves the *previous* complete file intact.
- **Checksums:** Stored hashes verifying a file wasn't silently truncated or corrupted.

**How this project addresses it:**
- **Live Game State:** **Zero durability.** Restarting the backend always generates a fresh city.
- **GPU / Full Trainer:** Saves full periodic checkpoints every `10` updates (keeping the last `5` numbered files, never pruning the best model), saves `model_best.pt` on new peak rolling average, and saves raw weights on normal completion. **No `Ctrl+C` or crash emergency save handler exists** in this script.
- **Local CPU Trainer:** Saves a full checkpoint *every* update (never pruned, retaining RNG & optimizer states), wraps execution in interrupt/exception handlers that write emergency checkpoints (`interrupted` / `error`), and always writes `model_final.pt` inside a final cleanup block.
- **Atomic writes & checksums:** **Not implemented.** All saves write directly over the target filename.

### Realistic Scenario — A Component Crashing Halfway Through an Operation
- **Crash mid-save of `model_best.pt`:** Because there is no temp-file-then-rename commit, `model_best.pt` becomes a **truncated, unreadable zip archive**. In GPU training, the next best recovery point is the latest surviving numbered `checkpoint_NNNNN.pt` (up to 9 updates older).
- **Crash mid-step inside one RL Worker Process:** Because the worker runs across an OS pipe inside the asynchronous vectorized environment, a hard crash (e.g., segmentation fault in native code) breaks the pipe and crashes the entire training run—there is **no** automatic worker respawn/supervisor loop.
- **Crash of the Browser Tab:** Zero impact on the backend server; the game keeps running (and the Live Agent keeps playing if enabled). Reopening the tab re-syncs immediately on the very next snapshot broadcast.
- **Crash of the Backend Server:** All active cities vanish immediately. Both browser and Live Agent drop into 2-second reconnect loops until an operator restarts the server on a brand-new city.

---

## 6. Scalability and Resource Management

**Fundamental problem:** Growing traffic, faster speeds, longer games, or larger training runs consume finite CPU cores, RAM, GPU VRAM, file descriptors, and OS synchronization objects. Unbounded growth eventually crashes the host.

**Without it:** Unreleased simulator handles leak RAM continuously during search; spawning dozens of workers exhausts GPU memory or OS shared-memory semaphores; growing games overflow fixed arrays.

**First-principles concepts:**
- **Vertical vs. horizontal scaling:** *Vertical* adds faster/bigger CPU, RAM, or GPU on one machine; *horizontal* spreads work across multiple networked machines.
- **Resource lifetime management & pooling:** Explicitly freeing allocated objects when done (especially across language boundaries where garbage collectors cannot see foreign pointers) and reusing fixed-size pools.
- **Bounded buffers:** Putting hard caps on queues and array dimensions to keep memory predictable.

**How this project addresses it:**
- **Scaling posture:** Strictly **single-machine vertical scaling** (no horizontal clustering, load balancers, or distributed parameter servers).
- **Memory safety measures:** Rollout buffers in the full trainer sit in CPU RAM (not GPU VRAM) to save graphics memory; PyTorch allocator fragmentation hints (`expandable_segments`) are enabled; asynchronous workers disable POSIX shared memory to prevent semaphore leaks; counterfactual clones are freed inside guaranteed cleanup blocks; line and train IDs recycle slots to stay compact.
- **Hard capacity caps:** Action space hardcodes max `30` stations, `7` lines, `15` insertable segments per line; native bridge and HTTP observation API cap edges at `200` directed segments (`100` bidirectional links); outbound client queues cap at `256`, action queue at `512`.

### Realistic Scenario — System Load Increasing Significantly
1. **10× speed (`tps = 300`) with 20 browser tabs connected:** The server attempts to serialize full JSON snapshots (including every station, every waiting passenger's destination shape, every line, every train, and the adjacency list) **300 times per second** × 20 clients = 6,000 JSON deliveries/second! CPU serialization overhead quickly spikes, causing tick cadence to slip below 300 TPS and filling slow clients' 256-message send buffers (silently dropping frames).
2. **A city surviving past 30 stations or 100 track segments:** Spawning never stops (`+1` station every 30s). Beyond station `#29`, the browser keeps drawing fine, **but the RL agent goes completely blind** to newer stations (`MaxStations = 30`). If active bidirectional track segments exceed `100` (`200` directed edges), the observation writer stops writing past index 199 **while continuing to increment the returned `numEdges` counter**—risking out-of-bounds mismatches downstream!
3. **Training with 32 parallel workers and large rollouts:** CPU RAM and process count climb linearly; GPU VRAM can exhaust during forward/backward batches (requiring smaller worker or step counts). Local CPU training saves a full checkpoint *every update without pruning*, eventually filling disk space on long runs!

---

## 7. Performance and Potential Bottlenecks

**Fundamental problem:** Even on fast hardware, one poorly structured hot path can dominate 80–95% of runtime.

**First-principles concept:** Performance analysis asks *"which step runs most often, and what does each run cost?"* Hot paths inside a 30 Hz loop or million-step RL rollout deserve lean representations; rare cold paths can prioritize clarity.

**Where this system is fast vs. where bottlenecks sit:**
- **Fast by design:** In-memory C ABI eliminates HTTP/JSON overhead during training; lazy graph rebuilds avoid rebuilding adjacency lists on physics-only ticks; GNN layers run batched on GPU; high-impact counterfactual lookahead incurs *zero* overhead on normal non-rebuild steps.
- **Verified bottlenecks:**
  1. *Legality mask generation:* Every macro-step iterates up to `435 + 420 + 3,150 = 4,005` candidate track edits, running geometric water-crossing checks on each.
  2. *Live server JSON broadcasting:* Re-marshals the entire world snapshot (no delta updates or binary framing!) on every single tick, even when nothing changed except train progress by `0.002`.
  3. *Counterfactual arbiter latency:* Evaluates up to `6` candidates × `48s` (`1,440` ticks) each when triggered—hundreds of times slower than a single neural forward pass.
  4. *Browser `findSegmentToInsert` & full redraw:* Rebuilds shared-edge maps and octilinear polylines on every animation frame (fast at ≤30 stations, grows linearly with segments).
  5. *Python sub-step overhead:* Calls Python → C → Go `Step` + `GetObservation` + `GetActionMask` + Python loops over stations up to 4 times per macro-step.
  6. *Unnecessary `DataParallel` overhead check & missing `GradScaler`:* Multi-GPU wrapping is configured but bypassed, and `float16` AMP without dynamic loss scaling can underflow small gradients on older GPUs.

---

## 8. Authentication, Authorization, and Security

**Fundamental problem:** Any networked service or file loader exposed to untrusted users or untrusted files can be hijacked, spoofed, overloaded, or used to execute arbitrary code.

**First-principles concepts:**
- **Authentication (AuthN):** Proving *who* you are (passwords, tokens, certificates).
- **Authorization (AuthZ):** Deciding *what* an authenticated user is allowed to do (for instance, only the game owner may restart or toggle AI).
- **Transport encryption (TLS):** Protecting messages in transit from eavesdropping or tampering.
- **Cross-Origin protection (CORS / Origin check):** Preventing a malicious website open in another browser tab from silently talking to your local server.
- **Safe deserialization:** Reading saved data files without letting them execute embedded code instructions.

**How this project addresses it (Honest Assessment):**
This project operates strictly on a **trusted local development posture**—virtually all production security controls are intentionally **absent**:
- **Zero Authentication & Zero Authorization:** Anyone able to reach port `6969` can read state, draw tracks, toggle AI, restart the game, or spam invalid actions.
- **Zero Encryption:** Plain unencrypted HTTP and WebSocket (`ws://`, `http://`).
- **Open Cross-Origin Access:** Backend accepts **every** WebSocket `Origin` header and returns wildcard `Access-Control-Allow-Origin: *` on HTTP responses.
- **Exposed Network Binding:** Both Vite (`--host`) and the Go server (`:6969`) bind to *all* network interfaces by default—not just `127.0.0.1` loopback!
- **No Rate Limiting:** Only channel buffer bounds (`512` actions, `4,096`-byte max message) curb floods.
- **Unsafe Checkpoint Deserialization:** Saved `.pt` files are loaded using Python pickle-enabled deserialization (`weights_only=False`), which can execute **arbitrary code** if someone replaces a checkpoint with a malicious file.

### Realistic Scenario — Unauthorized User Attempting Access
Suppose the developer launches `make game` on a shared university Wi-Fi network without a firewall:
- Any laptop on the same Wi-Fi subnet can connect to `http://<dev-ip>:3000` or open `ws://<dev-ip>:6969/ws`.
- A malicious webpage visited in the developer's own browser could silently open a WebSocket to `ws://localhost:6969/ws` (Cross-Site WebSocket Hijacking) and repeatedly send `restart` commands—because `CheckOrigin` unconditionally returns `true` and no token is required.
- Sharing an untrusted `.pt` checkpoint file with a teammate and loading it via `agent.py` or `train.py` executes arbitrary Python embedded in the archive with the user's full privileges.

---

## 9. Network Communication and Communication Reliability

**Fundamental problem:** Networks are unreliable: packets drop, connections go silently stale ("half-open") when cables unplug or laptops sleep, and messages can arrive faster than receivers process them.

**Without it:** Dead connections leak server memory forever; slow browsers stall the hub; abrupt drops freeze gameplay until manual page refresh.

**First-principles concepts:**
- **Heartbeat (Ping/Pong):** Periodic lightweight probe messages confirming the remote peer is still alive and reachable.
- **Full-duplex ordered stream (TCP + WebSocket):** Messages between one sender and one receiver arrive in the order sent, without manual reassembly.
- **Graceful vs. silent disconnect:** Sending a close frame tears down cleanly; silent network loss requires a read timeout to detect.

**How this project addresses it:**
```mermaid
sequenceDiagram
  participant Peer as Browser / Agent
  participant Read as Read Pump (60s deadline)
  participant Write as Write Pump (10s deadline, 54s ping)
  participant Hub as Broadcast Hub

  Write->>Peer: Ping (every 54s)
  Peer-->>Read: Pong (extends Read deadline +60s)
  Note over Peer,Read: Silent Wi-Fi drop occurs
  Write->>Peer: Ping (54s later)
  Note over Peer,Read: No Pong arrives -> 60s deadline expires!
  Read->>Hub: Unregister client & close outbound buffer
  Read->>Read: Close socket
  Note over Peer: Client notices close -> waits 2s -> reconnects
```
- **Timeouts:** `54s` ping interval, `60s` pong wait, `10s` write deadline, `4,096`-byte max incoming message.
- **Reconnect:** Browser and Live Agent both reconnect forever after a fixed `2s` pause.
- **Snapshot recovery:** Because the server pushes **full** snapshots (not incremental deltas), a reconnecting client immediately restores 100% accurate visual state on the very first message—no catch-up sync protocol needed!

### Realistic Scenario — Network Interruption Mid-Drag
Suppose a player pulls a line across the Thames just as Wi-Fi drops for 4 seconds:
- If dropped *before* release: drag completes locally in the browser, WebSocket isn't open, message is dropped with a console warning—nothing happens on the server.
- If dropped *right after* sending `add_line`: the server receives and applies it; the browser misses the next few broadcasts, detects close, reconnects 2 seconds later, and immediately sees the completed Thames line in the next full snapshot!
- If the network vanishes silently *without* closing TCP: the server holds that ghost client slot for up to `60s` until the pong deadline expires, silently dropping snapshots once the client's 256-slot buffer fills.

---

## 10. Monitoring, Logging, and Observability

**Fundamental problem:** When a complex simulation or training run misbehaves—scores collapse, agents idle, or actions fail silently—you need visibility into *what happened*, *why*, and *when*.

**Without it:** You are flying blind, guessing whether a flat score reflects a bad reward, a dead network, a broken checkpoint, or a frozen server.

**First-principles concepts:** The three pillars of production observability are **structured logs** (timestamped searchable event records), **metrics** (numeric trends over time like throughput, latency, error rates), and **traces** (tracking one request across multiple components).

**How this project addresses it:**
- **ML Training (Good Metrics):** Logs rich scalar telemetry to TensorBoard (`episodic_return`, `score` per city and overall, all reward breakdown channels, `SPS` throughput, learning rate, policy/value loss, entropy, KL divergence, clip fraction, `noop_rate`, expansion & redundancy metrics, track length, curriculum stage) plus stdout summaries and NaN/Inf warnings.
- **Live Server & Agent (Basic Logs Only):** Prints unstructured text lines to standard output/error (connections, received/applied actions, parse/apply errors, map restarts, dispatched AI actions).
- **Missing Production Pillars:** No structured JSON logging, no log levels/rotation, no `/metrics` Prometheus endpoint, no distributed tracing, no alerting, no committed TensorBoard event archives in the repo, and no live UI indicator of server tick latency or dropped frames.

---

## 11. Testing Strategies and Correctness Guarantees

**Fundamental problem:** Code that looks right statically often breaks on subtle edge cases—off-by-one indexing, flipped coordinate signs, stale contract fields, or broken scripts. Automated tests lock down expected behavior so edits don't silently introduce regressions.

**Without it:** Bugs like `add_carriage` payload drift, scrambled BC graph edges, or crashing ablation scripts slip in undetected and persist across commits.

**First-principles concepts:**
- **Unit tests:** Verify one small piece of logic in isolation (e.g., tunnel math or A\* routing).
- **Integration / contract tests:** Verify two subsystems agree on exact message shapes and behavior (e.g., browser drag → WebSocket parser → engine handler).
- **Concurrency / race tests:** Run overlapping operations under a race detector to catch unsynchronized memory accesses.
- **End-to-end / CI automation:** Automatically execute tests on every code change.

**Actual Testing Coverage in This Repository:**

| Layer | Automated Tests Present | Verified Status | Critical Blind Spots |
|---|---|---|---|
| Go Engine Rules (`cmd/*_test.go`) | **27 tests** across 8 files (maps, water, stations, physics, passengers, routing, topology, resources) | **27/27 PASS** (`0.022s`) | No direct tests for `action_space.go` bounds, `observation.go` loop edges, `ReverseLine` progress continuity, `StepMacroBreakdown`, `Clone`, or `gameover.go` recovery |
| Go Standalone CLI (`cmd/main.go`) | 17 manual print-check scenarios | **Stale** (outdated constants) | Not run automatically by `go test` |
| Go Server (`server/`) & C Bridge (`c_api/`) | **0 tests** | Build-checked only | Zero race-detector tests, zero WS/HTTP contract tests |
| Browser Frontend (`ui/`) | **0 tests** | Not built locally (`node_modules` absent) | Zero schema-contract checks against server (missed `add_carriage` bug!) |
| Python ML Stack (`ml/`) | **0 tests** | Static read only (`venv`/`.so` absent) | Zero checks for `env.py`, `model.py`, `ppo.py`, `agent.py`, `generate_expert_dataset.py` (missed `.reshape` bug!), or `run_reward_ablations.py` (missed `KeyError`!) |
| CI/CD Pipeline | **None** | — | No automated checks run on push or PR |

*(Notice the telling lesson: almost every verified cross-boundary bug in Phase 1 lives precisely in the **untested** layers—server concurrency, UI↔server JSON contract, C observation bounds, and Python ML scripts—while the tested core engine invariants are comparatively solid!)*

---

## Conceptual Troubleshooting & Scenario-Based Questions

Work through these realistic engineering scenarios before expanding the diagnostic checks.

1. **Silent Action Drops During High Speed:** A player switches to Fast mode (`300 TPS`) and notices that rapid drag-and-drop clicks occasionally appear to vanish—no track appears and no error toast pops up. Name **two** distinct places in the actual system where messages or updates can be dropped silently.
   <details><summary>Check</summary>(1) If the incoming action queue (`512` slots) fills up, the Read Pump performs a non-blocking drop and logs only on the server console. (2) If the client's outbound snapshot buffer (`256` slots) fills up, the Broadcast Hub silently skips sending snapshots to that slow client. (3) If the browser sends an out-of-range speed or loses its WebSocket briefly, actions aren't queued for retry.</details>

2. **Why Parallel Line Bug Exists in Live Play:** An automated test in the RL stack never builds two direct lines between Stations 0 and 1, yet a user sending raw WebSocket messages twice *can* build two parallel lines on top of each other. Why?
   <details><summary>Check</summary>The duplicate-direct-edge prevention rule lives inside the RL **action legality mask**, not inside the Simulation Core's `addLine` validator. The WebSocket server calls `ApplyAction` directly, bypassing the RL mask—and has no idempotency key to deduplicate identical requests.</details>

3. **Diagnosing a Sudden `KeyError` vs. Truncated Checkpoint:** Your colleague reports two problems: (a) a freshly cloned repo fails `make test` unless `gcc` and Go are installed, and (b) after killing a GPU training run at update 18 with `Ctrl+C`, update 18 is gone. Why did each happen?
   <details><summary>Check</summary>(a) Root `make test` depends on `build-lib`, which compiles the CGO C-shared library (`gcc` + Go required) before running `go test`. (b) Unlike the local CPU trainer (which saves every update and traps `Ctrl+C` for an emergency dump), the GPU trainer only saves numbered checkpoints every 10 updates (`10`, `20`, …) and has no interrupt handler—so updates `11..18` live only in RAM and vanish.</details>

4. **Shared Wi-Fi Security Audit:** You run the live game at a hackathon so friends can watch on a projector. Name **three** concrete security exposures active right now and the single concept missing from each.
   <details><summary>Check</summary>(1) Ports `3000` and `6969` bind all interfaces with no login/token (*authentication & authorization*). (2) `CheckOrigin: true` and wildcard CORS let any open malicious webpage control the server (*origin protection / CSWSH defense*). (3) Unencrypted HTTP/WS exposes traffic on shared Wi-Fi (*transport encryption / TLS*), and loading untrusted `.pt` files uses pickle (*safe deserialization*).</details>

5. **The Invisible Station Mystery:** A live game survives 18 minutes (`36` stations spawned on screen). Human players can connect Stations `#30`–`#35` normally, yet toggling **AI** on makes the agent completely ignore them—and `GET /api/obs` stops encoding new edges once the network gets dense. Explain both symptoms.
   <details><summary>Check</summary>Station spawning is unbounded, while RL action/observation arrays hardcode `MaxStations = 30` (so `#30..#35` cannot be indexed or seen by the agent). Separately, both the native bridge and `/api/obs` allocate `200` directed edge slots, and the observation writer stops filling past `200` while still incrementing the returned `numEdges` counter.</details>

6. **Server Panic Under Simultaneous Disconnect:** Under heavy automated testing with clients rapidly connecting, sending illegal moves, and disconnecting, the Go backend occasionally panics with *"send on closed channel"*. Trace the exact timing sequence causing this.
   <details><summary>Check</summary>Client submits an illegal action → Action Dispatcher processes it asynchronously and prepares an `action_error` → simultaneously, Client disconnects → Read Pump notifies the Broadcast Hub, which unregisters the client and closes its outbound send channel → Action Dispatcher calls `sendError` referencing the now-closed channel without synchronizing with the Hub's close → runtime panic kills the whole server process.</details>

