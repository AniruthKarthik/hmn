---
name: test-driven-development
description: "Designs and writes unit, integration, regression and edge-case tests using the red, green, refactor cycle with deterministic, meaningful assertions. Use when adding tests, writing a regression test for a bug, or working test-first."
---
# Test-driven development

## Cycle
1. RED: write the test from the requirement's acceptance check. Run it. It must fail, and the failure message must show the missing behavior, not a typo or import error. Record the command and key output line.
2. GREEN: the implementer makes it pass with the smallest change. Rerun and record.
3. REFACTOR: only with all tests green. Rerun after each step.

## Test design procedure
1. Find the project's framework and layout in CONTEXT.md. Copy the style of the nearest existing test (naming, helpers, fixtures, table-driven form).
2. Choose the level: unit for pure logic, integration for module or I/O boundaries, regression for a fixed bug. Prefer the lowest level that proves the behavior.
3. Build the case list from the requirement and the edge-case sweep in TASK.md. Add at least: one normal case, one boundary case, one invalid-input case, one failure-path case.
4. Edge-case generator by data type:
   - Numbers: 0, 1, -1, min, max, overflow neighbor, NaN or infinity where applicable.
   - Strings: empty, one char, very long, unicode, whitespace only, injection-looking input.
   - Collections: empty, one element, duplicates, unsorted, very large, nil versus empty.
   - Time: zero value, timezone change, leap day, monotonic jumps. Inject a clock.
   - I/O: missing file, no permission, partial read, closed handle, timeout.
   - Concurrency: parallel callers, ordering, cancellation. Use the language's race or thread tooling when present.
5. Determinism: no sleeps for synchronization, no real network, no dependence on wall clock, ordering of maps, or shared global state.
6. Assertions must be specific: compare exact values or error kinds. Avoid assertions that cannot fail (asserting a mock was called with itself, asserting no error on code that never errors).
7. Mutation sanity check for new tests: temporarily make a one-line breaking edit in the code under test, run the test, confirm it fails, then reverse that exact edit and confirm it passes. Record both runs. Skip if the code is not in your ownership and ask the orchestrator to run it.
8. Run the new tests 3 times. Any inconsistent result is FLAKY: report it, do not mark as pass.
9. Coverage: run the project's coverage tool only if it already exists. Report only printed numbers.

## Never
No deleted, skipped, commented-out or loosened tests. No test-only branches in production code. No new test dependencies without asking.
