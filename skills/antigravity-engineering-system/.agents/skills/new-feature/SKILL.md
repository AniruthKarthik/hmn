---
name: new-feature
description: "End-to-end feature workflow with gates: explore repository, analyze requirements, design, plan work units, write tests, implement, verify, independent review, fix loop, final verification. Use for any new feature or behavior change spanning more than one file."
---
# Workflow: new feature

Run by agent `principal-orchestrator`. Each step has a gate. Do not advance until the gate passes. Record every completed step in STATE.md.

| Step | Agent | Skill | Output | Gate |
|---|---|---|---|---|
| 0 Setup | orchestrator | `task-state-protocol` | task folder, user-dirty baseline | folder exists, baseline saved |
| 1 Understand repo | orchestrator | `repo-exploration` | CONTEXT.md | real commands listed, baseline run recorded |
| 2 Requirements | orchestrator | `requirements-analysis` | TASK.md | every R has a check, blocking questions asked in one batch |
| 3 Design | `software-architect` | `architecture-design` | DESIGN.md, PLAN.md | every unit at most 5 files, assumptions CONFIRMED or escalated |
| 4 Schedule | orchestrator | rule `orchestration-protocol` | OWNERSHIP.md | no ownership overlap, parallelism test recorded |
| 5 Tests first | `test-engineer` | `test-driven-development` | failing tests per unit | red evidence with the expected failure message |
| 6 Implement | `implementation-engineer` | `feature-development` | code per unit | acceptance commands green, HANDOFF with evidence |
| 7 Verify | orchestrator | `verification-protocol` | VERIFY.md | build, tests, lint pass or PRE-EXISTING only |
| 8 Review | `senior-code-reviewer`, plus others by trigger | `code-review` | review reports | verdict received from a separate context |
| 9 Fix loop | `implementation-engineer`, `test-engineer` | `feature-development` | fixes | each finding closed with evidence, re-review of the delta |
| 10 Docs | `documentation-engineer` | `documentation` | docs | only if behavior, interface or config changed |
| 11 Final | orchestrator | `verification-protocol` | final report | all requirements mapped to evidence, full diff inspected |

## Step notes
- Step 3 may be skipped when the change touches at most 3 files and adds no interface. Write a 5-line plan in PLAN.md instead.
- Step 5 may be merged into step 6 for trivial units. The implementer then writes no tests: `test-engineer` still adds them after.
- Step 6: run units sequentially unless the parallelism test passed. Maximum 3 parallel units.
- Step 8 triggers: `security-auditor` when the diff touches authentication, authorization, input parsing, secrets, crypto, or network code. `performance-engineer` when the diff touches a hot path, queries or locking. Reviews of non-overlapping areas may run in parallel.
- Step 9: maximum 3 loops per finding. Then escalate to the user with the ESCALATE format.
- Stage commits: orchestrator makes a single one-line commit (`git commit -m "<one-line message>"`), staging explicit task files, after verified major stages (Steps 5, 7, 9, and 10 when changed).
- Step 11: re-read TASK.md. For each R write `R# ok (evidence)` or `R# NOT MET`. Run `git status --porcelain` and `git diff`. Every changed file maps to a unit. Compare against the user-dirty baseline.

## Final report
Use the format in agent `principal-orchestrator`.
