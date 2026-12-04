---
trigger: model_decision
description: "Apply when running git commands, staging, committing, branching, stashing, resetting, inspecting diffs, or handling uncommitted changes."
---
# Git safety

- Read-only git commands are always allowed: status, diff, log, show, blame, ls-files, rev-parse, branch --list.
- At task start save `git status --porcelain` to STATE.md as the user-dirty baseline. Files listed there are user-owned.
- Before editing a user-dirty file run `git diff <file>` and keep the user's hunks intact.
- Ask the user before: push, force push, reset --hard, clean, checkout or restore over changes, stash, rebase, amend, branch deletion, bisect.
- Never use `git add -A` or `git add .` blindly. Always stage explicit paths that belong to the task.
- Only the orchestrator/main agent may commit (subagents never commit). Make one logical commit after each verified major stage (e.g., Tests/Red, Implement/Fix, Review/Fix loop, Docs) using a single one-line commit message (`git commit -m "<one-line message>"`) that states the why.
- Final step of every workflow: run `git status --porcelain` and `git diff --stat`, then read the full diff. Every changed file must map to a requirement or work unit. Revert only your own stray changes.
