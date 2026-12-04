---
name: repo-exploration
description: "Maps an unfamiliar repository and detects its languages, package managers, build system, test runner, linters and conventions before any change is made. Use at the start of every task or when CONTEXT.md is missing or stale."
---
# Repository exploration

Goal: produce `.antigravity-work/<task-id>/CONTEXT.md` (at most 120 lines) so no other agent re-explores the repository.

## Procedure
1. Repository facts: run `git rev-parse --show-toplevel`, `git status --porcelain`, `git log --oneline -5`. Not a git repository: record "no git" and skip git steps.
2. Detect the stack. Run `python3 .agents/skills/repo-exploration/scripts/detect_stack.py --help`, then run it with `--root .` (add `--json` for machine output). If `python3` is missing, try `python`. If neither exists, check marker files by hand: go.mod, Cargo.toml, package.json, pyproject.toml, requirements.txt, pom.xml, build.gradle, CMakeLists.txt, Makefile, Dockerfile, *.proto, migrations directories.
3. Treat the detector output as CANDIDATES. Verify each command you plan to use: read the Makefile target, package.json script or CI step that defines it, or run it with `--help`.
4. Map structure: list top-level directories, find entry points (main functions, server bootstraps, route or RPC registrations, CLI parsers) with grep_search. Name each major module in one line.
5. Learn conventions from 2 or 3 representative files in the area to change: naming, error handling, logging, configuration loading, test layout, dependency injection style.
6. Find the real commands. Priority order: CI workflow steps, then Makefile or task runner targets, then package scripts, then language defaults. Write one exact command each for build, unit test, single-test, lint, format-check, type-check.
7. Record the baseline. Run build and the fastest meaningful test subset once. Record pass or fail per command and list failures that exist before any change (pre-existing).
8. Write CONTEXT.md from `.agents/skills/task-state-protocol/templates/CONTEXT.md`.

## Decision tree
- Monorepo or workspaces (several manifests, workspaces field, go.work, Cargo workspace): scope all commands to the affected package. Record the package path.
- No tests found: write "NO TEST SUITE" in CONTEXT.md. The plan must add a minimal test harness first, using the language's standard tooling.
- Multiple package managers detected: use the one with a lockfile. If several have lockfiles, ask the user (single question).
- Build needs network or missing toolchain: record "BUILD NOT RUNNABLE: <reason>". Do not install anything (S2).

## Stop conditions
Read at most 8 files per round. Stop exploring when you can fill every CONTEXT.md field. Unknown fields are written as "Unknown" with what is needed to find out.
