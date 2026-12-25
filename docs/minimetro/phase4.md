# Phase 4 — Execution Flows & Runtime Behavior (`mini-metro`)

> **How to Read This Document:** Phase 3 showed the static blueprint of the system. This document brings it to life by tracing **every architecturally significant operation** from trigger to final outcome—including rejections, cancellations, timeouts, retries, recovery, and known failure paths. Flows are described purely through conceptual component responsibilities, decisions, data movement, and state transitions rather than source files, method names, or code fragments.

### Quick Orientation & Conceptual Component Names

All operations happen inside one of three runtime modes established earlier: **Live Interactive Mode** (Browser, Frontend Asset Server, Backend Server, and optional Live Agent), **Headless Training Mode** (Training Coordinator plus parallel Worker Processes each embedding the Simulation Core via the Native Bridge), or **Single-Process Evaluation/Tooling Mode**. We use these consistent conceptual names:

- **Browser side:** *Gesture Controller*, *HUD Controller*, *WebSocket Sync Client*, *Train Interpolator*, *Canvas Renderer*.
- **Backend Server side:** *Message Read Pump*, *Message Write Pump*, *Broadcast Hub*, *Action Dispatcher*, *Tick Loop*, *HTTP Observation Service*, *Action Parser*.
- **Simulation Core side:** *Simulation Engine*, *World State*, *Action Validator & Mutator*, *Event Scheduler*, *Topology & Routing Service*, *Observation & Mask Projector*, *Deep State Cloner*.
- **AI / Training side:** *Live Hybrid Agent*, *Training Coordinator*, *Worker Process*, *Environment Adapter*, *Native Bridge*, *Actor–Critic Network*, *PPO Optimizer*, *Curriculum Manager*, *Counterfactual Arbiter*, *Lookahead Searcher*, *Checkpoint Store*.

Every major flow below explicitly covers: trigger, input, initial receiver, validation/preparation, handoffs, exchanged data, decision logic, state changes, concurrency model, completion, user/caller visibility, and failure handling.

---

## Group 1 — Human-Initiated Live Operations

### Flow 1 — Selecting a City, Restarting, and Controlling Playback

**Trigger & Input:** The player clicks a city card (for example, `{"type": "select_map", "payload": {"map": "nyc"}}`), clicks Reset / Play Again (`restart`), presses Pause/Play/Fast (`pause`, `resume`, `set_speed` with `tps: 30` or `tps: 300`), or toggles the **AI** button (`toggle_ai`).

**Initial Receiver & Preparation:** The *HUD Controller* emits a JSON action envelope to the *WebSocket Sync Client*, which sends it over the open WebSocket connection. On the backend, that client's *Message Read Pump* forwards the raw message (tagged with the originating client) into the bounded internal action channel (capacity 512).

```mermaid
sequenceDiagram
  participant User as Human Player
  participant HUD as HUD Controller
  participant WSC as WS Sync Client
  participant Read as Message Read Pump
  participant Disp as Action Dispatcher
  participant Srv as Server Control State
  participant Loop as Tick Loop
  participant Hub as Broadcast Hub

  User->>HUD: Click "New York" card
  HUD->>WSC: select_map ("nyc")
  WSC->>Read: JSON text frame
  Read->>Disp: Queue raw message + client tag
  Disp->>Disp: Parse envelope -> server command
  Disp->>Srv: Lock control mutex
  Srv->>Srv: Build fresh seeded NYC World State
  Srv->>Srv: Atomically swap simulator reference
  Srv->>Srv: Set paused = false; drain pending action queue
  Srv-->>Disp: Release control mutex
  Loop->>Srv: Read new simulator reference
  Loop->>Hub: Broadcast fresh NYC snapshot
  Hub-->>WSC: Snapshot JSON
  WSC-->>HUD: Update map badge, score=0, resources, close modal
```

**Handoffs, Decisions & State Changes:** The *Action Dispatcher* runs sequentially in its own concurrent loop. After the *Action Parser* recognizes a server-control command (rather than a city edit), control passes to the server-command handler, which acquires the control mutex lock so playback flags cannot be torn mid-update:

- For **pause / resume**, the `paused` flag flips to `true` or `false`.
- For **set_speed**, the requested ticks-per-second value is parsed; only values between `1` and `300` are accepted, updating `tps` (invalid or out-of-range values are silently ignored).
- For **toggle_ai**, the `ai_enabled` boolean flips.
- For **select_map** or **restart**, a brand-new Simulation Core instance is built using the chosen (or current) city preset and a fresh nanosecond clock seed, placing three randomized starter stations clear of water. The server **atomically swaps** the active simulator pointer, clears `paused` to `false`, and **drains all leftover queued messages** from the action channel so stale clicks from the previous city cannot accidentally apply to the new one.

**Concurrency & Completion:** Reading from network sockets, dispatching commands, ticking physics, and broadcasting snapshots all run concurrently. Completion is implicit: there is no separate acknowledgment message. On the next tick iteration (at most 100 ms while paused, or immediately at 30–300 Hz while running), the *Tick Loop* reads the new state, builds a snapshot, and pushes it through the *Broadcast Hub*. The *HUD Controller* hides the map/game-over modal, resets the clock/score display, updates the active speed/AI button highlight, and repaints the new river geometry.

**Alternative & Failure Paths:**
- *Malformed JSON or unknown command:* Rejected by the *Action Parser*; an `action_error` message routes back to the originating client and appears briefly as a toast alert (for about 2.8 seconds).
- *Unrecognized map name:* Falls back silently to the London preset instead of failing.
- *Stale client clicks during restart:* Intentionally discarded when the action queue is drained.
- *Active AI on restart:* Notice that `ai_enabled` is **not** cleared on restart or map switch—the Live Hybrid Agent automatically resets its recurrent memory when it sees pause/dead transitions and continues playing the fresh city if AI mode remains on.

---

### Flow 2 — Creating a New Metro Line Across a River

**Trigger & Input:** In London, a player has 3 unused lines, 3 unused locomotives, and 3 unused tunnels. They press down on Station 0 (Circle, north bank of the Thames), drag across the river to Station 1 (Triangle, south bank), and release—producing `{"type": "add_line", "payload": {"stations": [0, 1]}}`.

```mermaid
flowchart TD
  A["Pointer down on Station 0\n(checks unused lines > 0)"] --> B["Pointer move: live dashed\noctilinear preview snaps to Station 1"]
  B --> C{"Released on a different\nvalid station?"}
  C -- "No (empty space or same station)" --> X1["Local cancel:\nclear drag preview; nothing sent"]
  C -- "Yes" --> D["Send add_line [0, 1] over WebSocket"]
  D --> E["Action Dispatcher ->\nSimulation Engine validator"]
  E --> F{"Alive, >=2 unique alive stations,\n>=1 locomotive, >=1 line,\nenough tunnels?"}
  F -- "No" --> X2["Return validation error;\nsend action_error toast to client;\nWorld State unchanged"]
  F -- "Yes" --> G["Deduct 1 line + required tunnels\n(1 for Thames crossing)"]
  G --> H["Reuse removed line slot or append;\nauto-spend 1 locomotive & spawn Train 0;\nbump Topology Version"]
  H --> I["Next Tick: rebuild routing graph;\nbroadcast updated snapshot"]
  I --> J["Browser draws colored octilinear line,\nriver bridge marker & Train 0"]
```

**Validation, Decisions & State Changes:**
1. *Client-side preparation:* Before sending anything, the *Gesture Controller* checks that at least one line token is available and renders a dashed preview line. Releasing on empty space or back on Station 0 cancels locally with zero network traffic.
2. *Server-side authoritative validation:* Once dispatched, the *Action Validator* enforces strict invariants in order: game must be alive; at least 2 stations supplied; **at least 1 spare locomotive must exist** (because every new line auto-deploys a train); every station ID must be valid, alive, and unique across the entire slice (rejecting loops like `[0, 1, 0]`); water-crossing checks count required tunnels (here, 1 crossing → 1 tunnel); tunnel inventory must cover the total; and at least 1 spare line token must exist.
3. *State mutation (on success):* The engine deducts 1 line token and 1 tunnel token, stores the new line (reusing an inactive removed slot if one exists so IDs stay compact), marks segment `0` as a tunnel crossing, **automatically deducts 1 locomotive** and activates a train (reusing an inactive train slot if available) placed at Station 0 heading forward, and increments the **topology version** counter.

**Concurrency, Completion & Visibility:** Validation and mutation occur inside the *Action Dispatcher* (note: as flagged in Phase 3, there is no mutex guarding the simulator against concurrent reads/writes from the *Tick Loop*, creating a known race hazard). On the next tick, the *Tick Loop* notices the bumped topology version, lazily rebuilds the adjacency routing graph, begins routing passengers onto the new line, and broadcasts a snapshot. The browser draws the colored track, places a bridge/tunnel marker where the line intersects the river centerline, removes one available line token from the inventory stack, lowers resource badges (`lines: 2, trains: 2, tunnels: 2`), and animates Train 0 departing Station 0.

**Alternative & Failure Paths:**
- *Zero tunnels left when crossing Thames:* Rejected with `"no tunnel tokens available"`; zero resources spent; toast shown to player.
- *Zero locomotives left (even with unused lines):* Rejected with `"cannot create a line without an available train"`.
- *Duplicate or dead station:* Rejected cleanly before any resource deduction occurs—partial deductions never happen.
- *Browser-to-backend disconnect during drag:* The *WebSocket Sync Client* logs a warning and drops the unsent command without crashing.

---

### Flow 3 — Modifying Existing Lines (Extend, Insert, Shorten, Loop, and Remove)

**Trigger & Input:** The player manipulates an existing track using drag gestures (or clicks an active line token in the HUD stack / right-clicks a track):
- Dragging a terminal end-cap onto an unconnected station → **Extend Line** (`from_front` true or false).
- Dragging the middle of a track segment over an intermediate station → **Insert Station** at that segment index.
- Dragging a terminal end-cap back onto its adjacent inner station → **Shorten Line** (or **Remove Line** if only 2 stations remain).
- Dragging one terminal end-cap onto the opposite terminal → **Close Loop** (≥3 stations).
- Clicking an active line badge or right-clicking a track/terminal → **Remove Line**.
- *(Note: **Open Loop** is supported by the backend engine and RL action space, though no UI button currently triggers it.)*

```mermaid
flowchart LR
  Input["Track Edit Action"] --> Type{"Which edit?"}
  Type -->|"ExtendLine"| Ext["Check alive, not on line,\ntunnel if water crossed;\nprepend/append station;\nif front: shift active trains +1"]
  Type -->|"InsertStation"| Ins["Clamp index [1..n-1];\ncompute netTunnels =\ncross1 + cross2 - origTunnel;\nspend OR refund tunnel;\nshift trains at >= index by +1"]
  Type -->|"ShortenLine"| Shr["Reject if loop or <=2 stops;\nrefund end tunnel if used;\nreset trains on cut end;\nrebuild graph & disembark\ninvalid-route riders"]
  Type -->|"CloseLoop / OpenLoop"| Lp["Close: need >=3 stops +\noptional wrap tunnel;\nOpen: refund wrap tunnel;\npenalize -0.50 if toggled\nwithin 1800 ticks (60s)"]
  Type -->|"RemoveLine"| Rem["Compute disruption cost;\nrefund line, all tunnels,\nextra carriages & trains;\ndump riders at nearest stop;\nmark line & trains reusable"]
  Ext & Ins & Shr & Lp & Rem --> Ver["Bump Topology Version;\nnext Tick broadcasts snapshot"]
```

**Concrete Scenario — Net Tunnel Refund on `InsertStation`:**
Suppose Line 0 crosses the Thames directly between Station 0 (north) and Station 1 (south), consuming 1 tunnel (`origTunnel = true`). Later, Station 2 spawns on the *south* bank, and the player inserts Station 2 between 0 and 1. Segment 0→2 still crosses the river (`cross1 = true`), segment 2→1 stays on land (`cross2 = false`). Net tunnels = $1 + 0 - 1 = 0$ (no extra charge). Conversely, if Station 2 sat on an island causing *both* new segments to cross water, net tunnels = $1 + 1 - 1 = +1$, requiring 1 spare tunnel (and failing cleanly if none are left). In rare cases where replacing an oblique water crossing eliminates water contact completely, net tunnels = $-1$, **refunding 1 tunnel token**.

**Concrete Scenario — Passenger Safety on `ShortenLine` and `RemoveLine`:**
- When shortening a 4-station line from the front, any train sitting on the removed first segment is snapped to the new front station heading forward with a fresh dwell pause; trains further down shift their segment index down by 1. The engine immediately rebuilds the routing graph and inspects *every* passenger riding on that line: anyone whose destination is now unreachable via that train's line/direction is disembarked onto the nearest remaining station's waiting queue to reroute.
- When removing a line completely, the engine first records a **disruption penalty** (`1.0 + 0.20 × dumped passengers + 0.50 × active trains + 1.50 × severed single-line stations`) for RL scoring, then refunds the line token, every segment tunnel (plus the wrap-around loop tunnel if closed), every extra carriage, and every locomotive. Onboard passengers are dumped onto whichever endpoint of their current segment is closer (based on `progress < 0.5`). Trains deactivate and clear so their slots can be reused later.

**Alternative, Cancellation & Failure Paths:**
- *Dragging a terminal cap into empty space:* Explicitly cancels locally without removing the line.
- *Shortening a closed loop or a 2-station line:* Rejected by the engine (the UI proactively converts a 2-station shorten gesture into `remove_line`).
- *Rapid loop toggling (RL/API):* The RL legality mask blocks toggling a loop again for 900 ticks (30s); if bypassed directly through the engine within 1,800 ticks (60s), the toggle succeeds but incurs a `-0.50` scoring penalty.
- *Known gap on closed loops:* Neither `ExtendLine` nor `InsertStation` explicitly guards against being applied to a closed loop, and the browser's segment hit-tester omits the closing wrap-around segment of a loop.
- *Known gap on `ReverseLine` (active during default training!):* Flipping a line's station order reverses segment index and direction, **without inverting train `progress` to `1.0 - progress`**, teleporting mid-segment trains. Because line-orientation augmentation defaults to `flip_prob = 0.5` in both the GPU and local CPU trainers, this teleportation fires continuously on active non-loop lines during normal training.

---

### Flow 4 — Deploying Fleet Capacity & Upgrading Hubs

**Trigger & Input:** The player drags a **Locomotive**, **Carriage**, or **Interchange** token from the left dock onto a line/train/station—or drags an active locomotive onto another line (**Reposition Train**), or drags an attached carriage off a train (**Transfer / Remove Carriage**).

```mermaid
flowchart TD
  Start["Drop Fleet or Hub Token"] --> Kind{"Token type?"}
  Kind -->|"Locomotive"| AddT["Validate line active & trains < 4;\ndeduct 1 train token;\nactivate train slot at start"]
  Kind -->|"Move active Locomotive"| RepT["Validate train active & target line;\nmove train to segment, progress=0;\nadjust direction at endpoints"]
  Kind -->|"Interchange Hub"| Hub["Validate station alive & not hub;\ndeduct 1 interchange token;\ncapacity 6 -> 18;\ndwell & service time halved"]
  Kind -->|"Carriage (from UI!)"| CarrUI["BUG: UI sends train_id;\nserver reads line_id (defaults to 0)!"]
  CarrUI --> CarrSrv["Server attaches carriage to\nfirst active train on Line 0\n(or fails if Line 0 inactive)"]
  Kind -->|"Carriage (from RL/API)"| CarrRL["Sends line_id directly;\nattaches +6 seats to first\nactive train on that line"]
```

**Concrete Scenario — Verified Contract Failure on Carriage Drop:**
A player drags a spare carriage onto Train 2 running on **Line 1**. The *Gesture Controller* finds the closest train and emits `{"type": "add_carriage", "payload": {"train_id": 2}}`. However, the backend *Action Parser* was migrated in an earlier RL refactor to expect `{"line_id": ...}`. Because `line_id` is absent in the JSON, it defaults to `0`. The server therefore deducts 1 carriage token and attaches it to the first active train on **Line 0** (or emits `"line is removed"` if Line 0 doesn't exist!). A similar mismatch breaks browser carriage-transfer drags (`remove_carriage` succeeds on the source train, refunding a carriage, then `add_carriage` attaches it to Line 0).

**Key Details for Valid Paths:**
- *Add Train:* Enforces `MaxTrainsPerLine` (default `4`). If a line already has 4 active trains, the engine rejects the action with `"max trains per line limit reached"`.
- *Reposition Train:* Can move a locomotive to a *different* line while keeping its onboard passengers (if any no longer fit the new line's route, boarding/alighting ejects them at the next stop). Endpoint segments force direction inward (`+1` at start, `-1` at end); loops force `+1`. Available in live play/server only—not in the 4,087-action RL space.
- *Upgrade Interchange:* Permanent upgrade. Raises station queue capacity from `6` to `18` and cuts both dwell time (`0.4s → 0.2s`) and per-passenger boarding/alighting time (`0.5s → 0.25s`) in half.

---

### Flow 5 — Responding to the Weekly Upgrade Freeze

**Trigger & Input:** Every 4,200 ticks (140 simulated seconds), the city freezes and displays a modal with two upgrade cards (for example, card `0` = *New Line*, card `1` = *Tunnel*). The player (or AI) clicks card `0` or card `1`, sending `{"type": "choose_reward", "payload": {"choice": 0}}`.

**Critical Contract — Positional Index, Not Upgrade Type:** The value `choice` is **always** `0` (first offered card) or `1` (second offered card)—never the upgrade type enum number (which also starts at `0` and `1`). The backend looks up `PendingRewardChoices[choice]`.

**Decision & State Changes:**
- If the chosen card is **Tunnel**, the engine grants **+2 tunnel tokens** (matching authentic *Mini Metro* bonuses).
- Any other card (*Line*, *Train*, *Carriage*, *Interchange*) grants **+1 token**.
- `PendingRewardChoices` is cleared to empty.
- On the very next tick, physics immediately **unfreezes** (trains resume mid-segment, passenger arrivals and overcrowding timers restart).
- *In RL mode:* While a reward is pending, the 4,087-element legality mask disables *every* action except slots `4050` and `4051` (cards 0 and 1), forcing the agent to resolve the freeze before editing tracks.

**Failure Paths:** Sending `choice: 2` or sending `choose_reward` when no reward is pending returns an error toast and leaves state untouched. If the player forgets to choose, the simulation simply remains frozen indefinitely—never overwriting the pending offer even if another event were scheduled.

---

## Group 2 — Automated Engine & Background Server Processes

### Flow 6 — The Continuous Simulation Tick & Broadcast Cycle

**Trigger:** Runs autonomously forever inside the backend server's *Tick Loop* (or driven in bursts by headless RL worker steps).

```mermaid
flowchart TD
  Start["Tick Loop Iteration"] --> ReadFlags["Lock control mutex;\nread tps, paused, ai_enabled;\natomically load simulator"]
  ReadFlags --> Frozen{"paused OR !alive?"}
  Frozen -- "Yes" --> IdleB["Broadcast current snapshot;\nsleep 100 ms"] --> Start
  Frozen -- "No" --> RewardCheck{"Pending reward\nchoices exist?"}
  RewardCheck -- "Yes (frozen inside engine)" --> SkipPhys["Skip all physics & timers;\n(still broadcast snapshot!)"] --> Broadcast
  RewardCheck -- "No" --> Graph["Lazily rebuild routing graph\nif topology version changed"]
  Graph --> Spawn["1. Spawn passengers\n(accelerating probability)"]
  Spawn --> Move["2. Move trains\n(accel/decel + corner slowdown;\nexpress skip if no work)"]
  Move --> Board["3. Dwell countdown,\nthen alight/transfer/board\none passenger per serviceTime"]
  Board --> Clock["4. GameTime += 1/30s;\nTick++; update queue growth\nrate every 30 ticks"]
  Clock --> Sched["5. Poll Event Scheduler\n(spawn station / weekly reward)"]
  Sched --> Over["6. Advance, pause, or recover\novercrowding timers"]
  Over --> Broadcast["Build full JSON snapshot;\npush to Broadcast Hub;\nsleep 1/tps seconds"] --> Start
```

**Concrete Physics Example (Single Train Arriving at a Busy Stop):**
Suppose Train 0 carries 2 passengers (1 wanting Circle, 1 wanting Square) and approaches Station 1 (Circle) along a 30-unit track segment:
1. Over the first 25% of progress, speed smoothly ramps from `30%` up to `100%` cruising speed (`18.0` units/s × corner multiplier `[0.6..1.0]`).
2. Approaching Station 1, the engine looks ahead: Station 1 *has* service work (the Circle rider wants to alight!), so the train decelerates symmetrically over the final 25% instead of cruising through at full speed.
3. At `progress >= 1.0`, it snaps to Station 1, pauses movement, and sets `DwellRemaining = 0.4s` (`0.2s` at an interchange).
4. During the next 12 ticks (0.4s), the train does **not** begin servicing riders yet—and any overcrowding timer at Station 1 **pauses**.
5. Once dwell hits `0`, `ServiceElapsed` accumulates. Every `0.5s` (`0.25s` at an interchange), **one** passenger is serviced in strict priority order: (a) deliver passenger whose destination matches this station (`Score++`), (b) disembark passenger who must transfer to another line/direction (placing them into Station 1's queue), or (c) board the first waiting passenger in FIFO order whose optimal route uses this train's line/direction.
6. When dwell is zero and no more passengers want to board or alight (or the train is full), the train clears its arrived flag and accelerates onward. If an intermediate non-terminal station needed *no* alighting or boarding, the train would skip it completely without slowing down or dwelling.

**Concurrency & Interpolation on the Browser Side:**
The server serializes the entire snapshot into JSON and hands it to the *Broadcast Hub*, which non-blockingly pushes it to each client's outbound buffer (capacity 256). If one client is slow and its buffer fills up, that snapshot is **silently dropped** for that client without stalling the server or other clients. Inside the browser, the *Train Interpolator* saves the previous and latest snapshot timestamps and smoothly glides each train between them at the monitor's refresh rate (typically 60–144 FPS), deliberately snapping instead of interpolating whenever a train changes line, reverses direction at a terminal, leaps >0.5 progress, or reuses a recycled train ID slot.

---

### Flow 7 — Scheduled Milestones: Station Spawning & Weekly Reward Generation

**Trigger:** Inside Step 5 of every active tick, the *Event Scheduler* pops any event whose `FireAt <= Tick`.

**Path A — Automatic Station Spawn (every 900 ticks / 30 simulated seconds):**
1. Determines allowed shape weights progressively based on current station count: `<7` stations → strictly base shapes (`Circle:10, Triangle:8, Square:6`); `7..9` stations → adds unique `Star(2)` and `Pentagon(2)` if not already on the map; `≥10` stations → adds unique rare landmarks (`Cross, Gem, Sector, Drop, Oval`, weight `1` each).
2. Runs up to **100 placement attempts** inside `[12, 88]²`, rejecting points within `4.0` units of any river/bay or within `12.0` units of an existing station.
3. *Fallback if map is crowded:* If all 100 attempts fail, places the station at a random fallback point in `[15, 85]²` without spacing/water checks.
4. Appends the alive station (capacity `6`, timer `-1`) and schedules the next spawn for `Tick + 900`.
5. *Note on RL boundary:* Station spawning has **no upper cap**, but the RL observation and action space only index IDs `0..29`. Stations spawned beyond index `29` become invisible and unaddressable to the RL agent (though playable in the browser!).

**Path B — Weekly Reward Offer (every 4,200 ticks / 140 simulated seconds):**
1. Guard: if pending choices already exist, returns immediately without overwriting them.
2. **Automatically grants +1 locomotive** to the resource pool immediately.
3. Builds candidate upgrade pool: includes *Line* (only if `activeLines + spareLines < 7`), always includes *Carriage* and *Interchange*, and includes *Tunnel* **only** if the map has water (so Berlin never receives Tunnel cards!).
4. If fewer than 4 lines are unlocked (`unlockedLines < 4` and `< 7`), **forces *Line* to be one of the two cards** paired with a random distinct other card, then randomly swaps slot 0/1. Otherwise shuffles and picks two distinct cards.
5. Populates `PendingRewardChoices` (freezing physics until Flow 5 completes) and reschedules the next offer for `Tick + 4200`.

---

### Flow 8 — Overcrowding Detection, Pause, Recovery, and Game Over

**Trigger:** Step 6 of every active tick evaluates every alive station's queue length against its capacity (`6` normal, `18` interchange).

```mermaid
stateDiagram-v2
  [*] --> Normal
  Normal --> Countdown: "len(Queue) > Capacity\n(set timer = 47.0s)"
  Countdown --> PausedAtPlatform: "Train dwelling here\n(timer frozen)"
  PausedAtPlatform --> Countdown: "Train finishes dwell\n(still over capacity)"
  Countdown --> Recovering: "len(Queue) <= Capacity\n(timer += dt)"
  Recovering --> Countdown: "len(Queue) > Capacity\n(resume subtracting dt)"
  Recovering --> Normal: "timer >= 47.0s\n(reset timer = -1)"
  Countdown --> GameOver: "timer <= 0.0s\n(Alive = false)"
  GameOver --> [*]
```

**Why `47.0s` Instead of `45.0s`?**
The engine adds a hidden `2.0`-second grace buffer on top of the visible `45.0`-second radial progress ring. During the first 2 seconds of overflow, the timer counts down from `47` to `45` while visual progress stays at `0%`—preventing brief spikes from flashing red alarms. Both the browser renderer and the RL observation progress metric compute progress against the `45s` visual window after subtracting the `2s` grace.

**Terminal Outcome:** The instant any station hits `timer <= 0`, `Alive` flips to `false` and the check returns immediately. On the next iteration:
- The live server stops calling physics ticks, broadcasts snapshots with `alive: false` every 100 ms, and displays the **Game Over** modal with final delivered score and a *Play Again* button.
- Any subsequent city-edit actions arriving over WebSocket are rejected with `"game is over"` (only server commands like `restart` or `select_map` succeed).
- The Live Hybrid Agent detects `!alive`, clears its LSTM memory, and waits.
- Headless RL workers return `done = true`, apply the `-200.0` terminal game-over penalty, zero that worker's LSTM state, and automatically reset on the next step.

---

### Flow 9 — Client Connection Lifecycle, Heartbeats, Reconnection, and Error Routing

**Trigger:** A browser tab or Live Hybrid Agent opens `ws://<host>:6969/ws`, or an active connection experiences idle silence, network drop, or a full queue.

**Connection Setup & Heartbeats:**
1. The backend upgrades the HTTP connection (accepting any origin) and spawns two concurrent loops per client: a *Message Read Pump* (max message size `4,096` bytes; read deadline `60s`) and a *Message Write Pump* (write deadline `10s`; ping ticker every `54s`).
2. The *Broadcast Hub* registers the client in its active set.
3. Every `54s`, the write pump emits a WebSocket *ping*. Receiving a *pong* extends the read deadline by another `60s`. If a client silently vanishes without closing cleanly, the read deadline expires and tears down the socket.

**Failure, Backpressure & Retry Paths:**
- *Client disconnects or fails write:* Read/write pumps close the socket and ask the *Broadcast Hub* to unregister the client and close its outbound buffer.
- *Client auto-retry:* The browser waits `2 seconds` after disconnect and retries forever. The Live Hybrid Agent similarly loops with a `2-second` retry sleep on connection loss or refused port.
- *Action channel full (512 pending actions):* The read pump performs a non-blocking send and **drops** the message with a server log rather than blocking the network reader.
- *Targeted error delivery (plus race note):* Parse/apply failures send `action_error` to the originating client's buffer only—falling back to broadcasting the error to **all** clients if that client's buffer is full. (If the *Broadcast Hub* unregisters and closes that buffer concurrently, a send-on-closed-channel panic is a known hazard.)

---

## Group 3 — Autonomous Agent & ML Execution Flows

### Flow 10 — Live Hybrid AI Decision Cycle

**Trigger:** While Live Interactive Mode is running and the player toggles **AI** on, the *Live Hybrid Agent* inspects incoming WebSocket snapshots and acts once every `120` ticks (`4` simulated seconds at 30 Hz).

```mermaid
flowchart TD
  Snap["WS Snapshot arrives"] --> Gate{"ai_enabled &&\n!paused && alive &&\ntick % 120 == 0?"}
  Gate -- "No (if paused/dead:\nreset LSTM state)" --> Ignore["Skip tick"]
  Gate -- "Yes" --> Poll["HTTP GET /api/obs\n(1.0s timeout)"]
  Poll --> OK{"HTTP 200?"}
  OK -- "No / Timeout / Error" --> Skip["Log error & skip;\nretry on next 120th tick"]
  OK -- "Yes" --> Reward{"Reward card masked\nopen (4050/4051)?"}
  Reward -- "Yes" --> RRule["Pick by fixed priority:\nLine > Train > Hub >\nCarriage > Tunnel"]
  Reward -- "No" --> NN["Forward pass through\nActor-Critic + LSTM\n(STOCHASTIC sampling!)"]
  NN --> Guard["Apply 6-Tier Override Stack:\n0. Reserve train for waiting lines\n1. Emergency hub upgrade\n2. Rescue unconnected station\n3. Proactive new line deploy\n4. Surplus train dispatch\n5. Surplus carriage dispatch\n6. Close loop (>=3 segs)"]
  RRule & Guard --> NoOp{"Final action == 0?"}
  NoOp -- "Yes" --> Quiet["Skip sending (avoid spam)"]
  NoOp -- "No" --> Send["Send action_by_id over WS;\nprint human-readable description"]
```

**Startup Checkpoint Priority:** At startup (unless `--model` is given), the agent scans all local run folders and sorts candidate checkpoints by `(hidden_dim, run_tier, model_rank, modification_time)`—preferring larger models (`256` over `32`), finetuned over standard over local runs, and `best` over `final` over numbered snapshots. If no checkpoint exists, it prints a warning and runs with fresh random weights (where the rule-based override tiers dominate gameplay).

**Important Behavioral Realities:**
- Unlike a pure neural policy, **6 deterministic heuristic tiers** can overwrite the neural network's choice (even ignoring the model when a new station is unconnected or spare lines sit idle).
- Notice two verified quirks: (1) neural decoding defaults to *stochastic sampling*, not deterministic argmax; (2) the agent's station-alive check only inspects the first 5 shape slots (`Circle..Pentagon`), **treating rare shapes (`Gem..Oval`) as dead** inside its override helpers.
- The agent receives no direct confirmation of whether its `action_by_id` succeeded (except any `action_error` frame, which it does not currently inspect).

---

### Flow 11 — Headless Reinforcement Learning Training Epoch

**Trigger:** An operator launches the full/GPU trainer or the fast local CPU trainer.

```mermaid
sequenceDiagram
  participant Coord as Training Coordinator
  participant W as N Worker Processes (async pipes)
  participant Bridge as Native Bridge + Go Engine
  participant Net as Actor-Critic + PPO Optimizer
  participant Disk as Local Disk (Checkpoints & Logs)

  loop Rollout: num_steps macro-steps
    Coord->>Net: Batched forward pass (no grad, optional AMP)
    Net-->>Coord: Masked actions, logprobs, values, next LSTM state
    Coord->>W: Send action batch over OS pipes
    par Inside each Worker (up to 4× 1s sub-steps)
      W->>Bridge: StepWithBreakdown (action on sub 0, NoOp on 1..3)
      Bridge-->>W: 8-channel Go reward, done flag
      W->>Bridge: GetObservation + GetActionMask
      W->>W: Add survival (+0.01) & py crowd;\nbreak early on done or overcrowd > 0
    end
    W-->>Coord: Obs, PBRS-shaped reward, done, episode info
    Coord->>Coord: Zero LSTM state for done workers;\nlog completed episodes & best model;\ncheck curriculum promotion
  end
  Coord->>Net: Compute GAE advantages & returns;\nnormalize advantages; decay LR & entropy
  loop Update epochs (contiguous 16-step chunks)
    Coord->>Net: Masked clipped PPO + value + entropy loss
    Net->>Net: Check approx KL > 0.015 (early stop?)
    Net->>Net: Clip grad norm (0.5) & Adam step
  end
  Coord->>Disk: Write TensorBoard scalars & checkpoint\n(prune old numbered saves in GPU trainer)
```

**Concrete Sub-Step Example (Early Emergency Break):**
Suppose the coordinator tells Worker 4 to execute `ExtendLine`. Inside Worker 4, sub-step `0` applies `ExtendLine` and advances Go physics `1.0s` (30 ticks), returning exact Go rewards normalized by actual elapsed time (note: if a reward card appeared after 12 ticks, Go stopped early after `0.4s`). Next, the worker reads the new observation. If every station looks calm, it automatically executes sub-steps `1`, `2`, and `3` with `NoOp` (total `4s` simulated). However, if Station 2 begins overcrowding on sub-step `1`, the worker **breaks early** immediately after sub-step `1` so the neural network can react right away rather than waiting 2 more blind seconds. After the loop ends, if PBRS is enabled, the worker adds $\gamma \Phi(s') - \Phi(s)$ (with $\Phi = 0$ on terminal game-over).

**Alternative, Failure & Recovery Paths:**
- *KL Divergence Early Stop:* If a minibatch update pushes the new policy too far from the rollout policy (`approx_kl > 0.015`), the optimizer **halts the remaining update epochs** immediately for stability.
- *Non-finite metric warning:* The local trainer checks all PPO metrics for `NaN`/`Inf` and prints a warning without silently swallowing them.
- *Crash or Ctrl+C interrupt:* The local trainer catches interrupts and exceptions, writing an emergency checkpoint (`checkpoint_interrupted.pt` or `checkpoint_error.pt`) containing weights, optimizer state, and RNG state—and its cleanup block always writes `model_final.pt` and closes worker processes and TensorBoard.
- *Environment wrapper exception:* Inside a worker, unexpected exceptions in observation reading return zeroed arrays with only `NoOp` legal; exceptions during stepping silently reset the episode and return `done = true`.
- *Checkpoint pruning:* The GPU trainer saves every 10 updates and deletes numbered snapshots beyond the last 5 (never deleting `model_best.pt`). The local trainer saves every update without pruning.
- *Known bugs in this flow:* Both trainers pass `best_avg_score` (monotone max) rather than `current_avg` into the curriculum check; default `--curriculum=True` overrides `--maps`/`--map-mode stratified` on the GPU trainer; and `DataParallel` is instantiated on multi-GPU hosts but bypassed during forward calls.

---

### Flow 12 — Counterfactual Lookahead Search & Behavioral Cloning Workflows

These offline workflows run in a **single process** directly over the Native Bridge (no WebSocket server or browser).

#### 12A — Multi-Horizon Counterfactual Arbitration & 1-Step Crisis Lookahead

```mermaid
flowchart TD
  Trigger["Policy proposes action a"] --> Mode{"Which planner?"}
  Mode -->|"Strategic Arbiter\n(eval & deletion study)"| High{"High-impact action?\n(Remove/Shorten/AddLine\nor busy hub Extend)"}
  High -- "No" --> Exec["Execute a directly"]
  High -- "Yes" --> Port["Build portfolio <= 6 candidates:\nKEEP (0), a, cheap dispatch,\nshorten/alt-line options"]
  Port --> Roll["For each candidate:\nDeep-clone simulator;\nsimulate forward 4s/16s/32s/48s;\napply game-over risk penalty"]
  Roll --> Hurdle["Subtract tier hurdle, cooldown &\nchurn penalties; tie-break in favor\nof lower disruption within margin"]
  Hurdle --> Exec2["Execute winner (if net > 0)\nelse KEEP (0)"]

  Mode -->|"Crisis Lookahead\n(evaluation mode)"| Crisis{"Any station timer > 0\nor queue fill > 75%?"}
  Crisis -- "No" --> Exec
  Crisis -- "Yes" --> TopK["Pick top-K valid policy priors\n(always including NoOp)"]
  TopK --> Sim1["For each candidate:\nclone simulator; step forward 4.0s\n(up to 16s via 4 sub-steps!); score\nr + discount*V(leaf) + c*prior"]
  Sim1 --> Exec3["Pick highest score;\non error, fall back to policy prior"]
```

Both planners guarantee **zero mutation** of the real environment because every simulated branch runs inside a freshly cloned simulator that is immediately freed inside a cleanup block. Notice an important limitation: the lookahead searcher evaluates only **one decision depth** (not a branching multi-turn tree), and the arbiter currently reads stale observation feature positions (`0:5` instead of `2:12` for shape, `28` for growth rate, `globals[8]` for occupancy) when diagnosing line health.

#### 12B — Offline Behavioral Cloning (BC) Pre-Training

1. *Dataset generation:* A single process runs the Greedy Heuristic (and optionally the Hybrid Live Agent) across rotating maps and sequential seeds, recording observations, legality masks, node/edge counts, and chosen actions into memory lists, then compressing them into one `.npz` file on disk. (**Known bug:** reshaping the `(2, 200)` edge tensor with `.reshape(200, 2)` instead of transposing scrambles the saved graph edges!)
2. *Supervised pre-training:* The BC trainer loads the `.npz` archive, splits 90% train / 10% validation (at least 100 samples), runs masked cross-entropy classification against the recorded expert actions with AdamW + cosine learning-rate decay, and saves the best validation-accuracy checkpoint to both `model_bc.pt` **and** `model_best.pt` (hardcoding `best_avg_score: 150.0`—which can overwrite a superior RL checkpoint in the same folder!).

---

## Summary Table of Concurrency & Failure Models

| Operation | Concurrency Model | Primary Failure / Rejection Path | Recovery / Cleanup |
|---|---|---|---|
| Map select / Restart / Speed | Sequential dispatch under control mutex + atomic pointer swap | Invalid JSON → `action_error`; invalid speed ignored | Drains stale action queue; resumes cleanly |
| `AddLine` / `ExtendLine` / `InsertStation` | Sequential dispatch vs. live tick loop *(unsynchronized race hazard)* | Missing train/line/tunnel/duplicate stop → error toast, zero partial spend | Drag cancel stays local; state unchanged |
| `ShortenLine` / `RemoveLine` | Same as above | Loop/2-stop shorten rejected; removes trigger refunds + passenger disembark | Trains & line slots marked reusable |
| `AddCarriage` (UI) | Same as above | **Payload mismatch** sends `train_id`, hits Line 0 | Unhandled contract bug |
| `ChooseReward` | Freezes tick loop until cleared | Wrong index or no pending offer → error toast | Keeps city frozen until valid `0`/`1` arrives |
| Overcrowding & Game Over | Inside fixed-timestep tick loop | Timer hits `0` → `Alive=false` | Stops physics; waits for `restart`/`select_map` |
| WebSocket I/O | 2 pumps/client + central Hub loop | Idle >60s, write >10s, queue full | Unregister/drop; browser & agent retry in `2s` |
| Live Hybrid Agent | Separate OS process; 120-tick poll | HTTP >1s timeout or WS drop | Skips tick / reconnects every `2s`; resets LSTM on pause/dead |
| RL Training | 1 Coordinator + N spawned Worker processes | KL >0.015 early stop; NaN warn; Ctrl+C/crash | Stops epoch; saves emergency `.pt`; resets errored worker |
| Counterfactual / Lookahead | Single process; sequential clone rollouts | Clone/search error | Frees clone in `finally`; falls back to policy prior |

---

## Flow-Reconstruction Exercises

Test your mastery by verbally tracing each new scenario step by step—naming every component, data exchange, decision gate, state change, and failure outcome—before expanding the checkpoints.

1. **Double-Water Insertion Failure:** A player on Tokyo has **1 tunnel token left**. Line 0 runs straight across land from Station 0 to Station 1. Station 2 sits on an island such that dragging the segment over Station 2 creates **two** water crossings. Trace what happens from mouse release to toast alert.
   <details><summary>Key trace checkpoints</summary>Gesture Controller detects segment hit → sends `insert_station` with `index=1` → Read Pump → Action Dispatcher → Action Validator calculates `cross1=true, cross2=true, origTunnel=false` → `netTunnels = 2` → compares `Tunnels (1) < netTunnels (2)` → rejects with `"no tunnel tokens available"` → zero tunnels spent, line unchanged, trains unchanged, topology version unchanged → `action_error` routed to originating client → HUD shows transient toast.</details>

2. **Overcrowding Saved Just in Time:** Station 4 (capacity 6) has 8 waiting passengers and its timer reads `4.0s` remaining (deep red). An empty train arrives needing to board 3 riders. Trace what happens to the timer during dwell, boarding, and after departure.
   <details><summary>Key trace checkpoints</summary>On arrival, `DwellRemaining = 0.4s` → overcrowding check sees `trainAtStation == true` and **pauses** timer at `4.0s` → dwell ends, `ServiceElapsed` ticks → 1st passenger boards after `0.5s` (queue 7, still > 6), 2nd boards after `0.5s` (queue 6, now `<= 6`!) → queue drops to capacity → timer stops subtracting and begins **recovering at `+dt`** each tick while queue stays `<= 6` → if it stays below capacity until `47.0s`, timer resets to `-1` (inactive).</details>

3. **RL Worker Emergency Break & Weekly Freeze:** During headless training, Worker 7 receives `AddTrain`. After `15` sub-ticks (`0.5s`), a weekly reward fires, freezing the city. Trace what happens inside Worker 7 and back in the Coordinator.
   <details><summary>Key trace checkpoints</summary>Sub-step 0 applies `AddTrain`, runs ticks `0..14` (`0.5s`) → Event Scheduler fires `EventReward` → grants `+1` train, populates 2 cards → `StepMacroBreakdown` breaks early with `reward_offered` (`SimulationSeconds = 0.5s`), scaling continuous reward channels by `0.5s` → Worker gets observation with `globals[11]=1`, card one-hots in `13..22`, and action mask allowing **only** `4050` and `4051` → Wait: notice Worker 7 still enters sub-step 1..3 with `NoOp` inside the 4-substep loop, which immediately returns frozen `0.0s` ticks until all 4 finish unless `done`/overcrowding triggers! Returns observation to Coordinator, which must pick `4050` or `4051` next step to unfreeze.</details>

4. **Live Agent Startup Before Backend Ready:** The operator starts the Live Agent 1 second before the Go server finishes compiling and binding port `6969`, with AI mode turned on once connected. Trace connection retry, model loading, and the first dispatched move.
   <details><summary>Key trace checkpoints</summary>Agent scans checkpoint folders → ranks by `(hidden_dim, tier, model_rank, mtime)` → loads `model_best.pt` into RAM → tries `ws://localhost:6969/ws` → connection refused → sleeps `2s` → retries → connects once backend binds → waits silently for snapshots with `ai_enabled=true`, `!paused`, `alive=true`, and `tick % 120 == 0` → polls `GET /api/obs` (`1s` timeout) → runs stochastic neural pass + 6 override tiers → if action `!= 0`, sends `action_by_id` over WS.</details>

5. **Training Interrupted With Ctrl+C:** Halfway through Update 12 of local CPU training, the operator presses `Ctrl+C`. Trace what is saved and what happens to worker processes.
   <details><summary>Key trace checkpoints</summary>Training loop raises `KeyboardInterrupt` → caught by local trainer interrupt handler → saves `checkpoint_interrupted.pt` (update, global step, model weights, optimizer state, PyTorch & NumPy RNG states) → enters `finally` block → saves raw weights to `model_final.pt` → closes all spawned worker processes cleanly → closes TensorBoard log writer → exits cleanly (note: in GPU `train.py`, no dedicated `KeyboardInterrupt` emergency save exists; only periodic 10-update checkpoints survive).</details>
