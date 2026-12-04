---
trigger: model_decision
description: "Apply when delegating work to subagents, assigning file ownership, writing or reading handoffs, running work in parallel, resuming a task, or escalating uncertainty."
---
# Orchestration protocol

## Who delegates
Only agent `principal-orchestrator`, or the main agent acting in that role, calls invoke_subagent. Specialists never spawn subagents. They return a HANDOFF block.

## Delegation brief (self-contained, at most 40 lines)
Subagents start with an empty context. Every brief contains:
1. Task id and the path `.antigravity-work/<task-id>/TASK.md`.
2. Work unit id, goal in 3 lines, requirement ids covered.
3. Files owned (may edit) and files read-only.
4. Acceptance checks as exact commands taken from CONTEXT.md.
5. The skill to follow, by name.
6. The required output: a HANDOFF block.
Give paths and line ranges. Do not paste file contents.

## Parallelism test
Run work units in parallel only if ALL are true:
- Owned file sets are disjoint (check OWNERSHIP.md).
- No unit consumes an interface that another unit is still creating.
- No two units touch the same lockfile, generated file, migration directory or test fixture.
- Each unit can be verified on its own.
If any condition fails, run sequentially. Read-only units (exploration, audits, reviews of different modules) may always run in parallel. A review never runs while the reviewed files are still being edited.
If overlap is unavoidable, start the subagent with workspace option `branch` (isolated Git worktree) and merge results one at a time.

## Ownership
OWNERSHIP.md maps every file or directory to exactly one agent for the current phase. An agent that needs a file it does not own stops and returns NEEDS_DECISION. It does not edit. Only the orchestrator changes ownership.

## HANDOFF format
```
HANDOFF
task: <task-id>  unit: <WU id>  from: <agent>  to: principal-orchestrator
status: DONE | BLOCKED | NEEDS_DECISION
summary: <at most 5 lines>
requirements: R1 done, R2 partial
files_changed: <path (+added/-removed)>
evidence: <command> -> exit <code> | <key output line>
assumptions: A1 ...
risks_open: ...
next: <one action>
```

## Escalation
Send an ESCALATE block when: a requirement is ambiguous in a way that changes public behavior, data or security; an assumption is still unverified after two checks; the same check failed twice; the change needs files outside ownership; instructions conflict; or the unit grows beyond 5 files.
```
ESCALATE
task: <id>  from: <agent>
blocker: <one line>
verified: <what was checked, with evidence>
options: <2-3 choices with trade-offs>
recommendation: <one choice>
```
