# Phase B — Business sources and controlled automation

> **Enterprise Platform** (5/7) · [Home](../README.md) · ← [Phase K: Triggers & Memory](04-triggers-memory-phase-k.md) · [Phase U: Operator & Apps](06-operator-apps-phase-u.md) →

This document tracks Phase B implementation built on top of Phase F (`F01`–`F09`), Phase O (`O01`–`O06`), Phase G (`G01`–`G10`), and Phase K (`K01`–`K05`).

## Authorized extraction and lead/client research (B01)

No new database migration is required; B01 composes O02 host-allowlisted HTTP boundaries (`interopHTTPClient`), F05 binary file exports (`store.PutFile`), F06 action governance (`internal/executor/actions.go`), and K01 workspace-shared domain memory (`store.PutMemory`).

**Worker (`internal/executor/research.go` — `research.collect`)**:
- Accepts approved web `sources` (max 25 per run) or inline `records`.
- **Network & destination policy**:
  - `allowedHosts` is **mandatory** whenever `sources` contains URLs.
  - Non-loopback plaintext HTTP is rejected (`https` required); private, link-local, unspecified, and cloud-metadata IPs (e.g. `169.254.169.254`) are blocked. Loopback HTTP is permitted only when `allowLoopbackTest: true` is explicitly set.
  - Redirects outside `allowedHosts` are blocked by `interopHTTPClient` (max 3 hops).
- **Data-use, rate, and outbound-contact policy**:
  - Explicit `dataUse` purpose must match an approved value (`lead_research`, `client_research`, `public_enrichment`, `internal_analysis`); prohibited purposes such as `resale` fail closed.
  - Enforces `maxRequestsPerRun` (default 10, max 25) and per-host `minIntervalMs` throttling (capped at 2000ms).
  - Refuses embedded outbound-contact flags (`sendEmail`, `sendMessage`, `notify`, `contactOutbound`) so contacting leads/clients remains a separately governed action (`gmail.send`, `smtp.send`, `slack.post`, etc.).
- **Normalization, deduplication, storage, and export**:
  - Extracts JSON objects/arrays, HTML (stripping `<script>`/`<style>` and tags while capturing `<title>`), and plain text under a `512 KiB` response cap with secret redaction (`observer.RedactString`).
  - Canonicalizes `email`, `domain`, and `sourceUrl`, stamps `retrievedAt` (RFC 3339 UTC) and `dataUse`, collapses duplicates (tracking `alternateSources` and `skippedDuplicates`).
  - When `storeInMemory: true`, persists unique records into K01 `domain_memories` (`scope: "workspace"`, full provenance including `sourceUrl` and `retrievedAt`).
  - When `exportFormat` is `"json"` or `"csv"`, writes the deduplicated batch as an immutable F05 `core.FileHandle`.
- Governed automatically in `internal/executor/actions.go` (`Category: "record"`, `Scope: "workspace:<ws>:research:collect"`).

Limits: live public web extraction depends on operator-approved domain allowlists and respects external site rate/terms policies; tests exercise local loopback JSON and HTML fixtures.

## CRM and read-oriented finance/reporting feeds (B02)

No new database migration is required; B02 reuses G01 `connector_grants` + vault token bundles, F05 immutable report exports (`store.PutFile`), F06 governance/`action_effects`, and O02 host-allowlisted HTTP boundaries (`interopHTTPClient`).

**Workers (`internal/executor/business.go`, registered in `executor.go`)**:
- **`crm.lookup`**: read-only contact lookup (`GET /contacts?email=...` or `GET /contacts/{id}`), requiring `crm.read` or `crm.write` in both `connector_grants` (`provider == "generic_oauth"`) and decrypted `OAuthTokenBundle`, enforcing `delegated_user` ownership, HTTPS (or loopback HTTP for tests), `1 MiB` response cap, secret redaction, and returning `etag` and `retrievedAt`.
- **`crm.upsert`** (governed in `internal/executor/actions.go`, `Category: "record"`, `Scope: "workspace:<ws>:crm:write"`): strictly requires `crm.write`, passes `If-Match: <expectedEtag>` on updates, maps HTTP `409`/`412` directly to `store.ErrConflict` (surfacing conflicting writes), and maps `5xx`/`408`/`429`/transport/malformed/secret-echo failures to `ErrOutcomeUncertain`.
- **`report.combine`**: combines up to 10 finance, warehouse, campaign, analytics, and Sheet metric sources (HTTPS/allowlist-checked URLs or inline `rows`).
  - Infers actual JSON field schemas per source and diffs against `expectedSchema`, surfacing `missing`, `added`, and `type_changed` entries via `schemaChanges` and `hasSchemaDrift: true`.
  - Tracks source freshness (`asOf` vs `maxAgeSeconds`), flagging `stale: true` and `hasStaleSources: true`.
  - Tolerates partial outages by default (`requireAllSources: false`), marking unreachable/failed feeds `status: "error"` with sanitized messages while returning healthy sources alongside `partialOutage: true`, `healthySourceCount`, and `failedSourceCount`.
  - Redacts sensitive fields in rows and exports immutable F05 JSON artifacts when `exportFormat: "json"`.

Limits: live CRM, finance, warehouse, and campaign feeds require operator-registered OAuth grants and API endpoints; tests exercise loopback fixtures.

## Approved social/content hooks and capability matrix (B03)

No new database migration is required. `internal/executor/social.go` defines an explicit `SocialCapabilities()` matrix (also exposed via `GET /api/v1/social/capabilities` in `internal/api/social.go`) across **YouTube**, **Instagram**, **LinkedIn**, and **X**:

| Platform | Permitted Reads (Paginated) | Permitted Publish / Reply | Explicitly Unavailable (No Silent Substitute) |
| --- | --- | --- | --- |
| `youtube` | `video_list`, `comments` (`youtube.readonly`) | `comment_reply` (`youtube.force-ssl`, 10,000 runes) | `video_upload` — requires Partner resumable multipart pipeline |
| `instagram` | `media_list`, `comments` (`instagram_basic`, `instagram_manage_comments`) | `media_publish`, `comment_reply` (`instagram_content_publish`, `instagram_manage_comments`, 2,200 runes) | `personal_publish` — Business/Creator accounts only |
| `linkedin` | `org_posts` (`r_organization_social`) | `post`, `comment_reply` (`w_member_social`, `w_organization_social`, 3,000 runes) | `personal_feed` — restricted to approved Community Management partner apps |
| `x` | `tweets`, `mentions` (`tweet.read`, `users.read`) | `post`, `reply` (`tweet.write`, 280 runes) | `dm_bulk_broadcast` — prohibited without user-initiated context |

**Enforcement**:
- `social.read` enforces read scopes across both `connector_grants` (`provider == "generic_oauth"`) and decrypted `OAuthTokenBundle`, pagination (`pageToken` / `limit`), `sourceUrl` + `retrievedAt` attribution, secret redaction, and `1 MiB` response caps.
- `social.publish` (governed in `internal/executor/actions.go`, `Category: "message"`, `Scope: "workspace:<ws>:social:<platform>:write"`) checks the capability matrix first, rejects unavailable surfaces with `ErrNotApplied` and their verified reason (**no silent substitute**), enforces per-platform rune limits, and maps `5xx`/`408`/`429`/transport/malformed/secret-echo failures to `ErrOutcomeUncertain`.

Limits: live social platform calls require operator-approved developer apps, App Review, and API tier quotas; tests exercise loopback fixtures.

## External automation bridge and constrained sandbox tasks (B04)

No new database migration is required. `internal/executor/automation.go` composes F06 governance/`action_effects`, F08 isolated external workers (`store.ListWorkers`), K03 verified event triggers (correlated async callbacks), and O02 host-allowlisted HTTP boundaries (`interopHTTPClient`).

- **`automation.invoke`** (governed in `internal/executor/actions.go`, `Category: "publish"`, `Scope: "workspace:<ws>:automation:<provider>"`):
  - Typed bridge for `n8n`, `make`, `zapier`, and `generic` webhooks.
  - Enforces mandatory `allowedHosts`, HTTPS outside loopback (`allowLoopbackTest: true` opt-in), private/link-local/metadata IP blocking, and off-allowlist redirect blocking.
  - Stamps `correlationId` in both `X-Orch-Correlation-ID` and the JSON envelope `{provider, correlationId, runId, workflowId, taskId, callbackUrl, payload}`.
  - Handles synchronous `200`/`201` results and async `202 Accepted` (`status: "pending_callback"`) that correlate back through K03 event triggers; maps `5xx`/`408`/`429`/transport/malformed/secret-echo failures to `ErrOutcomeUncertain`.
- **`sandbox.run`** (governed in `internal/executor/actions.go`, `Category: "record"`, `Scope: "workspace:<ws>:sandbox:<kind>"`):
  - Never runs arbitrary host `os/exec` commands in-process.
  - Enforces `kind` (`script` | `browser`), mandatory `allowedHosts`, private/metadata IP blocking, bounded output (`maxOutputBytes`, default `64 KiB`, hard cap `256 KiB` with `truncated: true`), and hard execution timeout (`timeoutSeconds`, default `10s`, hard cap `60s`) wired to `ctx` cancellation.
  - Fails closed on high-risk write HTTP methods (`DELETE`, `PUT`, `PATCH`) and actions (`delete`, `drop`, `purchase`, `transfer`, `wire`, `submit_payment`, `grant_admin`, `revoke_all`) unless `allowHighRiskWrites: true` is explicitly set (and gated by F06 approval).
  - Routes to an active F08 isolated external worker when `workerId` is provided, or executes a strictly bounded, cancelable fixture request when `fixtureUrl` is provided.

Limits: Business source fixtures exercise the local request and response paths. Live n8n/Make/Zapier endpoints and isolated headless-browser/script worker containers are external runtime prerequisites. PostgreSQL 17 integration tests verified migrations through version `36` on 2026-12-21; live accounts and multi-schema production drills remain release checks (`R06`, `R11`, `R18`).

### Resumed audit checkpoint

The business workers have local contract fixtures. Remaining release checks (`R06`, `R18` in [todo.md](../../todo.md)) cover distinct research dedup keys, explicit unknown source freshness, native social platform endpoints (or configured adapters), and wiring `sandbox.run` delegation and async `202 pending_callback` automation callbacks to durable execution state. [Audit details](../../progress.md)
