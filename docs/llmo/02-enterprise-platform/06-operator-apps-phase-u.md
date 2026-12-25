# Phase U — Operator experience, templates and user-facing apps

> **Enterprise Platform** (6/7) · [Home](../README.md) · ← [Phase B: Business Sources](05-business-sources-phase-b.md) · [Phase M: Multimodal & Voice](07-multimodal-voice-phase-m.md) →

This document tracks Phase U implementation built on top of Phase F (`F01`–`F09`), Phase O (`O01`–`O06`), Phase G (`G01`–`G10`), Phase K (`K01`–`K05`), and Phase B (`B01`–`B04`).

## Actionable operator and business-user workflows (U01)

U01 enables a non-technical operator to run the full workflow lifecycle in the web UI without editing YAML or JSON:

1. **Connected accounts and grant recovery (`ui/src/components/ConnectorConnections.tsx`)**:
   - Registers team or delegated-user OAuth grants via form fields, checks health, reconnects, refreshes, and revokes tokens.
   - Surfaces `EXPIRED` and `REVOKED` grants with red status badges and actionable recovery alerts directing operators to **Refresh** or **Reconnect**.
   - Shows a read-only role notice for members without `operator` or `owner` privileges.

2. **Agent creation, model selection, and tool assignment (`ui/src/pages/AgentsPage.tsx`, `internal/store/catalog.go`)**:
   - Builders and owners create and reconfigure agents directly on `/agents` (ID, display name, role, provider dropdown, filtered model dropdown, system instructions, registered tool checkboxes from `GET /api/v1/tools`, custom capability tags, and optional credential scope).
   - Submitting calls `POST /api/v1/catalog/agents` followed by `POST /api/v1/catalog/agents/{id}/versions/{version}/publish`, preserving immutable O01 versions.
   - `agentVersionToRecord` now copies `Spec.Capabilities` into `AgentRecord.Tools` so published agents retain their selected tools for both `AgentExecutor` and the UI.

3. **Trigger configuration and dry-run testing (`ui/src/components/TriggersPanel.tsx`, `internal/api/triggers.go`)**:
   - Target workflow selection uses a dropdown populated from `GET /api/v1/workflows` rather than raw ID entry.
   - Adds `POST /api/v1/triggers/{id}/test` (`owner`/`operator` RBAC) performing a safe dry-run check over five dimensions: trigger enabled status, target workflow existence/executability, Vault signing secret presence (under scope `connector:trigger:<id>`, boolean only — never exposes secret material), subscription expiry, and sample `eventType` filter match (with redacted preview payload).
   - Renders pass/fail check badges inline on each trigger card.

4. **Pre-save graph validation and structured task configuration (`ui/src/pages/WorkflowBuilderPage.tsx`, `internal/api/workflows.go`)**:
   - Adds `POST /api/v1/workflows/validate` (`owner`/`builder`/`operator` RBAC) checking limits, DAG cycles, `validateExecutableWorkflow`, and explicit `agentId` existence, returning the compiled topological execution plan (`stages`, `nodes`, `edges`) before saving.
   - `makeDefinition` now preserves explicit non-`generated-` `tr.AgentID` values even when `provider` and `model` are also provided, keeping the agent's tools and skill refs attached.
   - The builder adds a **Validate** toolbar button, an **Agent (optional)** dropdown that populates provider/model/system prompt, a **Task Prompt** (`config.prompt`) textarea, structured **Failure Policy** (`FAIL_FAST`, `CONTINUE_ON_FAILURE`) and **Join Mode** (`all`, `any`) controls (collapsing legacy raw JSON options under `<details>`), and a direct **Open Run & Approvals →** link after launching a run.

5. **Approval visibility and artifact downloads (`ui/src/pages/ExecutionsPage.tsx`, `ui/src/pages/ArtifactsPage.tsx`, `ui/src/pages/ExecutionHistory.tsx`, `ui/src/lib/downloadArtifact.ts`)**:
   - `ExecutionsPage` checks `/session` role and shows an explicit read-only banner on pending approvals when the caller lacks `approver`/`owner` rights, while still displaying server `403` errors on attempted mutations.
   - Shared `downloadArtifact` helper extracts text responses or formats structured objects into safe downloaded files (`.txt`, `.csv`, `.md`, `.json`) from both the Artifacts explorer and Execution History details.

**Verification (`internal/api/u01_test.go`, `ui/smoke/workflow.mjs`, `ui/smoke/u01-operator.mjs`)**:
- Go `-race` tests verify published agent tools, `POST /api/v1/workflows/validate`, explicit `agentId` preservation, `POST /api/v1/triggers/{id}/test` dry-run checks, secret redaction, and `reader` `403` denials.
- Existing `ui/smoke/workflow.mjs` and new `ui/smoke/u01-operator.mjs` both pass in headless Chromium against the real `-tags=browser_smoke` Go server with `VAULT_KEY` enabled, covering account register/check/revoke recovery, agent publish, validation failure + recovery (`join:"any"` with no dependencies), visual build/save/execute/approve, real artifact download content assertion, trigger dry-run checks, route-stubbed `EXPIRED` -> **Refresh** recovery, session-expiry re-login, and `reader` forbidden-action UX/API rejections.

Limits: the `EXPIRED` -> `Refresh` browser transition uses a Playwright route stub because no live external OAuth token server is configured (`R13`). PostgreSQL 17 integration tests verified migrations through version `36` on 2026-12-21; live OAuth IdP consent flows and editor/runtime alignment checks remain release tasks (`R08`, `R13`, `R15`, `R16`).

## Versioned reusable templates (U02)

U02 packages a workflow together with its referenced O01 agents and skills into immutable, credential-free, history-free versions backed by migration `000033_templates.{up,down}.sql`:

- **Core contract (`internal/core/template.go`)**:
  - `WorkflowTemplateSpec` declares `inputSchema`, `outputSchema` (reusing `core.FieldSchema`), `requiredConnections` (`alias`, `provider`, `scopes`, optional `grantType`), an acyclic `workflow` definition, and embedded `agents`/`skills`.
  - Validation rejects DAG cycles, undeclared `connectionAlias` references, hardcoded `options.credential`, embedded author credential/connector keys (`connectorId`, `credentialId`, `apiKey`, `accessToken`, `refreshToken`, `clientSecret`, `secretRef`, etc.), and `inlineSecretPattern` matches.
  - `TemplateBundle` (`format: "orch.template/v1"`, `status: "PUBLISHED"`, SHA-256 `checksum`) is the portable cross-workspace transfer format containing zero workspace IDs, runs, artifacts, events, memories, or credentials.

- **Storage (`internal/store/templates.go`, migration `000033`)**:
  - `template_versions` stores immutable versioned specs + checksums; `template_heads` tracks `current_version` and `previous_version` for atomic rollback; `template_instances` binds each instantiated workflow to its exact `template_version`, `pinned` flag (default `true`), and workspace-local `connection_bindings`.
  - `internal/store/postgres_test.go` and `scripts/backup-restore-drill.sh` expect migration version `33` (`template_versions`, `template_heads`, `template_instances`).

- **APIs and RBAC (`internal/api/templates.go`, `server.go`, `members.go`)**:
  - Authoring (`owner`, `builder`): `POST /api/v1/templates`, `POST /api/v1/templates/package` (extracts workflow + referenced agents/skills while converting author `connectorId` inputs into portable aliases), `POST /api/v1/templates/import`, `POST /api/v1/templates/{id}/versions/{version}/publish`, and `POST /api/v1/templates/{id}/rollback` (moves head without mutating existing instances).
  - Consumption (`owner`, `builder`, `operator`): `GET /api/v1/templates/{id}/versions/{version}/export`, `POST /api/v1/templates/{id}/instantiate` (validates target workspace connectors exist, match provider/grantType, are not `REVOKED`/`EXPIRED`, satisfy all required `GrantedScopes`, materializes embedded agents/skills, and pins by default), `POST /api/v1/template-instances/{id}/pin`, and `POST /api/v1/template-instances/{id}/upgrade` (rejects pinned instances with `409 Conflict` unless unpinned or `force: true`, re-validates new version scopes, reserves workflow before updating, and preserves `CreatedAt`).
  - Read (`validRole`): `GET /api/v1/templates`, `GET /api/v1/templates/{id}/versions`, `GET /api/v1/templates/{id}/versions/{version}`, `GET /api/v1/template-instances`.

- **CLI (`cmd/orch/templates.go`)**:
  - `orch template validate`, `export`, `import`, and `instantiate` (with repeatable `-bind alias=connectorId` and `-unpinned`).

- **UI (`ui/src/pages/TemplatesPage.tsx`, `WorkflowBuilderPage.tsx`, `DashboardLayout.tsx`, `App.tsx`)**:
  - Adds `/templates` sidebar route for browsing versions/heads, publishing, rolling back, exporting/importing portable bundles, instantiating with local connector dropdowns, pinning/unpinning, and upgrading instances.
  - Adds a **Package as Template** modal inside `WorkflowBuilderPage` for saved workflows.

**Verification**:
- `go test -race -count=1 ./internal/core ./internal/store ./internal/api ./cmd/orch` passed (`template_test.go`, two-workspace `TestU02TemplateCrossWorkspaceIsolationUpgradeRollbackAndPinning`, and CLI `TestTemplateCLICommands`).
- `go build ./cmd/server && go build ./cmd/orch`, `npm --prefix ui run lint && npm --prefix ui run build && node --test ui/tests/*.mjs` passed.

Limits: PostgreSQL 17 integration tests verified migrations through version `36` on 2026-12-21 (including `000033_templates` and custom-format `pg_dump`/`pg_restore`). Live multi-schema production drills remain release checks (`R10`).

## Scoped user-facing app surfaces (U03)

U03 publishes a standalone `form`, `chat`, or `report` view backed by a **pinned** U02 template instance, isolated from the operator interface and backed by migration `000034_published_apps.{up,down}.sql`:

- **Storage (`internal/store/apps.go`, migration `000034`)**:
  - `published_apps`: slug, title, description, mode (`form` | `chat` | `report`), active/previous release version, status (`ACTIVE` | `REVOKED`), and SHA-256 `token_digest` (never serialized in JSON responses).
  - `app_releases`: immutable releases pinned to `(template_id, template_version, workflow_id)` with `allowed_inputs`, `allowed_outputs`, `allow_artifacts`, and `allow_files`.
  - `app_runs`: maps every run started through an app to `(slug, release_version)` so app credentials can only inspect and download artifacts/files from runs owned by that exact app.
  - `internal/store/postgres_test.go` and `scripts/backup-restore-drill.sh` now verify migration version `36` (including `000034_published_apps`, `000035_reservation_retain_on_failure`, and `000036_voice_sessions`).

- **Strict credential & authorization boundary (`internal/api/session.go`, `internal/api/apps.go`, `members.go`)**:
  - Operator management routes (`GET/POST /api/v1/published-apps`, `GET /api/v1/published-apps/{slug}`, `POST /api/v1/published-apps/{slug}/rollback`, `POST /api/v1/published-apps/{slug}/revoke`) enforce RBAC (`owner`/`builder` to publish & rollback; `owner`/`builder`/`operator` to revoke; `validRole` to list/read).
  - Publishing rejects unpinned template instances and any `allowedInputs` field not declared in the template's `inputSchema`. Raw `app_...` tokens are returned only once at initial publish or `rotateToken: true`.
  - App-user routes (`/api/v1/apps/{slug}`, `/runs`, `/runs/{runId}`, `/runs/{runId}/artifacts/{artifactId}`, `/runs/{runId}/files/{fileId}/versions/{version}`) bypass operator cookies and require constant-time matching against `token_digest` for an `ACTIVE` app.
  - Conversely, `authMiddleware` detects app credentials (`X-App-Token` or `Bearer app_...` matching `published_apps.token_digest`) and blocks them with `403` from **all** operator APIs and `/api/v1/session`.

- **Policy-filtered outputs & validated artifact/file delivery (`internal/api/apps.go`)**:
  - Validates inputs strictly against the active release's `allowedInputs`.
  - Reads outputs using the release that started the run (preserving policy across rollbacks), strips forbidden/internal keys (`apiKey`, `secret`, `token`, `system_prompt`, `stack`, `error`, etc.), filters top-level keys to `allowedOutputs` (or safe summary defaults when empty), and redacts strings via `observer.RedactString`.
  - Collects F05 `FileHandle` references from policy-approved run artifacts (JSON-normalizing Go struct handles such as `core.FileHandle` in `MemoryStore`) and serves both artifacts and referenced files with `X-Content-Type-Options: nosniff` and `Content-Security-Policy: sandbox`. Unrelated workspace files return `403`; foreign runs return `404`.

- **Standalone UI (`ui/src/pages/PublishedAppPage.tsx`, `ui/src/App.tsx`, `TemplatesPage.tsx`)**:
  - `/apps/:slug` mounts **outside** `<SessionGate>` and `<DashboardLayout>`, so app users never load the operator sidebar, nav, session cookie, or WebSocket stream.
  - `TemplatesPage` adds a **Published User-Facing Apps** section to publish from pinned instances, copy the one-time app access key, open `/apps/:slug`, roll back, or revoke releases.

**Verification**:
- `go test -race -count=1 ./internal/store ./internal/api` passed (`TestU03PublishedAppIsolationPolicyOutputsArtifactsAndRollback` verifies unpinned rejection, undeclared input rejection, secret/field policy filtering, live F05 file download with `nosniff` + `sandbox` CSP, unrelated file `403`, foreign run `404`, rollback, revoke, and `403` blocking of app tokens from operator APIs + `/api/v1/session`).
- `go build ./cmd/server && go build ./cmd/orch`, `npm --prefix ui run lint && npm --prefix ui run build && node --test ui/tests/*.mjs`, and Playwright `ui/smoke/u03-app.mjs` all passed.

Limits: The local operator and app walkthroughs passed, and PostgreSQL 17 integration tests verified migrations through version `36` on 2026-12-21. Live accounts and multi-schema backup/restore drills remain release checks (`R10`).

### B04–U03 Audit Pass
Added dedicated test suites (`internal/executor/actions_governance_u_test.go`, `internal/store/templates_test.go`, `internal/store/apps_test.go`, `internal/api/security_matrix_u_test.go`, `ui/tests/download-artifact.test.mjs`) and fixed two hardening gaps uncovered by the audit:
1. **`internal/executor/actions.go`**: added `redactPreviewURL` (stripping URL userinfo and redacting sensitive query parameter values like `token`, `secret`, `key`, `sig`, `pass`, `auth`) and decoupled `digestPayload` from `previewData` for `automation.invoke` and `sandbox.run` so webhook/fixture query secrets never leak into approval previews.
2. **`internal/api/apps.go`**: extended `collectArtifactFileHandles` to decode JSON-string-encoded artifact payloads before walking for workspace `FileHandle` objects (matching struct normalization).

### Resumed audit checkpoint

Published app file listing and download derive references from policy-filtered artifact output and require the file to have been produced by that run. Hardening commits resolved U02 template rollback on failed `SaveTemplateInstance` (`76cfb48`), U03 active app/release recheck before `PrepareRun` with orphan `QUEUED` run cancellation if `RecordAppRun` fails (`43eebca`), and U03 execution from the immutable pinned `(rel.TemplateID, rel.TemplateVersion)` snapshot overlaid with instance `ConnectionBindings` (`76cfb48`, tested by `TestAppExecutesPinnedTemplateEvenIfWorkflowMutated`). Remaining U01 editor/runtime alignment checks live in [todo.md](../../todo.md) (`R08`, `R13`). [Audit details](../../progress.md)
