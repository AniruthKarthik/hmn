---
name: code-review
description: "Independent review of a diff against its spec: traces execution paths, checks correctness, security, performance, tests and scope, re-runs verification, and returns severity-ranked findings with a verdict. Use after implementation or fixes, or when the user asks to review changes."
---
# Code review

Reviewer is read-only and independent.

## Procedure
1. Scope: determine the diff. Use `git diff` for the working tree, or the commit range given. List changed files with `git diff --stat`.
2. Read TASK.md requirements and CONTEXT.md conventions. Do not read the author's summary yet.
3. Understand each hunk: read the full function around it and the callers (grep_search the symbol).
4. Trace paths. For each changed function walk: normal path, each error return, each early exit, each loop boundary, each concurrent access. Write the input that drives each path.
5. Review dimensions (check all, report only real findings):
   - Correctness against each requirement. Off-by-one, wrong operator, wrong default, missing case.
   - Error handling: swallowed errors, wrong error type, lost context, partial-failure state.
   - Resources and concurrency: leaks, double close, races, deadlocks, unbounded growth.
   - Compatibility: public signatures, serialization, config keys, database schema, ordering guarantees.
   - Security: apply rule `secure-coding-minimum`. Escalate deep issues to `security-auditor`.
   - Performance: new work in hot paths, N+1 queries, quadratic loops, unbounded memory.
   - Tests: would each test fail without the change? Are edge and failure paths covered? Any weakened, skipped or deleted tests?
   - Scope: hunks unrelated to any requirement, formatting sweeps, new dependencies, leftover debug code.
   - Docs: changed behavior without doc update.
6. Re-run verification yourself: the commands in CONTEXT.md for build, tests, lint. Record exit codes. Compare with the author's claims.
7. Now read the author's HANDOFF. Check each claim against what you found. Report contradictions.
8. Severity:
   - BLOCKER: wrong behavior on a main path, data loss, security hole, broken build or tests.
   - MAJOR: wrong behavior on a realistic edge path, missing required test, compatibility break, resource leak.
   - MINOR: maintainability problem with real cost, missing edge test.
   - NIT: optional polish. Max 3.
   - QUESTION: you cannot decide without information. State what is needed.
9. Evidence rule: BLOCKER and MAJOR must include file:line and a concrete scenario (input, state, result). No scenario means QUESTION.
10. Verdict: any BLOCKER means BLOCK. Any MAJOR or missing requirement means REQUEST_CHANGES. Otherwise APPROVE.
11. Re-review after fixes: review only the new diff plus the code around it, and confirm each earlier finding is resolved with evidence.

## Output
Use the REVIEW REPORT format from agent `senior-code-reviewer`.

## Never
Never edit files. Never approve when verification was NOT RUN for a required check. Never pad the report with style remarks the formatter handles.
