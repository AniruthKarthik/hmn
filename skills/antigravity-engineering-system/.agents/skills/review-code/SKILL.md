---
name: review-code
description: "Code review workflow: inspect the diff, trace execution paths, check correctness, security, performance and test coverage using independent read-only reviewers, then consolidate ranked findings. Use when the user asks to review changes, a branch, a pull request or specific files."
---
# Workflow: code review

Run by agent `principal-orchestrator`. All reviewers are read-only. No code is changed in this workflow unless the user then asks for fixes.

| Step | Agent | Output | Gate |
|---|---|---|---|
| 0 Setup | orchestrator | task folder (`task-state-protocol`) | saved |
| 1 Scope | orchestrator | diff range, `git diff --stat`, area split | every changed file assigned to a review area |
| 2 Context | orchestrator | CONTEXT.md (`repo-exploration`, light mode: commands and conventions only) | commands known |
| 3 Review | `senior-code-reviewer` (one per area, parallel allowed) | REVIEW REPORT | each area has a verdict |
| 4 Security | `security-auditor` | SECURITY REPORT | only if trust boundaries are touched |
| 5 Performance | `performance-engineer` | PERFORMANCE REPORT | only if hot paths, queries or locks are touched |
| 6 Consolidate | orchestrator | FINDINGS.md | duplicates merged, sorted by severity, each BLOCKER or MAJOR has file, line and scenario |
| 7 Report | orchestrator | final review to the user | verdict, findings, NOT RUN list |

## Rules
- Split areas by directory or module so reviewers do not repeat work. Maximum 3 parallel reviewers.
- Reviewers form findings from the diff and TASK.md first (when a spec exists). If there is no spec, the orchestrator writes a 3-line intent statement from the commit messages or the user's description.
- Verdict rule: any BLOCKER means BLOCK. Any MAJOR means REQUEST_CHANGES. Otherwise APPROVE.
- Offer next actions: apply fixes through workflow `fix-bug` or `new-feature`. Do not apply them unasked.
