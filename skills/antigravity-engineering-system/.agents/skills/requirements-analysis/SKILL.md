---
name: requirements-analysis
description: "Turns a request into a numbered requirements ledger with acceptance checks, edge cases, assumptions and non-goals. Use before designing or coding any feature, fix or refactor, and whenever requirements are vague."
---
# Requirements analysis

Output: `.antigravity-work/<task-id>/TASK.md` from `.agents/skills/task-state-protocol/templates/TASK.md`.

## Procedure
1. Copy the user's request verbatim into TASK.md under "Original request".
2. Extract requirements as R1, R2, ... One testable statement each. Use "must" for required, "should" for optional.
3. For each requirement write an acceptance check: an observable result or a command with expected output. A requirement without a check is rewritten until it has one.
4. Edge-case sweep. For each requirement ask the 7 questions and write only the ones that apply:
   - Input: empty, null, zero, huge, malformed, wrong type, unicode, duplicates?
   - State: first use, repeated use, partial state, stale state?
   - Concurrency: simultaneous callers, ordering, retries, idempotency?
   - Failure: dependency down, timeout, disk full, permission denied, partial write?
   - Scale: large data, slow path, memory growth?
   - Security: who may call it, what input is hostile, what data is sensitive?
   - Compatibility: existing callers, stored data, API consumers, config files?
5. Resolve ambiguity from the repository first: existing behavior, tests, docs, comments, git log of the area.
6. Triage what remains:
   - BLOCKING: the answer changes public behavior, stored data or security. Collect into one question block for the user.
   - NON-BLOCKING: choose the conservative option, record it as assumption A1, A2, ... and proceed.
7. Write non-goals: things a reader might expect that are explicitly out of scope.
8. Set the definition of done: all R checks pass, reviewer verdict APPROVE, full diff inspected, no unrelated changes.

## Quality bar
- Every requirement is testable. Every assumption is numbered. No requirement is hidden in prose.
- Never invent requirements the user did not ask for. Never drop one silently.

## Escalation
Two or more BLOCKING questions or any security-sensitive ambiguity: stop and ask the user before designing.
