# Phase G — Google Workspace and communication channels

> **Enterprise Platform** (3/7) · [Home](../README.md) · ← [Phase O: Interoperability](02-interoperability-phase-o.md) · [Phase K: Triggers & Memory](04-triggers-memory-phase-k.md) →

This document tracks Phase G implementation built on top of Phase F (`F01`–`F09`) and Phase O (`O01`–`O06`).

## Managed account consent and connection health (G01)

Migration 27 adds `connector_grants` inside each workspace schema (`internal/store/connectors.go`), indexed on `(grant_type, owner_member_id)`. Connector rows store only non-secret OAuth metadata, scope sets, and health state; tokens and optional client secrets live encrypted exclusively in the workspace vault (`credentials`).

**Team vs delegated-user grants**:
- `grantType: "team"` represents a shared workspace connection (`ownerMemberId` forced empty); operators and owners can inspect, connect, refresh, and revoke it.
- `grantType: "delegated_user"` binds strictly to one `ownerMemberId`. Non-owners cannot view, connect, refresh, revoke, or delete another member's delegated grant (`403`), and delegated grants are omitted from other members' `GET /api/v1/connectors` listings. Owners retain administrative visibility across the workspace.

**Vault binding (`internal/secrets/vault.go`)**:
- `PutConnectorGrant` / `ResolveConnectorGrant` seal an `OAuthTokenBundle` (`accessToken`, `refreshToken`, `tokenType`, `expiresAt`, `scopes`) with AES-256-GCM AAD bound to `workspaceID + "\x00" + credentialID` and an inner scope of `(ownerScope, provider, "connector.oauth")`, where `ownerScope` is `"team"` or `ownerMemberId`.
- Optional OAuth client secrets are referenced by `clientSecretRef` and decrypted strictly under action `"connector.client"` bound to `"connector:" + connectorID` (rejecting raw secrets such as `sk-...` during setup).

**Consent flow, health, refresh, and revocation (`internal/api/connectors.go`)**:
- `POST /api/v1/connectors/{id}/connect` starts an Authorization Code + PKCE (`S256`) flow using a single-use random `state` stored server-side (5-minute TTL, capped at 1024 pending entries) paired with an HMAC-signed `HttpOnly; SameSite=Lax` cookie (`orch_conn_oauth`, `Secure` on HTTPS). Reconnect reuses the same endpoint.
- `GET /api/v1/connectors/callback` verifies cookie signature, expiry, `state` match, and consumes the pending entry atomically (replays fail with `400`). It exchanges the code over a redirect-blocking HTTP client, compares returned scopes against `requestedScopes`, seals the encrypted token bundle, and transitions to `CONNECTED` or `INSUFFICIENT_SCOPES` (listing `missingScopes`).
- Token endpoint errors never forward raw `error_description` (which could echo credentials) and scrub request/response tokens and client secrets before persisting or returning `healthMessage`.
- `GET /api/v1/connectors/{id}/health` computes live status (`CONNECTED`, `INSUFFICIENT_SCOPES`, sticky `EXPIRED`, `REVOKED`, `PENDING`, `ERROR`) and returns `hasRefreshToken` as a boolean only — never secret material.
- `POST /api/v1/connectors/{id}/refresh` rotates the encrypted token bundle in the vault; `401`/`403`/`invalid_grant` transitions status to sticky `EXPIRED` and returns `409`.
- `POST /api/v1/connectors/{id}/revoke` deletes the vault credential, clears `grantedScopes` and `expiresAt`, and marks status `REVOKED`.

**Web UI (`ui/src/components/ConnectorConnections.tsx`, `ui/src/pages/ConfigPage.tsx`)**:
- Workspace Settings now exposes **Connected Accounts & Consent**, letting operators and owners register connectors, inspect requested/granted/missing scopes and status badges, initiate Connect/Reconnect, check health, refresh tokens, and revoke grants (while readers see read-only status for team grants).

Limits: live Google/Slack/Discord/WhatsApp OAuth consent flows require operator-registered OAuth apps, HTTPS callback URLs, and test accounts; local contract tests exercise a real loopback OAuth2 token fixture.

## Google Sheets integration (G02)

No new database migration is required; G02 builds directly on G01 `connector_grants` + vault OAuth bundles, F06 `action_effects` + attributable approvals, and O02 governed HTTP security boundaries.

Compiled workers (`internal/executor/google_sheets.go`, registered ahead of raw agent/provider dispatch in `internal/executor/executor.go`):
- **`sheets.read`**: calls `GET /v4/spreadsheets/{spreadsheetId}/values/{range}?valueRenderOption=UNFORMATTED_VALUE`, returning typed `values` (`string`, `float64`, `bool`). When `hasHeader: true`, maps rows into typed JSON objects (`columns`, `rows`). When `analyze: true`, computes `rowCount`, `columnCount`, and per-numeric-column `count`/`sum`/`min`/`max`/`avg`. Accepts either `spreadsheets.readonly` or full `spreadsheets` scope.
- **`sheets.update`**: calls `PUT /v4/spreadsheets/{spreadsheetId}/values/{range}?valueInputOption=USER_ENTERED|RAW`. Strictly requires write scope (`spreadsheets` / `https://www.googleapis.com/auth/spreadsheets`); read-only grants fail closed before issuing any HTTP request.
- **`sheets.append`**: calls `POST /v4/spreadsheets/{spreadsheetId}/values/{range}:append?insertDataOption=INSERT_ROWS`. Strictly requires write scope.

**Credential, scope, and delegation enforcement (`resolveSheetsToken`)**:
- `internal/api/credentials.go` installs `s.vault` as `ConnectorTokenResolver`.
- Checks `provider == "google_workspace"`, live connector status (rejecting `REVOKED`, `EXPIRED`, and `PENDING`), `delegated_user` ownership (other members cannot invoke someone else's delegated grant), and required scope presence in **both** `connector_grants.granted_scopes` and the decrypted `OAuthTokenBundle.Scopes`.
- Enforces `spreadsheetId` validation, bounded matrix size (`500` rows / `5000` cells), `1 MiB` response cap, redirect blocking, credential-echo detection, and restricts `baseUrl` overrides to loopback HTTP (production defaults to `https://sheets.googleapis.com`).

**F06 governance and duplicate-safe retries (`internal/executor/actions.go`)**:
- `describeAction` automatically marks `sheets.update` and `sheets.append` as `Governed: true, Category: "record"` with safe `destination: "sheets:<spreadsheetId>/<range>"`, `scope: "workspace:<ws>:sheets:write"`, a truncated cell preview (max 3 sample rows, zero tokens), and a canonical parameter digest.
- Re-running the same workflow/task with an explicit `options.action.idempotencyKey` hits `BeginActionEffect` and returns the cached result without issuing a second HTTP `POST`, preventing duplicate logical appends.
- HTTP `5xx`/`408`, transport errors, oversized responses, and echoed credentials return `ErrOutcomeUncertain` (`action_effects` marked `UNCERTAIN` for human review). HTTP `4xx` (other than `408`) returns `ErrNotApplied` (`FAILED`).

Limits: live Google Sheets API calls require an operator-registered Google Cloud OAuth app with Sheets scopes and a real owned test spreadsheet; contract tests verify behavior against a loopback Sheets v4 fixture.

## Google Drive integration (G03)

No new database migration is required; G03 builds on G01 `connector_grants` + vault OAuth bundles, F05 binary file handles (`store.FileStore`), F06 `action_effects` + attributable approvals, and O02 HTTP security boundaries.

Compiled workers (`internal/executor/google_drive.go`, registered ahead of raw agent/provider dispatch in `internal/executor/executor.go`):
- **`drive.search`**: queries `GET /drive/v3/files` (accepts `drive.readonly`, `drive.file`, or `drive` scope), returning matching file metadata (`id`, `name`, `mimeType`, `parents`, `size`, `md5Checksum`, `modifiedTime`, `version`) and `count`.
- **`drive.mkdir`**: creates folders (`POST /drive/v3/files` with `application/vnd.google-apps.folder`, optional `parentId`). Strictly requires write scope (`drive.file` or `drive`).
- **`drive.upload`**: reads bytes and metadata from an F05 workspace `core.FileHandle` (strictly validating workspace ownership, `id`, and `version`), uploads via multipart create (`POST /upload/drive/v3/files`) or conditional update (`PATCH ...` with optional `If-Match` `expectedEtag`). Returns `store.ErrConflict` on HTTP `409`/`412`.
- **`drive.download`**: fetches metadata first (rejecting files over `store.MaxFileBytes` = `8 MiB`), downloads bytes (`alt=media`), verifies exact `Content-Length`, declared metadata `size`, and `md5Checksum` (hex) **before** calling `store.PutFile`. Partial or corrupted transfers fail cleanly without publishing incomplete files, and stale `expectedVersion` returns `store.ErrConflict` without overwriting newer revisions.
- **`drive.delete`**: issues `DELETE /drive/v3/files/{driveFileId}` (write scope required).

**Permission removal, security, and F06 governance**:
- `resolveDriveToken` verifies `provider == "google_workspace"`, live connector status (rejects `REVOKED`/`EXPIRED`/`PENDING`), `delegated_user` ownership, and scope presence in both `connector_grants` and decrypted `OAuthTokenBundle`.
- HTTP `403` clearly reports `"google drive access denied (HTTP 403): permission may have been removed"` with `ErrNotApplied` and emits `TOOL_FAILED`.
- `describeAction` (`internal/executor/actions.go`) governs `drive.mkdir`, `drive.upload`, and `drive.delete` automatically (`Category: "file"`, `Scope: "workspace:<ws>:drive:write"`, safe preview without bytes/tokens, canonical digest), giving approval previews, duplicate-safe retries via `action_effects`, and `UNCERTAIN` marking on `5xx`/`408`/transport/secret-echo failures.

Limits: live Google Drive API calls require an operator-registered Google Cloud OAuth app with Drive scopes and an owned test account; contract tests exercise a loopback Drive v3 fixture. Change-channel watches/subscriptions belong to **K03**.

## Gmail integration (G04)

No new database migration is required; G04 composes G01 `connector_grants` + vault OAuth bundles, F05 attachment file handles (`store.FileStore`), F06 approvals/`action_effects`, and O06 `decision.classify` classification.

Compiled workers (`internal/executor/gmail.go`, registered ahead of raw agent/provider dispatch in `internal/executor/executor.go`):
- **`gmail.search`**: `GET /gmail/v1/users/me/threads` (requires `gmail.readonly`, `gmail.modify`, or `mail.google.com`).
- **`gmail.fetch`**: `GET /gmail/v1/users/me/threads/{threadId}?format=full`, extracts normalized messages (`from`, `to`, `subject`, `snippet`, decoded `body`), and when `saveAttachments: true`, downloads attachments (validating `store.MaxFileBytes` = `8 MiB`) directly into immutable F05 `core.FileHandle`s.
- **`gmail.draft`**: encodes an RFC 2822 message (blocking CR/LF header injection and invalid recipient syntax) and calls `POST /gmail/v1/users/me/drafts` (requires `gmail.compose`, `gmail.modify`, or `mail.google.com`; rejects `gmail.readonly`).
- **`gmail.send`**: sends an explicitly populated RFC 2822 message via `messages/send`. Strictly requires `gmail.send`, `gmail.modify`, or `mail.google.com` — **rejecting both `gmail.readonly` and `gmail.compose`**.

**Governance, approval binding, and ambiguous send recovery (`internal/executor/actions.go`)**:
- `describeAction` automatically governs `gmail.draft` (`Scope: "workspace:<ws>:gmail:compose"`) and `gmail.send` (`Scope: "workspace:<ws>:gmail:send"`, `Category: "message"`, `Destination: "gmail:<to>"`).
- The approval preview displays `to`, `cc`, `bcc`, `subject`, `threadId`, and a truncated `bodyPreview` (zero tokens). The canonical `ParamDigest` binds all of those fields so modifying a recipient or content after approval returns `ErrApprovalInvalidated`.
- Duplicate retries with the same `idempotencyKey` return the cached result from `action_effects` without re-sending. HTTP `5xx`/`408`, transport failures, malformed/oversized responses, and echoed credentials return `ErrOutcomeUncertain` (`UNCERTAIN` for human review) rather than risking duplicate sends.

Limits: live Gmail API calls require an operator-registered Google Cloud OAuth app with Gmail scopes and an owned test mailbox; contract tests exercise a loopback Gmail v1 fixture. Inbound mail polling/watch routing belongs to **K03**.

## Google Docs integration (G05)

No new database migration is required; G05 builds on G01 `connector_grants` + vault OAuth bundles, G03 Drive export (`drive/v3/files/{id}/export`), F05 binary file handles (`store.FileStore`), and F06 governance/`action_effects`.

Compiled workers (`internal/executor/google_docs.go`, registered ahead of raw agent/provider dispatch in `internal/executor/executor.go`):
- **`docs.create`**: `POST /v1/documents` with `{ title }`, returning `documentId`, `title`, and `revisionId`. Strictly requires `documents` write scope.
- **`docs.read`**: `GET /v1/documents/{documentId}`, extracting `title`, `revisionId`, and flattened plain text across `body.content[].paragraph.elements[].textRun.content`. Accepts `documents.readonly`, `documents`, `drive.readonly`, or `drive` scope.
- **`docs.edit`**: `POST /v1/documents/{documentId}:batchUpdate` with either caller `requests` (max 100) or convenience `insertText`/`insertIndex` and `writeControl.requiredRevisionId`. Strictly requires `documents` write scope.
  - **Concurrent edit conflict detection**: `HTTP 409`/`412`, as well as `HTTP 400` responses mentioning `FAILED_PRECONDITION` or `requiredRevisionId`/`revision` mismatches, return `store.ErrConflict` with an explicit concurrent-modification message.
- **`docs.export`**: exports a Google Doc through Drive (`GET /drive/v3/files/{documentId}/export?mimeType=...` supporting `text/plain`, `text/markdown`, `text/html`, and `application/pdf`), checks `store.MaxFileBytes` (`8 MiB`) and exact `Content-Length`, validates media integrity via `store.PutFile`, and saves an immutable F05 `core.FileHandle` that downstream steps (e.g. `file.read`) consume directly.

`describeAction` (`internal/executor/actions.go`) governs `docs.create` and `docs.edit` automatically (`Category: "file"`, `Scope: "workspace:<ws>:docs:write"`), hashing `documentId`, `requiredRevisionId`, and edit payload into `ParamDigest`, displaying safe metadata in approval previews (zero tokens), deduplicating retries via `action_effects`, and marking `5xx`/`408`/transport/secret-echo failures `UNCERTAIN`.

Limits: live Google Docs API calls require an operator-registered Google Cloud OAuth app with Docs/Drive scopes and an owned test account; contract tests exercise a loopback Docs v1 + Drive export fixture.

## Google Calendar integration (G06)

No new database migration is required; G06 builds on G01 `connector_grants` + vault OAuth bundles and F06 approvals/`action_effects`.

Compiled workers (`internal/executor/google_calendar.go`, registered ahead of raw agent/provider dispatch in `internal/executor/executor.go`):
- **`calendar.list`**: `GET /calendar/v3/users/me/calendarList` (accepts `calendar.readonly`, `calendar.events`, or `calendar`).
- **`calendar.freebusy`**: `POST /calendar/v3/freeBusy` validating RFC 3339 `timeMin`/`timeMax` (`timeMax > timeMin`) and IANA `timeZone` (`time.LoadLocation`), returning per-calendar `busy` intervals and boolean `available`.
- **`calendar.create`**: supports `proposeOnly: true` (returns validated proposal with zero HTTP calls) or creates an event via `POST /calendar/v3/calendars/{calendarId}/events?sendUpdates=...` (`none` by default so invitations are never dispatched implicitly; `all` and `externalOnly` require explicit opt-in). Validates `end > start`, IANA `timeZone`, and attendee emails.
- **`calendar.update`**: `PATCH /calendar/v3/calendars/{calendarId}/events/{eventId}?sendUpdates=...` with optional `If-Match` `expectedEtag` (`HTTP 409`/`412` → `store.ErrConflict`).
- **`calendar.cancel`**: `DELETE /calendar/v3/calendars/{calendarId}/events/{eventId}?sendUpdates=...`.

**Permissions, timezone/invitation safety, and F06 governance**:
- Strictly separates read scopes (`calendar.readonly`) from write scopes (`calendar.events`/`calendar`) across both `connector_grants` and decrypted `OAuthTokenBundle`, enforces `delegated_user` ownership, and surfaces `HTTP 403` clearly.
- `describeAction` (`internal/executor/actions.go`) governs non-proposal `calendar.create`, `calendar.update`, and `calendar.cancel` (`Category: "record"`, `Scope: "workspace:<ws>:calendar:write"`), hashing `summary`, `description`, `start`, `end`, `timeZone`, `attendees`, `sendUpdates`, and `expectedEtag` into `ParamDigest` so any schedule or invitation change invalidates prior approvals. Duplicate retries deduplicate via `action_effects`; `HTTP 5xx`/`408`/secret-echo return `UNCERTAIN`.

Limits: live Google Calendar API calls require an operator-registered Google Cloud OAuth app with Calendar scopes and a sandbox account; Calendar change subscriptions belong to **K03**.

## Slack actions and channel identity (G07)

Migration 28 adds `channel_identities` (`(channel, external_user_id)` → `member_id`, `allowed_channels`, `enabled`) and `channel_deliveries` (`(channel, delivery_id)` deduplication ledger) inside each workspace schema (`internal/store/channels.go`). Both tables are designed for reuse across Slack (G07), Discord (G08), WhatsApp Business (G09), and inbound event routing (K03).

**Outbound Slack workers (`internal/executor/slack.go`)**:
- **`slack.post`**: sends reports and threaded replies (`threadTs`) to `POST /api/chat.postMessage` (default `https://slack.com`, loopback-only `baseUrl` override). Strictly requires `chat:write` across both `connector_grants` (`provider == "slack"`) and decrypted `OAuthTokenBundle`, enforces optional `allowedChannels`, redirects, `1 MiB` response cap, and secret-echo detection.
- **`slack.notify_approval`**: looks up a live `store.ApprovalRecord` by `approvalId` and posts its safe redacted summary (operation, destination, scope, redacted preview — zero tokens) through the same governed path.
- Slack returns HTTP 200 even on errors; `slack.post` inspects `{ ok, error }` and maps `ratelimited`/`internal_error`/`service_unavailable`/`request_timeout` (plus HTTP `5xx`/`408`/`429`, transport failures, and secret echoes) to `ErrOutcomeUncertain` (`UNCERTAIN`), while auth/scope/channel errors return `ErrNotApplied`.
- `describeAction` (`internal/executor/actions.go`) governs both workers automatically (`Category: "message"`, `Scope: "workspace:<ws>:slack:write"`, canonical `ParamDigest` binding `channel`, `threadTs`, `text`, `approvalId`).

**Channel identity mapping and signed inbound events (`internal/api/slack.go`)**:
- Owner-only identity management: `GET /api/v1/channels/identities`, `PUT`/`DELETE /api/v1/channels/identities/{channel}/{externalUserID}` (verifying target `memberId` exists in the workspace or is `"owner"`).
- Signed inbound endpoint: `POST /api/v1/channels/slack/events` (bypasses browser session/CSRF middleware solely for `POST`, authenticated strictly by HMAC-SHA256 `X-Slack-Signature: v0=<hex>` using vault secret `slack-signing-secret` under scope `("connector:slack", "slack", "connector.client")` and a 5-minute timestamp replay window).
- Handles `url_verification` only after signature validation; enforces active `channel_identities` mapping, `allowedChannels` room check, live `store.Member` role lookup (so role changes and revocations apply immediately), atomic `ClaimChannelDelivery` deduplication, authorized `approve`/`reject` decisions (attributable to `ci.MemberID`), and `status` queries.

Limits: live Slack workspace integration requires an operator-registered Slack app, signing secret, and bot token. PostgreSQL 17 integration tests verified migrations through version `36` (`000036_voice_sessions`) on 2026-12-21; live vendor verification remains tracked in [todo.md](../../todo.md) (`R17`).

## Discord interactions and replies (G08)

No new database migration is required; G08 reuses migration 28 (`channel_identities` and `channel_deliveries` with `channel = "discord"`), `connector_grants` + vault OAuth bundles, and F06 governance/`action_effects`.

**Outbound Discord workers (`internal/executor/discord.go`)**:
- **`discord.post`**: posts messages and replies (`message_reference.message_id`) to `POST /api/v10/channels/{channelId}/messages` using `Authorization: Bot <token>` (default `https://discord.com`, loopback-only `baseUrl` override, URL-escaped snowflake IDs rejecting path characters).
- **`discord.notify_approval`**: reads a live `store.ApprovalRecord`, formats a redacted summary truncated cleanly on runes to Discord's 2000-character limit, and delivers it through the same governed path.
- **Safety invariants**: requires `bot` scope in **both** `connector_grants` (`provider == "discord"`) and decrypted `OAuthTokenBundle`, enforces `delegated_user` ownership plus optional `allowedGuilds` and `allowedChannels`, caps content at 2000 runes, and always sends `allowed_mentions: {"parse": []}` so untrusted workflow output cannot trigger `@everyone`/`@here`/role pings.
- **Errors and governance**: HTTP `5xx`/`408`/`429`, transport failures, oversized/malformed responses, and echoed credentials return `ErrOutcomeUncertain` (`UNCERTAIN`); HTTP `403` reports missing channel/bot permission (`ErrNotApplied`). `describeAction` (`internal/executor/actions.go`) governs both workers automatically (`Category: "message"`, `Scope: "workspace:<ws>:discord:write"`, canonical `ParamDigest` binding `connectorId`, `guildId`, `channelId`, `replyToMessageId`, `content`, and `approvalId`).

**Signed inbound Discord interactions (`internal/api/discord.go`)**:
- Route `POST /api/v1/channels/discord/interactions` bypasses browser session/CSRF middleware strictly for `POST`, verifying `X-Signature-Ed25519` over `timestamp + rawBody` using standard-library `crypto/ed25519` against the hex public key stored in the vault (`discord-public-key`, scope `("connector:discord", "discord", "connector.client")`) with a 5-minute timestamp replay window.
- Responds `{"type": 1}` (`PONG`) to `PING` interactions only after signature and timestamp verification; rejects unsupported interaction types, unknown slash commands, and malformed component `custom_id` values (`400`) before claiming delivery.
- Supports `APPLICATION_COMMAND` (`status`, `approve`, `reject`) and `MESSAGE_COMPONENT` (`approve:<workflowId>:<taskId>:<approvalId>` / `reject:...`), returning ephemeral responses (`flags: 64`).
- Enforces `channel_identities` (`enabled`), `allowedChannels` (supporting plain channel IDs, `"guild:<guildId>"` entries, or combined guild + channel allowlists that reject DMs when guild-scoped), live `store.Member` role checks (revocations apply immediately), and atomic `ClaimChannelDelivery` deduplication.

Limits: live Discord bot/interaction delivery requires an operator-registered Discord application, public key, bot token, and HTTPS interactions endpoint URL; inbound event routing triggers belong to **K03**. PostgreSQL 17 integration tests verified migrations through version `36` on 2026-12-21; live accounts and production drills remain release checks (`R17`).

## WhatsApp Business messaging (G09)

No new database migration is required; G09 reuses migration 28 (`channel_identities` and `channel_deliveries` with `channel = "whatsapp"`), `connector_grants` + vault OAuth bundles, and F06 governance/`action_effects`.

**Outbound WhatsApp Business workers (`internal/executor/whatsapp.go`)**:
- **`whatsapp.send_text`**: posts free-form replies (`context.message_id` when replying) to `POST /v21.0/{phoneNumberId}/messages` (default `https://graph.facebook.com`, loopback-only `baseUrl` override, `preview_url: false`, 4096-rune limit, redacted text). Enforces Meta's **24-hour customer service window** when `lastInboundAt` is provided (or required via `requireSessionWindow: true`), directing callers outside the window to `whatsapp.send_template`.
- **`whatsapp.send_template`**: posts pre-approved template messages (`templateName` validated against `[a-z0-9_]+`, `languageCode` default `"en_US"`, optional `allowedTemplates` allowlist, redacted `bodyParams` mapped to body component parameters) usable outside the 24-hour window.
- **Scoping & allowlists**: requires `whatsapp_business_messaging` in both `connector_grants` (`provider == "whatsapp"`) and decrypted `OAuthTokenBundle`, enforces `delegated_user` ownership, E.164 normalization (digits-only for Cloud API `"to"`), optional `allowedPhoneNumberIds`, and optional `allowedRecipients`.
- **Provider restriction surfacing & F06 governance**: maps Meta error codes `131047` (24h window expired), `131026` (undeliverable / not opted in), `132000`–`132016` (template mismatch/missing), `190` (auth), and `10`/`200` (permissions) to explicit `ErrNotApplied` errors, and `130429`/`80007`/`4`/`2` (plus HTTP `5xx`/`408`/`429`, transport failures, and secret echoes) to `ErrOutcomeUncertain` (`UNCERTAIN`). `describeAction` (`internal/executor/actions.go`) governs both workers automatically (`Category: "message"`, `Scope: "workspace:<ws>:whatsapp:send"`, canonical `ParamDigest` binding recipient, phone number ID, body/template, and params).

**Signed WhatsApp webhooks & delivery statuses (`internal/api/whatsapp.go`)**:
- Routes `GET` and `POST /api/v1/channels/whatsapp/webhook` bypass browser session/CSRF middleware strictly on that path.
- `GET` handles Meta's verification handshake (`hub.mode == "subscribe"`, constant-time comparison against vault `whatsapp-verify-token` under `connector.client`, `text/plain` `nosniff` challenge echo rejecting CR/LF/HTML).
- `POST` verifies `X-Hub-Signature-256: sha256=<hex>` over the exact raw payload using vault `whatsapp-app-secret` (constant-time HMAC-SHA256) and validates `object == "whatsapp_business_account"`.
- Authenticates and authorizes **all** inbound `messages[]` (`text` commands `status`/`approve`/`reject` and `interactive` button replies `approve:`/`reject:`) **before** claiming deliveries or mutating state — enforcing normalized E.164 `channel_identities`, `allowedChannels` (matched against `metadata.phone_number_id`), live `store.Member` RBAC/revocation, and atomic `ClaimChannelDelivery("whatsapp", "msg:"+id, "PROCESSED")` deduplication.
- Tracks outbound delivery `statuses[]` (`sent`, `delivered`, `read`, `failed` with sanitized `errorCode`) in `channel_deliveries` keyed by `"status:"+wamid+":"+status`, so distinct lifecycle transitions record cleanly while duplicate webhook deliveries deduplicate.

Limits: live WhatsApp Business API delivery requires an operator-registered Meta app, sandbox business account, approved templates, known test recipient, app secret, and verify token; trigger routing belongs to **K03**. PostgreSQL 17 integration tests verified migrations through version `36` on 2026-12-21; live accounts and production drills remain release checks (`R17`).

## Generic IMAP/SMTP integration (G10)

No new database migration or external Go dependency is required; G10 uses Go's standard library (`net`, `crypto/tls`, `net/smtp`, `net/mail`, `mime/multipart`, `encoding/base64`, `quotedprintable`) on top of G01 `connector_grants` (`provider == "imap_smtp"`), F05 binary file handles (`store.FileStore`), F06 `action_effects`/approvals, and migration 28's `ClaimChannelDelivery` deduplication ledger.

**Credential and transport boundaries (`internal/executor/mail.go`)**:
- `resolveMailCredentials` verifies `provider == "imap_smtp"`, live connector status, `delegated_user` ownership, and **separate** read/send scopes in both `connector_grants` and decrypted `OAuthTokenBundle` (`imap.read` for `imap.poll`, `smtp.send` for `smtp.send`).
- Credentials live encrypted inside `OAuthTokenBundle.AccessToken` (either JSON `{"username","password"}` or plain password paired with `accountLabel` as username). Passwords are scrubbed from every error string.
- TLS 1.2+ is required by default (implicit TLS for IMAPS 993 / SMTPS 465, or mandatory `STARTTLS` for SMTP 587). Plaintext (`useTLS: false` without `STARTTLS`) is blocked unless the host is loopback **and** `allowInsecureLocal: true` is explicitly set.

**Resumable IMAP polling (`imap.poll`)**:
- Connects via RFC 3501 IMAP4rev1, enforces `allowedMailboxes`, quotes arguments safely against CR/LF/quote injection, and reads messages with `BODY.PEEK[]` (preserving `\Seen` flags) under a bounded literal cap (`store.MaxFileBytes + 512 KiB`).
- Tracks a resumable cursor `"<uidValidity>:<lastUID>"`. If the server's `UIDVALIDITY` changes, the cursor resets safely to `0` (`cursorReset: true`).
- Parses multipart RFC 5322 messages (`base64` and `quoted-printable`), sanitizes attachment filenames, and saves attachments into immutable F05 `core.FileHandle`s when `saveAttachments: true`.
- Deduplicates per `("imap:<connectorId>:<mailbox>", "<uidValidity>:<uid>")` via `ClaimChannelDelivery` **after** each message is fetched and attachments are parsed — so mid-batch connection drops never skip unread messages and return the exact resumable cursor for retry.

**Governed SMTP sending (`smtp.send`)**:
- Validates `from` against `allowedFrom` (defaulting to matching `accountLabel` when it is an email address so delegated callers cannot spoof `From:`), validates `to`/`cc`/`bcc` against `allowedRecipients`, rejects CR/LF header injection, and redacts sensitive body content.
- Distinguishes **pre-DATA** failures (connect/TLS/AUTH/`MAIL FROM`/`RCPT TO` rejections → `ErrNotApplied`) from **during/after `DATA`** failures (connection loss or ambiguous close before `250 OK` → `ErrOutcomeUncertain`, marking `action_effects` `UNCERTAIN` for human review rather than blindly re-sending duplicates).
- `describeAction` (`internal/executor/actions.go`) governs `smtp.send` automatically (`Category: "message"`, `Scope: "workspace:<ws>:smtp:send"`, canonical `ParamDigest` binding host, port, sender, recipients, subject, and body).
- `ui/src/components/ConnectorConnections.tsx` now includes `"imap_smtp"` (`IMAP / SMTP`) in the connector provider selector.

Limits: periodic polling jobs belong to **K02**, inbound mail event routing belongs to **K03**, and live external IMAP/SMTP testing requires operator-supplied mail server credentials. PostgreSQL 17 integration tests verified migrations through version `36` on 2026-12-21; live accounts and destination/checkpoint release checks remain tracked in [todo.md](../../todo.md) (`R07`, `R17`).

### Resumed audit checkpoint

Connector POST creates a new grant, assigns its vault ID on the server, and returns `409` if the connector ID exists. Refresh requires completed consent and now serializes against revoke under `connOAuthMu` (`43eebca`), rechecking `Status != REVOKED` and matching `CredentialID` so in-flight refreshes cannot resurrect revoked grants. Gmail send takes explicit message content and recipients so approval previews and the provider request describe the same message; mutable draft IDs are rejected at send time. Outbound destination binding and live native account onboarding remain release checks (`R02`, `R16`, `R17`) in [todo.md](../../todo.md). [Audit details](../../progress.md)
