---
name: release-readiness
description: "Runs a production-readiness assessment: build, tests, static analysis, security checks, dependency and license checks, configuration, container and CI checks, migrations, documentation, observability and rollback, with evidence for each item. Use before a release, merge to main, or deployment."
---
# Release readiness

Each item ends as PASS, FAIL or NOT RUN with evidence (command, exit code, key output line). Missing evidence is NOT RUN, never PASS.

## Checklist
1. Clean state: `git status --porcelain` shows only intended changes. Branch and base known.
2. Build: clean build with the project's real command (from CONTEXT.md). Warnings recorded.
3. Tests: full test suite. Compare with baseline. Flaky tests listed separately.
4. Static analysis: every configured linter, formatter check and type checker. Use the repository's configuration only.
5. Security: secret scan (patterns for keys, tokens, private key headers), installed vulnerability tools (npm audit, pip-audit, cargo audit, govulncheck, mvn dependency-check), and a `security-auditor` report when trust boundaries changed.
6. Dependencies: lockfile consistent with manifest, no unpinned or git-URL dependencies without reason, new dependencies justified, license check with the project's tool if present.
7. Configuration: all required environment variables documented, safe defaults, debug flags off, no secrets in files, config validation on startup.
8. Containers (if Dockerfile exists): pinned base image, non-root USER, multi-stage, `.dockerignore`, no secrets in layers, health check. Run hadolint if installed.
9. CI: workflows exist, run the same checks as local, permissions minimal. Compare local commands with CI steps.
10. Database: migrations ordered, tested on scratch database, rollback or restore plan present (skill `database-schema-migrations`).
11. Compatibility: breaking changes listed, API contract tools run (rule `api-contracts`).
12. Documentation: README, changelog and operational notes updated for the change.
13. Observability: logs for failure paths, health endpoint or equivalent, metrics for critical paths where the project already has them.
14. Rollback: written steps to revert code and data. Time to revert estimated.

## Verdict
- READY: no FAIL, no NOT RUN on items 2, 3, 5.
- READY_WITH_RISKS: no FAIL on items 2 and 3, other gaps listed with owners.
- NOT_READY: any FAIL on items 2, 3, 5, 10, or any CRITICAL or HIGH security finding.

## Never
Never deploy, push, tag or publish (S2, S5). Never install tools to make a check run. Never convert NOT RUN into PASS.
