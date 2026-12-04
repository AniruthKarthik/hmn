---
name: fix-bug
description: "Bug-fix workflow with gates: reproduce, identify root cause, analyze blast radius, write a failing regression test, apply a minimal fix, verify, independent review. Use for failing tests, crashes, wrong results and regressions."
---
# Workflow: bug fix

Run by agent `principal-orchestrator`.

| Step | Agent | Skill | Output | Gate |
|---|---|---|---|---|
| 0 Setup | orchestrator | `task-state-protocol` | task folder, baseline | saved |
| 1 Context | orchestrator | `repo-exploration` | CONTEXT.md | commands and baseline recorded |
| 2 Reproduce and root cause | `debugging-specialist` | `debugging` | ROOT CAUSE REPORT | exact repro command with failing output, root cause at file and line, alternatives excluded |
| 3 Spec | orchestrator | `requirements-analysis` | TASK.md | R1 bug no longer occurs, R2 listed regression areas unchanged, blast radius included |
| 4 Red | `test-engineer` | `test-driven-development` | regression test | test fails for the root-cause reason (evidence) |
| 5 Fix | `implementation-engineer` | `feature-development` | minimal fix | regression test green, nothing else changed |
| 6 Verify | orchestrator | `verification-protocol` | VERIFY.md | no new failures vs baseline |
| 7 Review | `senior-code-reviewer` | `code-review` | review report | verdict, plus the question: root cause or symptom? is the fix minimal? |
| 8 Fix loop | as needed | | | maximum 3 loops |
| 9 Final | orchestrator | `verification-protocol` | final report | full diff inspected |

## Rules
- Step 2 cannot be skipped. A fix without a confirmed root cause is rejected.
- Not reproducible after 3 attempts: stop and ask the user for environment details.
- Step 5 touches only files named in the root cause report plus the regression test. Similar bugs found in the blast radius are reported, not fixed, unless the user agrees.
- Never silence the symptom: no broad catch, retry, sleep, or removal of the failing test.
- Stage commits: orchestrator makes a single one-line commit (`git commit -m "<one-line message>"`), staging explicit task files, after verified major stages (Steps 4, 6, and 8 when changed).
