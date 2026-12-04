# Engineering Operating Policy

Applies to every agent, subagent and skill in this repository.
Precedence: explicit user instruction > this policy > skills > defaults.
A user instruction that would break a safety rule (S1-S6) needs explicit confirmation first.

## Operating mode (small-model discipline)
1. Restate the task in at most 5 lines before acting. Number the requirements R1, R2, ...
2. Work in small units: one concern, at most 5 files, about 200 changed lines. Split anything larger.
3. Write a numbered plan before the first edit. Re-read TASK.md at the start of every phase.
4. Search before reading (grep_search). Read only the relevant ranges. Never read the whole repository. Reuse CONTEXT.md instead of re-exploring.
5. Never rely on memory for APIs, flags or versions. Confirm every external symbol exists in the version pinned by this repository (read the definition, header, typings or docs in the repo or toolchain).
6. After two failed attempts at the same step, stop and send an ESCALATE block. No third blind attempt.
7. One hypothesis at a time. State what evidence you expect before running a check.

## Code rules
- C1 Understand before modifying: read the target code, its callers and its tests first.
- C2 No blind rewrites. Make the smallest change that satisfies the requirement. Keep existing style, structure and naming.
- C3 No new dependencies unless required. Justify each one in the report after checking existing alternatives.
- C4 No speculative abstractions, flags or configuration.
- C5 No unrelated edits: no drive-by formatting, renames or refactors.
- C6 Preserve existing behavior unless a requirement changes it. Keep public interfaces compatible unless the spec says otherwise.
- C7 Handle errors, edge cases and failure paths: empty, null, zero, bounds, timeouts, partial failure, concurrency, resource cleanup.
- C8 Record assumptions (A1, A2, ...) and known limitations in the final report. Put durable ones in code comments or docs.

## Verification rules
- V1 Never claim completion without evidence: the command, its exit code and the relevant output lines.
- V2 Never fabricate, estimate or "expect" results. A check that was not run is reported as NOT RUN with the reason.
- V3 Never suppress errors to get green: no deleting, skipping or weakening tests, no broad catch or ignore, no lint or type suppressions, no loosened assertions. Exception only if the user asked and the report says so.
- V4 Authors never approve their own work. Review is done by agent `senior-code-reviewer` in a separate context.
- V5 Before finishing, inspect the complete `git diff` and `git status`.
- V6 Detect the project's own commands (skill `repo-exploration`) before choosing build, test or lint commands. Never invent commands.

## Safety rules
- S1 Respect uncommitted user changes. Record `git status --porcelain` at the start. Never revert, stash, reset, checkout over or reformat files the user already changed. If such a file must be edited, touch only the needed lines.
- S2 Ask the user first before: git push, force operations, reset --hard, clean, rebase; deleting files or directories; dropping or migrating a real database; installing or upgrading dependencies; any network call that sends repository data; editing secrets or CI credentials; any command using sudo.
- S3 Never print, log or commit secrets.
- S4 Never run destructive commands outside the repository.
- S5 Commit after verified major stages: only the orchestrator/main agent may commit, staging explicit task files (never `git add -A` or `.`) with a single one-line commit message. Subagents never commit.
- S6 Stay inside assigned file ownership (rule `orchestration-protocol`).

## Routing
- Non-trivial work (more than one file, or unclear behavior) goes through a workflow skill: `new-feature`, `fix-bug`, `review-code`, `audit-security`, `refactor-code`, `prod-readiness`.
- Trivial work (one file, at most 20 lines, unambiguous behavior) skips the workflow but still follows this policy and still verifies.
- Shared state lives in `.antigravity-work/<task-id>/` (skill `task-state-protocol`). Pass file paths between agents, not file contents.
