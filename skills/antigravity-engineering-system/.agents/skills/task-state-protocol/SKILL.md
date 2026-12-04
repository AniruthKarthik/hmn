---
name: task-state-protocol
description: "Defines the shared task folder, state files, templates, ownership table, handoff rules and resume procedure that let multiple agents coordinate without losing requirements. Use when starting, resuming, delegating or finishing any multi-step engineering task."
---
# Task state protocol

Shared state lives in `.antigravity-work/<task-id>/` at the repository root. It is the single source of truth between agents and between conversations.

## Create a task folder (orchestrator only)
1. `task-id` = `YYYYMMDD-<short-slug>`, for example `20261122-add-rate-limit`.
2. Run: `mkdir -p .antigravity-work/<task-id> && printf '*\n' > .antigravity-work/.gitignore`
   The folder ignores itself, so it never enters commits.
3. Copy templates from `.agents/skills/task-state-protocol/templates/` as needed: TASK.md, CONTEXT.md, PLAN.md, OWNERSHIP.md, STATE.md, VERIFY.md, FINDINGS.md. Fill in; delete unused sections.
4. Record in STATE.md the user-dirty baseline: output of `git status --porcelain`.

## File roles and writers
| File | Purpose | Writer |
|---|---|---|
| TASK.md | Request, requirements R#, assumptions A#, non-goals, definition of done | orchestrator |
| CONTEXT.md | Repo map, stack, real commands, conventions, baseline | orchestrator |
| DESIGN.md, PLAN.md | Design and work units WU# | software-architect, orchestrator |
| OWNERSHIP.md | File to agent mapping for the current phase | orchestrator only |
| STATE.md | One line per phase and decision log | orchestrator only |
| VERIFY.md | Commands run with exit codes and key lines | orchestrator (reviewers report their own runs in reports) |
| FINDINGS.md | Consolidated review findings with status | orchestrator |
| repro/, perf/ | Scratch scripts and baselines | debugging-specialist, performance-engineer |

Specialists return a HANDOFF block in their final message. The orchestrator copies the essentials into STATE.md. Specialists never edit STATE.md, OWNERSHIP.md or TASK.md.

## Size caps (keep files cheap to re-read)
TASK.md 80 lines. CONTEXT.md 120 lines. STATE.md grows one line per phase. VERIFY.md keeps at most 15 lines per command.

## Resume procedure (new conversation or after /compact)
1. List `.antigravity-work/` and pick the latest task folder that has no `DONE` line in STATE.md.
2. Read STATE.md, TASK.md, then PLAN.md and OWNERSHIP.md.
3. Run `git status --porcelain` and compare with the baseline. Differences are either task changes or new user changes. Do not touch new user changes.
4. Continue at the first phase without a completion line.

## Role-switch mode (when subagents cannot be invoked)
If invoke_subagent is unavailable, run each role in a fresh conversation. Select the agent in the agent picker where one exists, or start the message with: "Act as the agent defined in .agents/agents/<name>.md. Task folder: .antigravity-work/<task-id>/. Unit: <WU id>." Reviews must always run in a new conversation. Pass results through files in the task folder.

## Finish
Last STATE.md line: `DONE <date> <result>`. Leave the folder in place for audit. It is ignored by Git.
