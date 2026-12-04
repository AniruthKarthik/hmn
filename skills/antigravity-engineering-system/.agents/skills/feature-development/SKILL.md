---
name: feature-development
description: "Implements one work unit with the smallest correct change, verified APIs, error handling and focused verification. Use when writing or modifying production code for a feature, fix or refactor unit."
---
# Feature development (one work unit)

## Procedure
1. Read the brief. Restate the goal in 3 lines. List owned files. Re-read the unit's requirements in TASK.md.
2. Read before writing: the target code, its direct callers (grep_search for the symbol), and its tests. Note existing patterns for errors, logging and naming.
3. Verify external symbols: for each library function, method, flag or config key you plan to use, open its definition or docs in the repository or toolchain and confirm name, signature and version. Remove any symbol you cannot confirm.
4. Plan: write 3 to 8 numbered steps. Each step names a file and a function.
5. Check the test state. If tests for this unit exist from `test-engineer` (red state), run them now and confirm they fail for the expected reason.
6. Implement step by step. After each step run the narrowest check (compile, type-check, or focused test). Fix before moving on.
7. Self-checklist before reporting:
   - Error paths return or propagate errors. Nothing is swallowed.
   - Resources are released on every path (close, defer, finally, RAII).
   - Inputs at boundaries are validated.
   - Concurrency: shared state is protected or confined.
   - No TODO placeholders, dead code, debug prints or commented-out code left behind.
   - No new dependency, no unrelated edit, formatting limited to touched lines.
8. Run the unit's acceptance commands, then the project's broader fast checks (build, lint, type-check, unit tests of the package).
9. Inspect `git diff` for your owned files. Every hunk must map to a requirement.
10. Return a HANDOFF.

## Stuck ladder
- Same step fails once: re-read the error and the code it points to. Form one hypothesis. Test it.
- Fails twice: stop. Send ESCALATE with the exact command, the output lines and your two hypotheses.
- Needs a file you do not own: return NEEDS_DECISION.

## Never
Never edit tests to match your code. Never catch and ignore to pass. Never add flags or abstractions for hypothetical needs.
