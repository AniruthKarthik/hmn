# Phase 5 — Deep Dive into Internal Mechanisms (`mini-metro`)

> **How to Read This Document:** Phases 1–4 gave you the inventory, vocabulary, architecture, and execution flows. This chapter unpacks **ten non-trivial internal mechanisms** from first principles, complete with manual traces and concrete numbers, so you could build a simplified version of every subsystem from scratch in *any* programming language. Source files, function names, and framework identifiers are intentionally avoided; short language-independent pseudocode appears only where it genuinely clarifies an algorithm, always accompanied by a complete prose explanation.

---

## Mechanism 1 — Water-Crossing Detection & Safe Station Placement

### 1. Specific Problem Solved
The city world contains rivers (modeled as ribbons with thickness) and bays (modeled as closed shapes). Whenever a line is created, extended, split by an inserted station, or closed into a loop, the engine must decide exactly how many tunnel tokens the edit costs—and whenever a new station spawns, it must avoid dropping the station underwater or right on top of an existing station.

### 2. Underlying CS Concepts
- **Two-dimensional Euclidean geometry:** Straight-line distance via the Pythagorean theorem.
- **Orientation test (2D cross product):** Determining whether three points turn clockwise, counter-clockwise, or sit on the same line.
- **Point-to-segment projection:** Clamping a perpendicular drop onto a finite segment.
- **Ray-casting point-in-polygon:** Counting boundary crossings of a horizontal ray to test enclosure.
- **Rejection sampling:** Repeatedly picking random candidate points until one satisfies all constraints.

### 3. Why a Naive Approach Is Insufficient
Checking only whether two infinitely thin centerlines cross misses three real cases: (a) a track segment whose endpoint stops *inside* a wide river channel without touching its centerline, (b) a track completely *enclosed* inside a bay polygon without touching any shore edge, and (c) stations spawning on dry land just 1 pixel away from a river edge, making every outgoing connection unexpectedly cost a tunnel.

### 4. Actual Strategy Implemented
Water combines two primitives: **thick river segments** (centerline endpoints plus a channel width) and **water polygons** (ordered boundary vertices). A track segment crosses water if it intersects *any* river centerline, has either endpoint within half a river's width of a centerline, has either endpoint inside a polygon, or intersects any polygon edge. Station spawning uses bounded rejection sampling enforcing both a water-clearance margin and a minimum station-to-station distance, falling back to an unconstrained position only after exhausting attempts.

### 5. Step-by-Step Operation
1. **River test:** Compute bounding-box overlap between track `(p1, p2)` and river `(r1, r2)` as a fast reject. If boxes overlap, compute four cross-product orientations; if `r1, r2` lie on opposite sides of `(p1, p2)` *and* `p1, p2` lie on opposite sides of `(r1, r2)`, return *crosses*. Otherwise, compute the clamped point-to-segment distance from `p1` to `(r1, r2)` and from `p2` to `(r1, r2)`; if either is $\le \text{width}/2$, return *crosses*.
2. **Polygon test:** Run ray-casting on `p1` and `p2`: loop over every polygon edge `(v_i, v_j)`; whenever the vertex heights straddle the point's height (`y`), compute where the edge crosses `y` and toggle an `inside` flag if that crossing lies to the right of `x`. If either endpoint is inside, return *crosses*. Otherwise, run the segment-intersection test against every polygon edge.
3. **Safe spawn sampling:** For starter stations, allow up to `200` random draws inside `[18, 82]²` requiring `water_margin = 4.0` and `min_dist = 18.0`. For later dynamic spawns, allow up to `100` draws inside `[12, 88]²` requiring `water_margin = 4.0` and `min_dist = 12.0`. Each candidate checks distance to every river centerline $\le \text{width}/2 + 4.0$, polygon interior, distance to every polygon edge $\le 4.0$, and distance to every alive station.

### 6. Information Needed
Track endpoints `(p1, p2)`, list of river segments `(from, to, width)`, list of water polygon vertex rings, existing alive station positions (for spawning), and random number stream (for spawning).

### 7. Decision Logic
Returns the logical **OR** over all water bodies: hitting even one river or polygon marks the segment as requiring a tunnel. For multi-segment lines, each consecutive segment is tested independently and consumes its own tunnel.

### 8. Information Produced
Boolean `crosses_water` per segment (stored as a per-segment tunnel flag on the line) or a valid `(x, y)` coordinate for a newly placed station.

### 9. Interaction with Other Mechanisms
Governs action legality (masking unaffordable crossings), resource spending/refunding during track edits, bridge marker placement in the browser renderer, and starter/dynamic station generation.

### 10. Edge Cases & Abnormal Inputs
- **Collinear or endpoint-touching segments:** Because the intersection check uses *strict* inequalities (`>` and `<`), two segments that graze at a vertex or lie on top of each other return `false` unless caught by the thick-river distance test.
- **Degenerate polygons (<3 vertices) or zero-length river segments:** Polygons with fewer than 3 vertices safely return `false`; zero-length segments return direct endpoint distance (avoiding division by zero).
- **Overcrowded map during spawning:** After 100 failed tries (dynamic spawn), the fallback drops the station into `[15, 85]²` **without** guaranteeing water clearance or spacing—so late-game stations can occasionally land near water or neighbors.
- **Thick river crossing only the middle?** *Important subtlety:* If a track passes very close to the *side* of a thick river channel without touching its centerline and both endpoints lie outside `width/2`, the river test only checks centerline intersection + endpoint distance—not segment-to-segment distance!

### 11. Complexity
- **Time:** $O(R + V)$ per water check, where $R$ is river segment count and $V$ is total polygon vertices (tiny on all 4 maps: $R \le 3$, $V \le 5$). Spawning is $O(T \cdot (R + V + N))$ with $T \le 200$ tries and $N$ stations.
- **Space:** $O(1)$ extra memory.

### 12. Advantages, Limitations & Assumptions
Fast, exact enough for straight track segments, zero external libraries. *Assumptions:* Tracks are evaluated as **straight lines** between stations (even though the browser draws 45° octilinear elbows—so a displayed elbow can visually skirt a corner differently from the logical check). Polygons may be non-convex (ray-casting handles concavity), though tiny self-intersections are untested.

### Worked Example — Manual Water-Crossing Trace
Suppose London has a river segment from `(0, 40)` to `(30, 45)` with `width = 6.0` (half-width `3.0`). Test track `(10, 30) → (10, 50)`:
- Bounding boxes: track `x=[10,10], y=[30,50]`; river `x=[0,30], y=[40,45]`. They overlap (`10 ∈ [0,30]` and `[30,50]∩[40,45] ≠ ∅`).
- Orientations around river line `(0,40)→(30,45)`: point `(10,30)` lies well *below* (one sign), `(10,50)` lies *above* (opposite sign).
- Orientations around track line `(10,30)→(10,50)`: river start `(0,40)` is *left* (`x=0 < 10`), river end `(30,45)` is *right* (`x=30 > 10`) → opposite signs.
- **Result:** Both pairs straddle → **crosses = true** (1 tunnel required).

Now test `(10, 30) → (10, 39.5)` (stops short of centerline):
- Centerline intersection is `false` (both ends below the river line).
- River height at `x = 10` is $40 + \frac{10}{30}(5) = 41.67$. Distance from `(10, 39.5)` to the tilted centerline is $\approx 2.14 \le 3.0$ (half-width).
- **Result:** Endpoint inside thick river channel → **crosses = true**.

**Check Your Understanding:**
1. Why does ray-casting count *odd vs. even* crossings to decide polygon enclosure?
2. If a segment has length zero, why is clamping projection $t$ to $[0, 1]$ insufficient without checking $l^2 = 0$?
3. *Practical Scenario:* A square bay polygon spans `[40..100, 0..40]`. A player links two stations inside a tiny island sitting in a hole inside a bay, or links `(50, 20) → (60, 20)` entirely inside the bay. Why would a pure edge-intersection check fail, and which check catches it?

<details><summary>Scenario Hint</summary>Neither endpoint crosses an edge, so edge-intersection returns false. The ray-casting point-in-polygon check catches both endpoints inside the bay and returns true.</details>

---

## Mechanism 2 — Transfer-Prioritized A\* Routing & Hub Starvation Prevention

### 1. Specific Problem Solved
Every waiting passenger wants to reach *any* alive station matching their target shape (not a specific station ID). At each stop, the engine must decide: (a) should an onboard rider alight here (delivered or transferring)? and (b) should a waiting rider board *this* arriving train?

### 2. Underlying CS Concepts
- **State-space graph expansion:** Representing search states not just by place (`station`) but also by mode (`line`, `direction`).
- **Heuristic shortest-path search (A\*):** Ordering partial routes in a min-heap by $f(n) = g(n) + h(n)$, where $h$ never overestimates remaining cost (*admissible*).
- **Lexicographic-style penalty weighting:** Using a cost penalty vastly larger than normal edge weights to enforce strict priority order.

### 3. Why a Naive Approach Is Insufficient
1. *Plain station-level Breadth-First Search (BFS):* Ignores line changes, causing passengers to zigzag across three lines when a single direct line takes one extra stop.
2. *Live train-wait simulation inside A\*:* Causes passengers to pick erratic detours chasing whichever train happens to be momentarily closest, breaking *Mini Metro*'s predictable rule that passengers always prefer fewer transfers.
3. *Single-winner tie breaking:* If two lines both reach a Square in 1 transfer and Line A is 0.2 seconds shorter, strict comparison makes passengers refuse to board an empty Line B train arriving right in front of them (*hub starvation*).

### 4. Actual Strategy Implemented
Two cooperating rules run together:
- **Optimal Route A\*** over `(station, line, direction)` tuples using ride time + dwell time + a **1,000-unit line-change penalty** + a **500-unit direction-reversal penalty**, guided by straight-line travel time to the nearest alive station of the target shape at max speed (`18.0` units/s).
- **Boarding Eligibility Filter** used when trains stop:
  1. If this train directly reaches the destination shape along its direction (or anywhere on a closed loop) → **always allow boarding (0 transfers)**.
  2. Otherwise, if *any other* active line passing through this station reaches the destination shape directly → **reject boarding** (wait for the direct 0-transfer line!).
  3. Otherwise, consult Optimal Route A\*. Allow boarding if this train matches A\*'s first hop, *or* if the optimal route needs $\ge 1$ transfer and this train reaches a transfer hub served by another line going straight to the destination shape (equal 1-transfer alternative—prevents starvation!).

### 5. Step-by-Step Operation (Pseudocode + Prose)
```text
init min_heap with (station=origin, line=NONE, dir=0, g=0, f=h(origin))
while heap not empty:
    cur = pop smallest f
    if cur already beaten by recorded dist[cur]: skip
    if cur.station != origin and kind(cur.station) == destKind:
        reconstruct path & return (transfers, firstLine, firstDir, cost)
    for each neighbor nb in adjacency[cur.station]:
        for each active line L on edge (cur.station, nb):
            dir = travel direction along L from cur.station to nb (always +1 on loops)
            penalty = 0
            if cur.line != NONE and cur.line != L: penalty = 1000
            else if cur.line == L and cur.dir != dir: penalty = 500
            newG = cur.g + rideTime(cur.station, nb) + dwell(nb) + penalty
            if newG improves dist[(nb, L, dir)]:
                record dist & prev; push (nb, L, dir, newG, newG + h(nb))
return unreachable
```
*(In prose: the algorithm starts with no line committed so boarding the very first train incurs zero penalty. Every step moves one station along a specific line and direction, charging travel time, station dwell (`0.2s` at interchanges, `0.4s` elsewhere), and large transfer/reversal penalties. Because `h` assumes a straight-line shortcut at peak speed with zero dwell and zero transfers, it never overestimates true cost, so the first goal state popped is optimal. Walking backward from the goal yields the first line and direction.)*

### 6. Information Needed
Cached adjacency graph (`station → neighbors`, `(u,v) → lines`), alive station positions & shapes, interchange flags, line loop flags, origin station ID, and target shape.

### 7. Decision Logic
Priority hierarchy: `0 transfers` strictly beats `1 transfer` (because `~1,000 >>` any map ride time), which strictly beats `2 transfers`. Within the same transfer count, reversing direction on a single line costs `500`, and otherwise shorter ride + dwell time wins.

### 8. Information Produced
A route record: `{reachable, isDirect, transfers, nextLineID, nextDirection, totalCost}`.

### 9. Interaction with Other Mechanisms
Reuses the lazily rebuilt topology graph. Drives express station skipping (a train skips a stop if no rider needs to alight or can board), boarding/alighting order, and passenger disembarkation during line shortening.

### 10. Edge Cases & Abnormal Inputs
- **Origin already matches destination shape:** Immediately returns reachable, direct, `nextLineID = -1`.
- **Target shape not yet on map / isolated origin:** Heuristic returns infinity or adjacency is empty → immediate unreachable result.
- **No-transfer check bug on direct-priority step 2:** Notice step 2 checks if *another* line contains `destKind` anywhere on that line (even in the opposite direction on a non-loop line, which still takes one train bounce at a terminal to reach).
- **Dead code note:** A helper estimating live train wait time exists beside A\* but is never called.

### 11. Complexity
- **Time:** $O(E_s \log V_s)$ where search vertices $V_s = \text{stations} \times \text{lines} \times 2$ directions. With $\le 30$ stations and $\le 7$ lines, worst-case heap size is small (a few hundred states), running in microseconds.
- **Space:** $O(V_s)$ for distance/predecessor maps and heap.

### 12. Advantages, Limitations & Assumptions
Matches *Mini Metro* player intuition cleanly and guarantees queue-size independence (tests explicitly confirm routing cost does not change when 18 passengers pile up). *Assumption:* Train presence is ignored—if a line exists with zero active trains (not normally possible under auto-spawn), A\* would still route along it.

### Worked Example — Manual A\* Trace (4 Stations, 2 Lines)
Map: `0 (Circle)` at `(0,0)`, `1 (Triangle)` at `(18,0)`, `2 (Cross)` at `(36,0)`, `3 (Square)` at `(36,18)`.
- **Line 0 (non-loop):** `0 — 1 — 2`. Segment ride times: `18/18 = 1.0s` each. Dwell = `0.4s`.
- **Line 1 (non-loop):** `1 — 3`. Segment `1→3` length $\sqrt{18^2+18^2} = 25.46 \Rightarrow 1.41\text{s}$.
- Query: from `0 (Circle)` to **`Square`** (only at Station 3).

| Step | Popped State `(st, L, dir)` | `g` | `h` (to St 3 at 18 u/s) | `f = g+h` | Notes |
|---:|---|---:|---:|---:|---|
| 1 | `(0, NONE, 0)` | 0.00 | $\sqrt{36^2+18^2}/18 = 2.24$ | 2.24 | Expands `(1, L0, +1)`: `g = 1.0+0.4 = 1.40` |
| 2 | `(1, L0, +1)` | 1.40 | $\sqrt{18^2+18^2}/18 = 1.41$ | 2.81 | Expands `(2, L0, +1)`: `g=2.80`, `(3, L1, +1)`: `g=1.40+1.41+0.40+1000=1003.21`, `(0, L0, -1)`: `g=502.80` |
| 3 | `(2, L0, +1)` | 2.80 | $1.00$ | 3.80 | Only neighbor is `1` reversing dir (`g=504.20`) |
| 4 | `(1, L0, -1)` | 502.80 | 1.41 | 504.21 | Expands `(0, L0, -1)` (worse) and `(3, L1, +1)` (`g=1504.61`) |
| 5 | `(3, L1, +1)` | **1003.21** | 0.00 | **1003.21** | **GOAL!** Reconstruct: `Line 0 (+1)` → transfer at `1` → `Line 1 (+1)` (1 transfer). |

**Check Your Understanding:**
1. Why must the heuristic divide straight-line distance by *maximum* speed with *zero* dwell to remain admissible?
2. Why does the boarding filter include rule 3 (checking equal 1-transfer hubs) after checking A\*'s primary route?
3. *Practical Scenario:* At Hub 1, Line A goes directly to Square in 3 stops, while Line B reaches Square via 1 transfer on Line C. Will a passenger waiting at Hub 1 for Square board Line B?

<details><summary>Scenario Hint</summary>No—Rule 2 of the boarding filter sees that Line A serves Square directly (0 transfers) from Hub 1, so the passenger rejects the 1-transfer Line B train and waits for Line A.</details>

---

## Mechanism 3 — Train Kinematics, Express Skipping & Ordered Servicing

### 1. Specific Problem Solved
Trains should look and behave like physical railcars—accelerating smoothly from stops, braking into busy stations, slowing around sharp track bends, gliding straight past stations with no riders to serve, and taking finite time to load/unload passengers—without complex continuous rigid-body physics.

### 2. Underlying CS Concepts
- **Normalized arc-progress parameterization:** Representing position along any segment as $p \in [0, 1)$.
- **Sinusoidal easing curve:** Smooth velocity ramp from minimum launch speed to cruising speed.
- **Vector dot product:** Measuring the turn angle between incoming and outgoing track segments.
- **Priority-ordered discrete servicing:** Draining dwell time before servicing one passenger per fixed interval.

### 3. Why a Naive Approach Is Insufficient
Constant-speed linear motion makes trains stop dead and teleport to full speed, and stops them unnecessarily at empty stations—destroying realism and artificially inflating line round-trip time. Allowing all waiting passengers to teleport onto a train in one tick removes the value of interchanges (which exist specifically to halve dwell and boarding time) and destroys capacity-vs-headway tension.

### 4. Actual Strategy Implemented
- **Segment base travel time:** $\frac{\text{EuclideanLength}}{18.0}$ seconds (`trainSpeed = 1.8 × 10.0`).
- **Velocity multiplier** over progress $p \in [0, 1]$:
  - First `25%` (if `just_departed`): $\text{min}(1,\ 0.30 + 0.70 \sin(\frac{p}{0.25} \cdot \frac{\pi}{2}))$.
  - Middle `50%`: constant `1.0`.
  - Last `25%` (only if next stop is a terminal *or* needs passenger service): symmetric $\sin(\frac{1 - p}{0.25} \cdot \frac{\pi}{2})$ ramp down to `0.30`.
- **Corner slowdown multiplier** at the departing station (using unit vectors of incoming segment $u$ and outgoing segment $v$):
  $$\text{corner} = \text{clamp}(0.7 + 0.3 \cdot (\hat{u} \cdot \hat{v}),\ 0.6,\ 1.0)$$
  (Straight line $\hat{u}\cdot\hat{v} = 1 \Rightarrow 1.0$; 90° bend $\hat{u}\cdot\hat{v} = 0 \Rightarrow 0.7$; terminal turnaround $\Rightarrow 0.7$; sharp hairpin clamped at `0.6`.)
- **Express pass-through:** Upon crossing $p \ge 1.0$, a train stops **only** if it reached a non-loop terminal *or* has service work (delivery, transfer alight, or eligible queued passenger with room). Otherwise it keeps `progress - 1.0` and cruises straight through without decelerating, stopping, or resetting dwell.
- **Ordered servicing:** While stopped, `dwell_remaining` (`0.4s` normal, `0.2s` interchange) counts down to zero **first**. Only then does `service_elapsed` accumulate; each `0.5s` (`0.25s` interchange) services **exactly one** passenger in strict order: (1) deliver matching destination (`Score++`), (2) disembark transferring rider onto platform queue, (3) board first FIFO-eligible waiting rider.

### 5. Step-by-Step Worked Example
Compare two consecutive 18-unit segments (`base = 1.0s` each) departing Station B:
- **Case A (Straight, express skip past B):** $\hat{u} \cdot \hat{v} = 1.0 \Rightarrow \text{corner} = 1.0$. Train didn't stop at B (`accel = false`) and C needs no service (`decel = false`). Multiplier stays `1.0` everywhere → traverses B→C in exactly **`1.00s`**.
- **Case B (90° turn at B, stops at B then C):** $\hat{u} \cdot \hat{v} = 0.0 \Rightarrow \text{corner} = 0.7$. At $p = 0.125$ (halfway through accel), $\sin(\frac{\pi}{4}) = 0.707$, so profile $= 0.30 + 0.70(0.707) = 0.795$. Effective multiplier $= 0.795 \times 0.7 = \mathbf{0.556}$ (progress advances $0.556\times \Delta t$ per second).
- **Case C (Dwell + servicing 2 riders at normal stop):** Arrives → dwells `0.40s` (12 ticks) → rider 1 alights at `+0.50s` (`0.90s` total) → rider 2 boards at `+0.50s` (`1.40s` total) → departs immediately with `service_elapsed = 0`. At an **interchange**, the exact same stop takes only $0.20 + 0.25 + 0.25 = \mathbf{0.70\text{s}}$ (twice as fast!).

### 6. Information Needed
Active trains, line station sequences & loop flag, station positions/kinds/interchange flags, onboard riders, platform queues, and `dt = 1/30s`.

### 7. Decision Logic
Stop condition is a boolean check on *(is non-loop terminal)* OR *(onboard match/invalid route)* OR *(space left AND eligible waiting rider)*. Servicing strictly prioritizes freeing seats (delivery, then transfer) before boarding.

### 8. Information Produced
Updated train `(segment, progress, direction, dwell, serviceElapsed)`, updated station queues, updated train passenger slices, and incremented `Score`.

### 9. Interaction with Other Mechanisms
Feeds `trainAtStation` (which **pauses overcrowding timers** whenever `dwell_remaining > 0`!) and observation train-proximity features `[29..31]`. Note a subtle edge case: overcrowding pauses *only* while `dwell_remaining > 0`, **not** during the slower subsequent `service_elapsed` loading phase!

### 10. Edge Cases & Abnormal Inputs
- **Very large `dt`:** A `for progress >= 1.0` loop steps across multiple segments if needed, and `for service_elapsed >= serviceTime` services multiple riders sequentially.
- **Line with <2 stations or removed:** Skipped safely.
- **Capacity:** Base locomotive = `6` seats; each extra carriage adds `+6` seats (`6 × carriages`).
- **Disembarked transfer rider:** Appended to the *back* of the station queue (FIFO fairness).

### 11. Complexity
- **Time:** $O(T \cdot (P_{\text{train}} + Q_{\text{station}}))$ per tick for service-work checks (`T ≤ 28` trains), plus routing lookups for eligible riders.
- **Space:** $O(1)$ auxiliary memory (filters station queue in place).

### 12. Advantages, Limitations & Assumptions
Produces believable, symmetric acceleration/deceleration and strong strategic incentive to upgrade busy transfer hubs. *Assumption:* `cornerMultiplier` is computed at the *departing* station for the entire next segment rather than only near the bend itself, which slightly exaggerates slowdown on very long legs after a sharp corner.

**Check Your Understanding:**
1. Why does servicing *deliveries and transfers* before *boarding* matter when a train arrives completely full (6/6)?
2. Why does the engine test `just_departed` before enabling acceleration easing on `p < 0.25`?
3. *Practical Scenario:* A train carries 1 passenger wanting Square, approaches a non-terminal Triangle station with 0 waiting riders, and exits along a straight line. Will it decelerate entering Triangle?

<details><summary>Scenario Hint</summary>No. Triangle is not a terminal, the onboard rider neither wants Triangle nor needs to transfer there, and the queue is empty—so deceleration at the end is disabled, the train passes straight through at full speed, and never dwells.</details>

---

## Mechanism 4 — Resource Accounting, Track Mutations & Slot Reuse

### 1. Specific Problem Solved
Every rail edit consumes or refunds scarce, indivisible tokens (lines, trains, carriages, tunnels, interchanges) while active trains keep moving along mutable station lists. Removing a station or line must never leak tokens, strand trains out of bounds, or erase onboard passengers.

### 2. Underlying CS Concepts
- **Asset conservation / double-entry intuition:** Every token spent on a segment or vehicle is tracked so removing it refunds the exact count.
- **Index remapping under array mutation:** Adjusting integer pointers (train `segment` indices) whenever elements are prepended, inserted, or deleted from a sequence.
- **Slot recycling (object pooling):** Reusing deactivated line/train array slots instead of growing arrays unboundedly and invalidating fixed-size ID spaces (like `MaxLines = 7`).

### 3. Why a Naive Approach Is Insufficient
1. Always appending new lines after deleting old ones would push line IDs past `6`, breaking the fixed 7-line RL action space and color palette.
2. Splitting a tunnel segment blindly with `canSpend(1 tunnel)` fails when inserting an island station creates *two* river crossings (`net = 2`).
3. Mutating a line slice in place with Go slice-aliasing or forgetting to shift train indices puts trains onto the wrong track segments.

### 4. Actual Strategy Implemented
- **All-or-nothing pre-validation:** Every mutation checks *all* constraints (alive, unique, token sufficiency) before changing any counter or slice.
- **Line slot reuse:** `AddLine` scans for any removed line slot before appending. `spawnOrCreateTrain` scans for any inactive train slot before appending.
- **Per-segment tunnel ledger:** Each line stores `TunnelAt[i]` mirroring `Stations[i] → Stations[i+1]`, plus `LoopTunnel` for the wrap edge.
- **Copy-on-edit insertion:** `InsertStation` allocates fresh `Stations` and `TunnelAt` slices (avoiding buffer aliasing) and shifts trains at `segment >= insertIndex` up by `+1`.
- **Disruption accounting:** `RemoveLine` records `1.0 + 0.20·dumpedPax + 0.50·activeTrains + 1.50·severedStations`; `ShortenLine` records `0.10`.
- **Safe disembarkation:** `RemoveLine` dumps riders onto the nearer segment endpoint (`progress < 0.5`). `ShortenLine` rebuilds the routing graph immediately and disembarks *only* riders whose route is now unreachable or uses another line/direction.

### 5. Worked Example — `InsertStation` Tunnel Ledger & Train Remapping
Suppose Line 0 is `[St0, St1, St2]` with `TunnelAt = [true, false]` (1 tunnel used on `0→1`), 2 spare tunnels in inventory, Train A at `segment=0, progress=0.4`, Train B at `segment=1, progress=0.2`:
- **Action:** Insert `St3` at `index = 1` (between `St0` and `St1`).
- **Tunnel math:** `origTunnel = TunnelAt[0] = true`.
  - *Subcase 1:* `St0→St3` crosses water (`true`), `St3→St1` crosses water (`true`) → `net = 2 - 1 = +1`. Spends 1 tunnel (`inventory: 2 → 1`). New `TunnelAt = [true, true, false]`.
  - *Subcase 2:* Neither crosses water → `net = 0 - 1 = -1`. **Refunds 1 tunnel** (`inventory: 2 → 3`). New `TunnelAt = [false, false, false]`.
- **Station slice:** `[St0, St3, St1, St2]`.
- **Train remapping:** Train A has `segment=0 < 1` (unchanged, stays at `0`). Train B has `segment=1 >= 1` → incremented to **`segment=2`** (still pointing to `St1 → St2`!).

### 6. Information Needed
Current resource pool, active lines & tunnel arrays, trains & passengers, water geometry, and target edit parameters.

### 7. Decision Logic
Strictly validates preconditions before applying updates atomically in one handler invocation. `AddLine` auto-spends 1 locomotive (rejects line creation if zero locomotives exist so no "dead line" can sit idle without a train).

### 8. Information Produced
Updated lines, trains, resources, disembarked queues, accumulated disruption penalty (drained on next reward calculation), and incremented `TopologyVersion`.

### 9. Interaction with Other Mechanisms
Feeds `TopologyVersion` (triggering lazy graph rebuild), `Observation` (updated line membership & inventories), `Scoring` (disruption channel), and the browser renderer (which detects recycled train IDs whose `line_id` changed to skip interpolation!).

### 10. Edge Cases & Abnormal Inputs
- **Verified bug in `ReverseLine` (triggers continuously in default training):** Flips `Stations` and `TunnelAt`, sets `segment = (n-1) - segment` and flips `direction`, **without inverting `progress` to `1.0 - progress`**, teleporting mid-segment trains. Both training scripts enable line-orientation reversal augmentation at `p = 0.5` by default on every non-terminal step, making this bug active throughout normal training.
- **Verified gap on closed loops:** `ShortenLine` rejects loops, but `ExtendLine` and `InsertStation` do not check `IsLoop`.
- **Unbound line deletion:** Removing a line with zero riders still incurs the base `1.0` disruption cost plus `0.50` per train and `1.50` per station left completely isolated (`linesServing <= 1`).
- **Train ID reuse:** When Line 0 is removed and recreated, Train 0 keeps `ID=0`—which is why the frontend interpolator specifically checks `prev.line_id !== train.line_id`!

### 11. Complexity
- **Time:** $O(N + L \cdot |line| + T \cdot P)$ for `RemoveLine` / `ShortenLine` (with rerouting per rider on shorten); $O(|line| + T)$ for `InsertStation` / `ExtendLine`.
- **Space:** $O(|line|)$ for copied slices during insertion.

### 12. Advantages, Limitations & Assumptions
Zero token leaks on legal edit sequences, compact reusable IDs, no orphaned riders. *Limitation:* `InsertStation` keeps `progress` unscaled when a train is currently halfway across the split segment (`segment == index - 1`), so the train rides slightly farther before reaching the new intermediate stop instead of mapping geometrically onto the split pair.

**Check Your Understanding:**
1. Why does `AddLine` require at least 1 spare locomotive even before the player tries to drag a locomotive token?
2. What would break in the RL system if `RemoveLine` never recycled removed line indices?
3. *Practical Scenario:* A line has 3 stations (`[0,1,2]`), 1 tunnel on segment `0→1`, 1 locomotive with 1 extra carriage, and 4 onboard riders. Two of those stations are served by no other line. What exact tokens are refunded and what disruption penalty is recorded when the line is removed?

<details><summary>Scenario Hint</summary>Refunds: 1 line, 1 tunnel, 1 locomotive, 1 carriage. Disruption penalty: `1.0 + 0.20*(4) + 0.50*(1) + 1.50*(2) = 1.0 + 0.8 + 0.5 + 3.0 = 5.3`. All 4 riders are placed onto the closer station endpoint of their segment.</details>

---

## Mechanism 5 — Overcrowding Countdown, Grace Buffer & Recovery State Machine

### 1. Specific Problem Solved
A brief rush of 7 passengers at a 6-seat station should create urgency without instantly ending the game—while sustained unaddressed congestion *must* reliably terminate the run and feed both a smooth visual alarm and a differentiable warning signal to the AI.

### 2. Underlying CS Concepts
- **Finite state machine (FSM)** with continuous timer state.
- **Hysteresis / grace buffer:** Separating the internal trigger threshold from the visible alarm start to eliminate flicker.
- **Linear recovery:** Counting back up when pressure clears so transient spikes don't accumulate unfairly forever—yet repeated spikes stay dangerous.

### 3. Why a Naive Approach Is Insufficient
Instant death at `queue > 6` makes the game unplayable. Resetting the timer immediately back to full the instant `queue == 6` lets a station hover forever at 6↔7 riders without ever dying (*exploit*).

### 4. Actual Strategy Implemented
- **Capacity:** `6` standard, `18` interchange.
- **Failure timer:** `overcrowdingFailureSeconds = 45.0 + 2.0 = 47.0` (`2.0s` hidden grace + `45.0s` visual countdown).
- **Inactive sentinel:** `-1.0`.
- **Update per tick (`dt = 1/30s`):**
  - If `queue > capacity`: if timer `< 0`, initialize to `47.0s`. Else if **no train is currently dwelling** at this station (`dwell_remaining > 0`), subtract `dt`. If timer `<= 0`, set `Alive = false` and stop checking immediately.
  - Else (`queue <= capacity`): if timer `>= 0`, **add `dt`**. Once timer `>= 47.0`, reset back to `-1.0`.
- **Visual/RL progress mapping:** $\text{progress} = \text{clamp}\left(1 - \frac{\text{timer} - 2.0}{45.0},\ 0,\ 1\right)$.

### 5. Worked Example — Tick-by-Tick Timeline
Station capacity = `6`.
| Time | Queue | Dwelling Train? | Timer (`s`) | Visible Progress | State |
|---:|---:|---|---:|---:|---|
| `0.0s` | 6 | No | `-1.0` | `0.00` | Normal |
| `0.03s` | 7 | No | `47.00` | `0.00` | Enters Grace |
| `2.03s` | 7 | No | `45.00` | `0.00` | Grace ends; ring starts |
| `24.53s` | 8 | No | `22.50` | `0.50` | Halfway to failure |
| `24.53–24.93s` | 8 | **Yes (`dwell=0.4s`)** | `22.50` | `0.50` | **Paused** |
| `25.43s` | 6 | No | `22.53` | `0.499` | Recovering (`+dt`) |
| `47.93s` | 5 | No | `-1.0` | `0.00` | Reset to Normal |

### 6. Information Needed
Every alive station's queue length, capacity, current timer, `dt`, and whether any active train currently has `dwell_remaining > 0` at that station.

### 7. Decision Logic
Strictly threshold-based (`>` vs `<=` capacity). Note that **two separate RL node features** encode overcrowding slightly differently: feature `[22]` uses `OvercrowdingProgress` (respecting the 2s grace), while feature `[27]` uses `1 - timer / 47.0` (nonzero immediately during grace!).

### 8. Information Produced
Updated per-station timer and `Alive` boolean.

### 9. Interaction with Other Mechanisms
Feeds `GameOver` state, browser radial progress ring (turns red above `70%` progress), RL emergency early-break (`overcrowd_progress > 0`), and `StationCrowdPenalty` exponential term `exp(progress)`.

### 10. Edge Cases & Abnormal Inputs
- **Exact boundary `queue == capacity`:** Counts as *not* overflowing (starts recovery).
- **Multiple stations failing simultaneously:** First station in slice order reaching `<= 0` ends the game immediately.
- **Reward freeze active:** Physics step returns early before calling overcrowding checks, so timers freeze fairly while choosing weekly cards.

### 11. Complexity
$O(N \cdot T)$ per tick (checks active trains per overflowing station); $O(1)$ space.

### 12. Advantages, Limitations & Assumptions
Prevents flicker and `6↔7` exploits cleanly. *Subtle quirk:* Overcrowding pauses during `dwell_remaining > 0` only, so during slow multi-passenger boarding after dwell finishes, the timer resumes ticking down until enough riders board to drop the queue to `<= capacity`.

**Check Your Understanding:**
1. Why is linear recovery (`+dt`) better than instant reset to `-1` when a queue drops from 7 to 6?
2. What is the exact difference between RL node feature `[22]` and `[27]` during the first 1.5 seconds of overflow?
3. *Practical Scenario:* A station holds 6 riders, timer sits at `1.0s` left, and a train starts dwelling (`0.4s`) with 10 riders waiting. What happens `0.3s` later? `0.6s` later (if riders haven't boarded yet)?

<details><summary>Scenario Hint</summary>At `+0.3s`, dwell is still active, so the timer stays paused at `1.0s`. At `+0.6s`, dwell ended at `0.4s`, so `0.2s` has subtracted leaving `0.8s` (first rider boards at `0.4 + 0.5 = 0.9s`, cutting it very close!).</details>

---

## Mechanism 6 — Parallel-Offset Octilinear Layout & Train Interpolation

### 1. Specific Problem Solved
Raw straight lines between stations overlap completely whenever two metro lines share a corridor, and discrete 30 Hz (or slower) network updates make moving trains appear jerky on 60–144 Hz screens.

### 2. Underlying CS Concepts
- **Unit perpendicular normal vector:** Rotating `(dx, dy)` by 90° to `(-dy/len, dx/len)` to shift parallel tracks side by side.
- **Octilinear routing:** Constraining edges to 0°, 45°, and 90° angles with quadratic Bézier rounded bends (*fillets*).
- **Cumulative arc-length parameterization:** Walking a multi-segment polyline evenly by physical pixel length rather than segment index.
- **Linear interpolation (*lerp*) with discontinuity guards:** Blending between consecutive snapshots while resetting on jumps.

### 3. Why a Naive Approach Is Insufficient
Drawing straight overlapping lines hides shared tracks and places trains on top of each other. Lerping naively across all snapshots causes trains to zip backward across the map when they bounce at a terminal or reuse a deactivated train slot on a different line.

### 4. Actual Strategy Implemented
- **Shared-edge offset:** Build a canonical key `"min(a,b)-max(a,b)" → [lineIDs]`. Sort sharing lines by ID. Shift each line perpendicular to the segment by `(index - (count - 1) / 2) × 8.0` pixels.
- **Octilinear elbow:** If `|dx| < 4`, `|dy| < 4`, or `||dx| - |dy|| < 4` pixels, draw a straight segment. Otherwise insert one elbow corner so the track takes a 45° diagonal leg of length `min(|dx|, |dy|)` followed by a horizontal or vertical leg, rounded with a quadratic curve (`filletRadius = 14px`, capped at half each leg's length).
- **Consistent train positioning:** Trains walk the **exact same offset + octilinear polyline** using `targetDist = effectiveProgress × totalPolylineLength`, ensuring locomotives never float off the painted track. Backward motion (`direction = -1`) maps `effectiveProgress = 1.0 - rawProgress` between `stations[seg-1]` and `stations[seg]`.
- **Interpolation guard:** Blend `prev.progress + (curr.progress - prev.progress) * alpha` (`alpha ∈ [0, 1]`), **aborting** lerp whenever: no previous frame, `line_id` changed (catches recycled train slots!), `segment` changed, `direction` flipped, or `|progress jump| > 0.5`.

### 5. Worked Example — Parallel Offset & Octilinear Bend
Two lines (`ID 0` and `ID 2`) share `(100, 100) → (200, 140)`:
- Sorted sharing lines: `[0, 2]` (`count = 2`).
  - Line 0 (`index = 0`): shift $= (0 - 0.5) \times 8 = -4\text{ px}$.
  - Line 2 (`index = 1`): shift $= (1 - 0.5) \times 8 = +4\text{ px}$.
- Octilinear elbow for unshifted segment: `dx = 100`, `dy = 40`. Since `dx > dy`, diagonal leg moves `40px` right and `40px` down to elbow **`(140, 140)`**, then horizontal leg runs `60px` to `(200, 140)`.
- Total unshifted polyline length = $\sqrt{40^2+40^2} + 60 = 56.57 + 60 = 116.57\text{ px}$.
- A train moving forward at `progress = 0.6` targets `0.6 × 116.57 = 69.94 px`: passes the entire diagonal (`56.57 px`) and continues `13.37 px` along the horizontal leg → drawn at **`(153.37, 140)`** facing angle `0°`!

### 6. Information Needed
Lines, stations, trains, viewport transform, previous/current snapshots and timestamps (`performance.now()`).

### 7. Decision Logic
Deterministic geometry + frame-time ratio `alpha = clamp((now - currentAt) / (currentAt - previousAt), 0, 1)`.

### 8. Information Produced
Canvas pixels for tracks, bridge markers, end-caps, locomotives, and trailing carriages (`26 px` spacing behind locomotive along its heading angle).

### 9. Interaction with Other Mechanisms
Completely read-only on the client side; shares exact shared-edge offset math with the browser's `DragHandler` so click/drag hit-testing aligns with painted tracks.

### 10. Edge Cases & Abnormal Inputs
- **Trailing carriages on bends:** Carriages are placed at `head - c * 26 * unitHeading` rather than walking backward along the track curve—so around sharp elbows, trailing carriages briefly swing straight off the corner!
- **Loop wrap segment:** Drawn in rendering, **omitted** in drag-handler segment hit-testing.
- **Bridge markers:** Positioned by intersecting the straight segment against river centerlines only (polygons are not checked for markers).

### 11. Complexity
- **Time:** $O(S + T)$ per animation frame (`S` total track segments, `T` active trains).
- **Space:** $O(T)$ interpolation history maps + $O(S)$ shared-edge map rebuilt per frame.

### 12. Advantages, Limitations & Assumptions
Iconic, crisp subway-map aesthetic with zero server load. *Assumptions:* Assumes snapshots arrive relatively regularly; under sudden browser tab backgrounding, `alpha` clamps cleanly at `1.0`.

**Check Your Understanding:**
1. Why must the shared-edge key sort `(stA, stB)` canonically as `min-max`?
2. Why does the interpolator discard history when `prev.line_id !== curr.line_id` for the same train ID?
3. *Practical Scenario:* Three lines (`0, 1, 4`) share one vertical track going straight down. What perpendicular pixel shifts do Lines `0`, `1`, and `4` receive?

<details><summary>Scenario Hint</summary>Sorted `[0, 1, 4]` gives indices `0, 1, 2`. Multipliers are `-1, 0, +1`, so shifts are **`-8 px`, `0 px`, and `+8 px`** (centered cleanly on the corridor).</details>

---

## Mechanism 7 — Combinatorial 4,087-Action Space, Legality Masking & Hierarchical Factorization

### 1. Specific Problem Solved
A neural network needs a fixed-size discrete output indexing every legal city edit across up to 30 stations and 7 lines, without wasting learning updates on illegal moves or letting huge edit categories drown out tiny critical ones.

### 2. Underlying CS Concepts
- **Mixed-radix / triangular array packing:** Mapping multi-parameter structs `(line, station, end)` into contiguous flat integer IDs.
- **Logit masking:** Setting forbidden logits to $-\infty$ (practically `-1e9` or `-1e4` in 16-bit floats) before softmax.
- **Chain rule of probability:** Factorizing $\log P(a) = \log P(\text{type } t) + \log P(a \mid \text{type } t)$.

### 3. Why a Naive Approach Is Insufficient
1. Allowing illegal actions forces RL to waste millions of samples discovering game rules (like river-tunnel budgets).
2. A **flat** softmax over 4,087 outputs gives `InsertStation` (3,150 slots = **77.1%**) over 3,000× more untrained initial mass than `NoOp` (1 slot = 0.02%) and 450× more than `AddTrain` (7 slots = 0.17%), starving essential fleet/idle actions and inflating policy-gradient variance.

### 4. Actual Strategy Implemented
Fixed 4,087-slot layout across **12 semantic slices**:
`NoOp [0]`, `AddLine [1..435]` (upper triangle $30 \times 29 / 2 = 435$), `ExtendLine [436..855]` ($7 \times 30 \times 2 = 420$), `InsertStation [856..4005]` ($7 \times 30 \times 15 = 3150$), `AddTrain [4006..4012]` (7), `AddCarriage [4013..4019]` (7, indexed by `lineID`), `UpgradeInterchange [4020..4049]` (30), `ChooseReward [4050..4051]` (2), `CloseLoop [4052..4058]` (7), `OpenLoop [4059..4065]` (7), `RemoveLine [4066..4072]` (7), `ShortenLine [4073..4086]` (14).

At every step, the engine fills a 4,087-boolean legality mask enforcing alive/dead, resource pools, multi-tunnel net costs, duplicate direct-link prevention on `AddLine`, 3-station minimum on `CloseLoop`, 900-tick loop toggle cooldown, and reward-freeze exclusivity (only `4050`/`4051` enabled). In the model, a **type head** picks masked log-probabilities over the 12 categories, and each category's conditional parameter head computes masked log-probabilities strictly *within* its slice, summing them back into a joint 4,087 log-probability vector.

### 5. Worked Example — Encoding/Decoding & Flat vs. Hierarchical Probability
**Decode `action_id = 499`:**
- Lies in `ExtendLine [436..855]`. Offset `idx = 499 - 436 = 63`.
- `fromFront = (63 % 2 == 0)` → **`false`** (back end).
- `rem = 63 // 2 = 31`.
- `stationID = 31 % 30` → **`1`**.
- `lineID = 31 // 30` → **`1`**.
- Meaning: **Extend Line 1's back endpoint to Station 1.**

**Contrast flat vs. hierarchical on an untrained model** (assuming all logits start near `0`, with 1 `NoOp`, 7 `AddTrain`, 100 legal `InsertStation`):
- *Flat softmax:* $P(\text{Insert}) = \frac{100}{108} = \mathbf{92.6\%}$, $P(\text{AddTrain}) = \frac{7}{108} = 6.5\%$, $P(\text{NoOp}) = \frac{1}{108} = \mathbf{0.9\%}$.
- *Hierarchical (3 valid types):* Each valid type starts at **`33.3%`**—so `NoOp`, `AddTrain`, and `InsertStation` compete equally at the intent stage regardless of how many parameter combinations exist!

### 6. Information Needed
Full simulator state (for mask), `action_id` (for decoding), and model latent embeddings + mask (for hierarchical logits).

### 7. Decision Logic
In deterministic evaluation mode, the model performs **two-stage hierarchical argmax**: first select the highest-probability *valid action type*, then select the highest-probability *valid action inside that type's slice*. Legacy checkpoints automatically mask out `RemoveLine` and `ShortenLine` (`4066..4086`) to stop untrained deletion loops.

### 8. Information Produced
Typed action struct (Go), 4,087 boolean mask (Go→Python), and masked joint log-probabilities over 4,087 actions (Python).

### 9. Interaction with Other Mechanisms
Decouples PPO loss calculation (which simply indexes `newlogprob` on the flat 4,087 vector!) from hierarchical decoding. Pairs directly with `probing.py` diagnostics checking $\sum P(a \in \text{slice}_t) = P(\text{type}_t)$.

### 10. Edge Cases & Abnormal Inputs
- **All-zero mask fallback:** Python guarantees `mask[0] = true` if a mask ever arrives empty.
- **FP16 overflow:** Mask value drops from `-1e9` to `-1e4` under 16-bit mixed precision so it doesn't overflow to `-Inf`/`NaN`.
- **Missing loop mask:** `ExtendLine` and `InsertStation` do not check `!line.IsLoop`.
- **Missing `RepositionTrain` / `RemoveCarriage`:** Present in server, omitted from RL action space.

### 11. Complexity
- **Time:** Mask generation checks up to 435 `AddLine` pairs + 420 `ExtendLine` + 3,150 `InsertStation` pairs (each testing water crossings) per macro-step.
- **Space:** `4,087` bytes per environment mask.

### 12. Advantages, Limitations & Assumptions
Eliminates illegal moves and parameter-count bias while remaining compatible with standard flat PPO buffers. *Limitation:* Hardcoded `MaxStations = 30` and `15` insertable segment slots truncate stations/segments beyond those caps.

**Check Your Understanding:**
1. Why is `AddCarriage` indexed by `lineID` (7 slots) instead of `trainID` (28 slots)?
2. Why does the model use `-1e4` instead of `-1e9` when running under `float16` mixed precision?
3. *Practical Scenario:* Suppose `AddLine` had `10` legal options, `NoOp` was legal, and a pending weekly reward just fired. Which action slots are `true` in the 4,087 mask, and what is `type_valid` count?

<details><summary>Scenario Hint</summary>Only slots `4050` and `4051` (ChooseReward card 0 and card 1) are `true`; all other 4,085 slots—including `NoOp` and `AddLine`—are `false`. Only 1 type (Type 7: ChooseReward) is valid.</details>

---

## Mechanism 8 — Multi-Channel Time-Normalized Reward & PBRS

### 1. Specific Problem Solved
Delivering passengers happens sparsely and long after tracks were drawn, making credit assignment noisy. Meanwhile, macro-steps vary in duration (e.g., `0.3s` if a station spawns early vs. `1.0s` normally), so unscaled per-step penalties distort rewards wildly.

### 2. Underlying CS Concepts
- **Dense vs. sparse rewards:** Adding intermediate operational signals without breaking the true objective.
- **Time-rate normalization:** Multiplying continuous penalty/bonus rates by elapsed $\Delta t$.
- **Potential-Based Reward Shaping (Ng, Harada & Russell, 1999):** $F = \gamma \Phi(s') - \Phi(s)$ leaves the optimal policy invariant via telescoping sums.

### 3. Why a Naive Approach Is Insufficient
1. Pure `delivery` reward leaves untrained agents wandering blindly for thousands of steps.
2. Applying a full penalty on a `0.03s` interrupted step charges 30× too much per second compared to a `1.0s` step.
3. Giving raw state desirability $\Phi(s)$ directly encourages "reward farming" without moving passengers.

### 4. Actual Strategy Implemented
- **8 Go channels** (per sub-step of elapsed duration $\Delta t$):
  - *Event terms (unscaled):* `Delivery (+1/rider)`, `GameOver (-200)`, `LoopReversal (-0.50)`, `Disruption (-(1 + 0.2·pax + 0.5·trains + 1.5·severed))`.
  - *Continuous rate terms ($\times \Delta t$):* `CrowdPenalty = -0.30 · Σ(overflowRatio² + exp(progress))`, `Connectivity = +2.0 · (reachableKindPairs / 45)`, `Redundancy = -0.05 · Σ(max(0, lines-2))` (non-interchange only), `TrackEfficiency = -0.01 · (totalTrackLen / 100)`.
- **Python wrapper layers** (across up to 4 sub-steps):
  - `survival = +0.01` per non-terminal sub-step.
  - Overlapping `sub_py_crowd`: `-0.3 · overcrowd_progress` and `-0.1 · (queue/6 - 0.8)` if `> 0.8` *(note: double-counts crowd pressure and hardcodes cap 6!)*.
  - Optional **PBRS** once per macro-step: $\Phi(s) = -(0.2 Q_{\text{stress}} + 1.0 O_{\text{stress}} + 0.5 U_{\text{unconn}} + 0.3 H_{\text{headway}})$, where $Q_{\text{stress}} = \sum (q/\text{cap})^2$, $O_{\text{stress}} = \sum \text{progress}^2$, $H_{\text{headway}} = \sum_{\text{segs}>4} (\text{segs}-4)^2$. Terminal state forces $\Phi(s') = 0$.

### 5. Worked Example — Numeric PBRS + Step Reward Calculation
Single `1.0s` step on a 3-station city (Circle, Triangle, Square; all connected via 1 line of length `40`, 2 segments, 0 overcrowding), $\gamma = 0.995$:
- **Before (`s`):** Station queues are `[4, 3, 2]` (caps `6`). Unconnected = `0`, Headway = `0`, Overcrowd = `0`.
  $Q_{\text{stress}} = (4/6)^2 + (3/6)^2 + (2/6)^2 = 0.444 + 0.250 + 0.111 = 0.806$.
  $\Phi(s) = -(0.2 \times 0.806) = \mathbf{-0.161}$.
- **Step (`1.0s`):** 1 passenger delivered (`+1.0`), 3 reachable kind pairs out of 45 (`+2.0 × 3/45 = +0.133`), track length `40` (`-0.01 × 0.4 = -0.004`), survival (`+0.01`), crowd (`0`), redundancy (`0`). Subtotal = **`+1.139`**.
- **After (`s'`):** Queues drop to `[3, 3, 2]`: $Q_{\text{stress}} = 0.250 + 0.250 + 0.111 = 0.611 \Rightarrow \Phi(s') = \mathbf{-0.122}$.
- **PBRS term:** $F = 0.995(-0.122) - (-0.161) = -0.121 + 0.161 = \mathbf{+0.040}$.
- **Total shaped reward:** $1.139 + 0.040 = \mathbf{+1.179}$ (agent immediately rewarded for draining queue!).

### 6. Information Needed
Delivered delta, elapsed `SimulationSeconds`, alive stations/queues/interchanges, graph reachability, track lengths, disruption/loop accumulators, and `obs` for PBRS.

### 7. Decision Logic
Pure arithmetic aggregation over modular weights (configurable at runtime via C API for ablation experiments).

### 8. Information Produced
Scalar shaped step reward + 9- or 10-key episode breakdown dictionary (logged to TensorBoard).

### 9. Interaction with Other Mechanisms
Feeds PPO advantage computation and counterfactual arbiter candidate evaluation.

### 10. Edge Cases & Abnormal Inputs
- **Terminal state:** $\Phi(s_{\text{terminal}}) = 0$, preventing large negative potential from canceling out the `-200` game-over signal.
- **Unconnected new station:** Adding a station spikes `U_unconn` by `+1`, giving immediate `-0.5` PBRS pressure until connected.
- **PBRS blind spot:** Counts line segments from `edge_attrs` (omitting loop wrap edges) and ignores how many trains run on that line (so a 6-segment line with 4 trains is still penalized identically to one with 1 train!).

### 11. Complexity
$O(N^2 + E)$ per step (BFS reachability for up to 10 station-kind representatives; trivial for $N \le 30$).

### 12. Advantages, Limitations & Assumptions
Time normalization fixes variable macro-step scaling; PBRS speeds up early credit assignment. *Limitation:* Because the Python layer adds an extra non-PBRS `sub_py_crowd` term using hardcoded capacity `6`, an interchange holding `10/18` riders gets penalized unfairly by Python even though Go considers it safe!

**Check Your Understanding:**
1. Why is `Delivery` *not* multiplied by `durationScale`, while `CrowdPenalty` *is*?
2. Why does PBRS force $\Phi(s') = 0$ on game-over?
3. *Practical Scenario:* A line has 6 segments and 1 train. If a player extends it to 7 segments (without changing queues), how much does the PBRS potential $\Phi$ change?

<details><summary>Scenario Hint</summary>`headway_stress` rises from $(6-4)^2 = 4$ to $(7-4)^2 = 9$ (increase of `+5`). Multiplied by `-0.3`, $\Phi$ drops by **`-1.5`**, delivering an immediate shaping penalty against stretching an already long line.</details>

---

## Mechanism 9 — GATv2 Message Passing, DiffPool & Spatial Cross-Attention

### 1. Specific Problem Solved
Convert a variable-size, arbitrarily wired transit graph into permutation-invariant representations for (a) whole-city decisions (value, action type, fleet dispatch) and (b) pairwise spatial targeting (which two stations to link, which endpoint to extend).

### 2. Underlying CS Concepts
- **Dynamic graph attention (GATv2):** Computing edge attention weights *after* applying a nonlinearity to concatenated `[sender || receiver || edge]`—so ranking of neighbors depends dynamically on the receiving station.
- **Differentiable pooling (DiffPool):** Soft-clustering $N$ nodes into $K=4$ learned super-nodes so graph summaries always have fixed size.
- **Scaled dot-product cross-attention + geometric bias:** Matching query vectors against key vectors with distance-aware logit offsets.
- **Gated recurrence (LSTM):** Carrying temporal trends across consecutive macro-steps.

### 3. Why a Naive Approach Is Insufficient
A plain Multi-Layer Perceptron (MLP) breaks whenever station indices are reordered. Older static graph attention (GATv1) applies the linear score *before* mixing query and key, restricting every node to rank neighbors in roughly the same global order. Mean/max pooling alone discards regional cluster structure (e.g., "north bank is calm, south bank is exploding").

### 4. Actual Strategy Implemented
1. **3× GATv2 layers** (4 heads, hidden width $H$, residual skip `x3 = x3 + x2`). Each layer broadcasts global context onto nodes, projects nodes/edges, computes dynamic attention logits normalized per destination node via numerically stable softmax, aggregates multi-head messages, updates **both** node embeddings *and* edge embeddings, and updates the global context vector. (A legacy 3-layer simpler GNN trunk remains inside the model for loading older checkpoints.)
2. **DiffPool:** A small MLP assigns each active station (masking padded slots) to 4 soft clusters via softmax over the node axis; multiplying cluster weights by node embeddings yields a `[4, H]` regional summary flattened and concatenated with global context → `[5H]`.
3. **1-layer LSTM** maps `[5H]` → `[5H]` preserving hidden/cell memory across time.
4. **Cross-Attention Scorers:** Both `AddLine` (stations vs. stations, symmetrized across `(u, v)`) and `ExtendLine` (14 line-end queries vs. 30 candidate stations) compute 4-head attention shifted by a learned geometric bias MLP fed `[dist, |dx|, |dy|, dist²]`—initialized explicitly to prefer shorter links!

### 5. Step-by-Step Mini Intuition Trace (1 Attention Head, 3 Nodes)
Station `B` (overcrowding!) has two incoming edges: from `A` (empty, close, Line 0) and from `C` (full of riders wanting B's shape, Line 1).
- Edge `A→B` produces raw attention score `0.2`; edge `C→B` produces `2.2`.
- Stable softmax subtracts max (`2.2`): $\exp(0.2-2.2) = 0.135$, $\exp(0) = 1.0$. Sum $= 1.135$.
- Attention weights: $\alpha_{A\to B} = 0.12$, $\alpha_{C\to B} = \mathbf{0.88}$.
- Station `B` absorbs 88% of its incoming update from the urgent `C` corridor and only 12% from quiet `A`—and simultaneously updates both edges' embeddings for Layer 2!

### 6. Information Needed
`nodes [B,30,32]`, `edges [B,2,200]`, `edge_attrs [B,200,10]`, `globals [B,23]`, `num_nodes`, `num_edges`, `lstm_state`, `action_mask`.

### 7. Decision Logic
Pure differentiable neural forward pass (plus two explicit structural priors: geometric-distance initialization in the cross-attention bias MLP, and a hardcoded `-0.75 * max(0, linesServing - 2)` logit penalty for non-interchange stations).

### 8. Information Produced
Joint masked log-probabilities `[B, 4087]`, scalar critic value `[B, 1]`, and next LSTM state `(hx, cx)`.

### 9. Interaction with Other Mechanisms
Pairs with `_extract_line_representations` (pools node embeddings + 8 line stats for `AddTrain`/`AddCarriage`/`RemoveLine`/`ShortenLine`), symmetric card MLP (evaluates `ChooseReward` card 0 and card 1 identically so slot order doesn't bias choices), and PPO/BC trainers.

### 10. Edge Cases & Abnormal Inputs
- **Zero edges (`E = 0` at start of game):** Short-circuits message passing safely, returning projected node features and updated global mean pool.
- **Padded station rows:** Masked out of DiffPool softmax so dummy zero rows never dilute cluster summaries.
- **Sequence vs. single-step shapes:** Automatically flattens `[B, T, ...]` for GNN layers, then restores `[B, T, ...]` before running the LSTM over time.
- **Legacy checkpoint loading:** Mutates state dict on the fly (zero-padding widened inputs, cloning missing head weights, switching trunk flag to legacy GCN).

### 11. Complexity
- **Time:** GNN layers $O(E \cdot H + N \cdot H^2)$; cross-attention $O(N^2 \cdot H)$ (`N=30`, very small).
- **Space:** Model size varies sharply by hidden width (`hidden_dim=256` checkpoint is ~93 MB; `hidden_dim=32` is ~4.6 MB).

### 12. Advantages, Limitations & Assumptions
Handles arbitrary station counts, permutation symmetry, directional congestion, and spatial geometry in one model. *Limitation:* Because closed-loop wrap edges are omitted from exported `edges`, the GNN sees a closed loop as an open chain missing its last link! Also, hardcoded `-0.75` redundancy attenuation and initial geometric biases mix hand-crafted priors into learned weights.

**Check Your Understanding:**
1. Why is softmax normalized per *destination node* in GATv2 instead of across all edges in the entire graph?
2. Why does the `AddLine` scorer average `S + S^T` before pulling the upper triangle?
3. *Practical Scenario:* At tick 0 (zero lines drawn, `num_edges = 0`), can the network still rank candidate `AddLine` pairs intelligently? How?

<details><summary>Scenario Hint</summary>Yes! The zero-edge short-circuit passes projected node features (positions, shapes, starter demand) and global context through DiffPool and the LSTM; then the `AddLine` cross-attention scorer uses both those station embeddings and explicit pairwise `[dist, |dx|, |dy|, dist²]` geometry to score every `(u, v)` pair.</details>

---

## Mechanism 10 — Sequence-Chunked PPO, Hybrid Override Stack & Counterfactual Lookahead

### 1. Specific Problem Solved
Turn noisy, delayed transit trajectories into stable policy improvements (PPO), bridge remaining policy weaknesses during live play (hybrid override stack), and verify risky structural edits before committing them (counterfactual lookahead).

### 2. Underlying CS Concepts
- **Generalized Advantage Estimation (GAE):** Exponentially weighted blend of temporal-difference (TD) errors balancing bias and variance.
- **Proximal Policy Optimization (PPO):** Clipping probability ratios inside $[1-\epsilon, 1+\epsilon]$ to prevent destructive updates.
- **Contiguous sequence minibatching:** Preserving recurrent state continuity when shuffling training batches.
- **Risk-constrained counterfactual rollouts:** Comparing cloned futures against a `KEEP` baseline with hurdle/cooldown/churn penalties.

### 3. Why a Naive Approach Is Insufficient
Shuffling individual transitions destroys LSTM memory continuity. Unclipped policy gradients overshoot and collapse into passive `NoOp` idling. Deleting busy lines during temporary congestion triggers cascading overcrowding deaths.

### 4. Actual Strategy Implemented
- **PPO + GAE:** Computes backward TD residuals $\delta_t = r_t + \gamma V(s_{t+1})(1 - d_{t+1}) - V(s_t)$ with $\gamma = 0.995, \lambda = 0.95$. Slices rollout `[T, B]` into contiguous `seq_len = 16` chunks carrying each chunk's stored initial `(hx, cx)`. Updates with `clip = 0.2`, clipped value loss, annealed entropy bonus (`0.05 → 0`), gradient norm clip `0.5`, and early stop on `approx_kl > 0.015`.
- **Live Hybrid Override Stack** (live browser agent, every 120 ticks):
  - Reward card open → fixed priority (`Line > Train > Interchange > Carriage > Tunnel`).
  - Otherwise runs stochastic neural pass, then applies: (0) block `AddTrain` if it spends the last locomotive needed for a waiting line; (1) emergency interchange (`score ≥ 50`); (2) rescue unconnected station via extend/insert/add line; (3) proactive `AddLine` if spare line+train exist and line is idle/long/high-value; (4) surplus train dispatch; (5) surplus carriage dispatch; (6) loop closing (`≥3` segs).
- **Counterfactual Arbiter** (evaluation/experiment scripts only): For high-impact edits (`RemoveLine`, `ShortenLine`, `AddLine`, busy hub `ExtendLine`), clones the simulator for up to `6` candidates (always including `KEEP`), rolls forward across **4 horizons** (`4s, 16s, 32s, 48s`, weights `0.15, 0.25, 0.30, 0.30`), applies a `-250` dominating game-over risk penalty if *any* horizon dies, subtracts tier hurdle + age-decaying cooldown + recent-edit churn penalties, and prefers lower-disruption actions within tie margin `0.35`.

### 5. Worked Examples — Manual GAE, PPO Clip & Arbiter Trace

**A. 3-Step Backward GAE Trace** ($\gamma = 0.99, \lambda = 0.95$, non-terminal `dones=0`, `V(next) = 10`):
- Given `r = [1, 2, 0]`, `V = [5, 6, 8]`.
- `t = 2`: $\delta_2 = 0 + 0.99(10) - 8 = 1.90 \Rightarrow A_2 = \mathbf{1.90}$.
- `t = 1`: $\delta_1 = 2 + 0.99(8) - 6 = 3.92 \Rightarrow A_1 = 3.92 + (0.99 \times 0.95)(1.90) = 3.92 + 1.787 = \mathbf{5.71}$.
- `t = 0`: $\delta_0 = 1 + 0.99(6) - 5 = 1.94 \Rightarrow A_0 = 1.94 + (0.9405)(5.71) = 1.94 + 5.37 = \mathbf{7.31}$.
- Returns `R = A + V = [12.31, 11.71, 9.90]`.

**B. PPO Ratio Clipping Check** ($\epsilon = 0.2$, so clip range is `[0.8, 1.2]`):
- Good action (`A = +2.0`) whose probability jumped from `0.20` to `0.30`: ratio $r = 1.50$. Unclipped $= 1.50 \times 2 = 3.0$; clipped $= 1.20 \times 2 = \mathbf{2.4}$ (`min` picks `2.4`, flattening the gradient so it stops pushing further!).
- Bad action (`A = -2.0`) whose probability jumped from `0.20` to `0.30`: ratio $r = 1.50$. Unclipped $= -3.0$; clipped $= -2.4$ (`min` picks **`-3.0`**—allowing full downward penalty!).

**C. Counterfactual Arbiter Comparison** (no emergency, `recent_edits = 1`, `tie_epsilon = 0.35`):
- `KEEP` baseline aggregate utility: `+4.0`.
- `RemoveLine 0` (`age = 60s > 45s`, so cooldown = `0`): utility `+5.3` → $\Delta u = +1.3$. Minus hurdle `1.0` → net score **`+0.30`**.
- `AddTrain 0`: utility `+4.25` → $\Delta u = +0.25$. Minus hurdle `0.05` + dispatch bonus `0.15` → net score **`+0.35`**.
- **Decision:** `AddTrain 0` wins outright (and even if `RemoveLine 0` scored `+0.55`, the `0.35` tie margin would *still* pick cheaper `AddTrain 0`!).

### 6. Information Needed
Rollout buffers + initial LSTM states (PPO); HTTP obs JSON + globals (Live Hybrid Agent); deep-cloned simulator + portfolio + churn history (Arbiter).

### 7. Decision Logic
PPO maximizes clipped surrogate + value MSE + entropy. Hybrid agent applies deterministic priority overrides. Arbiter enforces `net_score > 0` else `KEEP`.

### 8. Information Produced
Updated neural weights & TensorBoard scalars (PPO); single `action_id` per 120 ticks (Live Agent); `InterventionResult` with candidate deltas and regret (Arbiter).

### 9. Interaction with Other Mechanisms
Connects the entire RL stack end-to-end: GNN+LSTM produces logits/values, Go engine supplies exact transitions/masks/clones, and Curriculum Manager expands the active map pool.

### 10. Edge Cases & Abnormal Inputs
- **Verified bugs across these modules:** (1) `train.py`/`train_local.py` pass monotone `best_avg_score` into curriculum checks; (2) `train.py` default `--curriculum=True` overrides `--maps`/`--map-mode`; (3) `agent.py` ignores rare shapes `7..11` in override checks; (4) `intervention.py` reads wrong obs indices (`0:5`, `28`, `globals[8]`) inside line-health diagnostics; (5) `mcts.py` evaluates only 1 decision depth using flat argmax instead of hierarchical argmax and passes `duration=4.0` to a 4-substep env (up to `16s` lookahead!).
- **KL spike:** Early-stops remaining epochs cleanly.
- **Interrupted local run:** Writes emergency checkpoint and final weights inside cleanup handlers.

### 11. Complexity
- **PPO:** $O(\text{epochs} \cdot T \cdot B \cdot \text{modelForward})$.
- **Arbiter:** Evaluates `K ≤ 6` candidates × up to `48s` simulated forward (`1,440` ticks each) on every *high-impact* proposal (`0` overhead on normal steps).

### 12. Advantages, Limitations & Assumptions
Combines stable on-policy learning with practical safety guards and counterfactual verification. *Assumption:* Sequence chunking assumes `T` is divisible by `seq_len = 16` and `b_size` is divisible by `num_minibatches`.

**Check Your Understanding:**
1. Why does PPO take the *minimum* of unclipped and clipped surrogate objectives (instead of always clipping the ratio)?
2. Why does the Live Hybrid Agent block `AddTrain` when `unused_trains <= unused_lines` and `unused_lines > 0`?
3. *Practical Scenario:* In the arbiter example above, suppose `KEEP` had `has_game_over = false` (`+4.0`) and `RemoveLine 0` caused a game over at horizon `48s` (even though it delivered extra riders at `4s` and `16s`). How does the arbiter treat `RemoveLine 0`?

<details><summary>Scenario Hint</summary>Because any terminal failure triggers the dominating game-over risk constraint (`-250` on the failing horizon plus another `-250` subtracted from aggregate utility), `RemoveLine 0` scores far below `KEEP` and is decisively rejected despite short-term delivery gains.</details>

---

## Congratulations — Phase 5 Complete

If you can work through the scenario checks above without opening the repository, you now understand not just *what* `mini-metro` does and *how* it is organized, but **how every major algorithm, physics law, contract, neural layer, and training safeguard works from first principles**—including the exact places where the current implementation has real bugs or simplifying assumptions.
