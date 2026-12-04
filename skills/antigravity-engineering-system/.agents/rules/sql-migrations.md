---
trigger: glob
globs: "*.sql, **/migrations/**, **/migrate/**, **/db/migrate/**"
description: "Database migration safety, with PostgreSQL specifics."
---
# SQL and migrations
- Never edit a migration that has already been applied or released. Add a new one.
- Use expand then contract: add new structures, backfill in batches, switch code, remove old structures in a later release.
- PostgreSQL: create indexes on existing tables with CONCURRENTLY outside a transaction, set lock_timeout, add NOT NULL through a validated CHECK first, avoid table rewrites on large tables.
- Every migration has a rollback path or an explicit note that it is irreversible.
- Run migrations only against a scratch database. Never against real data (S2).
- Use the migration tool the repository already uses.
