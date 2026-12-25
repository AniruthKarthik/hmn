# Phase O — Interoperability, agents, skills and model policy

> **Enterprise Platform** (2/7) · [Home](../README.md) · ← [Phase F: Foundations](01-foundations-phase-f.md) · [Phase G: Connectors](03-connectors-phase-g.md) →

This document tracks Phase O implementation built on top of the completed Phase F foundations (`F01`–`F09`).

## Versioned agents, skills and typed run inputs (O01)

Migration 23 adds `skill_versions`, `skill_heads`, `agent_versions`, and `agent_heads` inside each workspace schema. Drafts receive sequential version numbers (`DRAFT`). Publishing updates the head pointer atomically (`PUBLISHED`) and, for agents, projects the published head into the legacy `agents` table so existing lookup paths (`GET /api/v1/agents`, task `agentId` bindings) stay compatible. Publishing an older version performs an atomic rollback without erasing version history.

`internal/core/catalog.go` defines strict specs and validators:
- `SkillSpec` carries reusable `instructions` (max 32 KiB), typed `inputSchema`/`outputSchema` (`FieldSchema` supporting `string`, `int`, `number`, `bool`, `map`, `array`, `file`), capability references, and scope-only `credentialScopes` (embedded bearer tokens and common secret prefixes are rejected).
- `AgentSpec` carries role, optional provider/model pair, `systemPrompt`, `capabilities`, scope-only `credentialScope`, and `skillRefs` (`id` + optional `version`; `0` resolves the currently published head at run pin time). `SaveAgentVersion` rejects references to missing or unpublished skills.
- `RunInput` carries optional per-run `goal` (max 16 KiB), `event` object, workspace-bound `files` (`[]core.FileHandle`, max 32), and `params` object (total JSON max 128 KiB).

REST routes (`internal/api/catalog.go`):
- Workspace-readable: `GET /api/v1/catalog/skills`, `.../skills/{id}/versions`, `.../skills/{id}/versions/{version}`, and matching `/catalog/agents` routes.
- Builder/owner-only: `POST /api/v1/catalog/skills`, `POST .../skills/{id}/versions/{version}/publish`, and matching `/catalog/agents` routes.
- `POST /api/v1/workflows` tasks now accept optional `agentId` (binding catalog agents without duplicating provider/model).
- `POST /api/v1/workflows/{id}/execute` remains backward compatible with an empty body, and optionally accepts `{ "input": { ...RunInput } }`.

At workflow admission, `snapshotDefinition` writes a numeric version into each snapshotted agent's skill reference and stores the matching `SkillVersion` in the run definition. An unversioned reference resolves the published head once for that skill during admission. Two agents in the same run can use different revisions. `prepare` validates `RunInput` and its workspace file handles before saving it with the run. For a single selected agent, the executor adds the pinned instructions and run input to its prompt. Direct agent execution uses `options.credential` when supplied and otherwise resolves the selected agent's `credentialScope` on a task-local copy. Approvals for tasks bound to an agent use the same direct-execution credential reference in their preview and digest. Model-policy execution uses the selected connection's scoped credential and the same prepared prompt. Publishing or rolling back the catalog after workflow admission does not change a run's pinned version. Older snapshots retain their recorded skill lookup behavior.

`dsl.WorkflowDefinition` also accepts optional `input_schema` (`InputSchema`), preserving local YAML/JSON authoring compatibility.

Limits: the visual workflow builder UI does not yet expose dedicated forms for authoring skill/agent version drafts (REST/API authoring is shipped; guided non-technical forms belong to U01).

## Governed tools and declarative connectors (O02)

Migration 24 adds `tool_actions` inside each workspace schema. Owners register credentialed declarative HTTP API actions. Builders and owners manage uncredentialed actions (`PUT /api/v1/tools/{name}`, `DELETE /api/v1/tools/{name}`); all workspace roles can inspect `GET /api/v1/tools`. Action definitions specify `method`, `baseUrl` (HTTPS required for all non-loopback hosts), optional `pathTemplate` with `{param}` substitution (`url.PathEscape`), explicit `allowedHosts` egress allowlist (defaults to the `baseUrl` host), typed `inputSchema`/`outputSchema` (`core.FieldSchema`), optional `credentialId` + `authHeader`/`authScheme` (`Bearer` or `raw`), `sideEffect` + F06 `category`, deny-by-default `allowedAgents`, `maxResponseBytes` (default 64 KiB, max 1 MiB) and `timeoutMs` (default 15 s, max 60 s).

Credentials are bound separately in the workspace vault (`internal/secrets/vault.go`) using `scope.Action == "tool.invoke"`, strictly matching `(workspace, agentId, toolName, "tool.invoke")`. LLM `"generate"` keys cannot be reused for tool invocations, and tool credentials cannot leak into definitions, logs, responses or error strings.

`internal/providers/types.go` extends `Message`, `GenerateRequest`, and `GenerateResponse` with backward-compatible `ToolDefinition` and `ToolCall` structs. `internal/providers/openai` maps `tools`, `tool_calls`, and `tool_call_id` (returning tool calls even when `content` is `null`).

Both execution paths share the single `governedToolInvoker.Invoke` path in `internal/executor/tools.go`:
- **Model-directed tool calls**: `AgentExecutor.Execute` attaches allowed tool definitions when `provider.Capabilities().SupportsTools` is true and runs a bounded loop (up to 5 rounds), appending redacted, bounded `role: "tool"` messages (16 KiB max) back to the model and accumulating token usage across rounds.
- **Explicit workflow steps**: the compiled `tool.invoke` worker accepts `{ "tool": "<name>", "arguments": {...} }` and executes the exact same validator, policy check, credential resolver, redirect-restricted HTTP client (max 3 redirects, rejects hosts outside `allowedHosts`), output schema check, and secret-echo detector.

Side-effect tools (`sideEffect: true`) route automatically through F06 `store.ActionStore` (`BeginActionEffect` / `FinishActionEffect`): duplicate invocations return cached results without repeating the HTTP call, `4xx` (except `408`) marks `FAILED`, and timeouts/5xx/read errors/secret echoes mark `UNCERTAIN` for human review. Every call emits correlated `TOOL_INVOKED` or `TOOL_FAILED` audit events.

Limits: OpenAI is the first provider adapter wired for native function/tool calling; Anthropic/Gemini/Groq tool-call mappers and dedicated visual connector authoring UI remain follow-on work (G01/U01).

## Bidirectional MCP and A2A interoperability (O03)

No new database migration is required; O03 builds directly on durable runs (`000010`), scoped trigger keys, vault `tool.invoke` secrets (`000017`), and correlated `TOOL_INVOKED`/`TOOL_FAILED` events.

**Inbound MCP server (`POST /api/v1/mcp`, `internal/api/mcp.go`)**:
- JSON-RPC 2.0 over HTTP supporting protocol versions `2025-03-26` and `2024-11-05` (unsupported versions return JSON-RPC `-32602`).
- `tools/list` exposes workspace workflows as `workflow:<id>` plus `execution.status` (scoped trigger credentials see only their permitted workflow).
- `tools/call` on `workflow:<id>` enforces `operator`/`owner` role or matching scoped trigger key with `idempotencyKey`, validates optional `core.RunInput`, pins it onto the run, and returns `{ runId, workflowId, status, handle }`. `execution.status` monitors status by authorized handle.

**Inbound A2A agent protocol (`internal/api/a2a.go`, protocol version `0.2.0`)**:
- `GET /.well-known/agent.json` returns public protocol discovery metadata without exposing tenant workflow names.
- `GET /api/v1/a2a/agent` (authenticated, all workspace roles) exposes workspace skills (workflows) and capabilities.
- `POST /api/v1/a2a/tasks` (operator/owner), `GET /api/v1/a2a/tasks/{runID}` (all roles), `POST /api/v1/a2a/tasks/{runID}/cancel` (operator/owner), and `POST /api/v1/a2a/tasks/{runID}/resume` (operator/owner) support version checks, idempotency keys, typed `RunInput`, and artifact retrieval.

**Outbound interop workers (`internal/executor/interop.go`)**:
- Compiled `mcp.call` worker validates `protocolVersion`, enforces HTTPS-or-loopback and `allowedHosts` (blocking cross-host redirects), resolves optional vault credentials under `tool.invoke` scope `"mcp:<tool>"`, calls `initialize` then `tools/call`, guards response size (`1 MiB`) and secret echoes, and emits correlated `TOOL_INVOKED`/`TOOL_FAILED` events.
- Compiled `a2a.invoke` worker validates `protocolVersion` (`0.2.0`), resolves optional vault credentials under `"a2a:<workflowId>"`, submits `POST /api/v1/a2a/tasks`, polls status until terminal, propagates local cancellation/timeout via best-effort `POST .../cancel`, handles `401`/`403` cleanly without leaking secrets, and correlates `remote_run_id` in durable events.

Limits: live external IDE clients (e.g. VS Code/Claude Desktop) and external third-party A2A servers require operator deployment configuration and credentials; contract tests exercise a real peer orchestrator instance and JSON-RPC MCP fixture over `httptest`.

## Bounded, goal-driven coordination and durable handoffs (O04)

Migration 25 adds `coordination_handoffs` inside each workspace schema (indexed on `(parent_run_id, created_at)` and `(child_run_id)`), paired with `store.HandoffStore` (`RecordHandoff`, `UpdateHandoff`, `ListHandoffs`) in `internal/store/handoffs.go`.

Instead of requiring manual per-run task/agent wiring, `POST /api/v1/goals` (`internal/api/goals.go`, `operator`/`owner`) accepts a `GoalRequest` (`goal`, optional `requiredCapabilities`, optional typed `core.RunInput`, `maxDepth`, `maxTasks`, `timeoutMs`, `maxTokens`, `failurePolicy`, `depth`). `GET /api/v1/goals/{runID}` is readable by all workspace roles and `POST /api/v1/goals/{runID}/cancel` is restricted to `operator`/`owner`.

Execution flow in `internal/executor/coordinator.go`:
1. **Bounds and quota validation**. `normalize` caps `maxDepth` (1–5, default 2), rejects `depth >= maxDepth`, caps `maxTasks` (1–16, default 10), and caps `timeoutMs` (100–300000, default 60000). `StartGoal` validates input file handles and checks `maxTokens` against the daily token limit. The preflight quota check is advisory. The durable start enforces the running limit for the parent and again for every child. A child denied a slot ends before generating and its handoff records the failure.
2. **Dynamic capability discovery**: `discoverSpecialists` lists all published `AgentVersion` heads (`ListAgentVersions(ctx, "")`) in deterministic order with no per-run manual assignment — scaling cleanly past 100+ specialist definitions. When `requiredCapabilities` is omitted, capabilities are matched directly against the goal text.
3. **Parent/child durable lineage**: `execution_runs` enforces `FOREIGN KEY (workflow_id, parent_id) REFERENCES execution_runs(workflow_id, id)`. The parent coordinator run and every delegated child run share `workflow_id = "goal-" + parentRunID` with `child.ParentID = parentRunID`. Each delegation snapshots and pins the exact `AgentVersion` and referenced `SkillVersion`s into the child run definition so later catalog publishes never change historical replays.
4. **Parallel delegation and handoffs**: Independent specialists run in parallel goroutines. Each delegation persists a `DELEGATED` `HandoffRecord` (`selectedAgentId`, `selectedAgentVersion`, `depth`, `capability`, `reason`) and emits a `HANDOFF_RECORDED` event (wired into WebSocket fan-out and `AuditLogger`). Child results are updated atomically to `COMPLETED`, `FAILED`, or `CANCELED` and merged into a single `"Merged Goal Result"` JSON artifact on the parent run.
5. **Cancellation causes, partial failure, and budgets**: `StartGoal` layers `context.WithCancelCause` under `context.WithTimeoutCause` so external `CancelGoal`/`CancelRun` (`errGoalCanceled`), timeout (`errGoalTimeout`), and `FAIL_FAST` sibling cancellation (`errGoalFailFast`) produce distinct terminal statuses (`FAIL_FAST` cancels siblings as `CANCELED` while marking the parent `FAILED`, not `CANCELED`). `CONTINUE_ON_FAILURE` merges partial outputs and error entries (`partialFailure: true`) as long as at least one specialist succeeds; if all delegated specialists fail, the parent is marked `FAILED`. Optional `maxTokens` sums `TASK_TOKEN_USAGE` across completed child runs before finalizing each child run, failing over-budget delegations with `store.ErrBudgetExhausted`.

Limits: multi-level recursive sub-coordinator delegation (an agent autonomously submitting a child goal back through `StartGoal`) is bounded via `depth`/`maxDepth` at the entry point, and UI visualizations of handoff trees belong to U01.

## Workspace-scoped model connections and policy-driven routing (O05)

Migration 26 adds `model_connections` inside each workspace schema (`internal/store/model_connections.go`), separating model account configuration from vault secrets (`credentialId` references a workspace vault grant — raw keys are rejected). Each workspace manages its own connections, privacy tiers, entitlements, rate limits, and fallback chains in full isolation.

**Account type and endpoint enforcement (`ValidateModelConnection`)**:
- Supported `accountType` values are `api_key`, `enterprise_sso`, and `local`. Consumer/chat subscription types (e.g. `consumer_subscription`, `chatgpt_plus`, `claude_pro`, `personal_chat`) are explicitly rejected during setup with `store.ErrUnsupportedModel` (`400 Bad Request`).
- Supported `privacy` tiers are `standard` (rank 1), `enterprise_zero_retention` (rank 2), and `local_only` (rank 3). `local` connections default to `local_only`, require a loopback/RFC1918/`.local` endpoint, and forbid declaring any fallback connection with a lower privacy tier.

**Local / OpenAI-compatible offline adapter (`internal/providers/openai/provider.go`, `internal/config/providers.go`)**:
- `openai.NewCompatibleProvider(name, baseURL, apiKey, caps, localOnly)` reuses the existing OpenAI chat/models mappers over `httpclient.NewClientWithHTTP`. When `localOnly` is true, a custom `localOnlyRoundTripper` blocks non-loopback/private hosts at the transport layer and disables HTTP redirects (`CheckRedirect`), preventing cloud egress or silent downgrade even on redirects or misconfiguration.
- Both server and CLI share `LOCAL_LLM_URL` (plus optional `LOCAL_LLM_API_KEY`) registration via `config.RegisterProviders`.

**Entitlement verification (`POST /api/v1/models/connections/{id}/verify`)**:
- Owner-only endpoint probing `/models` through the connection's adapter and vault credential (`ResolveModelSecret` scoped to `action: "generate"`), persisting `VERIFIED` (with discovered models), `DENIED` (`401`/`403`, redacted message), or `UNAVAILABLE` (`5xx`/transport errors). Re-saving metadata without changing endpoint, credential, or account type preserves an existing `VERIFIED` status.

**Policy-driven routing (`internal/executor/model_policy.go`, `core.ModelRoutingPolicy`)**:
- `ModelPool.Route` evaluates workspace connections against `requiredCapabilities`, `privacy` ceiling, `maxLatencyMs`, `maxCostPer1kUsd`, preference (`cost`, `latency`, `privacy`), and explicit `allowedFallbacks`, returning both the ordered fallback chain and exact rejection reasons for excluded connections. When capable connections exist but are blocked by privacy, routing fails with `ErrPrivacyViolation` (`403`) rather than `ErrMissingCapability` (`422`).
- `local_only` policies and `local_only` primaries lock the fallback chain ceiling to `local_only` so an offline outage never downgrades to cloud.
- Per-connection `TokenBucketLimiter` enforces `rateLimitRps`/`rateLimitBurst`, and outage cooldowns (`30s` after transient/5xx failures) steer subsequent traffic to permitted fallbacks while leaving existing tasks without `options.modelPolicy` on the backward-compatible legacy path.
- REST routes (`internal/api/models.go`): `GET /api/v1/models/connections`, `GET /api/v1/models/connections/{id}`, and `POST /api/v1/models/route` (all workspace roles); `PUT`/`DELETE /api/v1/models/connections/{id}` and `POST /api/v1/models/connections/{id}/verify` (owner-only). `ui/src/pages/ProvidersPage.tsx` renders a read-only summary of workspace model connections.

Limits: interactive editing of model connections in the web UI belongs to U01, and live enterprise subscription/SSO provider account checks require operator-supplied credentials.

## Typed decision actions and evaluation steps (O06)

No new database migration is required; O06 builds on `core.ExecutionOptions`, existing deterministic `options.when` branch evaluation, O05 `ModelPool` routing, and durable `DECISION_RECORDED` trace events (`internal/events/types.go`, subscribed by WebSocket and `AuditLogger`).

`core.DecisionSpec` (`internal/core/execution_options.go`) supports two strict classification modes:
- `kind: "bool"` (must not declare `labels`)
- `kind: "enum"` (requires `1`–`64` unique labels, forbidding `"ABSTAIN"` as a label so abstention remains unambiguous)

Optional controls include `question`, `minConfidence` (`0`–`1`), `allowAbstain`, `onInvalid` (`fail`, `abstain`, or `review`), `reviewers` (up to 8 secondary reviewers via `agentId`, `connectionId`, or `provider`+`model`), and `onDisagree` (`review`, `abstain`, or `fail`).

Execution (`internal/executor/decisions.go`):
- Compiled `decision.classify` (and any task declaring `options.decision`) resolves the target model in priority order: O05 `options.modelPolicy` → pinned catalog `agentId` (capturing `version`) → explicit `provider`+`model` (respecting `managedOnly` and vault credentials).
- Responses are parsed strictly as a single JSON object (optionally stripping one markdown code fence); missing decisions, wrong scalar types, labels outside the closed set, or invalid/out-of-range confidence values are rejected as invalid.
- **Branch safety invariant**: whenever `outcome` is not `"DECIDED"` (i.e. `ABSTAIN`, `REVIEW`, `INVALID`, or `DISAGREED`), `decision` is forced to `null` so downstream `options.when` conditions checking a decided value can never fire accidentally, while dedicated review/abstain branches match `needsReview: true`, `abstained: true`, or `outcome`.
- **Reviewer cross-check**. Each reviewer evaluates the same input independently and records a vote with its provider, model, version, outcome and redacted error. A disagreement or provider error applies `onDisagree`. Failure to reserve or persist usage stops the review and the task reports the accounting error.
- **Usage and budgets**. Before each primary or reviewer call, the executor reserves estimated prompt tokens, up to 512 output tokens and estimated spend. It settles reported usage before parsing the decision. Missing usage and ambiguous provider errors are accounted at the reserved estimate. Known provider rejections release the reservation. Workflow trace events also record reported token counts.
- **Repeatable fixture evaluation**: compiled `decision.evaluate` and RBAC-protected `POST /api/v1/decisions/evaluate` (`operator`/`owner`, `internal/api/decisions.go`) classify up to 200 labeled examples and report `total`, `correct`, `incorrect`, `abstained`, `needsReview`, `invalid`, `accuracy`, and `decidedAccuracy`, alongside model/provider/version metadata.

Workflow and API evaluations share the workspace budget, including reviewer calls for each fixture item. The synchronous API has no run ID and still creates usage reservations. On an accounting error it stops processing examples. A cap refusal returns a conflict and completed calls remain charged. Ad hoc reservations that survive an interruption count through their UTC budget day.

Every classify and evaluate execution emits a correlated `DECISION_RECORDED` event containing `workspace_id`, `actor`, `provider`, `model`, `version`, `connection_id`, `outcome`, `decision`, `confidence`, `disagreed`, and `invalid`.

Limits: visual decision/reviewer configuration forms in the workflow builder belong to U01, and live accuracy benchmarks against real hosted or local weights depend on operator model endpoints.

### Resumed audit checkpoint

Owners manage credentialed HTTP tools; builders can register or update uncredentialed tools, and the store checks the current record at write time. Hardening commits resolved `O02` uncertain-effect error wrapping (`store.ErrEffectUncertain` on `EffectUncertain`, `ErrNotApplied` on `4xx != 408` in `76cfb48`), `O04` shutdown/admission tracking (`StopAdmission`/`Wait` in `43eebca`) and inter-child `maxTokens` enforcement (`76cfb48`), and `O06` reviewer privacy ceilings (`local_only`/`enterprise_zero_retention` in `43eebca`). Independent MCP IDE clients, durable A2A peer polling, pre-call goal token reservation inside `runGoal`, and full coordinator plan/skill snapshot persistence remain release tasks (`R03`, `R05`, `R12`) in [todo.md](../../todo.md). [Audit details](../../progress.md)
