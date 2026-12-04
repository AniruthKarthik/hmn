---
name: refactoring
description: "Improves internal structure without changing behavior: establishes a green baseline, identifies concrete design problems, plans small reversible steps, verifies behavioral equivalence after each step. Use for cleanup, decomposition, deduplication, renames and restructuring requested as refactoring."
---
# Refactoring

Rule: behavior change and structure change never share a step.

## Procedure
1. Baseline: run build and tests. All must pass, or failures must be recorded as pre-existing. Save results to VERIFY.md.
2. Safety net: check coverage of the code to restructure. If behavior is not covered, write characterization tests first (assert current outputs, including quirks) through `test-engineer`. Commit-sized: tests alone first.
3. Find concrete problems with evidence, not taste:
   - Functions longer than about 60 lines or nesting deeper than 3: grep and measure.
   - Duplicated blocks: same logic in 3 or more places.
   - God types or files with unrelated responsibilities.
   - Parameter lists longer than 5, boolean flag parameters that switch behavior.
   - Cyclic dependencies between modules.
   - Primitive obsession and repeated validation of the same data.
   Each problem is recorded with file, line and the cost it causes (bug risk, change friction).
4. Choose the smallest set of moves that remove the stated problems: extract function, rename, move, inline, introduce parameter object, introduce interface at an existing seam, replace conditional with polymorphism only when 3 or more branches repeat.
5. Plan steps. Each step: a single move, at most 5 files, leaves build and tests green, can be reverted alone. Write the step list in PLAN.md.
6. Execute one step at a time through `implementation-engineer`. After each step run the full fast test set and compare with the baseline.
7. Behavioral equivalence checks, as available: unchanged tests pass, golden-output comparison before and after, public API signature diff (exported symbols unchanged), benchmark parity for hot paths.
8. Review by `senior-code-reviewer` with this extra question: does any hunk change behavior?

## Stop conditions
A test needs modification to pass: stop. That is a behavior change. Return NEEDS_DECISION.
The step grows beyond 5 files: split it.

## Never
No mixed refactor and feature work. No renaming public symbols without checking all callers and exported APIs. No formatting sweeps outside touched code.
