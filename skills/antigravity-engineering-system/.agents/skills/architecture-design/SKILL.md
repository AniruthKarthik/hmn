---
name: architecture-design
description: "Designs a minimal change that fits the existing architecture, with interfaces, data flow, failure modes, compatibility and a work-unit plan. Use before implementing changes that touch more than 3 files, add an interface, change a data model, or cross a module boundary."
---
# Architecture design

Outputs: `DESIGN.md` and `PLAN.md` in `.antigravity-work/<task-id>/`.

## Procedure
1. Current state: trace the existing flow for the affected feature from entry point to storage or output. List files and functions with line ranges. Do not design before this trace exists.
2. Constraints: list what must not change (public API, schema, wire format, performance budget, supported platforms).
3. Options: only when a real choice exists, write 2 options with benefits, costs and risks. Pick one and give the reason. If one option is obviously the smallest change, say so and stop.
4. Interfaces: for every new or changed boundary write the signature, parameter and return types, error values, invariants, thread-safety and compatibility impact.
5. Data and control flow: numbered steps for the main path and each failure path.
6. Failure modes: for each external call or shared resource list timeout, partial failure, retry safety, cleanup.
7. Security and data: boundaries crossed, inputs trusted or not, sensitive data, authorization checks.
8. Migration and compatibility: data migration, config changes, deprecation path, rollout and rollback.
9. Test strategy: which requirements are covered by unit, integration or regression tests, with names.
10. Work units in PLAN.md. Each unit: id, goal, owned files (at most 5), interfaces it consumes or produces, dependencies on other units, acceptance commands. Order by dependency.
11. Revalidate: for every assumption in the design, re-open the code and confirm it. Mark each CONFIRMED or ASSUMED.

## Anti-over-engineering checklist (all must be answered NO)
- Does the design add a layer, interface or config option with only one user?
- Does it introduce a dependency that the standard library or existing code can replace?
- Does it change code that no requirement touches?
- Does it generalize beyond TASK.md?

## Stop conditions
An ASSUMED item that affects public behavior, data or security: return NEEDS_DECISION.
