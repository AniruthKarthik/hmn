---
name: database-schema-migrations
description: "Designs database schemas, queries and safe migrations with expand and contract rollout, locking awareness for PostgreSQL and other databases, batched backfills, rollback plans and scratch-database testing. Use for schema changes, new tables or indexes, data backfills and query changes."
---
# Database schema and migrations

## Procedure
1. Detect the migration tool and layout (flyway, liquibase, alembic, goose, golang-migrate, prisma, knex, diesel, sqlx, Django, Rails, plain SQL). Reuse it. Do not introduce another.
2. Read the current schema from migrations or a schema dump. List affected tables, constraints, indexes, and every query that touches them (grep_search).
3. Schema design checklist: primary key on every table, foreign keys with explicit ON DELETE behavior, NOT NULL and CHECK where the domain requires them, appropriate types (exact numeric for money, timestamptz for instants, UUID or bigint keys per project convention), index for each frequent filter, join or sort column, uniqueness enforced in the database.
4. Choose the rollout. Use expand then contract:
   - Expand: add nullable columns, new tables, new indexes. Old code keeps working.
   - Migrate: backfill in batches (for example 1000 rows per transaction), idempotent, resumable.
   - Switch: deploy code that uses the new structure.
   - Contract: remove old structures in a later release.
5. PostgreSQL lock rules: `CREATE INDEX CONCURRENTLY` (outside a transaction), set `lock_timeout` and `statement_timeout` for DDL, add NOT NULL via `CHECK (col IS NOT NULL) NOT VALID` then `VALIDATE CONSTRAINT`, add foreign keys `NOT VALID` then validate, avoid column type changes that rewrite large tables, avoid adding a volatile default on a large existing table.
6. Reversibility: write the down migration or state "irreversible" with the reason and a restore plan.
7. Query review: parameterized statements only, no N+1 patterns, bounded result sets, explicit column lists, transactions as short as possible, isolation level justified.
8. Test only on a scratch database (a local or containerized instance created for this task). Apply up, check schema, run the application tests, apply down if reversible. Never run against real data (S2). If no scratch database is available, report NOT RUN and review SQL by reading.
9. Write the migration plan in PLAN.md: ordered steps, locks taken, expected duration class, rollback steps, code deploy order.

## Never
Never edit an applied migration. Never drop or rename a column in the same release that stops using it. Never backfill a large table in one transaction.
