---
name: performance-optimization
description: "Measures first, then optimizes: defines a metric and baseline, profiles, ranks hotspots, analyzes complexity, queries and concurrency, and verifies each change by re-measurement. Use for slow code, high CPU or memory, slow database queries, lock contention and latency or throughput goals."
---
# Performance optimization

## Procedure
1. Metric and target: name the metric (latency p50 or p95, throughput, peak memory, startup time, query time), the unit, the workload and the target. No target means ask the orchestrator for one or define "improve measurably, keep correctness".
2. Baseline: run the workload at least 5 times (or the tool's statistical mode). Record median, min, max, environment (CPU count, OS, versions, data size). Save to `.antigravity-work/<task-id>/perf/baseline.txt`.
3. Profile with what is installed:
   - Go: `go test -bench . -benchmem -cpuprofile`, pprof.
   - Rust: `cargo bench` if present, `perf`, flamegraph if installed.
   - Python: `cProfile`, `pytest-benchmark` if present, `timeit`.
   - Node: `--cpu-prof`, `--prof`, `console.time` in a script.
   - Java: JFR via `jcmd`, simple timing harness.
   - C and C++: `perf stat` and `perf record`, `gprof`, `valgrind --tool=callgrind`.
   - PostgreSQL: `EXPLAIN (ANALYZE, BUFFERS)` on a scratch database, `pg_stat_statements` if enabled.
   - Linux: `time -v`, `strace -c`, `iostat`, `vmstat`.
4. Rank hotspots by measured share of the metric. Work on the top one only.
5. Analyze the hotspot:
   - Complexity: Big-O of loops over input size, nested scans, repeated sorting, string building by repeated concatenation.
   - Allocation: per-iteration allocations, copies, boxing, large temporary structures.
   - I/O: unbuffered reads, per-item round trips, missing batching, missing connection reuse.
   - Database: N+1 queries, missing index for the filter or sort, `SELECT *`, unbounded result sets, offset pagination on large tables, long transactions, lock waits.
   - Concurrency: lock contention, coarse locks, goroutine or thread leaks, unbounded queues, missing backpressure, false sharing.
   - Caching: only with a clear key, invalidation rule and size bound.
6. Propose one change per hotspot: what, why it helps, expected effect, risk, owned files. Return it to the orchestrator. After `implementation-engineer` applies it, re-measure with the same workload and run count.
7. Keep a change only if the improvement is larger than the run-to-run spread and all tests pass. Otherwise recommend reverting it.
8. Repeat from step 4 until the target is met or the top hotspot yields less than the noise level.

## Never
No optimization without measurement. No numbers that did not come from a real run. No readability sacrifice for gains below the noise level. No benchmarks against production data or services.
