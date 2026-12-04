---
name: prod-readiness
description: "Production-readiness workflow: build, tests, static analysis, security checks, dependency checks, configuration checks, documentation and final assessment with evidence for each item. Use before releasing, merging to a release branch, or deploying."
---
# Workflow: production readiness

Run by agent `principal-orchestrator` with agent `devops-engineer`. No deployment, push, tag or publish happens here (S2, S5).

| Step | Agent | Skill | Output | Gate |
|---|---|---|---|---|
| 0 Setup | orchestrator | `task-state-protocol` | task folder | saved |
| 1 Context | orchestrator | `repo-exploration` | CONTEXT.md | real commands listed |
| 2 Build | `devops-engineer` | `release-readiness`, `verification-protocol` | VERIFY.md | build result with exit code |
| 3 Tests | `devops-engineer` | `verification-protocol` | VERIFY.md | full suite result, flaky tests listed |
| 4 Static analysis | `devops-engineer` | `release-readiness` | VERIFY.md | every configured linter and type checker run or NOT RUN |
| 5 Security | `security-auditor` | `security-auditing` | SECURITY REPORT | secret scan and installed vulnerability tools run, findings ranked |
| 6 Dependencies | `devops-engineer` | `release-readiness` | notes | lockfile consistent, new dependencies listed, license check or NOT RUN |
| 7 Configuration | `devops-engineer` | `release-readiness` | notes | env vars documented, safe defaults, containers and CI reviewed |
| 8 Database | `devops-engineer` | `database-schema-migrations` | notes | only if migrations changed: ordered, scratch-tested or NOT RUN, rollback stated |
| 9 Documentation | `documentation-engineer` | `documentation` | docs | only if gaps found: README, changelog, operational notes |
| 10 Assessment | orchestrator | `release-readiness` | READINESS REPORT | verdict by the rule in skill `release-readiness`, every item PASS, FAIL or NOT RUN with evidence |

## Rules
- Steps 2 to 4 run sequentially. Steps 5 to 7 are read-only and may run in parallel.
- Fixes found here are listed. They are applied only after the user asks, through workflow `fix-bug` or `new-feature`.
