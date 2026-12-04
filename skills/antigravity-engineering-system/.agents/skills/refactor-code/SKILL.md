---
name: refactor-code
description: "Refactoring workflow: establish a green baseline, find design problems with evidence, plan incremental steps, implement one step at a time, verify behavioral equivalence, and review. Use for restructuring, decomposition, deduplication and cleanup that must not change behavior."
---
# Workflow: refactoring

Run by agent `principal-orchestrator`.

| Step | Agent | Skill | Output | Gate |
|---|---|---|---|---|
| 0 Setup | orchestrator | `task-state-protocol` | task folder | saved |
| 1 Baseline | orchestrator | `repo-exploration`, `verification-protocol` | CONTEXT.md, VERIFY.md | build and tests green, or failures recorded as PRE-EXISTING |
| 2 Safety net | `test-engineer` | `test-driven-development` | characterization tests | tests pass on unchanged code (evidence) |
| 3 Problems | `software-architect` | `refactoring` | problem list with file, line, cost | each problem has evidence, no style-only items |
| 4 Plan | `software-architect`, orchestrator | `refactoring` | PLAN.md steps | each step is one move, at most 5 files, independently green |
| 5 Execute | `implementation-engineer`, one step at a time | `refactoring`, `feature-development` | code | after each step: full fast tests green, same results as baseline |
| 6 Equivalence | orchestrator | `verification-protocol` | VERIFY.md | tests unchanged, public API signatures unchanged, golden outputs equal, hot-path benchmark parity if measured |
| 7 Review | `senior-code-reviewer` | `code-review` | review report | verdict, plus: does any hunk change behavior? |
| 8 Final | orchestrator | `verification-protocol` | final report | diff inspected, no test modified |

## Rules
- Steps run sequentially. No parallel edits.
- A needed test modification means behavior changes: stop and return NEEDS_DECISION.
- Do not mix feature work or bug fixes into the refactor. Record them as separate follow-ups.
- Stage commits: orchestrator makes a single one-line commit (`git commit -m "<one-line message>"`), staging explicit task files, after verified major stages (Steps 2, 5/6, and 7 when changed).
