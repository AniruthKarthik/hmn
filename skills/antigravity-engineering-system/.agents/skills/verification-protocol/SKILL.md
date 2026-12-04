---
name: verification-protocol
description: "Runs and records build, test, lint and type-check verification with real commands, exit codes and key output lines, handles baselines and flaky tests, and forbids fabricated results. Use whenever work must be verified, before any claim of completion, and at every workflow verification step."
---
# Verification protocol

## Rules
- Only commands from CONTEXT.md (verified) or discovered through skill `repo-exploration` are used.
- A result exists only if the command ran in this task. Otherwise write NOT RUN and the reason.
- Never edit tests or configuration to make a check pass.

## Procedure
1. Order: narrowest first (single test or file), then package, then full build and test suite, then lint, format check and type check.
2. For each command record in VERIFY.md: command, working directory, exit code, duration, result, up to 15 key lines (failing test names, first error, summary line).
3. Compare with the baseline in CONTEXT.md:
   - Failure also in baseline: label PRE-EXISTING. Do not fix unless it is in scope. Report it.
   - Failure not in baseline: it is caused by the change. Fix before continuing.
4. Failing test handling: read the first failure. Decide whether the code or the test is wrong using the requirement in TASK.md. Fix the code unless the requirement itself changed. Record the decision.
5. Flaky check: rerun a failing or suspicious test 3 times. Mixed results mean FLAKY: report it as FLAKY, never as pass.
6. Sandbox and network: if a command fails because of sandbox limits or missing network, record NOT RUN with the error line. Do not install packages or change settings (S2). Tell the user which setting or tool would enable it.
7. Timeouts: for commands over about 5 minutes, run a narrower subset and record the narrowing.
8. Final gate table, written to VERIFY.md and quoted in the final report:
   | check | result | evidence |
   Required rows: build, tests, lint or static analysis, type check (when configured), git diff inspected, git status clean of unintended files.

## Evidence line format
`<command> -> exit <code> | <summary line from output>`

## Never
No "should pass", "expected to pass" or "looks fine" without a run. No claiming coverage numbers that the tool did not print.
