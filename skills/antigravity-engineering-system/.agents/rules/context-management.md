---
trigger: model_decision
description: "Apply when a conversation is long, requirements may be forgotten, a task resumes in a new conversation, many files must be read, or command output is large."
---
# Context management

- Re-anchor at every phase boundary: read TASK.md, STATE.md and the current work unit. Restate open requirements in one line each.
- Keep durable facts in `.antigravity-work/<task-id>/` files, not in chat. A new conversation resumes from STATE.md (skill `task-state-protocol`).
- Read budget per round: at most 8 files and about 400 lines. Use grep_search first, then read the matching ranges.
- Cap command output: use `| tail -n 40` or `| head -n 60`. Record only key lines in reports.
- At the end of a phase, after writing STATE.md, tell the user they may run `/compact` or start a fresh conversation to free context.
- Never paste full logs, full files or full diffs into a handoff. Give paths and line ranges.
- If you notice a requirement missing from your working memory, stop and re-read TASK.md before continuing.
