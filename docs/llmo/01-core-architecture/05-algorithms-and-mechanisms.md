# Phase 5: Internal Mechanisms, Algorithms & Engineering Foundations

> **Core Architecture** (5/10) · [Home](../README.md) · ← [Execution Flows](04-execution-flows.md) · [Data & Consistency](06-data-and-consistency.md) →

## Current implementation reference

The current mechanism guides cover per-worker scope checks, connector approval binding, typed decisions, retrieval and image handle hydration. The original chapter describes the core scheduling and context algorithms. [Checkpoint and reading order](../README.md).


## Real files and current foundation reference

F05 adds versioned binary files, workspace-bound handles, upload/download APIs, immutable revisions, expiry and revocation. The compiled file.create, file.read and file.write workers pass handles between tasks and runs. See [01-foundations-phase-f.md](../02-enterprise-platform/01-foundations-phase-f.md) for the full current contracts, call traces, limits and verification evidence. Earlier descriptions of JSON task outputs still apply to those existing artifacts.


 
## Durable execution admission and recovery

F04 preserves QUEUED admissions across a process crash. After the listener binds and all workspaces initialize, the owning runtime loads their immutable definitions and inherited artifacts and starts them once. Previously RUNNING work becomes INTERRUPTED. Committed task results remain available, and incomplete or uncertain work requires explicit continuation subject to the F06 effect ledger and reconciliation rules. Migration 18 stores owner_epoch. Database execution writes compare the active generation while holding a shared row lock, so results from an old runtime cannot commit after ownership transfer.

Overlap defaults to reject. WORKFLOW_OVERLAP_JSON in a self-hosted deployment or workflowOverlap in a shared workspace manifest can select queue for individual workflow IDs. Queued executions wait FIFO. Admission is capped at 64 reservations per workspace and eight waiting runs per workflow. Definition edits retain exclusive admission. Waiting runs can be canceled before they start. Graceful shutdown cancels admitted work. Forced process loss leaves unclaimed work available for startup recovery. Each tenant has an independent task limiter. F08 adds remote worker claims and result leases.



## Authorization and provider keys

A bootstrap owner manages members through /api/v1/members. Reader, builder, operator and approver roles share read access and have distinct write permissions. Built-in user keys support browser sign-in, while service keys support API/CLI requests. SSO members use their configured issuer subject and receive the same role checks. PUT /api/v1/credentials/{id} accepts a provider key, scope and future expiresAt. DELETE revokes it. Every provider attempt resolves the current grant, so expiry and revocation block later attempts. Connector OAuth grants remain future work.


## Workspace access (F02)

Member keys are randomly generated. Storage retains the digest. The signed browser cookie binds that digest to a CSRF token and an expiry. The role is looked up for each request, so changing a role affects existing sessions.

## Workspace ownership (F01)

The singleton constraint on workspace_binding allows one successful initial claim. Concurrent initializers insert with conflict handling and then read the recorded owner. A mismatching initializer cannot proceed to run reconciliation.

This guide examines the **internal algorithms, data structures, and systems-engineering mechanisms** powering the **Large Language Model (LLM) Orchestrator** beneath the system architecture and flows mapped in [01-repository-overview.md](01-repository-overview.md) through [04-execution-flows.md](04-execution-flows.md). Every mechanism is unpacked from first principles using conceptual mechanics, worked manual traces, state tables, and language-independent pseudocode so an engineer in *any* programming language can understand and reconstruct a simplified equivalent from scratch.

Every subsystem explicitly addresses all twelve engineering dimensions: problem solved, computer science foundations, why naive designs fail, implemented strategy, step-by-step execution, required inputs, decision logic, produced outputs, cross-mechanism interactions, edge cases, complexity bounds, and trade-offs—ending with conceptual questions and a practical test scenario.

---

## Subsystem 1: Graph Safety Validation & Deterministic Stage Wave Planning

### 1. Problem, CS Foundations & Why Naive Approaches Fail
- **Specific Problem:** Before calling billable external **Artificial Intelligence (AI)** services or allocating execution threads, the system must prove two properties on any submitted task graph: **(a) structural validity** (zero circular loops, zero broken prerequisite links, bounded workload size) and **(b) deterministic maximal-parallel wave scheduling** across retries, previews, and restarts.
- **Underlying CS Concepts:** A **directed graph** models tasks as **vertices** ($V$) and dependencies as **directed edges** ($E$), where $U \to V$ denotes "$V$ requires $U$ first." A cycle-free directed graph is a **Directed Acyclic Graph (DAG)**. **Depth-First Search (DFS)** detects cycles using three exploration states (*unvisited*, *on current active recursion trail*, and *completely verified safe*), while **Kahn's Topological Sorting Algorithm** groups tasks into parallel waves by counting unmet prerequisite **in-degrees**.
- **Why Naive Fails:** Iterating tasks in declaration order fails on out-of-order definitions. Re-scanning every remaining vertex per wave takes $O(|V|^2)$ quadratic time near 1,000 tasks. Scheduling from unsorted hash-map iterations produces random wave orderings on identical runs. Checking only task count ignores nested loops—where 100 tasks looping 100 times each would secretly launch 10,000 paid requests!

### 2. Implemented Strategy & Step-by-Step Mechanics
The planner combines three sequential passes:
1. **Structural & Workload Caps:** Enforces URL-safe (Uniform Resource Locator) identifier rules (non-empty, max 255 characters, disallowing whitespace, slashes, `?`, `#`, `\`, control codes, `.`, and `..`), caps total tasks at 1,000, retries at 20, timeouts at 24 hours, forbids duplicate edges and reserved runtime input keys, and caps an aggregate **work-unit budget** at 2,000 (1 unit per ordinary task, configured loop-limit units per bounded loop task). Sequential text workflow files without explicit dependencies automatically compile into chained edges.
2. **Three-State DFS Validation:** Verifies every prerequisite exists, forbids self-loops, and traces prerequisite links with two boolean maps (*visited anywhere* and *currently active on recursion trail*) to catch back-edges immediately.
3. **Sorted-Frontier Kahn Wave Builder:** Computes initial in-degrees and a forward lookup mapping each task to its dependents, gathers zero-in-degree nodes into Stage 0, **sorts each stage alphabetically by task identifier**, and decrements outgoing dependents' in-degrees to emit Stage 1, 2, etc.

```text
procedure PLAN_EXECUTION_WAVES(tasks):
    verify_references_and_bounds(tasks)
    verify_acyclic_three_state_dfs(tasks)

    in_degree  <- empty count map
    dependents <- empty adjacency map (prerequisite -> list of child tasks)
    frontier   <- empty list

    for each task in tasks:
        in_degree[task.identifier] <- count(task.dependencies)
        if in_degree[task.identifier] == 0:
            append task.identifier to frontier
        for each dep_id in task.dependencies:
            append task.identifier to dependents[dep_id]

    stages <- empty list
    level  <- 0
    while count(frontier) > 0:
        sort_alphabetically(frontier)
        append stage(level, frontier) to stages
        next_frontier <- empty list
        for each finished_id in frontier:
            for each child_id in dependents[finished_id]:
                in_degree[child_id] <- in_degree[child_id] - 1
                if in_degree[child_id] == 0:
                    append child_id to next_frontier
        frontier <- next_frontier
        level <- level + 1

    return stages
```

### 3. Concrete Manual Worked Traces

#### Trace A: Catching a Cycle with Three-State DFS
Given `{ A -> [], B -> [C], C -> [B] }`:
1. Visit `A`: `visited[A]=true`, `active[A]=true`. Zero dependencies -> `active[A]=false` (verified safe).
2. Visit `B`: `visited[B]=true`, `active[B]=true` -> recurse to `C`: `visited[C]=true`, `active[C]=true` -> follow edge to `B`: sees `active[B] == true` -> **Cycle detected immediately!** Aborts before scheduling or spending money.

#### Trace B: Planning a 5-Node Diamond + Cross-Edge DAG
Given `t0` (`[]`), `t1` (`[t0]`), `t2` (`[t0]`), `t3` (`[t1, t2]`), `t4` (`[t0, t3]`):
- **Initial State:** `indegree`: `t0:0, t1:1, t2:1, t3:2, t4:2`. `dependents`: `t0:[t1,t2,t4]`, `t1:[t3]`, `t2:[t3]`, `t3:[t4]`. Initial `frontier = [t0]`.
- **Wave 0:** Sort `[t0]` -> **Stage 0: `[t0]`**. Decrement `t1->0` (enqueue), `t2->0` (enqueue), `t4->1`. Next frontier: `[t1, t2]`.
- **Wave 1:** Sort `[t1, t2]` -> **Stage 1: `[t1, t2]`**. Decrement `t3` twice (`2->1->0`, enqueue). Next frontier: `[t3]`.
- **Wave 2:** Sort `[t3]` -> **Stage 2: `[t3]`**. Decrement `t4->0` (enqueue). Next frontier: `[t4]`.
- **Wave 3:** Sort `[t4]` -> **Stage 3: `[t4]`**. Empty next frontier -> **Done!** Notice `t4` is correctly delayed until Stage 3 because it waits on both `t0` and `t3`.

### 4. Information Flow, Edge Cases, Complexity & Trade-Offs
- **Information Needed:** Task identifiers, prerequisite identifier arrays, iteration limits, retry/timeout caps.
- **Decision Rules:** Rejects structural violations, missing links, self-edges, cycles, >1,000 tasks, or >2,000 work units; assigns maximal-stage waves deterministically.
- **Outputs Produced:** Descriptive validation errors or deterministic ordered parallel stage plan.
- **Peer Interactions:** Called read-only by declarative workflow compilation, blueprint save/replace validation, stage preview endpoints, and execution admission.
- **Edge Cases & Abnormal Inputs:** Duplicate edges in one task's dependency list are blocked upfront so counts never distort. Shared diamond subgraphs short-circuit on visited-and-inactive status, keeping DFS strictly linear instead of exponential. Invalid URL characters (`.`, `..`, whitespace, slashes) fail at save time.
- **Complexity:** Validation + DFS: $O(|V| + |E|)$ time, $O(|V|)$ recursion/state space. Kahn planner: $O(|V| + |E| + \sum_i |F_i|\log|F_i|) \subseteq O(|V|\log|V| + |E|)$ time and $O(|V| + |E|)$ memory.
- **Advantages, Limitations & Assumptions:** Reproducible schedules, zero wasted AI spend on invalid graphs. Limitation: stage-barrier model executes Stage $k+1$ only after all Stage $k$ tasks settle (rather than dynamic work-stealing across stages). Assumes task topology is fixed before run start and all workflow tasks fit comfortably below the 1,000-node memory ceiling.

### Test Your Understanding — Subsystem 1
1. *Conceptual:* Why must three-state DFS retain vertices in `visited` after popping them from `active`, and what fails on a graph containing 50 stacked diamonds if you clear `visited` on backtrack?
2. *Practical Scenario:* A DAG contains 25 independent branches, where 21 branches each execute a bounded per-item loop capped at 100 items (no cycles). Does validation pass or fail? Explain which exact check triggers!

<details>
<summary>Check Answers (Subsystem 1)</summary>

1. If `visited` were cleared on backtrack, every shared diamond node would be re-explored twice per parent (`2^50` paths!), collapsing from $O(|V| + |E|)$ into exponential timeout. Keeping `visited = true` proves that any already-completed safe subgraph cannot contain a cycle back to the current active trail.
2. It fails upfront! Even with only 25 vertices (well under the 1,000-task cap), the workflow aggregate work budget computes `21 × 100 = 2,100` work units, violating the hard 2,000-unit workflow ceiling before execution begins.

</details>

---

## Subsystem 2: Adaptive Control Flow (Conditional Gating, Join Semantics, Sequential Loops & Dual Failure Policies)

### 1. Problem, CS Foundations & Why Naive Approaches Fail
- **Specific Problem:** Real workflows require conditional skipping (e.g., skipping an escalation email if customer sentiment is positive), merging optional branches cleanly without hiding real errors, looping safely over variable-length extracted arrays, and tolerating non-critical task failures independently of global abort rules.
- **Underlying CS Concepts:** **Three-Valued Dependency Algebra** separating *completed*, *intentionally skipped (branch condition)*, and *broken (failed, canceled, or dependency-skipped)*. **Arbitrary-Precision Rational Arithmetic** for canonical numeric comparison across JavaScript Object Notation (JSON) serialization boundaries. **Bounded Sequential Iteration** over dynamic nested paths.
- **Why Naive Fails:** Treating conditional skips like normal completions lets `all`-join downstream steps execute with missing outputs; treating skips like failures crashes `any`-join summaries cleanly designed for optional paths. Comparing values with naive string formatting fails when integer `10` round-trips through JSON persistence as `10.0`.

### 2. Implemented Strategy & Step-by-Step Mechanics
1. **Strict Precedence Gate:** Before starting a task or borrowing execution capacity, the gate checks all direct prerequisites: any broken parent (`failed`, `canceled`, `dependency-skipped`) immediately forces a `dependency-skipped` outcome regardless of join setting! Next, if any parent was `condition-skipped`, `"all"` join (or `"any"` join with zero completed parents) marks `condition-skipped`; `"any"` join with at least one completed parent proceeds!
2. **Path Lookup & Exact Rational Equality:** Nested lookups traverse dictionary keys and non-negative integer list indices (up to 32 levels deep). For scalar checks (`equals`, `not_equals`), JSON-encoded outputs matching as text succeed immediately; otherwise, if both serialized values start like numbers (`-` or `0`–`9`), exact canonical rational parsing compares mathematical equality (`10/1 == 10.0`). Existence checks (`exists`, `not_exists`) succeed based purely on path presence.
3. **Bounded Sequential Iteration:** Iterates from `0` up to array length (strictly verifying array length $\le$ configured cap between 1 and 100, forbidding iteration over raw byte strings), running full retry/fallback mechanics per item and returning an aggregate array under key `"items"`.
4. **Decoupled Two-Level Failure Policies:** Evaluates *sibling early-abort* separately from *overall run success*—allowing workflow-wide continue-on-failure to let independent branches finish while still failing the run unless **that specific failing task itself** explicitly opted into continuing!

```text
procedure EVALUATE_TASK_GATE(workflow, task):
    completed_count   <- 0
    conditional_skips <- 0

    for each dep_id in task.dependencies:
        parent <- lookup_task(workflow, dep_id)
        if parent.status == "completed":
            completed_count <- completed_count + 1
        else if parent.status == "skipped" and parent.skip_reason == "condition":
            conditional_skips <- conditional_skips + 1
        else:
            return skip("dependency_broken")

    if conditional_skips > 0 and (task.join_rule != "any" or completed_count == 0):
        return skip("condition_unmet")

    if task.branch_condition exists:
        source <- lookup_task(workflow, task.branch_condition.source_id)
        if source.status != "completed" or not matches_condition(source.output, task.branch_condition):
            return skip("condition_unmet")

    if task.iteration_config exists:
        source <- lookup_task(workflow, task.iteration_config.source_id)
        if source.status != "completed":
            return skip("condition_unmet")

    return run_task
```

### 3. Concrete Manual Worked Traces
Consider diamond graph $A \to \{B, C\} \to D$ under workflow policy `continue-on-failure`:
- **Scenario 1 (Rational Match & Optional Branch):** `A` outputs `{"score": 10}`. `B` tests `A.score == 10.0`. JSON text `"10"` $\neq$ `"10.0"`, both start numerically -> exact rational fractions `10/1 == 10/1` -> **`B` runs!** Meanwhile, if `A` output `{"score": 4}`, `B` marks `skipped (condition)`, `C` marks `completed`, and `D` (`join: "any"`) sees `1 completed, 1 condition-skipped, 0 broken` -> **`D` executes using `C`!**
- **Scenario 2 (Broken Prerequisite Override Test):** Suppose `B` fails after retries without a task-level continuation override (`workflow = continue-on-failure, task B = inherited/empty`). Sibling `C` is **not** canceled and finishes cleanly! At `D`, gating hits `B == failed` -> **`D` marks `skipped (dependency)` even if `D` uses `join: "any"`!** Because `B` lacked an explicit task-level `continue-on-failure` override, the final run status settles as **`failed`**! Had `B` explicitly carried task-level `continue-on-failure`, `C` finishes, `D` skips cleanly, and the overall run finishes **`completed`**.

### 4. Information Flow, Edge Cases, Complexity & Trade-Offs
- **Information Needed:** Prerequisite statuses/skip reasons, output maps, join rule (`all`/`any`), scalar condition target/operator/value, iteration source array and limit, task + workflow failure policies.
- **Decision Rules:** Dependency failures dominate conditional skips; rational equality resolves numeric formatting mismatches; task failure policy overrides workflow failure policy on run verdict.
- **Outputs Produced:** Task skip reasons (`condition` vs `dependency`), `{ "items": [...] }` aggregated loop results, sibling cancellation triggers, overall run verdict.
- **Peer Interactions:** Runs inside Stage Execution waves prior to prompt assembly and concurrency semaphore acquisition; drives Prompt Assembler per loop item.
- **Edge Cases:** Iterating over a JSON array containing more elements than configured limit (`3 > limit 2`) fails immediately rather than silently dropping trailing items. Path pointing to raw byte buffer instead of JSON array is rejected cleanly. Condition evaluating against an object or list fails with scalar expectation error.
- **Complexity:** Gating takes $O(\text{in-degree} + \text{path depth})$ time where $\text{path depth} \le 32$; sequential iteration executes $O(L \cdot A)$ attempts ($L \le 100$ items, $A$ attempts per item).
- **Advantages, Limitations & Assumptions:** Prevents corrupt downstream merges after real crashes while supporting rich branching; protects numeric comparisons after database round-trips. Limitation: no complex multi-field boolean logic expressions (`AND`/`OR`) in branch rules; loop items execute sequentially and abort all-or-nothing on unrecovered single-item errors. Assumes conditional inputs fit structured scalar or array values rather than streaming blobs.

### Test Your Understanding — Subsystem 2
1. *Conceptual:* Why does an `any`-join merge task refuse to run when prerequisite `B` *failed*, yet proceed cleanly when prerequisite `B` *skipped due to a branch condition*?
2. *Practical Scenario:* Task `Extract` emits `{"records": ["x", "y", "z"], "flag": 1}`. Task `Check` depends on `Extract`, tests a branch condition `flag == "1"`, and enables bounded per-item iteration over `records` with limit `2`. Trace both evaluations carefully!

<details>
<summary>Check Answers (Subsystem 2)</summary>

1. Conditional skips represent *expected control flow paths* planned into the graph (`B` wasn't needed); failure represents *broken upstream computation*. Allowing `any` joins to proceed on errors would silently swallow failures and emit incomplete results masquerading as normal completions.
2. First, the branch condition compares integer `1` (serialized as `"1"`) against expected string `"1"` (serialized as `"\"1\""`). Because the expected JSON text begins with a quote `"` (not `-` or digit `0`–`9`), rational parsing does not activate—JSON string comparison differs (`"1"` $\neq$ `"\"1\""`), so `Check` immediately marks `skipped (condition)` and never executes iteration extraction! (Even if `flag` matched `1`, `records` length 3 > limit 2 would fail extraction cleanly.)

</details>

---

## Subsystem 3: Prompt Context Assembly, Conservative Byte Budgeting & Ambiguity-Safe Interpolation

### 1. Problem, CS Foundations & Why Naive Approaches Fail
- **Specific Problem:** Constructing multimodal prompts safely by replacing template placeholders with upstream outputs, fitting prior artifacts inside model context limits without heavy vendor-specific tokenizer libraries, avoiding corrupt Unicode Transformation Format 8-bit (**UTF-8**) splits when clipping long texts, and catching ambiguous task display-name references or invalid inline images upfront.
- **Underlying CS Concepts:** **Byte-Upper-Bound Token Estimation** (1 UTF-8 byte $\ge$ 1 token conservative upper bound for typical tokenization). **UTF-8 Prefix-Byte Invariant** (continuation bytes always match binary `10xxxxxx`, while character starting bytes begin with `0xxxxxxx` or `11xxxxxx`). **Single-Pass Lexed Template Substitution** with symbol precedence and ambiguity flagging.
- **Why Naive Fails:** Skipping budget checks causes expensive Hypertext Transfer Protocol (**HTTP**) `400` context-length rejections from model vendors. Slicing strings at fixed byte counts breaks multi-byte Unicode characters mid-sequence. Iterative multi-pass string replacement loops or re-expands `{{...}}` strings present inside untrusted model outputs, and colliding human task names silently pull the wrong predecessor's data!

### 2. Implemented Strategy & Step-by-Step Mechanics
1. **Conservative Token-to-Byte Budget:** Calculates `budget = min(128 KiB, context window - configured max output tokens - 32 framing tokens - 2048 * image count)`. Defaults context window to `128,000` for modern wide-context model families (such as GPT-4o and GPT-4.1) and `8,192` otherwise unless explicitly overridden. Rejects immediately if the base system prompt already consumes the budget, or if images exist without vision capability enabled.
2. **Half-Budget User Instruction Protection:** Whenever loop items, dependencies, or prior artifacts exist, guarantees the interpolated user prompt receives at least `max(remaining budget / 2, min(remaining budget, raw template length))`, preventing bulky artifacts from starving the actual task instruction.
3. **Single-Pass Dotted-Prefix Substitution:** Extracts all `{{token}}` markers once via regular expression. Splits dotted tokens on every period (so names containing periods match properly), seeds exact canonical keys (loop item, loop index, and exact task identifier) first, then adds display-name aliases (stripping `" Output"`) *only* if zero name collisions occurred across earlier artifacts. Appends text left to right in one scan, clipping cleanly along UTF-8 start bytes.
4. **Tiered System Context Packing & Dual Image Validation:** Packs supplementary system context in strict priority order: (1) current loop item JSON, (2) direct dependency outputs, (3) remaining frozen earlier-stage artifacts, clipping smoothly with `"\n[Context truncated]"`. Validates inline images (at most 2) for zero line-break whitespace inside strict radix-64 binary-to-text (**Base64**) data, at most `256 KiB` decoded length, genuine Portable Network Graphics (**PNG**) or Joint Photographic Experts Group (**JPEG**) binary headers, and `1..1024` pixels per side.

### 3. Concrete Worked Example: Budget Partition & Alias Collision
Suppose model window is `8,192`, configured maximum output tokens is `1,024`, `1` validated PNG is attached, and base system prompt is `15` bytes:
1. `total budget = min(131072, 8192 - 1024 - 32 - 2048) = 5,088` bytes. Remaining context after 15-byte system prompt = `5,073` bytes.
2. Prior artifacts hold Task `"a1"` (display name `"Draft Output"`, output `{"body": "OK"}`) and Task `"a2"` (display name `"Draft Output"`, output `{"body": "NO"}`). Prompt asks `"Use {{a2.body}} ignoring {{Draft.body}}"`:
   - Reserved user budget = `max(5073 / 2, min(5073, 39)) = 2,536` bytes.
   - `"a1"` and `"a2"` bind unambiguously (`a2.body` resolves to `"NO"`).
   - `"Draft"` collides across `"a1"` and `"a2"` -> flagged ambiguous and **excluded**! Final user message becomes `"Use NO ignoring {{Draft.body}}"`.
3. Suppose system artifact string hits byte budget inside a 4-byte emoji (`F0 9F 98 80`) at continuation byte index 2 (`98`). Backing up while `byte & 0xC0 == 0x80` stops cleanly right before `F0`, preserving valid UTF-8 before appending `"\n[Context truncated]"`.

### 4. Information Flow, Edge Cases, Complexity & Trade-Offs
- **Information Needed:** Agent system instruction, prompt template, loop item/index, dependency output map, stage-start frozen artifacts, window overrides, inline images, provider vision support flag.
- **Decision Rules:** Vision mismatch or base system overflow -> configuration error; colliding alias names -> leave placeholder unresolved; user prompt reserves >= 50% when context exists; context packs priority-first until remaining bytes drop below notice length.
- **Outputs Produced:** Assembled messages (optional system message + user message with images) bounded strictly inside token window.
- **Peer Interactions:** Reads lazy-sorted stage artifacts; passes assembled request directly into external provider HTTP adapters.
- **Edge Cases:** Budget smaller than truncated notice drops the notice instead of underflowing negative slice lengths. Invalid UTF-8 bytes in inputs sanitize to valid replacement characters before slicing. Output from earlier model containing `{{a1}}` stays literal text because expansion operates in one left-to-right pass!
- **Complexity:** $O(|P| + \text{injected artifacts} + \sum \text{clipped text bytes})$ time; $O(\min(128\text{ KiB}, \text{window}))$ memory.
- **Advantages, Limitations & Assumptions:** Zero external tokenizer dependencies, safe against broken Unicode and recursive template re-injection. Limitation: 1 byte = 1 token under-utilizes non-overridden 100k+ models unless explicit context limits are configured. Assumes American Standard Code for Information Interchange (**ASCII**) English/JSON character density roughly approximates 1 byte $\ge$ 1 token safely without exceeding provider tokenizers.

### Test Your Understanding — Subsystem 3
1. *Conceptual:* Why does single-pass pattern interpolation prevent prompt-injection template loops if Step 1 emits text containing `{{Step1}}`, and why must clipping happen along byte positions matching `(b & 0xC0) != 0x80`?
2. *Practical Scenario:* Task `T` runs on default window `8,192`, maximum output tokens `1,000`, `0` images, and a `100`-byte base system prompt, while the raw prompt template is `200` bytes referencing task `A`'s `"text"` field (`{{A.text}}`, where that value is `4,500` bytes long). Compute total prompt budget, reserved user prompt budget, whether `A`'s field fits in full or truncates, and how much space remains for stage system context!

<details>
<summary>Check Answers (Subsystem 3)</summary>

1. Single-pass scanning records placeholder slice bounds `(start, end)` solely on the original prompt template before inserting values, appending inserted text verbatim without re-running pattern matching—guaranteeing zero recursive placeholder expansion. Stepping back until finding a byte not matching binary `10xxxxxx` (`0x80` top two bits) lands precisely on the leading byte of the clipped multi-byte character so no invalid truncated UTF-8 sequence reaches remote provider Application Programming Interfaces (**APIs**).
2. Total prompt budget = `8192 - 1000 - 32 = 7,160` bytes; after 100-byte base system prompt, remaining context budget = `7,060`. Since prior task `A` exists, reserved user prompt budget = `max(7060 / 2, min(7060, 200)) = 3,530` bytes. The `4,500`-byte field exceeds `3,530`, so the user message clips cleanly at `3,530` bytes (including the `\n[Context truncated]` notice)! Remaining system context space is `7160 - 100 - 3530 = 3,530` bytes—allowing stage dependency artifacts to pack into system context cleanly!

</details>

---

## Subsystem 4: Two-Tier Backpressure, Tight Semaphore Scope, Shared Call Budgets & Jittered Retries

### 1. Problem, CS Foundations & Why Naive Approaches Fail
- **Specific Problem:** Concurrent DAG waves across many workflows risk saturating network sockets, provider rate limits, or host memory—while naive locking across human pauses or retry sleeps deadlocks healthy runs, and un-capped fallback loops across retries risk geometric API cost spikes.
- **Underlying CS Concepts:** **Per-Resource Admission Leases**, **Global Counting Semaphores** (bounding concurrent active execution permits), **Tight Critical-Section Permit Scoping**, **Shared Retry/Fallback Budgets**, and **Bounded Exponential Backoff with Positive Fractional Jitter**.
- **Why Naive Fails:** Holding a global concurrency permit around an entire task causes total starvation whenever tasks pause for hours awaiting human approval or sleep 60 seconds between rate-limit retries. Allowing `N` retries × `M` fallback candidates multiplies API calls unexpectedly. Fixed-interval retries synchronize traffic bursts into repeated `429` outages ("thundering herd").

### 2. Implemented Strategy & Step-by-Step Mechanics
1. **Tier 1 — Workflow Admission Lease (Cap 64) & Stage Pool (Cap 100 workers):** Exclusive per-workflow lease protects concurrent start/update/delete races; each stage wave creates at most `min(100, tasks)` worker units pulling tasks atomically.
2. **Tier 2 — Tightly Scoped Global Counting Semaphore (Default 100 Permits):** Acquired *only* inside the single-attempt wrapper right after reliability middleware (panic recovery -> schema output validation) invokes it, and released via guaranteed cleanup immediately when that single attempt returns—*never* held during human approval waits, database failure recording, or retry backoff sleeps!
3. **Shared Per-Item Call Budget & Fault Classification:** Each item allocates `maximum retries + 1 + 2` provider calls shared across retries and fallback routing. Inside an attempt, if a task routes across multiple sorted executor agents (`1` primary + up to `2` fallbacks), transient (`408`, `5xx`, transport) or throttled (`429`) errors decrement budget and try the next candidate immediately; non-fallback faults (bad config, `400`/`401`/`403`, cancellation, empty reply) break out instantly!
4. **Clamped Jittered Backoff Floored by Retry Hints:** On retry eligibility (attempt index $\le$ configured maximum retries, positive remaining budget, and untyped, transient, or throttled fault), computes configured backoff (`0` for immediate, fixed delay, or exponential geometric growth), clamps to `[0, 60s]`, adds up to `+10%` random jitter if positive, floors by provider HTTP `Retry-After` hint (parsed integer seconds or HTTP timestamp, clamped `[0, 60s]`), emits retry telemetry, and sleeps permit-free! *(Note: an unused continuous **Token Bucket** rate-limiter using fractional elapsed refill up to 24-hour sleeps also exists in the codebase library.)*

### 3. Concrete Manual Worked Trace: Shared Budget & Semaphore Timeline
Task `Analyze` runs with global semaphore limit `1`, maximum retries `2` (total **3 attempts**, shared budget `= 2 + 1 + 2 = 5` calls), exponential backoff (`2s` initial delay, factor `2.0`), sorted routed agents `[A1, A2, A3]`:
1. **Attempt 1:** Borrow 1 permit -> `A1` (remaining budget `4`) -> `503` (transient, fallback allowed!) -> `A2` (remaining budget `3`) -> `429` (`Retry-After: 4`, throttled, fallback allowed!) -> `A3` (remaining budget `2`) -> `503`. Exhausted 3 candidates in Attempt 1 -> **Release permit immediately!** Save attempt 1 failure.
2. **Backoff Sleep 1:** Configured delay formula for Attempt 1 gives `2s`; adding up to `+10%` jitter yields say `2.12s`, floored against `A3`'s `Retry-After` (`0`) -> sleep `2.12s` **holding zero permits** (unrelated Workflow B runs right through the 1-permit semaphore during this sleep!).
3. **Attempt 2:** Borrow 1 permit -> `A1` (remaining budget `1`) -> returns `200 OK` valid JSON! Log token usage event -> Release permit -> Commit `completed` status + artifact! Total provider calls: `4` (strictly $\le 5$).

### 4. Information Flow, Edge Cases, Complexity & Trade-Offs
- **Information Needed:** Global concurrency limit, per-stage task list, task retry policy, sorted candidate agent list, HTTP status codes & `Retry-After` headers, cancellation contexts.
- **Decision Rules:** Fault kind drives instant abort vs fallback switch vs post-sleep retry; schema output-validation failures return untyped errors outside the fallback loop so retries stay on the same model without failing permanently on the first malformed JSON!
- **Outputs Produced:** Attempt failure records, task-retried telemetry events, bounded active provider sockets, final task output map or error.
- **Peer Interactions:** Bridges Stage Workers, Prompt Assembler, Provider Adapters, and Storage Engine.
- **Edge Cases:** Server `Retry-After` header set to `99999` seconds clamps safely at `60s` so remote clock bugs cannot stall runs indefinitely. Negative or immediate-retry delays bypass `+10%` jitter multiplication (`delay == 0`) while still honoring clamped `Retry-After` headers!
- **Complexity:** $O(1)$ semaphore acquire/release via bounded queue; worst-case active network fan-out strictly bounded at $O(\text{concurrency limit})$; total item provider spend strictly $O(\text{maximum retries} + 3)$.
- **Advantages, Limitations & Assumptions:** Deadlock-free across arbitrary human approval pauses, prevents retry traffic synchronization ("thundering herd", where colliding retries overwhelm a recovering service simultaneously) and fallback billing explosions. Limitation: counts active concurrent HTTP calls rather than tokens-per-minute external billing windows. Assumes provider transient outages recover within exponential 60-second windows.

### Test Your Understanding — Subsystem 4
1. *Conceptual:* Suppose the global concurrency limit is set to `1`. Explain how a task requiring human approval AND a task sleeping 45 seconds after HTTP `429` both allow a third workflow to complete in 1 second without changing the limit.
2. *Practical Scenario:* Task `Extract` has maximum retries `1`, an immediate-retry strategy, and Primary Provider returns HTTP `200 OK` with malformed output missing required schema field `"price"` on Attempt 1. Does Attempt 2 switch to a fallback model, or retry Primary Provider? What if Attempt 1 returned HTTP `401 Unauthorized`?

<details>
<summary>Check Answers (Subsystem 4)</summary>

1. Human approval pauses run *before* ever touching the global semaphore (`0 permits held`). Backoff retry sleeps happen *outside* the attempt scope after guaranteed semaphore release (`0 permits held`). Therefore the sole permit stays free for the third workflow throughout both waits!
2. For schema mismatch: token usage logs immediately, the fallback closure returns cleanly, then outer **output validation** catches the missing `"price"` field and returns an untyped error -> **does NOT trigger fallback models**, yet retry eligibility treats untyped errors as retryable so Attempt 2 retries Primary Provider cleanly! For HTTP `401 Unauthorized`: the provider mapper classifies it as a **configuration** fault -> neither fallback-eligible nor retry-eligible -> aborts immediately on Attempt 1!

</details>

---

## Subsystem 5: Immutable Snapshots, Cycle-Safe Reflection Copying, Progress Checkpoints & Idempotent Recovery

### 1. Problem, CS Foundations & Why Naive Approaches Fail
- **Specific Problem:** Long-running workflows frequently pause for approvals, crash mid-run during host restarts, or suffer template edits after an earlier run failed. Naive mutation corrupts shared memory maps, resuming after a blueprint edit scrambles partially finished outputs, and retrying timed-out launch requests creates duplicate paid executions.
- **Underlying CS Concepts:** **Snapshot Isolation** separating live mutable blueprints from frozen run histories. **Cycle-Safe Recursive Graph Copying** via visited memoization keyed by memory address, type, and length. **Canonical Cryptographic Content Hashing** (Secure Hash Algorithm 256-bit, **SHA-256**) over runtime-stripped definitions. **Deterministic Key Derivation** for **Idempotency** (ensuring repeated identical operations return one canonical execution).
- **Why Naive Fails:** Sharing dictionary references across memory reads/writes causes concurrent callers to corrupt stored data silently. Keying a cycle-detection memo table solely by memory pointer address misbehaves on sub-slices sharing a starting address with different lengths! Resuming against a live template mixes yesterday's outputs with today's added or removed tasks. Hashing raw un-cleaned definitions falsely breaks checkpoints whenever timestamps or temporary dependency outputs mutate.

### 2. Implemented Strategy & Step-by-Step Mechanics
1. **Projection vs. Immutable History Split:** Creating or editing workflows updates mutable blueprint tables, whereas launching a run snapshots the entire validated definition, cleaned task templates, and resolved agents into an immutable run record. Resuming an interrupted, failed, or canceled parent rebuilds strictly from the parent's frozen snapshot, retains completed tasks with freshly cloned artifacts, resets unfinished tasks to pending, and enables the **live projection flag** *only* if the parent blueprint still references that exact parent run.
2. **Cycle-Safe Deep Copy with Length-Aware Memoization:** Recursively clones arbitrary maps, slices, pointers, arrays, and structs while indexing seen references by `(memory address, concrete type, slice length)`. If a sub-slice shares the same base pointer address but differs in length, it gets its own independent copy rather than reusing the truncated/longer sibling slice!
3. **Runtime-Sanitized SHA-256 Signature & Version-2 Checkpoints:** Computes a canonical JSON projection of the workflow containing *only* static blueprint fields (explicitly omitting statuses, errors, timestamps, attempts, and temporary injected dependency maps) and hashes it with SHA-256. Each completed stage persists a compact **Version-2 progress marker** (`stage index + definition hash + workflow identifier`, zero duplicated task blobs because durable task state lives atomically alongside). Legacy Version 0 and Version 1 full-task snapshots remain readable for backward compatibility.
4. **Scoped SHA-256 Idempotency Keys & Conservative Reboot Recovery:** When a caller includes a valid idempotency header (`1..128` trimmed characters), the server computes `"run-" + hex digest of SHA-256(operation + null byte + scope + null byte + key)` and performs a pre-lock lookup returning HTTP `202 Accepted` cleanly on retries. Meanwhile, rebooting processes recover unclaimed queued runs automatically and sweep only previously running executions into interrupted state, expiring undecided approvals. Committed results remain available for explicit continuation.

```text
procedure COMPUTE_RUN_IDENTIFIER(operation, scope_id, caller_key):
    canonical_input <- operation + byte(0) + scope_id + byte(0) + caller_key
    return "run-" + hex_encode(sha256(canonical_input))

procedure VERIFY_CHECKPOINT_SAFETY(workflow, checkpoint_bytes):
    decoded <- parse_json(checkpoint_bytes)
    if decoded.workflow_id != workflow.identifier:
        reject("mismatched workflow")
    if decoded.version == 2:
        expected_signature <- sha256_canonical_static_definition(workflow)
        if decoded.stage < 0 or decoded.signature != expected_signature or count(decoded.tasks) > 0:
            reject("corrupt or incompatible definition checkpoint")
        return valid
```

### 3. Concrete Manual Worked Traces
- **Trace A (Template Edit + Deleted Blueprint + Resume):** Run `R1` runs Blueprint `V1` (`[T1, T2, T3]`), completes `T1` (`artifact A1`), finishes Stage 0 (persisting a Stage 0 checkpoint with hash `H1`), then crashes mid-`T2`. On reboot, server reconciles `R1 -> interrupted`. Operator deletes `V1` from active blueprint listings and calls Resume on `R1` with HTTP header `Idempotency-Key: "fix-42"`:
  1. Server hashes `("resume", "R1", "fix-42")` -> illustrative digest `"run-8c1a..."`. Not found yet.
  2. Loads `R1`'s immutable snapshot `V1` (succeeds even though `V1` was deleted from live blueprint storage!).
  3. Validates Stage 0 checkpoint hash matches `H1` cleanly. Keeps `T1` completed (`A1` cloned as `A1_child`), resets `T2` and `T3` to pending, sees parent blueprint missing -> disables the **live projection flag**.
  4. Saves child run `"run-8c1a..."` (`parent = R1`, `queued`) atomically and launches! Retrying `"fix-42"` immediately returns `"run-8c1a..."` with HTTP `202 Accepted` without re-creating anything.
- **Trace B (Sub-Slice Memoization Corner Case):** Imagine a base byte buffer `B = [1, 2, 3, 4]` where field 1 holds prefix slice `B[0:1]` and field 2 holds `B[0:4]`. Both start at identical memory pointer address `&B[0]`! Including `length` (`1` vs `4`) in the deep-copy memo key ensures field 2 still copies all 4 bytes cleanly instead of collapsing onto the 1-byte slice!

### 4. Information Flow, Edge Cases, Complexity & Trade-Offs
- **Information Needed:** Static workflow blueprints, resolved agents, live runtime artifacts, caller idempotency headers, persisted checkpoints.
- **Decision Rules:** Only `failed`, `interrupted`, or `canceled` parents resume (`completed` or active returns HTTP `409 Conflict`); null-byte separation inside `operation + \0 + scope + \0 + key` prevents key boundary spoofing (`"ab" + "c"` vs `"a" + "bc"`).
- **Outputs Produced:** Immutable run snapshots, Version-2 progress checkpoints, cloned child artifacts, deterministic `run-...` identifiers.
- **Peer Interactions:** Joins HTTP Admission, Storage ACID (Atomicity, Consistency, Isolation, Durability) transactions, Execution Engine stage boundaries, and Startup Crash Reconciliation.
- **Edge Cases:** Failing inside Stage 0 before Stage 0 checkpoint commits still resumes cleanly because missing checkpoints are permitted before Stage 0 finishes! Cyclic pointers inside in-memory structures terminate immediately via `(address, type, length)` memoization.
- **Complexity:** Hashing & snapshot creation $O(|V| + |E|)$ per run launch; Version-2 checkpoint per stage $O(1)$ constant JSON bytes (`~200 bytes` vs megabytes of duplicated outputs!).
- **Advantages, Limitations & Assumptions:** Resumes stay safe across arbitrary later blueprint edits/deletions while keeping per-stage checkpoint overhead tiny. Limitation: cannot time-travel backwards to re-run an *already completed* middle stage without creating a fresh run, and volatile in-memory storage discards all snapshots on shutdown. Assumes stage-level atomicity is granular enough so re-running an interrupted mid-stage task from pending is acceptable.

### Test Your Understanding — Subsystem 5
1. *Conceptual:* Why does the SHA-256 checkpoint signature routine strip runtime statuses, outputs, and injected dependency maps before hashing, and why does deterministic run-identifier derivation separate tuple components with null bytes (`\x00`)?
2. *Practical Scenario:* Yesterday `Run1` failed on Stage 3. Today, an operator executes a brand-new run `Run2` on the updated workflow template (making `Run2` the active live run pointer) and *then* triggers Resume on yesterday's `Run1` (producing `Run3`). Trace how the **live projection flag** behaves for `Run3` and why!

<details>
<summary>Check Answers (Subsystem 5)</summary>

1. If runtime statuses or timestamps changed the hash, every task completion would invalidate the blueprint signature, breaking validation on resume; only static structure/inputs govern blueprint compatibility. Separating `(operation, scope, key)` with literal zero bytes (which cannot appear inside validated ASCII paths/keys) guarantees distinct scopes can never concatenate into ambiguous hash collisions.
2. When `Run3` prepares resume from `Run1`, admission checks whether the live workflow record's active run pointer equals `Run1`. Since `Run2` already superseded it (active run pointer is `Run2` rather than `Run1`), `Run3` **disables the live projection flag**: it resumes and completes `Run1`'s work cleanly in immutable execution history without overwriting or corrupting today's `Run2` status visible in main blueprint listings!

</details>

---

## Subsystem 6: Relational Consistency, Leadership Advisory Locks, Monotonic Event Sequences & Keyset Pagination

### 1. Problem, CS Foundations & Why Naive Approaches Fail
- **Specific Problem:** Persisting multi-worker updates safely on a Structured Query Language (**SQL**) relational database (implemented with PostgreSQL) raises four classic concurrency bugs: **(a)** two orchestrator processes running simultaneously against one schema causing split-brain overwrites; **(b)** User Interface (**UI**) readers seeing torn half-updated runs ("run completed while task still says running"); **(c)** concurrent transaction commits assigning out-of-order auto-increment event numbers that cause polling clients to silently skip committed events forever; and **(d)** offset-based pagination slowing down linearly and duplicating/missing rows under concurrent inserts or locale mismatches.
- **Underlying CS Concepts:** **Advisory Locks** (application-coordinated locks checked at session or transaction scope). **Repeatable-Read Snapshot Isolation** (all read queries inside one read transaction share a single frozen snapshot). **Balanced Search Tree (B-Tree) Multi-Column Keyset Pagination** using consistent bytewise **C-locale Collation** (comparing raw byte values identically across locales).
- **Why Naive Fails:** Without session ownership locks, deploying a rolling update where two containers briefly overlap corrupts workflow queues. Without snapshot isolation, separate queries see inconsistent states mid-commit ("read tearing"). Relying purely on database-generated auto-increment identity columns lets Transaction 101 commit 2 milliseconds *before* Transaction 100—if a client cursor polls right at 1 millisecond, it observes sequence `101`, advances its cursor to `101`, and **never sees `100` when Transaction 100 commits 1 millisecond later**!

### 2. Implemented Strategy & Step-by-Step Mechanics
1. **Dedicated Session Leadership Lock:** At server startup, the database engine opens an extra dedicated connection (separate from the general query pool) and acquires a non-blocking session advisory lock keyed to `(hashed database name, hashed schema-executor namespace)`. Any second orchestrator pointing at that schema fails fast immediately with a conflict (`409`). The lock holds cleanly until process exit/connection close.
2. **Repeatable-Read Multi-Table Snapshots & Row Share Locks:** Reading complex run details (joining run summaries, task states, retry attempts, artifacts, and human approvals) and reading paged event histories execute strictly inside read-only repeatable-read snapshot transactions. Meanwhile, active run task mutations first take a shared row lock on the owning active run record, confirming status hasn't terminated unexpectedly and returning whether live projection rows should update.
3. **Serialized Sequence Assignment & Atomic Token Rollup CTE:** Every durable audit insert acquires a short **transaction-level advisory lock** inside a single **Common Table Expression (CTE)** relational statement before allocating the sequence number and ignoring duplicate event identifiers (`on conflict ignore`) before rolling tokens into a cumulative per-model token totals table! Because the transaction advisory lock stays held until transaction commit, sequence `N+1` *cannot commit or become visible* ahead of sequence `N`!
4. **C-Collation B-Tree Keyset Pagination & Reset Detection:** Workflows, queued tasks, runs, and traces query via lexicographic multi-column tuple comparisons (`(col 1, col 2, col 3) > (last 1, last 2, last 3)` fetching `N + 1` rows to detect whether more pages exist) matching partial B-tree indexes using raw bytewise (`C`) collation—ensuring exact parity with in-memory bytewise sorting! Event cursor reads additionally inspect the highest persisted sequence number: if a caller's requested cursor exceeds that maximum (for instance, an in-memory server restarted from zero), the store activates a **cursor reset flag** and returns the latest window cleanly.

```text
  WITHOUT Transaction Sequence Serialization:
    Tx A gets Seq 100 (slow commit @ t=5ms) ──┐
    Tx B gets Seq 101 (fast commit @ t=2ms) ──┼──▶ Poller @ t=3ms reads [101], sets cursor=101!
                                              └──▶ Tx A commits @ t=5ms -> Event 100 MISSED FOREVER!

  WITH Transaction-Scoped Advisory Lock Serialization:
    Tx A acquires XactLock -> gets Seq 100 -> COMMITS & releases lock @ t=5ms
    Tx B waits on XactLock ─────────────────▶ acquires lock -> gets Seq 101 -> COMMITS @ t=6ms!
    Poller @ t=3ms sees <=99; @ t=7ms reads [100, 101] in strict commit order! ZERO GAPS!
```

### 3. Concrete Manual Worked Traces
- **Trace A (3-Column Partial Queue Index Keyset Seek):** Queue UI lists active tasks (`pending`, `running`, `waiting for approval`) ordered by `(status, workflow identifier, task identifier)` with page limit `2`. Active tasks sorted in bytewise C order are:
  `1: (pending, wf-1, t1)`, `2: (pending, wf-1, t2)`, `3: (pending, wf-2, t1)`, `4: (running, wf-1, t3)`.
  - Page 1 (`empty start cursor`): Database seeks partial B-tree index directly, returns #1 and #2 (next cursor `(pending, wf-1, t2)`). Even if 10,000 `completed` tasks sit in storage, the **partial index** excludes finished tasks completely!
  - Even if a new task `(pending, wf-0, t9)` inserts right before the user clicks Next Page, querying `(status, workflow, task) > (pending, wf-1, t2)` jumps straight to #3 and #4—**zero skipped or duplicated items!**
- **Trace B (In-Memory Server Reboot Reset):** Browser holds `cursor = 480`. In-memory server restarts cleanly (latest persisted sequence `= 12`). Next browser cursor poll sends `after cursor 480`: store compares `480 > 12` -> activates the **reset flag**, returns events `1..12` plus next cursor `12`, curing stale cursor deadlock automatically!

### 4. Information Flow, Edge Cases, Complexity & Trade-Offs
- **Information Needed:** Database connection pools, schema name, cursor tuples, write timeouts (`5s` per operation except startup reconciliation/ownership lock), SQL error state mappings.
- **Decision Rules:** Unique/exclusion violations map to `conflict`; missing foreign key (FK) or zero matching rows map to `not found`; syntax/value constraint violation maps to `invalid argument`; network/pool failure maps to `service unavailable`. A regular-expression numeric guard inside SQL (`^[0-9]{1,15}$`) protects cumulative token arithmetic against malformed negative or overflow JSON payloads!
- **Outputs Produced:** Gapless event cursors, deduplicated cumulative token totals, tear-free run snapshots, paged slices, exclusive single-replica lease.
- **Peer Interactions:** A unified storage contract hides implementation differences cleanly between volatile memory and PostgreSQL across all engine, API (Application Programming Interface), and observer layers.
- **Edge Cases:** Retried writes carrying a duplicate event identifier hit the primary-key conflict guard and return an empty inserted row set inside the CTE, so cumulative model token totals are **never double-counted** on retry! Aborted transactions release advisory locks automatically on crash or rollback.
- **Complexity:** Keyset B-tree seeks run $O(\log N + L)$ regardless of page depth ($N$ = total rows, $L$ = page size), vs $O(K + L)$ linear row-skipping degradation for offset pagination at row offset $K$. Transaction serialization lock serializes *audit event inserts* only across short ~1 millisecond SQL writes, not long external LLM network calls!
- **Advantages, Limitations & Assumptions:** Mathematically eliminates sequence-cursor gaps, read tearing, duplicate token billing, and split-brain container writes. Limitation: session ownership intentionally prevents multi-node active-active scaling against a single database schema; serialized sequence lock becomes a single write bottleneck if hundreds of tasks commit thousands of audit events per second. Assumes single-executor schema ownership matches operational deployment topology.

### Test Your Understanding — Subsystem 6
1. *Conceptual:* Why do database keyset queries and B-tree indexes explicitly specify binary C collation instead of default Operating System (OS) language collation, and why is returning a next-page cursor from fetching `N + 1` rows faster and safer than offset pagination?
2. *Practical Scenario:* Worker 1 persists a task token-usage event (`600` tokens, unique event ID `"evt-7"`), succeeds, and suppose a retry accidentally submits `"evt-7"` a second time. Explain step-by-step why cumulative token totals gain **exactly 600 tokens**, never 1,200!

<details>
<summary>Check Answers (Subsystem 6)</summary>

1. Default UTF-8 language collations ignore hyphens or sort punctuation differently from native bytewise string comparisons, causing database queries to disagree with in-memory test store sorting or miss B-tree index usage under lexicographical comparisons. Keyset pagination seeks directly into the sorted B-tree at `(last 1, last 2)` in $O(\log N)$ time without counting/discarding preceding rows, and remains immune to row-shift duplicates when new rows arrive earlier in sort order.
2. Event persistence executes one chained CTE statement: the initial insertion subquery tries to write `"evt-7"` while ignoring primary-key conflicts and returning only rows actually inserted. On the second call with `"evt-7"`, primary-key conflict skips the insert cleanly so the newly inserted set contains **zero rows**, and the chained token-rollup update reads from that empty set and adds zero tokens!

</details>

---

## Subsystem 7: Non-Blocking Event Fan-Out, Head-of-Line Isolation, Deduplication, Percentile Analytics & Catalog Cache

### 1. Problem, CS Foundations & Why Naive Approaches Fail
- **Specific Problem:** Execution engines generate rapid event bursts fed simultaneously to disk logs, metrics, and potentially lagging browser WebSockets serving the User Interface (**UI**). Blocking workers waiting on slow sockets kills throughput, closing connections prematurely breaks UI history, simple averages disguise tail latency spikes, and concurrent page refreshes can stampede external model catalog endpoints.
- **Underlying CS Concepts:** **Bounded Asynchronous Publish-Subscribe (Pub/Sub)** buffering. **Head-of-Line Blocking Elimination** (preventing a slow recipient from stalling unrelated fast recipients) via isolated non-blocking drop-and-disconnect queues. **Dual-Path Event Reconciliation (Stream + Poll)** via idempotent set union by event identifier. **Nearest-Rank Order Statistics** ($p$-th percentile). **Single-Flight Cache Refresh** (coalescing concurrent cache misses into one shared upstream request).
- **Why Naive Fails:** Calling HTTP socket writes inside task workers freezes an entire workflow whenever one laptop loses Wi-Fi mid-stream! Writing *every* event inside a background audit subscriber would double-write every task/run transition already committed atomically before broadcast. Arithmetic latency mean hides a 10-second outlier behind nine 100-millisecond calls. Issuing live model-catalog calls on every dashboard click triggers vendor rate limits!

### 2. Implemented Strategy & Step-by-Step Mechanics
1. **Ordered Bounded Async Hub + Selective Buffered Audit Persistence:** Commit-before-broadcast pushes committed events into a 1,000-slot central channel (overflow increments a global overflow counter cleanly). In server mode, **1 dispatch worker** empties that queue sequentially (preserving emission order; Command-Line Interface (**CLI**) standalone mode uses 10 workers), invoking subscribers wrapped in panic recovery. Slow audit consumers subscribe behind isolated 256-slot queues, emitting structured console logs for every event and persisting to database storage **only as a fallback if an event lacks a run identifier** (since reserved stage start, completion, and failure events attach the active run identifier automatically and already commit synchronously ahead of central bus broadcast!).
2. **Per-Socket 256-Slot Backpressure Isolation + Dual-Path Browser Merge:** Each open WebSocket connection spawns its own 256-slot queue fed non-blockingly (dropping immediately if full rather than blocking). Filling 256 entries increments a live drop counter, fires that socket's lagged-client cancellation signal, and disconnects cleanly *without pausing the central event bus*! Meanwhile, browsers pair live WebSockets with 5-second cursor history polls, merging both streams in an associative map keyed by unique event identifier (and clearing buffered client state automatically when a cursor reset flag arrives).
3. **Nearest-Rank Latency Percentiles & Sanitizing Parser:** Trace analytics sorts observed call latencies ascending and selects exact index `ceiling(count * p) - 1` (`p = 0.50` for median, `0.95` for 95th-percentile tail), defending against corrupt negative, missing, Not-a-Number (**NaN**), Infinity (**Inf**), or `> 1 billion` numeric fields, and computes exact United States Dollars (**USD**) costs when matching pricing rates exist.
4. **Single-Flight Model Catalog Cache with Time-to-Live (TTL) + Cooldown:** Each registered vendor entry holds a private mutual-exclusion lock, cached model slice, expiration timestamp, and active refresh completion signal. If 20 browsers query models while expired, the first caller creates one shared refresh signal, launches a background 3-second timeout query, and Callers 2–20 simply await that *exact same completion signal* rather than firing 20 HTTP calls! Success caches for `1 minute`; failure applies a `5 second` cooldown; metrics endpoints read instant zero-network cached catalog snapshots.

### 3. Concrete Manual Worked Traces
- **Trace A (WebSocket Burst Overflow + Reconnect):** Socket queue holds 256 slots. Browser hangs offline for 30s while a run emits 300 events (`e1..e300`):
  1. Events `e1..e256` fill the socket's channel.
  2. On `e257`, non-blocking push hits overflow -> increments live drop counter (`1`), triggers that connection's lag cancellation -> socket write loop breaks and cleanly unregisters all 14 event-type subscriptions! Workflow finishes `e257..e300` unhindered in database storage.
  3. 3 seconds later, browser Wi-Fi returns -> WebSocket auto-reconnects while 5s cursor poll sends last known sequence (position of `e200`) -> receives durable `e201..e300` from database -> merges `[e1..e256]` (deduplicated against `e201..e256` by ID) + `[e257..e300]` = **100% lossless ordered log!**
- **Trace B (Nearest-Rank Percentiles Across 10 Calls):** Sorted latencies (ms): `[100, 110, 120, 130, 140, 150, 160, 170, 200, 2500]`:
  - `p50` index = `ceiling(10 * 0.50) - 1 = 5 - 1 = 4` -> **`140 ms`**!
  - `p95` index = `ceiling(10 * 0.95) - 1 = ceiling(9.5) - 1 = 10 - 1 = 9` -> **`2,500 ms`** (immediately exposing the 2.5s tail outlier that average `378 ms` obscures!).

### 4. Information Flow, Edge Cases, Complexity & Trade-Offs
- **Information Needed:** Post-commit events, WebSocket origins/pings, cursor positions, latency arrays, pricing rates, provider model catalog endpoints.
- **Decision Rules:** Non-blocking send on queue saturation -> drop & disconnect lagging socket; missing run identifier -> persist via audit fallback; cache expired + refresh already active -> join existing flight completion signal.
- **Outputs Produced:** Live JSON WebSocket frames, structured audit logs, lossless merged browser feeds, percentile/cost analytics, cached provider catalogs.
- **Peer Interactions:** Bridges Storage commits, Execution telemetry, API Gateway WebSockets/Metrics/Trace, and external vendor catalog APIs.
- **Edge Cases:** Panicking event subscriber recovers locally inside a protective wrapper instead of killing the shared event bus dispatch worker! Reverse proxy or network timeouts closing slow clients clean up subscription entries via guaranteed disconnect cleanup so memory never leaks across thousands of disconnects.
- **Complexity:** Fan-out $O(S)$ per event across $S$ active sockets ($O(1)$ per socket due to bounded non-blocking queues); analytics sorting $O(C \log C)$ over $C$ model calls in one run.
- **Advantages, Limitations & Assumptions:** Protects backend execution and healthy browsers completely from stalled tabs; zero thundering herd on external model catalogs. Limitation: client-side in-memory UI buffer caps recent view slices (`500` cursor events / `200` live WebSocket events on screen—full older audit requires paginated trace queries!). Assumes short 1-minute catalog staleness and 5-second browser reconciliation latency are acceptable.

### Test Your Understanding — Subsystem 7
1. *Conceptual:* Why does the audit subscriber inspect whether an event has a blank run identifier before writing events to storage, and how does single-flight caching protect external model providers when 100 UI tabs refresh simultaneously?
2. *Practical Scenario:* A run executes 20 calls to Provider Beta (`19` calls take `90..150 ms`; `1` retry-recovered outlier takes `4,100 ms`). Compute exact nearest-rank 95th-percentile (`p95`) latency index and explain what happens if the live drop counter increases while a healthy run completes!

<details>
<summary>Check Answers (Subsystem 7)</summary>

1. Every run-scoped state change (run creation, run completion, task state persistence, approval updates, and reservation-scoped stage/retry/token emissions) already persists its audit row atomically or synchronously in storage *before* broadcasting onto the event bus; writing again inside the audit subscriber would waste database writes/collide on duplicate IDs, so the audit subscriber prints all events to standard output and limits its storage fallback strictly to unreserved events lacking a run identifier! Single-flight uses one shared refresh completion signal guarded by a per-provider lock so 99 waiting requests block briefly on the first concurrent worker's single 3-second HTTP request instead of spawning 100 redundant network calls.
2. `ceiling(20 * 0.95) - 1 = ceiling(19.0) - 1 = 19 - 1 = 18` (0-indexed, i.e., 19th smallest value, just below the 20th/max!). If the live drop counter increments, a slow WebSocket subscriber (or slow buffered consumer) overflowed its 256-slot buffer and dropped live push delivery—**zero execution data was lost**, because durable records already committed to relational storage before central bus broadcast, and clients self-heal via 5-second cursor polling!

</details>

---

## Subsystem 8: Cryptographic Session Security, Same-Origin Parsing, Anti-Forgery & Scoped Least Privilege

### 1. Problem, CS Foundations & Why Naive Approaches Fail
- **Specific Problem:** Securing one HTTP server serving three distinct populations simultaneously—headless admin scripts, interactive browser Single-Page Applications (**SPAs**), and untrusted single-workflow Continuous Integration (**CI**) triggers—without leaking administrator keys in client code, allowing byte-by-byte timing leaks, permitting cross-site WebSocket or Representational State Transfer (**REST**) forgery, or allowing CI triggers to delete workflows or probe foreign run IDs.
- **Underlying CS Concepts:** **Timing-Safe Cryptographic Hashing** (SHA-256 + constant-time byte comparison). **Hash-Based Message Authentication Code (HMAC)** authenticated `HttpOnly; SameSite=Strict` session cookies paired with **Double-Check Cross-Site Request Forgery (CSRF)** headers. **Strict URL Scheme/Host Origin Parsing** aware of Transport Layer Security (**TLS**) reverse-proxy forwarding headers. **Principle of Least Privilege** and **Existence Masking**.
- **Why Naive Fails:** Simple byte-by-byte equality stops on the first mismatched byte—allowing statistical timing side-channel probes to recover characters one at a time and exposing secret lengths! Storing master administrator keys in browser persistent storage leaks them permanently to any **Cross-Site Scripting (XSS)** payload. Relying *only* on **Cross-Origin Resource Sharing (CORS)** fails on WebSockets (which bypass browser CORS response blocking) and on simple cross-site form submissions. Returning HTTP `403 Forbidden` when a scoped CI key queries another workflow's run ID leaks whether that foreign run ID exists!

### 2. Implemented Strategy & Step-by-Step Mechanics
1. **Hash-First Constant-Time Auth:** Incoming API key headers (custom key header or Bearer authorization token) and browser login passwords are *both* hashed with SHA-256 into fixed 32-byte digests first, then compared using constant-time byte comparison—eliminating *both* content timing leaks and length timing leaks!
2. **Stateless Ephemeral HMAC Session Cookies + CSRF:** Session login exchanges an admin key once over an exact-origin channel for an `HttpOnly` (hidden from browser scripts), `SameSite=Strict` (withheld on cross-site navigation), API-path-scoped, TLS-aware `Secure` cookie holding `(anti-forgery token, expiration timestamp, HMAC-SHA256 signature under ephemeral server key)` (12-hour TTL), returning the anti-forgery token in JSON for client Random Access Memory (**RAM**) storage only. All cookie-authenticated mutations (methods other than `GET` and `HEAD`) require **both** exact same-origin match **and** constant-time matching anti-forgery request header!
3. **Strict Same-Origin URL & WebSocket Guard:** Parses the HTTP `Origin` header rejecting mismatched schemes (treating direct TLS or proxy-forwarded Hypertext Transfer Protocol Secure (**HTTPS**) indicators as `https`, otherwise `http`), case-insensitive host mismatches against the target `Host`, or *any* unexpected username/password credentials, path, query string, or URL fragment components. WebSocket upgrades apply the exact same strict check (permitting empty non-browser origins, exact same-origin, or an explicit non-wildcard allowed-origin whitelist) plus re-check credential validity on every 25-second heartbeat!
4. **Scoped Workflow Trigger Isolation & Startup Checks:** Parses a JSON credential mapping from unique workflow identifiers to distinct 32–256 character ASCII secrets (forbidding commas/spaces and disallowing collisions with the administrator master key; aborting server boot if the administrator master key is missing!). Security middleware hashes incoming header credentials and locks matched requests to restricted route permissions: **only** that single workflow's execute route (with mandatory `Idempotency-Key` header) and run status read route (returning existence-masked HTTP `404` on foreign workflows; all other routes return `403`).

### 3. Concrete Manual Worked Traces (Three Blocked Attacks)
- **Attack A (Crafted Origin Bypass Attempt):** Attacker sends `Origin: https://attacker@orch.example.com/login` targeting the login endpoint over HTTPS behind Nginx (carrying an HTTPS forwarded-protocol header).
  - Parser checks scheme (`https` matches) and hostname (`orch.example.com` matches!) — **BUT** detects embedded URL userinfo (`attacker@`) and non-empty path (`/login`) -> **same-origin validation rejects immediately with HTTP `403 Forbidden`!**
- **Attack B (Cross-Site Cookie Replay Despite Permissive Wildcard CORS):** Attacker hosts a malicious form on `https://evil.site` submitting a workflow deletion POST targeting a victim's open browser session even when wildcard CORS headers are enabled.
  - Even with permissive CORS headers, modern browsers withhold `SameSite=Strict` cookies cross-site; even if an older browser somehow attached cookies, the third-party site lacks the memory-only anti-forgery token (inaccessible inside `HttpOnly` cookie and SPA RAM), AND `Origin: https://evil.site` fails strict same-origin parsing -> **triple-blocked cleanly with `403`!**
- **Attack C (Scoped Trigger Foreign Status Probe):** Scoped CI token authorized strictly for `wf-alpha` requests status for `run-beta-999` (a valid run belonging to `wf-beta`).
  - Route check permits status reads -> handler fetches run summary, checks `allowed workflow ("wf-alpha") != target run workflow ("wf-beta")` -> returns **HTTP `404 Not Found`** (identical response to a completely nonexistent run ID, zero existence leak)!

### 4. Information Flow, Edge Cases, Complexity & Trade-Offs
- **Information Needed:** Master administrator key, scoped trigger credentials JSON, HTTP `Origin`, `Host`, forwarded-TLS header, anti-forgery header, session cookies, HTTP method & matched route capability.
- **Decision Rules:** Public health, readiness, and login endpoints bypass auth; leaving the master administrator key unset unlocks development mode safely (binding loopback `127.0.0.1` by default and **forcing container Compose configuration file editing disabled** even if its feature toggle was turned on!).
- **Outputs Produced:** Signed session cookies, RAM-held anti-forgery tokens, scoped authorization identities, HTTP security denials (`401`/`403`/`404`).
- **Peer Interactions:** Surrounds all REST API routes, WebSocket hub upgrades, and reverse-proxy header chains.
- **Edge Cases:** Restarting the server intentionally generates a fresh random ephemeral signing key in memory, safely invalidating all earlier browser session cookies rather than trusting static fallback secrets.
- **Complexity:** $O(1)$ SHA-256 hash + 32-byte constant-time compare + $O(1)$ hash map lookup per HTTP request/heartbeat.
- **Advantages, Limitations & Assumptions:** Strong defense in depth against timing side channels, XSS session theft (`HttpOnly`), CSRF, WebSocket origin hijacking, and excessive CI privileges. Limitation: single ephemeral signing key is process-local (compatible with the single-executor design), requiring human re-login on server restarts. Assumes trusted upstream reverse proxies sanitize forged `X-Forwarded-Proto` headers at the network edge.

### Test Your Understanding — Subsystem 8
1. *Conceptual:* Why does hashing both secrets with SHA-256 *before* running constant-time byte comparison eliminate length side-channel leaks that raw constant-time comparison alone might miss if lengths differ? And why do WebSockets re-validate authentication on 25-second heartbeats?
2. *Practical Scenario:* An operator launches the server in production with the master administrator key unset, yet supplies a JSON map of scoped workflow trigger credentials and turns on the Compose file-editing toggle. Describe what happens at boot and for Compose editing routes!

<details>
<summary>Check Answers (Subsystem 8)</summary>

1. Many standard constant-time slice comparison primitives immediately exit early when two byte slices have different lengths—leaking exact key character length via microsecond timing probes! Hashing arbitrary-length inputs via SHA-256 compresses both into guaranteed 32-byte digests so byte comparison always scans identically across 32 bytes regardless of input length. WebSockets are long-lived network connections established once via HTTP handshake; re-checking key/session validity on 25-second heartbeats terminates tabs automatically if the 12-hour session expires mid-stream or the server signing secret changes!
2. Server startup **immediately aborts with a configuration error** because scoped workflow trigger credentials strictly refuse to load whenever the master administrator key is blank. Even if scoped trigger keys were omitted, Compose configuration file editing stays **forced disabled** unless a non-empty master administrator key is configured!

</details>
