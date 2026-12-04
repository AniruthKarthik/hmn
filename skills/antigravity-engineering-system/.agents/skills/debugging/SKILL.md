---
name: debugging
description: "Systematic root-cause analysis: reproduce, form hypotheses, test them cheaply, isolate the cause, analyze blast radius, and specify the minimal fix and regression test. Use for failing tests, crashes, wrong output, hangs, leaks and intermittent failures."
---
# Debugging

## Procedure
1. Reproduce first. Get one exact command and its failing output. Save it to `.antigravity-work/<task-id>/repro/` with run_command. Reduce it: remove inputs and steps until the smallest failing case remains.
   - Not reproducible after 3 attempts: record environment (OS, versions, config, data) and ESCALATE. Do not guess a fix.
2. Read the first error, not the last. Locate the first failing line in the output and open that code.
3. Hypothesis table. Write rows: id, hypothesis, evidence for, evidence against, cheapest check that separates it from the others. Start with at most 3 hypotheses.
4. Run the cheapest discriminating check. Update the table. Discard hypotheses with contradicting evidence. One change per experiment.
5. Narrow the location:
   - Recent regression: `git log -p -- <path>` and `git blame` on the failing lines. Do not run `git bisect` without asking (it changes HEAD, S2).
   - Wrong value: print or inspect values at the boundaries between steps, halving the pipeline each time.
   - Intermittent: look for shared state, ordering, time, randomness, resource limits. Run the repro in a loop of 20 and record the failure rate.
6. Temporary instrumentation goes in repro scripts or is clearly marked `DEBUG-TMP`. Every marker is removed before the end. Check with `grep -rn "DEBUG-TMP"`.
7. State the root cause as one sentence: "<file:line> does X when Y, which causes Z." Back it with: the check that confirms it and one check that excludes the nearest alternative.
8. Blast radius: grep for the same pattern elsewhere. List other call sites and data states affected.
9. Specify the minimal fix (what to change and why it is the smallest). Specify the regression test: input, expected output, location.
10. Output a ROOT CAUSE REPORT (format in agent `debugging-specialist`).

## Tools by stack (use only what is installed; check with `which`)
- Go: `go test -run <T> -v -race`, `dlv`, pprof.
- C and C++: `gdb` or `lldb` with a backtrace, AddressSanitizer or UndefinedBehaviorSanitizer builds, `valgrind`.
- Python: `pytest -x -vv --pdb`, `python -X faulthandler`, `python -m trace`.
- JavaScript and Node: `node --inspect-brk`, `--trace-warnings`, `--trace-uncaught`, test runner single-test mode.
- Rust: `RUST_BACKTRACE=1`, `cargo test <name> -- --nocapture`.
- Java: `jstack`, `jcmd`, remote debugger flags, `-Xlog`.
- PostgreSQL: `EXPLAIN (ANALYZE, BUFFERS)` on a scratch database, `pg_stat_activity`, server logs.
- Linux: `strace -f -tt`, `ltrace`, `lsof`, `ss -tpn`, `dmesg`, `journalctl`, `ulimit -a`, `/proc/<pid>/status`.

## Never
No fix by retry, sleep, broad catch, or disabling the failing test. No theory presented as cause without a confirming check.
