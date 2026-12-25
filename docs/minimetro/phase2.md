# Phase 2 — Project Overview & Foundational Concepts (`mini-metro`)

> **How to Read This Guide:** This document assumes you understand basic programming concepts (variables, loops, conditionals, arrays, dictionaries, and functions) but have **no prior knowledge** of this project, its architecture, game simulation, networking protocols, or machine learning. Technical terms are introduced only after the idea behind them is explained, and acronyms are spelled out the first time they appear. Read Section A first to understand *what* we are building and *why*, then work through Section B in order—each concept builds directly on the ones before it.

---

## Section A — Understanding the Project

### What the Project Is

This project is an interactive transit-network simulator paired with an artificial intelligence (AI) research and training testbed, modeled after the minimalist strategy game *Mini Metro*. At its heart lies a deterministic computer model of a growing city subway system: stations of different geometric shapes appear over time, passengers arrive at stations wishing to travel to stations of other shapes, and limited resources—rail lines, trains, passenger carriages, river tunnels, and high-capacity interchange hubs—must be allocated and reconfigured to keep everyone moving. On top of that single simulation core sit two distinct ways to interact with the world: a browser-based visual interface that lets a human watch or play the city in real time, and an automated training and decision-making stack that teaches a neural network to design and operate subway networks on its own.

### The Real-World Problem It Solves

Managing a growing transit network is a classic **dynamic resource-allocation and network-design problem under uncertainty**. Cities do not appear all at once; neighborhoods emerge, commuter demand surges unevenly, rivers create expensive bottlenecks, and budgets restrict how many tracks and vehicles can operate simultaneously. Decisions made early—such as stretching one line too far across a city instead of splitting it into two shorter loops—may look harmless for minutes before causing cascading congestion and system failure later.

Before investing real money, steel, or public disruption in a transit redesign (or, in research settings, before evaluating expensive real-world scheduling algorithms), engineers and researchers need a fast, reproducible sandbox where thousands of network layouts and dispatching policies can be stress-tested safely. This project provides that sandbox specifically for evaluating modern learning-based optimization strategies against traditional hand-written rules on an evolving transit graph.

### Who Its Intended Users Are

Two primary audiences benefit from this system. First, **machine learning (ML) and optimization researchers or students** use the fast headless simulator to train, compare, probe, and ablate autonomous agents—exploring how graph-based neural networks, reward design, staged training curricula, and short-horizon lookahead planning perform on a difficult combinatorial problem. Second, **interactive players and visual inspectors** use the web interface to play the game manually, observe how geography and passenger demand evolve, toggle an AI agent on and off to watch its decisions live, and visually diagnose where congestion forms.

### Why the Problem Exists

A transit system is hard to optimize because four pressures collide at the same time. First, **structure and capacity are coupled**: adding a track changes how passengers route themselves, which shifts queues onto transfer hubs, which then requires more trains or bigger stations. Second, **resources are scarce and indivisible**: you cannot buy half a tunnel or a tenth of a locomotive; spending a tunnel to cross a river leaves you unable to cross somewhere else until a new weekly grant arrives. Third, **consequences are severely delayed**: a poor line extension often causes no immediate penalty, only revealing itself minutes later when passenger arrival rates accelerate and trains can no longer complete a round trip before a station overflows. Fourth, **the number of possible edits explodes quickly**: even on a modest city of 30 stations and 7 lines, there are thousands of legal ways to add, extend, insert, shorten, loop, or equip tracks at any given moment.

### How the Project Addresses the Problem Conceptually

Rather than mixing graphics, human mouse clicks, and AI mathematics into one monolithic program, the project separates its responsibilities into three cooperating layers around a single source of truth:

```mermaid
flowchart LR
  subgraph L1["1. Simulation Core"]
    Sim["Deterministic City World\n(stations, rivers, lines, trains,\npassengers, rewards, game-over)"]
  end
  subgraph L2["2. Live Visualization"]
    Web["Backend Streaming Server\n+ Browser Canvas Interface"]
  end
  subgraph L3["3. Autonomous Decision Stack"]
    ML["Fast In-Memory Training Bridge\n+ Graph Neural Network Policy\n+ Optional Search & Rule Guards"]
  end
  Sim <-->|"Persistent network stream\n(real-time human or AI play)"| Web
  Sim <-->|"Direct in-memory library calls\n(thousands of fast steps/sec)"| ML
```

1. **A single, fast, deterministic simulation core** represents the city as abstract coordinates (a 100-by-100 square), tracks, stations, vehicles, and queues. Because the rules live completely outside any web browser, the exact same city logic can run smoothly at human speed for watching or thousands of times faster for AI training—and given the same starting seed, it produces reproducible outcomes.
2. **A live visualization and control layer** streams periodic snapshots of the city to a web browser, draws smooth metro maps and moving trains on a two-dimensional canvas, and sends human drag-and-drop gestures (or commands from a live AI agent) back to the simulation core.
3. **An autonomous learning and planning layer** interacts directly with the simulation core in memory (bypassing network overhead during training). It translates the city into structured numerical arrays, restricts choices to legal moves, scores candidate actions with a graph-aware neural network equipped with short-term memory, and updates its behavior through trial-and-error feedback—supplemented in the repository by utilities for staged training, imitation learning from heuristic rules, diagnostic probing, and counterfactual lookahead testing.

### Major Features, Capabilities, and System Boundaries

The simulator supports four city geographies—London (a curving river), New York City (two river channels and a bay), Tokyo (a river and a coastal bay), and Berlin (an open plain with no water and no starting tunnels). Cities begin with three randomized starter stations (circle, triangle, and square), three rail lines, three locomotives, and either three tunnels or zero (in Berlin). New stations spawn every 30 simulated seconds, progressively unlocking up to ten distinct geometric shapes. Trains accelerate smoothly out of stations, slow down around sharp turns, skip intermediate stops with no passenger work, carry six passengers per locomotive or attached carriage, and reverse direction at line ends or circle endlessly on closed loops. Passengers route across multiple lines while strongly preferring fewer transfers over shorter distances. Every 140 simulated seconds (displayed as seven days in the browser), the city grants one free locomotive and pauses until the player picks one of two upgrade cards (a new line, carriage, interchange hub, or two tunnels). Exceeding a station's queue capacity (6 normally, 18 for an upgraded interchange) begins a 45-second visual countdown (with a 2-second grace buffer) that pauses whenever a train dwells at the platform and ends the game if it runs out.

Just as important are the **system boundaries**. This project deliberately stops at an abstract, research-oriented simulation: there are no user accounts, login systems, databases, cloud deployments, or real-world map data imports. All city state resides purely in memory and vanishes when the server stops; only trained AI weight files, offline demonstration datasets, and training metric logs are saved to disk. While the repository's documentation envisions a fully autonomous global pause-and-rebuild optimizer, pure neural live gameplay, and full tree-search planning, the actual codebase is honest in its current state: the live browser agent combines neural predictions with rule-based safety overrides, the counterfactual planner is wired into evaluation scripts rather than live play, and several experimental scripts have known wiring bugs that remain outside this conceptual overview.

### What a Typical User Interaction Looks Like

A **human player** launches the simulation server and web interface, chooses one of the four cities from a modal menu, and sees three starter stations beside any rivers or bays. By pressing and dragging from a station (or from an available line token) to another station, the player draws a new colored metro line; dragging a line's end cap extends it, bends it into a loop, or shortens it; dragging a track segment over a station inserts that stop in the middle; dragging locomotive, carriage, or interchange tokens upgrades capacity. A clock in the top corner ticks through a seven-day cycle, freezing the city with a two-card upgrade prompt at the end of each week. At any point, the player can pause, fast-forward up to ten times normal speed, restart with a fresh random layout, or toggle the **AI button** to hand control to the live autonomous agent and watch it dispatch moves every few simulated seconds.

A **machine learning experimenter** skips the browser during training. They compile the simulation core into a native shared library, launch a training script that spins up many parallel headless cities in memory, and monitor learning curves (passengers delivered, survival length, loss metrics, and stage promotions) over hundreds of thousands or millions of steps. Afterward, they evaluate saved checkpoints across fixed random seeds and maps to measure average score, consistency, and causes of station overcrowding.

### Why a Simpler or Conventional Approach May Be Insufficient

At first glance, one might wonder why this project does not just write a single JavaScript game loop in the browser, or solve transit routing with a simple greedy rule ("always connect the nearest unconnected station to the nearest line"). A browser-only program fails the AI requirement: training a reinforcement learning policy requires executing millions of simulation steps quickly across many parallel processor cores, which would be orders of magnitude too slow inside a single browser tab—and duplicating the game rules separately in JavaScript for display and Python for training would invite subtle rule mismatches where the AI learns to exploit physics that differ from what the human sees.

Similarly, a purely naive greedy heuristic fails as cities mature. Connecting stations based only on immediate distance creates sprawling, unbalanced lines where trains take longer than 45 seconds to return to a busy hub, guaranteeing overcrowding failure once passenger arrival rates climb. Conversely, attempting to solve the entire city globally by brute-force search is computationally hopeless because the number of possible network graphs and vehicle assignments grows astronomically with every added station. And treating the city like a fixed-size spreadsheet or photograph (the standard input format for classic image-based AI) struggles because stations appear at arbitrary coordinates, connections matter more than empty space, and the number of active stations changes throughout every game. That combination of speed, fidelity, long-horizon trade-offs, and irregular graph structure motivates every foundational concept explored next.

---

## Section B — Foundational Concepts

The concepts below are arranged in **prerequisite order**, progressing from how the simulated city advances in time, to how networks are represented and searched, to how separate programs talk to each other, and finally to how neural networks learn to manage the city.

```mermaid
flowchart TD
  P1["Part I: Simulation & Geometry\n1. Fixed-Timestep Loop\n2. Discrete-Event Scheduling\n3. Deterministic PRNG\n4. 2D Computational Geometry"]
  P2["Part II: Graphs & Concurrency\n5. Graphs & Topology\n6. A* Shortest-Path Search\n7. Concurrency & Synchronization"]
  P3["Part III: Interop & Visualization\n8. FFI & Shared Libraries\n9. WebSockets & Streaming\n10. Canvas 2D & Interpolation"]
  P4["Part IV: Reinforcement Learning\n11. MDPs & RL Basics\n12. Obs/Actions & Masking\n13. PBRS Reward Shaping\n14. Vectorized Environments"]
  P5["Part V: Neural Nets & Planning\n15. GNNs, GAT & DiffPool\n16. Cross-Attention Scoring\n17. Recurrent Memory (LSTM)\n18. Actor-Critic, GAE & PPO\n19. BC & Curriculum Learning\n20. Counterfactual Lookahead"]

  P1 --> P2
  P2 --> P3
  P1 --> P4
  P2 --> P4
  P3 --> P4
  P4 --> P5
```

---

### Part I — Simulation and Geometric Foundations

#### 1. Discrete-Time Simulation and Fixed-Timestep Game Loops

**The problem that led to its existence:** Real-world motion and queues change continuously over time, but a digital computer executes instructions one step at a time. If a program advances movement using however long the previous frame happened to take on a user's computer, fast machines and slow machines compute slightly different trajectories, collisions, and timers—making physics unstable and experiments impossible to repeat.

**What it means in simple language:** Instead of letting time drift unpredictably, the program slices time into tiny, identical chunks (called *ticks*) and updates the entire world once per chunk.

**How it works from first principles:** Suppose a simulation chooses a fixed time step $\Delta t = \frac{1}{30}$ of a second (30 Hertz). Each iteration of the simulation loop asks every subsystem—spawners, moving vehicles, boarding queues, countdown timers—to advance by exactly $\Delta t$ seconds. Because $\Delta t$ is constant, velocity multiplied by $\Delta t$ always yields the exact same displacement, regardless of how fast the host computer executes the loop. To run in "fast-forward" mode, the simulation does not enlarge $\Delta t$ (which would make objects leap through checkpoints); it simply executes more identical ticks per wall-clock second.

**A simple example independent of this project:** Imagine simulating a leaking bucket that loses 2 milliliters per second while receiving 5 milliliters per second. Using $\Delta t = 0.5$ seconds, every tick adds $2.5$ mL and removes $1.0$ mL, producing a net $+1.5$ mL per tick. Whether you run 60 ticks over 30 real seconds or compute all 60 ticks in a millisecond on a fast server, the bucket contains the exact same volume at tick 60.

**Why it is relevant to this project:** Train braking curves, passenger boarding intervals, and overcrowding countdowns must behave identically whether a human watches at normal speed, fast-forwards at 10× speed, or an AI runs thousands of headless simulated seconds in a fraction of a real second.

**Where and how the project uses it:** The simulation engine advances physics in fixed $\frac{1}{30}$-second ticks. The web server adjusts real-time speed by changing how frequently it calls the tick function (from 30 up to 300 ticks per wall-clock second) while keeping $\Delta t$ constant. The AI wrapper groups up to 30 sub-ticks into one-second macro-decisions so the learning algorithm does not have to choose an action 30 times per second.

---

#### 2. Discrete-Event Scheduling

**The problem that led to its existence:** Alongside smooth continuous updates like train motion, simulations have rare, scheduled occurrences—such as a new building opening every 30 seconds or a weekly budget arriving every 140 seconds. Checking dozens of ad-hoc countdown variables on every single tick clutters the core loop and makes it easy for overlapping timers to drift out of sync.

**What it means in simple language:** A discrete-event scheduler is a sorted to-do list stamped with future tick numbers. Whenever the simulation clock reaches or passes an item's timestamp, that event fires and gets removed from the list.

**How it works from first principles:** Each scheduled item stores two pieces of data: *when* it should fire (a future tick counter) and *what* kind of event it represents. Inserting a new event keeps the list sorted in ascending order of fire time. On each simulation tick, the scheduler peels off every event at the front of the list whose fire time is less than or equal to the current tick, returning them to the main loop to execute. Recurring events simply schedule their own next occurrence relative to the current tick when they fire.

**A simple example independent of this project:** A bakery simulator ticks once per minute to bake loaves currently in the oven, while keeping a sorted event list: *(minute 15: delivery truck arrives), (minute 60: morning rush starts), (minute 240: oven maintenance)*. At minute 15, the scheduler pops the delivery event, triggers unloading, and schedules the next delivery for minute 75.

**Why it is relevant to this project:** Separating smooth physics from sparse city milestones keeps the main tick loop clean and ensures that cloning a simulation state (for lookahead planning) automatically preserves exact future station spawns and reward deadlines.

**Where and how the project uses it:** The simulation engine maintains an ascending list of two event kinds: station spawning (recurring every 900 ticks, or 30 simulated seconds) and weekly reward offers (recurring every 4,200 ticks, or 140 simulated seconds).

---

#### 3. Pseudo-Random Number Generation (PRNG) and Deterministic Seeding

**The problem that led to its existence:** Games and scientific simulations need unpredictability—stations should appear in different places, and passengers should demand varied destinations—yet debugging and fair benchmarking require the ability to replay the exact same sequence of "random" events twice.

**What it means in simple language:** Computers rarely generate true physical randomness. Instead, they use a mathematical formula called a **Pseudo-Random Number Generator (PRNG)** that takes a starting number (the *seed*) and produces a long sequence of numbers that *look* random. Same seed, identical sequence; different seed, completely different sequence.

**How it works from first principles:** Internally, a PRNG stores a hidden numerical state. Each time the program asks for the next random number, a deterministic formula transforms the current state into a new state and outputs a number derived from it. Initializing the generator with a fixed seed (say, `1001`) locks the starting point of the entire sequence. Note that if you copy a running simulation mid-way through, you only preserve identical future randomness if you copy the PRNG's internal state as well—re-seeding from scratch creates a different future stream.

**A simple example independent of this project:** Two scientists want to compare two supermarket checkout layouts against the same unpredictable crowd of shoppers. By giving both simulations the same seed, shoppers arrive at the exact same times with identical basket sizes in both experiments, ensuring any wait-time difference is caused solely by the layout, not luck.

**Why it is relevant to this project:** Comparing an AI agent against a rule-based baseline requires testing both on the exact same city layouts and passenger surges. Deterministic seeding makes bug reproduction, automated unit tests, and fair cross-policy evaluation possible.

**Where and how the project uses it:** Each simulator instance owns its own seeded PRNG (used to place starter stations, spawn new stations and shapes, sample passenger destinations, and randomize weekly reward cards). The live web server seeds from the current nanosecond clock so every human game feels fresh, while evaluation scripts pass fixed seeds (`1000`–`1009`) across policies. Notably, the engine's state-cloning routine re-seeds the clone from a simple hash of tick and score rather than copying the live generator's exact internal state—meaning a clone's future randomness diverges from its parent's stream.

---

#### 4. Two-Dimensional Computational Geometry

**The problem that led to its existence:** In a spatial simulation, questions like *"does this straight rail segment cross a river?"* or *"is this proposed station too close to a bay?"* cannot be answered by simple equality checks. Without reliable geometric tests, tracks could cross water for free or stations could spawn underwater.

**What it means in simple language:** Computational geometry turns visual shapes—points, straight segments, wide rivers, and enclosed polygons—into algebraic tests that return clear true/false answers and distances.

**How it works from first principles:** Four elementary operations power this project's map rules:

1. **Euclidean distance** computes the straight-line distance between two points $(x_1, y_1)$ and $(x_2, y_2)$ via the Pythagorean theorem: $\sqrt{(x_2 - x_1)^2 + (y_2 - y_1)^2}$.
2. **Point-to-segment distance** projects a point onto the infinite line containing a segment, clamps that projection to lie within the segment endpoints, and measures the Euclidean distance to the clamped point. Adding a half-width turns a thin centerline into a thick river channel.
3. **Segment intersection** uses the sign of two-dimensional cross products (orientation tests) to check whether the endpoints of one segment lie on opposite sides of the other segment and vice versa. (Strict inequalities miss collinear or endpoint-touching edge cases.)
4. **Point-in-polygon (ray casting)** draws an imaginary horizontal ray from a test point out to infinity and counts how many polygon edges the ray crosses. An odd count means the point lies *inside* the polygon; an even count means *outside*.

Separately, **octilinear layout** restricts drawn transit lines to horizontal, vertical, and 45-degree diagonal segments (like classic subway maps), replacing raw diagonal lines between stations with one diagonal leg plus one horizontal or vertical leg, rounded slightly at the bend.

**A simple example independent of this project:** A drone flight-planner checks whether a straight path between two rooftops crosses a no-fly park boundary by running segment-intersection tests against every fence edge of the park and point-in-polygon checks on both rooftops.

**Why it is relevant to this project:** Bridges and tunnels are scarce resources; crossing water must be enforced accurately whenever a line is created, extended, split by an inserted station, or closed into a loop, and newly spawned stations must avoid sitting inside rivers or bays.

**Where and how the project uses it:** The simulation engine represents rivers as thick line segments and bays as polygons, combining intersection, distance, and ray-casting tests to gate tunnel spending and keep spawned stations clear of water by a safety margin. On the display side, the browser canvas converts each track segment into a parallel-offset, 45-degree octilinear path with rounded corners—and detects where multiple lines share a segment so they run side by side instead of overlapping.

---

### Part II — Graphs, Routing, and Concurrency

#### 5. Graphs and Graph Topology Representation

**The problem that led to its existence:** A transit network is defined less by exact screen pixels than by *connectivity*—which stations connect directly to which, and via which lines. Storing only a list of lines forces every lookup ("what stations can I reach from here?") to scan every line repeatedly.

**What it means in simple language:** A **graph** is a collection of *nodes* (also called vertices) connected by *edges*. In a subway map, stations are nodes and direct track segments between consecutive stations are edges. The pattern of connections—independent of stretching or moving them on paper—is called the graph's **topology**.

**How it works from first principles:** Graphs are commonly stored as an **adjacency list**: a lookup table mapping each node to the list of neighboring nodes directly linked to it. Edges can be **undirected** (allowing travel both ways, suitable for standard two-way tracks) or **directed** (one-way arrows, useful for representing directional features like forward/backward traversal). A node's **degree** is the number of edges (or distinct neighbors) attached to it; a degree of zero means the station is completely isolated. A **cycle** (or **loop**) occurs when a path leaves a node and returns to it without repeating edges—such as a circular subway line where the last station links back to the first.

**A simple example independent of this project:** A social network models people as nodes and friendships as undirected edges. Checking whether Alice knows Bob is a single lookup in Alice's adjacency list, and counting Bob's friends gives his degree.

**Why it is relevant to this project:** Passenger routing, connectivity rewards, station degree checks, and neural network message passing all operate directly on the rail graph. Rebuilding the graph only when topology changes (tracked via a version counter) avoids wasting work on physics-only ticks where no tracks moved.

**Where and how the project uses it:** Whenever an action alters tracks (adding, extending, inserting, shortening, removing, or toggling a loop), the engine increments a topology version counter. Before running routing or scoring, the engine lazily rebuilds a cached adjacency list and an edge-to-lines lookup map. In parallel, the machine learning interface exports the active network as a directed edge list where each track segment becomes a pair of opposite arrows. (One verified bug: closed-loop wrap-around edges are included in the internal routing graph, but omitted from the exported neural network edge list.)

---

#### 6. Heuristic Shortest-Path Search (A\* Algorithm)

**The problem that led to its existence:** Finding the best route across a network by blindly checking every possible path becomes slow as connections multiply. Standard shortest-path search (Dijkstra's algorithm) explores uniformly in all directions, even directly away from the destination.

**What it means in simple language:** **A\* (pronounced "A-star")** is a smart pathfinding algorithm that explores the most promising partial routes first by adding the *actual cost traveled so far* to a *rough optimistic estimate of the cost remaining*.

**How it works from first principles:** A\* maintains a priority queue (a collection that always yields the smallest-score item next) of candidate states. For every state $n$, it computes:

$$f(n) = g(n) + h(n)$$

Here, $g(n)$ is the exact accumulated cost from the starting point to state $n$, and $h(n)$ is the **heuristic**—an optimistic guess of the remaining cost to the goal. As long as $h(n)$ never *overestimates* the true remaining cost (an **admissible** heuristic), the first time A\* pulls a goal state from the priority queue, it is guaranteed to have found a minimum-cost path.

Crucially, the state need not be just a station ID. By defining a search state as *(station, current line, travel direction)*, A\* can attach a large extra cost whenever the next step switches to a different line (a **transfer penalty**) or reverses direction on the same line. That turns A\* into a **multi-criteria router**: a large transfer penalty (say, 1,000 units compared to a few seconds of ride time) forces the algorithm to prefer zero-transfer direct routes over faster one-transfer routes, using travel time purely as a tie-breaker.

```mermaid
flowchart LR
  A["Start: Circle\n(no line yet)"] -->|"Line 0, ride 2s"| B["Triangle\n(Line 0, fwd)"]
  B -->|"Stay Line 0, ride 2s\n(no transfer penalty)"| C["Square\n(Line 0, fwd)\nTotal ≈ 4s"]
  B -->|"Switch to Line 1\n(+1000 penalty!)"| D["Square\n(Line 1, fwd)\nTotal ≈ 1002s"]
```

**A simple example independent of this project:** A car navigation app computes routes from Boston to Miami. Between two roads of equal driven distance, it expands the highway pointing south first because the straight-line distance to Miami ($h$) is smaller than on a highway heading north.

**Why it is relevant to this project:** Authentic *Mini Metro* passengers prioritize minimizing line changes rather than chasing temporary train positions. Without transfer-aware A\*, passengers would constantly hop on and off trains or detour unnecessarily.

**Where and how the project uses it:** Whenever a passenger needs to board or alight at a station, the engine queries A\* over *(station, line, direction)* states using straight-line travel time at maximum speed as the admissible heuristic, a 1,000-unit line-transfer penalty, and a 500-unit direction-reversal penalty. Additional boarding logic prevents starvation at multi-line hubs by allowing passengers to board any line that achieves the same minimal transfer count toward their destination shape. (An unused helper estimating live train wait times remains in the routing file as dead code.)

---

#### 7. Concurrency, Shared Mutable State, and Synchronization

**The problem that led to its existence:** Modern servers must do several things at once: run a steady simulation clock, listen for incoming messages from web browsers, and answer snapshot requests. If two concurrent tasks read and modify the same variable or list in memory at the exact same instant without coordination, data can be corrupted, partially updated, or cause the program to crash. This bug is called a **data race**.

**What it means in simple language:** Concurrency means multiple independent flows of execution making progress simultaneously inside one program (in Go, lightweight tasks called *goroutines*). Synchronization tools act like traffic rules so those flows do not collide on shared memory.

**How it works from first principles:** Three foundational tools prevent data races:

1. **Mutual exclusion locks (*mutexes*):** A lock guards a piece of shared state. Before reading or writing it, a task must acquire the lock; any other task requesting the lock waits until the first releases it. A read–write lock allows many simultaneous readers *or* one exclusive writer.
2. **Atomic operations:** For a single machine-sized value like a memory pointer or counter, an atomic swap or load guarantees the operation completes instantaneously as one indivisible step—preventing a reader from seeing a half-written address. Crucially, making a *pointer* atomic does **not** protect the fields *inside* the object it points to.
3. **Message channels:** Instead of sharing memory directly, one task sends data values through a bounded queue (*channel*) to another task that owns the state and processes messages sequentially.

**A simple example independent of this project:** Two bank tellers simultaneously read an account balance of \$100, each adds \$50, and each writes back \$150—losing \$50. A mutex around the read-modify-write forces one teller to wait until the other finishes, producing the correct \$200 balance.

**Why it is relevant to this project:** The backend server runs a simulation loop, a message-dispatching loop, a client-broadcasting hub, and network read/write loops for every connected browser or AI agent. Without complete synchronization, restarting a map, sending an action, and polling an observation simultaneously can corrupt internal lists or crash the server.

**Where and how the project uses it:** The server uses channels to route incoming actions and outgoing broadcasts, a mutex for playback flags (pause/speed/AI toggle), and an atomic pointer when replacing the simulator on map restart. However, as documented in Phase 1, synchronization is **incomplete**: the simulator's internal state is still accessed concurrently by the tick loop, action dispatcher, and observation endpoint without a simulator lock, and error sends do not guard against a closing client channel. By contrast, the C library bridge protects its handle lookup table with a read–write lock, relying on each Python worker owning its own separate simulator instance.

---

### Part III — Cross-Language Communication and Visualization

#### 8. Foreign Function Interfaces (FFI) and Shared Libraries

**The problem that led to its existence:** Different programming languages excel at different tasks. Compiled languages like Go run tight physics loops very quickly, while Python dominates machine learning ecosystems. Communicating between them over network sockets during training works, but serializing millions of arrays to text and passing them through the operating system network stack becomes a massive bottleneck.

**What it means in simple language:** A **Foreign Function Interface (FFI)** lets code written in one language call functions written in another directly inside the same process, passing raw memory pointers instead of network messages. A **shared library** is a compiled bundle of machine code (`.so` on Linux) that other programs can load on demand at runtime.

**How it works from first principles:** The universal meeting ground between languages is the **C Application Binary Interface (ABI)**—a strict agreement on how simple numbers (integers, floating-point values, memory pointers) sit in memory and how functions are called. Go can compile a package into a C-compatible shared library that exposes selected functions alongside a C header file listing their exact parameter types. Python loads that binary using a built-in binding library, declares matching argument and return types, allocates contiguous memory buffers, and passes pointers straight to Go. Go fills those buffers in place, and Python wraps the same bytes as numerical arrays with zero text parsing.

**A simple example independent of this project:** A Python audio editor needs to apply a real-time echo filter to millions of sound samples per second. Writing the sample loop in Python is slow, so the team compiles a small C or Rust shared library and calls it via FFI, passing a pointer to the audio array directly.

**Why it is relevant to this project:** Training a reinforcement learning agent requires millions of simulation steps and thousands of graph observations per minute. In-memory FFI calls eliminate HTTP/JSON overhead completely while ensuring the AI trains against the exact same Go simulation engine that drives the browser UI.

**Where and how the project uses it:** A build script compiles the Go C-bridge package into a Linux shared library exporting 13 functions (creating, freeing, and cloning simulators, stepping physics with reward breakdowns, reading vectorized observations and legal-action masks, and configuring scoring). Python wraps those 13 C symbols into a standard reinforcement learning environment object, keeping each Go simulator alive behind an opaque integer handle until explicitly freed.

---

#### 9. WebSocket Protocol and Real-Time Client–Server Streaming

**The problem that led to its existence:** Classic web communication uses **Hypertext Transfer Protocol (HTTP)**, which follows a strict *request–response* pattern: the browser asks, the server answers, and the conversation ends. If a live game wants smooth updates 30 times per second, having the browser repeatedly send new HTTP requests wastes header overhead and adds latency—and the server cannot spontaneously push errors or state changes without waiting to be asked.

**What it means in simple language:** **WebSocket** is a persistent, two-way ("full-duplex") communication pipe between a browser and a server. Once opened, either side can send messages at any time without asking permission or repeating full HTTP headers.

**How it works from first principles:** A WebSocket begins as a normal HTTP request asking to "upgrade" the connection. If the server agrees, the underlying Transmission Control Protocol (TCP) connection stays open indefinitely. Both sides exchange lightweight framed messages (commonly text formatted in **JavaScript Object Notation (JSON)**, a human-readable key–value text format). Heartbeat messages (*ping/pong*) detect silently dropped connections so the server can clean up resources and the client can reconnect automatically after a short delay.

```mermaid
sequenceDiagram
  participant Client as Browser / Live Agent
  participant Server as Backend Server
  Client->>Server: HTTP GET /ws (Upgrade: websocket)
  Server-->>Client: 101 Switching Protocols (persistent pipe open)
  Server-->>Client: JSON state snapshot (tick 1)
  Server-->>Client: JSON state snapshot (tick 2)
  Client->>Server: JSON action command (add_line)
  Server-->>Client: JSON action_error (if illegal)
  Server-->>Client: JSON state snapshot (tick 3, updated line)
```

**A simple example independent of this project:** A collaborative whiteboard app uses WebSocket so that the moment one person moves a sticky note, the server immediately pushes the new coordinates to every other viewer's screen without anyone hitting Refresh.

**Why it is relevant to this project:** A transit game changes continuously (trains moving, queues growing, timers ticking) while accepting sporadic user or AI actions at any moment. WebSocket allows the server to broadcast live state snapshots smoothly and deliver instant error feedback while keeping the protocol language-agnostic so both a browser and a Python script can connect simultaneously.

**Where and how the project uses it:** Both the TypeScript frontend and the live Python agent connect to the Go server's WebSocket endpoint on port 6969 to receive continuous JSON state snapshots and send JSON action envelopes. For occasional large numerical queries, the live Python agent also uses a plain HTTP `GET` request to fetch the vectorized observation and action mask tensor payload. (Because this is a local development tool, origins are unrestricted and traffic is unencrypted.)

---

#### 10. Two-Dimensional Immediate-Mode Canvas Rendering and Interpolation

**The problem that led to its existence:** Drawing dozens of moving trains, curved tracks, station shapes, and tiny passenger icons using standard webpage HTML elements quickly becomes sluggish and awkward to align mathematically. Moreover, network snapshots may arrive unevenly (say, 30 times per second or slower under pause/load) while modern monitors refresh at 60 to 144 frames per second, making raw snapshot positions look stuttery.

**What it means in simple language:** An **immediate-mode 2D canvas** is a blank pixel grid that the program wipes clean and redraws from scratch on every monitor refresh. **Linear interpolation** (often nicknamed *lerping*) fills in smooth intermediate positions between two successive snapshots so motion appears fluid.

**How it works from first principles:** On each browser animation frame, the renderer clears the canvas, applies a **world-to-screen coordinate transform** (mapping abstract city coordinates like `[0, 100]` to pixel widths and heights with margins), and paints layers from back to front: background, water bodies, rail lines, stations and queues, trains and onboard passengers, and drag overlays. To keep lines crisp on high-resolution ("Retina") screens, the canvas pixel buffer is scaled by the monitor's **Device Pixel Ratio (DPR)**—the ratio of physical screen pixels to logical CSS pixels. For moving trains, the renderer remembers the previous snapshot position $p_{\text{prev}}$ and latest position $p_{\text{curr}}$, computes how much time fraction $\alpha \in [0, 1]$ has elapsed, and draws the train at:

$$p(\alpha) = p_{\text{prev}} + \alpha \cdot (p_{\text{curr}} - p_{\text{prev}})$$

When an object suddenly reverses direction, jumps across a large gap, or reuses an old vehicle slot ID on a different line, interpolation is intentionally skipped so the vehicle does not appear to glide backwards across the map.

**A simple example independent of this project:** A weather radar receives satellite images once every five minutes but wants a smooth cloud animation on screen. Between two radar captures, it blends positions proportionally to elapsed time so clouds drift steadily rather than snapping every five minutes.

**Why it is relevant to this project:** Trains, crowds, and drag-and-drop track previews must feel crisp and responsive at full monitor refresh rate while keeping the backend decoupled from display resolution and browser frame rates.

**Where and how the project uses it:** The frontend uses the browser's built-in HTML5 Canvas 2D Application Programming Interface (API) inside a continuous animation-frame loop, scaling by DPR and transforming the simulator's 100×100 coordinate space to fill any window size. A dedicated interpolator smooths train progress between incoming WebSocket snapshots, with guards to reset history when train IDs are recycled or directions flip at terminals.

---

### Part IV — Sequential Decision-Making and Reinforcement Learning

#### 11. Markov Decision Processes (MDP) and Reinforcement Learning (RL)

**The problem that led to its existence:** In traditional supervised programming, you must tell the computer *exactly* which action to take—or provide thousands of pre-labeled correct answers. For a dynamic game like *Mini Metro*, nobody has a formula for the optimal network layout in every situation, yet we can easily score the outcome: more delivered passengers and longer survival are better.

**What it means in simple language:** **Reinforcement Learning (RL)** trains a decision-maker (the *agent*) through trial and error inside an *environment*. At each step, the agent observes the world, picks an action, and receives a numerical *reward* signal telling it how good or bad the outcome was. Its goal is to discover a decision rule (called a **policy**) that maximizes *long-term* cumulative reward, not just the next immediate step.

**How it works from first principles:** Formally, RL problems are modeled as a **Markov Decision Process (MDP)**—a mathematical tuple describing:

- **States ($S$):** Complete descriptions of the current situation. (The "Markov" assumption means the current state captures enough information to predict future outcomes without needing the entire past history.)
- **Actions ($A$):** Choices available to the agent.
- **Transitions ($P(s' \mid s, a)$):** How the environment moves to the next state $s'$ after action $a$ is taken in state $s$.
- **Rewards ($R(s, a, s')$):** Immediate scalar feedback.
- **Discount factor ($\gamma \in [0, 1)$):** Controls patience. Future rewards $k$ steps away are multiplied by $\gamma^k$. A $\gamma$ near `1` (such as `0.995`) means the agent values outcomes far in the future almost as highly as immediate rewards.

A complete run from start to game-over is an **episode**. The **return** is the discounted sum of rewards over an episode: $G_t = r_t + \gamma r_{t+1} + \gamma^2 r_{t+2} + \dots$. A **value function** $V(s)$ estimates the expected future return starting from state $s$ if the agent keeps following its policy.

**A simple example independent of this project:** Teaching a thermostat controller to keep a building comfortable while minimizing electricity bills. It observes room temperature and time of day (state), adjusts heating/cooling (action), and receives negative reward for discomfort or high energy cost. Over many simulated days, it learns to pre-cool rooms before afternoon peaks.

**Why it is relevant to this project:** Choosing a transit layout is a textbook sequential decision problem: connecting two stations now changes passenger flows and overcrowding risks minutes later, so the agent must optimize cumulative discounted outcomes rather than greedy single-step gains.

**Where and how the project uses it:** The simulation engine serves as the environment, each macro-step (up to 4 simulated seconds, breaking early on emergencies) acts as one MDP decision step, the neural network represents the policy and value function, and each game runs as an episode ending when any station overflows its timer. Because instantaneous snapshots omit trends like train schedules and queue momentum, the problem is actually *partially observable*—motivating recurrent memory in Concept 17.

---

#### 12. Observation Design, Action Spaces, and Action Masking

**The problem that led to its existence:** Neural networks only accept fixed-size grids of floating-point numbers and output fixed-size vectors of scores. Yet a subway city grows from 3 stations to 30, and most actions (like extending a line that does not exist yet, or crossing a river with zero tunnels) are illegal in any given state. Letting an agent pick illegal moves wastes training time and forces it to learn the rules of legality by trial and error instead of strategy.

**What it means in simple language:** **Observation design** translates the game world into fixed-shape numerical arrays with padding for unused slots (plus counts telling the model which slots are real). **Action masking** attaches a list of true/false flags indicating which actions are currently legal, zeroing out the probability of picking anything forbidden. **Hierarchical action factorization** breaks one giant choice into a smaller two-step decision: *first pick what kind of move to make, then pick which specific target to apply it to*.

**How it works from first principles:** Suppose an agent outputs a raw score (*logit*) for every possible action. Before converting those scores into probabilities (via the *softmax* function, which turns arbitrary scores into positive numbers summing to 1), any illegal action has its logit replaced by a huge negative number (such as $-10^9$). After softmax, illegal actions receive essentially **zero probability** and can never be sampled—nor do they corrupt learning gradients.

Even with masking, flat action spaces suffer when one action category vastly outnumbers others. If 3,150 actions are "insert a station into a segment" while only 7 actions are "add a train," a flat untrained model naturally puts huge probability mass on insertion purely by volume. Hierarchical factorization fixes this using the chain rule of probability:

$$\log P(\text{action}) = \log P(\text{category}) + \log P(\text{specific parameters} \mid \text{category})$$

Now every category competes fairly at the first level (12 categories instead of 4,087 flat slots), and each category's specialized head picks only among its own valid targets.

**A simple example independent of this project:** In chess, there are thousands of possible square-to-square moves, but in any turn only ~30 are legal. Action masking hides every illegal move (like moving a pinned piece), and a hierarchical head could first pick *which piece type* to move (pawn, knight, rook) and then *which legal destination*.

**Why it is relevant to this project:** With 30 maximum station slots, 7 lines, and 15 insertable segments per line, the discrete action space contains **4,087 actions**, of which 3,150 (77%) are station insertions and only 1 is "do nothing." Without masking and factorization, early training collapses under illegal moves and insertion dominance.

**Where and how the project uses it:** Observations pad up to 30 stations (32 numerical features each: position, 10-shape indicator, 10-destination queue counts, overcrowding progress/timer, degree, interchange status, fill ratio, line count, and incoming train count/load/proximity), up to 200 directed track edges (10 features each), and 23 global summary numbers (resources, week timer, normalized score, network crowding, and two 5-way reward card encodings). The Go engine computes a 4,087-element boolean legality mask every step, and the neural network factorizes decisions into 12 action categories plus specialized parameter heads.

---

#### 13. Sparse Rewards and Potential-Based Reward Shaping (PBRS)

**The problem that led to its existence:** If an agent only receives a reward when a passenger finally arrives at their destination (or a big penalty when the game ends), early untrained agents rarely deliver enough passengers to learn *why* one network layout worked better than another. Yet if designers casually add extra bonus points ("+10 for building a loop"), agents often *hack* the reward—repeatedly opening and closing loops to farm points without actually transporting anyone.

**What it means in simple language:** **Reward shaping** adds extra dense hints to guide an agent while it learns. **Potential-Based Reward Shaping (PBRS)** is a mathematically proven way to add those hints *without changing what the truly optimal strategy is*.

**How it works from first principles:** Define a **potential function** $\Phi(s)$ that assigns a "desirability score" to every state (for instance, higher when queues are small, stations are connected, and overcrowding timers are quiet). Instead of giving $\Phi(s)$ directly as a reward—which an agent could farm forever by staying in a safe state—PBRS adds only the *discounted change* in potential between consecutive states:

$$F(s, a, s') = \gamma \Phi(s') - \Phi(s)$$

Because consecutive terms cancel out across an entire trajectory (a *telescoping sum*), adding $F$ shifts every policy's total return by the exact same constant determined by the starting state $\Phi(s_0)$. Proven by Ng, Harada, and Russell (1999), the **optimal policy remains mathematically unchanged** while the agent gets immediate credit the moment it shrinks a dangerous queue or connects an isolated station.

**A simple example independent of this project:** Suppose a robot tries to exit a maze with reward +100 only at the exit. Adding $\Phi(s) = -\text{distance to exit}$ gives a small positive hint for stepping closer and an equal negative hint for stepping back. Walking in circles nets zero reward, so the robot cannot cheat—yet it learns the path far faster.

**Why it is relevant to this project:** Line placement mistakes take minutes to trigger overcrowding deaths, creating a brutal delayed credit-assignment problem. Dense shaping feedback tells the agent immediately when queues swell, stations remain unconnected, or single lines grow too long.

**Where and how the project uses it:** The Go engine returns an 8-channel reward breakdown (deliveries, connectivity ratio, overcrowding penalty, game-over penalty, station redundancy penalty, rapid loop-toggle penalty, track-length penalty, and line-deletion disruption penalty), scaling continuous rates by elapsed simulated time. The Python environment wrapper optionally adds PBRS using a negative potential combining squared queue fill, squared overcrowding progress, unconnected station count, and a penalty for lines exceeding four segments. (Because the wrapper also adds an overlapping Python crowding penalty using a hardcoded capacity of 6, the combined reward has a verified quirk documented in Phase 1.)

---

#### 14. Vectorized Parallel Environments and Experience Collection

**The problem that led to its existence:** In reinforcement learning, the agent must collect fresh gameplay experience with its current policy before updating its neural network. Playing one city at a time leaves the Graphics Processing Unit (GPU) mostly idle waiting for a single Central Processing Unit (CPU) core to advance physics, and consecutive steps from a single game are heavily correlated—which destabilizes neural network updates.

**What it means in simple language:** A **vectorized environment** runs many independent copies of the game side by side (say, 16 or 32 cities simultaneously in separate processes). At every step, the AI receives a *batch* of observations, returns a *batch* of actions, and advances all cities in parallel.

**How it works from first principles:** Each worker process runs its own memory-isolated simulator instance. A coordinator process collects the current observation from every worker, stacks them into one batched tensor (which neural networks evaluate efficiently in a single GPU pass), dispatches the chosen action back to each worker, and waits for all workers to complete their step. Because different workers run different maps and random seeds at different stages of a game, a single rollout mixes diverse experiences together—improving both speed and gradient stability. When a worker's game ends, it automatically resets and starts a new episode without pausing the other workers.

**A simple example independent of this project:** A driving instructor testing a self-driving algorithm runs 16 separate simulated cars at once—some on highways, some in rain, some in city traffic—collecting 16 minutes of varied driving experience for every 1 real minute elapsed.

**Why it is relevant to this project:** Training a deep graph neural network over millions of transit decisions would be impractically slow on a single simulator instance, and mixing cities like Berlin, London, Tokyo, and New York across workers keeps the policy from overfitting to one geography.

**Where and how the project uses it:** Both the full training script and the fast local training script spawn multiple parallel Python worker processes using Gymnasium's asynchronous vectorized environment wrapper, configured with isolated spawning and disabled shared-memory buffers to prevent operating-system resource leaks. Each worker holds its own Go simulator handle via the C shared library.

---

### Part V — Neural Architectures, Learning Algorithms, and Planning

#### 15. Message-Passing Graph Neural Networks (GNN), Graph Attention, and Differentiable Pooling

**The problem that led to its existence:** Standard tabular neural networks expect input column #7 to always mean the same thing—if you shuffle two rows, the answer changes completely. Image networks (convolutional layers) assume pixels sit on a rigid grid. Neither assumption fits a transit map: stations can appear in any order, have any number of neighbors, and connect in arbitrary branching webs.

**What it means in simple language:** A **Graph Neural Network (GNN)** learns directly on a network of nodes and edges by letting connected nodes repeatedly "talk" to their neighbors (*message passing*). Changing the order in which stations are listed in memory does not change the network's understanding—a property called **permutation invariance**.

**How it works from first principles:** Each station starts with a vector of raw features (shape, position, queue, overcrowding timer). In one GNN layer:

1. Every edge builds a **message** combining the sender node's features, the receiver node's features, and the edge's own features (such as line ID, distance, and tunnel flag).
2. Each receiver node gathers all incoming messages from its neighbors and combines them into a summary vector.
3. Each node updates its own representation by blending its previous state with the incoming summary; edges and a global summary vector can update simultaneously.

Stacking three layers lets information travel up to three hops along the subway network—so a station learns not just about its own queue, but whether a transfer hub two stops away is overflowing.

In **Graph Attention Networks (specifically GATv2)**, instead of weighting every neighbor's message equally, the network learns a *dynamic attention score* for each incoming edge based on the sender, receiver, and edge together. Using **multi-head attention** runs several independent weighting patterns in parallel (for instance, one head watching congestion while another tracks shape connectivity). Finally, because different cities have different numbers of active stations, **Differentiable Pooling (DiffPool)** softly assigns every active station into a fixed small number of learned clusters (such as 4 regional summaries), producing a fixed-size vector describing the whole city regardless of how many stations exist.

```mermaid
flowchart LR
  Raw["Station Nodes (N×32)\n+ Track Edges (E×10)\n+ Globals (23)"] --> GAT["3× GATv2 Message-Passing Layers\n(dynamic multi-head neighbor attention\n+ evolving edge embeddings)"]
  GAT --> Pool["DiffPool\n(soft-assign N stations\ninto 4 learned clusters)"]
  GAT --> PerNode["Per-Station Embeddings\n(for targeting specific stations)"]
  Pool --> Summary["Fixed-Size City Summary\n(4 clusters + global context)"]
```

**A simple example independent of this project:** Predicting traffic jams across a city road network. Each intersection updates its congestion estimate by listening more strongly to incoming roads that are currently backed up (attention) than to empty side streets, and repeating this three times lets bottlenecks propagate upstream.

**Why it is relevant to this project:** A *Mini Metro* map grows dynamically from 3 to 30 stations across four very different cities. Only a graph-aware architecture can generalize across unseen station counts, layouts, and line topologies without memorizing slot numbers.

**Where and how the project uses it:** The actor-critic model passes station, edge, and global features through three stacked GATv2 layers with four attention heads and a residual skip connection (preserving backward compatibility with a legacy 3-layer simpler GNN trunk when loading older checkpoints). It then summarizes the graph into 4 soft clusters via DiffPool while keeping the per-station embeddings available for scoring specific station actions.

---

#### 16. Attention Mechanisms and Cross-Attention Scoring

**The problem that led to its existence:** Once the network has learned an embedding vector for every station, it still needs to score *pairs* of stations (for creating a new line between station $u$ and station $v$) or match a *line endpoint* against every candidate station (for extending a line). Simply concatenating all 30 station embeddings into one giant list loses geometric structure and balloons parameter counts.

**What it means in simple language:** **Cross-attention** lets one set of items (*queries*) dynamically compare itself against another set of items (*keys*) to gather relevant context (*values*) and produce a compatibility score for every pair—while incorporating explicit spatial clues like how far apart two stations lie.

**How it works from first principles:** Each query item (such as a station or a line endpoint) is projected into a query vector $Q$; each candidate station is projected into a key vector $K$ and a value vector $V$. Similarity scores come from dot products $Q K^T / \sqrt{d}$, optionally shifted by a learned **geometric bias** computed from pairwise distance and coordinate offsets $(\text{dist}, |\Delta x|, |\Delta y|, \text{dist}^2)$. Softmax turns those shifted logits into attention weights over candidates to aggregate contextual information, which combines with the query and key vectors to output a final score for every `(query, candidate)` pair.

**A simple example independent of this project:** Matching freelance translators (queries) with documents (keys). Each translator compares their skill profile against every document's language and topic—plus a penalty for time-zone distance—to score the best pairings.

**Why it is relevant to this project:** Deciding where to build a new rail line or extend an existing endpoint is inherently relational: a short link between a crowded Circle and a nearby unserved Square beats a cross-map link between two identical Circles.

**Where and how the project uses it:** The model applies a 4-head spatial cross-attention scorer with geometric distance bias (initialized to prefer shorter links) for both creating new lines (symmetrized so pair `(u, v)` scores the same as `(v, u)`) and extending existing lines. It also applies a hardcoded logit attenuation penalizing connections to already crowded non-interchange stations served by more than two lines.

---

#### 17. Recurrent Neural Networks and Long Short-Term Memory (LSTM)

**The problem that led to its existence:** A single snapshot of a subway city hides vital trends. Seeing 5 waiting passengers at a station tells you nothing about whether a nearly empty train arrived 2 seconds ago and is clearing the platform, or whether the queue just surged from 1 to 5 with no train in sight. In MDP terms, a single frame is *partially observable*.

**What it means in simple language:** A **Recurrent Neural Network (RNN)** keeps a running mental notebook (called a *hidden state*) that updates at every time step by blending what it sees *right now* with what it remembered from *previous steps*. **Long Short-Term Memory (LSTM)** is a gated RNN design that learns *what to remember*, *what to forget*, and *what to reveal* so useful memories survive across dozens of steps without fading away.

**How it works from first principles:** An LSTM carries two vectors from step $t-1$ to step $t$: a long-term **cell state** (acting like a conveyor belt) and a working **hidden state**. Three learned "gates"—sigmoid filters outputting values between `0` (block completely) and `1` (pass completely)—control the flow:

- The **forget gate** decides which outdated memories to erase from the cell state.
- The **input gate** decides which new observations to write into the cell state.
- The **output gate** decides which parts of the updated memory become the hidden output for the policy and value heads.

Crucially, when a game ends and a fresh city begins, both memory vectors must be reset to zeros so memories from a dead city do not leak into the next episode. During training, rollouts are sliced into contiguous time sequences (not shuffled individual frames) so the LSTM actually learns temporal dependencies.

**A simple example independent of this project:** Reading a mystery novel sentence by sentence. When you see *"She dropped the key"*, you understand who *"she"* is and why the key matters only because your working memory retained details from earlier chapters—and when you start a brand-new book, you clear that memory.

**Why it is relevant to this project:** Knowing recent queue changes, reward cadence, and whether previous line edits helped or hurt enables smoother, less jittery dispatching over time.

**Where and how the project uses it:** After pooling the graph and appending global features into a fixed-size summary vector, the model feeds that summary into a single-layer LSTM whose output drives both the policy heads and the critic value head. Training stores initial LSTM states for each 16-step sequence chunk and zeros hidden states whenever an episode terminates.

---

#### 18. Actor–Critic Methods, Generalized Advantage Estimation (GAE), and Proximal Policy Optimization (PPO)

**The problem that led to its existence:** Basic reinforcement learning updates the policy simply by reinforcing actions that led to high returns. In practice, raw returns are wildly noisy, and taking too large a gradient step can suddenly wreck a decent policy—so badly that it collects terrible data afterward and never recovers.

**What it means in simple language:** **Actor–Critic** pairs two cooperating roles inside one model: the **actor** chooses actions (the policy), while the **critic** judges how good a state is (the value function $V(s)$). **Generalized Advantage Estimation (GAE)** measures whether an action turned out *better or worse than expected* while smoothing noise. **Proximal Policy Optimization (PPO)** keeps each training update safely close to the previous policy by clipping overly aggressive probability shifts.

**How it works from first principles:**

1. **Advantage:** Instead of asking *"was the return big?"*, we ask *"was the outcome better than the critic predicted?"* That difference is the **advantage** $A_t$. Positive advantage increases the action's probability; negative advantage decreases it.
2. **GAE:** One-step estimates ($\delta_t = r_t + \gamma V(s_{t+1}) - V(s_t)$) have low variance but rely heavily on the critic being accurate (high bias). Summing full episodes has zero bias but huge variance. GAE blends them using a smoothing parameter $\lambda \in [0, 1]$:
   $$\hat{A}_t = \delta_t + (\gamma \lambda) \delta_{t+1} + (\gamma \lambda)^2 \delta_{t+2} + \dots$$
3. **PPO Clipped Objective:** Let $r_t(\theta) = \frac{\pi_\theta(a_t \mid s_t)}{\pi_{\theta_{\text{old}}}(a_t \mid s_t)}$ be the ratio of new action probability to old action probability. PPO maximizes the smaller of the unclipped gain $r_t \hat{A}_t$ and a clipped version constraining $r_t$ inside $[1 - \epsilon, 1 + \epsilon]$ (here $\epsilon = 0.2$). If a step tries to move the policy more than 20% in one update, the incentive flattens out.
4. **Stability Guards:** Training also subtracts an **entropy bonus** (rewarding healthy exploration early on, annealed toward zero over training), clips gradient norms, clips critic value updates, and stops an update epoch early if the average change between old and new policies—measured by approximate **Kullback–Leibler (KL) divergence**—exceeds a small safety threshold.

**A simple example independent of this project:** A tennis coach (critic) expects a beginner to win 40% of points against a rival. When a new serve tactic wins 60%, the advantage is +20%, so the player (actor) practices it more—while gradually adjusting stance rather than overhauling their entire swing overnight (PPO clipping).

**Why it is relevant to this project:** A 4,087-action transit game has high variance and catastrophic cliff edges (one bad deletion kills a city). PPO's conservative updates, GAE smoothing, and entropy annealing prevent sudden policy collapse into passive "do nothing" behavior.

**Where and how the project uses it:** A single shared graph-plus-LSTM trunk feeds both the hierarchical actor heads and a scalar critic head. After each rollout batch, the PPO trainer computes GAE ($\gamma = 0.995$, $\lambda = 0.95$), normalizes advantages, linearly decays learning rate and entropy weight (`0.05 → 0`), and updates over contiguous 16-step sequence minibatches with clip factor `0.2`, max gradient norm `0.5`, and KL early-stopping target `0.015`.

---

#### 19. Imitation Learning (Behavioral Cloning) and Curriculum Learning

**The problem that led to its existence:** Training a complex policy completely from scratch (*tabula rasa*) on a hard map can trap it in failure: on constrained river maps, random agents exhaust tunnels and die before discovering basic routing. Conversely, training solely on an easy map leaves the agent helpless on hard maps—and switching maps one after another causes **catastrophic forgetting**, where learning the new map overwrites skills from the old one.

**What it means in simple language:** **Behavioral Cloning (BC)** jump-starts a neural network by treating an expert's recorded choices as labeled examples and training the network to mimic them via standard supervised learning. **Curriculum Learning** organizes training from easy tasks to hard tasks—and an *expanding pool* curriculum keeps earlier tasks mixed in so the agent never forgets them.

**How it works from first principles:** In BC, an existing expert (a human or strong heuristic rule set) plays many episodes, recording `(observation, legal mask, chosen action)` tuples. The neural network minimizes **cross-entropy loss** against the expert's actions—boosting the predicted probability of the exact move the expert picked in each state. Once bootstrapped, RL fine-tuning can improve beyond the expert.

In an expanding-pool curriculum, Stage 1 trains on the simplest environment until the agent clears both a minimum experience threshold and a rolling average score target. Stage 2 *adds* a harder environment while retaining Stage 1 in the sampling mix. Later stages continue widening the pool until all environments run simultaneously.

**A simple example independent of this project:** Learning to drive starts in an empty parking lot (Stage 1), adds quiet neighborhood streets while still practicing parking (Stage 2), adds highways (Stage 3), and finally combines rain and night traffic (Stage 4)—rather than throwing a first-day student straight onto an icy freeway.

**Why it is relevant to this project:** Berlin has no rivers (ideal for mastering basic line layout and train dispatch), whereas London, Tokyo, and New York add progressively tighter water chokepoints and tunnel scarcity. Bootstrapping and staging drastically improve sample efficiency.

**Where and how the project uses it:** A 4-stage expanding curriculum progresses from Berlin (Stage 1) → Berlin + London (Stage 2) → + Tokyo (Stage 3) → all four maps including New York (Stage 4). Separate scripts implement an offline BC pipeline generating demonstrations from heuristic/hybrid policies and pre-training the model with masked cross-entropy. (As documented in Phase 1, the curriculum advancement check currently compares against the all-time best rolling score instead of the current rolling score, and the dataset generator contains an edge-reshaping bug—both worth knowing when reading the code.)

---

#### 20. Counterfactual Lookahead Search

**The problem that led to its existence:** A neural network policy chooses actions by fast intuition (a single forward pass). During a rare overcrowding crisis—or before committing an irreversible, disruptive action like deleting a busy line—pure intuition can misjudge whether moving a train, extending a track, or simply waiting will actually save the station.

**What it means in simple language:** **Counterfactual lookahead** answers *"what would happen if I took action A instead of action B?"* by secretly duplicating the current game state, simulating each candidate move forward for a short window in parallel mental sandboxes, comparing the outcomes, and only then committing the best move in the real game.

**How it works from first principles:** Suppose the simulator supports deep in-memory cloning—copying all stations, queues, lines, trains, timers, and scheduled events cleanly. Given a shortlist of top candidate actions (always including "do nothing" as a baseline), the planner clones the current state once per candidate, applies the candidate move inside its private clone, advances physics forward (for example, 4 to 48 simulated seconds), and scores the outcome using cumulative rewards plus the critic's estimate of the resulting leaf state. Adding disruption hurdles or tie-breaking margins ensures the planner only approves high-impact structural changes (like deleting a line) when the simulated gain clearly beats doing nothing or making a cheaper local edit.

**A simple example independent of this project:** A chess player pauses before sacrificing a queen, mentally playing out *"if I take the knight, they respond with check; if I castle instead, my position stays safe"* on an imaginary board—never touching the real pieces until the best line is clear.

**Why it is relevant to this project:** Fast, deterministic in-memory cloning lets an agent test consequences directly against the true physics engine before risking a destructive network demolition or a fatal station overflow.

**Where and how the project uses it:** The Go engine provides deep cloning, exposed through the C library and Python wrapper. Two separate Python modules build on it: a **strategic intervention arbiter** that evaluates candidate portfolios (comparing keep, dispatch, local edit, expansion, and major rebuild) across four future horizons (`4s, 16s, 32s, 48s`) with churn penalties, and a **crisis lookahead searcher** that performs a 1-step forward rollout plus critic evaluation during overcrowding alerts (inspired by Monte Carlo Tree Search, though it does not yet build a multi-level search tree). Both are currently invoked in evaluation and experiment scripts rather than the live web-server agent.

---

## Conceptual Self-Assessment

Try answering these questions in your own words without opening the repository. Expand each item to compare your reasoning.

1. **Fixed Timestep vs. Fast-Forward:** Why does speeding up the server to 10× normal speed execute more $\frac{1}{30}$-second ticks per real second instead of simply multiplying $\Delta t$ by 10?
   <details><summary>Check reasoning</summary>A larger $\Delta t$ lets trains overshoot stations, alters discrete acceleration/deceleration sampling, and distorts overcrowding and dwell timing. Running more identical small ticks preserves identical physics at higher wall-clock speed.</details>

2. **Transfer Penalties in A\*:** Why does adding a 1,000-unit cost to every line change cause A\* to produce *authentic* subway routing instead of purely shortest physical paths?
   <details><summary>Check reasoning</summary>Because typical segment ride times are only a few seconds, a 1,000-unit transfer penalty dominates travel time. Any route with fewer transfers strictly beats a route with more transfers, leaving physical travel time to break ties among equal-transfer paths.</details>

3. **Atomic Pointers and Data Races:** Why isn't storing the simulator inside an atomic pointer enough to prevent data races in a concurrent server?
   <details><summary>Check reasoning</summary>An atomic pointer only guarantees that swapping the pointer to a brand-new simulator (such as on restart) does not tear the memory address itself. Multiple goroutines following that same pointer can still read and mutate the simulator's internal slices and maps simultaneously unless guarded by a lock or single owner.</details>

4. **FFI vs. WebSocket:** Why does the project use WebSockets for the browser interface but a C-compatible shared library for reinforcement learning training?
   <details><summary>Check reasoning</summary>WebSockets work across browsers, languages, and machines with easy debugging and asynchronous broadcasts—ideal for 30 Hz interactive play. RL training runs millions of steps on the same machine, so direct in-memory FFI calls eliminate network serialization and operating-system socket overhead.</details>

5. **Action Masking & Factorization:** Even when every illegal action is masked out, why can a flat 4,087-action policy head still behave badly early in training?
   <details><summary>Check reasoning</summary>Because action categories are massively imbalanced (3,150 station insertions vs. 1 no-op or 7 train additions), an untrained flat softmax assigns most probability mass to insertion simply by slot count, producing noisy gradients and starving rare but critical actions. Two-stage factorization lets all 12 categories compete on equal footing first.</details>

6. **Why Potential Differences Cannot Be Farmed:** In Potential-Based Reward Shaping, why do we add $\gamma \Phi(s') - \Phi(s)$ instead of just giving $\Phi(s')$ as a reward?
   <details><summary>Check reasoning</summary>Giving $\Phi(s')$ directly lets an agent collect repeated bonuses simply by idling in a decent state or looping between two rewarding states. Taking the discounted difference cancels out intermediate terms across a trajectory, preserving the original optimal policy while still rewarding immediate progress.</details>

7. **GNN + LSTM Together:** What distinct problem does the Graph Neural Network solve that the LSTM cannot, and vice versa?
   <details><summary>Check reasoning</summary>The GNN solves *spatial/structural irregularity*—it understands variable numbers of stations connected in arbitrary topologies without depending on list order. The LSTM solves *partial observability over time*—it tracks trends across consecutive frames (like whether queues are filling or draining) that no single snapshot reveals.</details>

8. **Expanding Curriculum vs. Sequential Curriculum:** Why does Stage 2 train on *both* Berlin and London instead of replacing Berlin entirely with London?
   <details><summary>Check reasoning</summary>Replacing earlier maps entirely can trigger catastrophic forgetting, where optimizing for new water-crossing constraints overwrites basic open-grid routing skills learned earlier. Keeping earlier maps inside an expanding pool retains prior capabilities while adding new challenges.</details>
