---
name: audit-security
description: "Security audit workflow: map attack surfaces, inspect trust boundaries, find and validate vulnerabilities with evidence, assign severity, recommend fixes, and re-audit after fixes. Use for security reviews of a repository, module or change."
---
# Workflow: security audit

Run by agent `principal-orchestrator` with agent `security-auditor`. Read-only unless the user requests fixes.

| Step | Agent | Skill | Output | Gate |
|---|---|---|---|---|
| 0 Setup | orchestrator | `task-state-protocol` | task folder | saved |
| 1 Context | orchestrator | `repo-exploration` | CONTEXT.md | stack and entry-point candidates known |
| 2 Attack surface | `security-auditor` | `security-auditing` | surface list | every entry point listed with caller and trust level |
| 3 Trust boundaries | `security-auditor` | `security-auditing` | boundary lines | each boundary has the data and checks crossing it |
| 4 Find | `security-auditor` (one per module, parallel allowed, max 3) | `security-auditing` | candidates | each candidate has location and hypothesis |
| 5 Validate | `security-auditor` | `security-auditing` | labeled findings | each is CONFIRMED, LIKELY or THEORETICAL with a source-to-sink path |
| 6 Severity | `security-auditor` | `security-auditing` | ranked findings | rubric applied, THEORETICAL at most LOW |
| 7 Fixes | `security-auditor` recommends | | fix specifications | each fix names function and safe API |
| 8 Apply (only if the user asked) | `implementation-engineer`, `test-engineer` | `feature-development`, `test-driven-development` | fixes and tests | tests show the exploit input is rejected |
| 9 Re-audit | `security-auditor` (fresh context) | `security-auditing` | closure report | every fixed finding re-traced as closed, no new issue |
| 10 Report | orchestrator | | final report | `not_checked` and NOT RUN tools listed |

## Rules
- Dependency and secret scans use installed tools only. Missing tools are reported as NOT RUN.
- Never print secret values. Never test against external systems.
