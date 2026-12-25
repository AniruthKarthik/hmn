# Phase 1: Repository Architecture & Codebase Investigation

> **Core Architecture** (1/10) · [Home](../README.md) · [Foundational Concepts](02-foundational-concepts.md) →

## Current implementation reference

For the current repository inventory, migrations, runtime boundaries and test evidence, use the checkpoint map. The numbered architecture walkthrough also covers the original CLI, DAG and persistence design. [Checkpoint and reading order](../README.md).


## Real files and current foundation reference

F05 adds versioned binary files, workspace-bound handles, upload/download APIs, immutable revisions, expiry and revocation. The compiled file.create, file.read and file.write workers pass handles between tasks and runs. See [01-foundations-phase-f.md](../02-enterprise-platform/01-foundations-phase-f.md) for the full current contracts, call traces, limits and verification evidence. Earlier descriptions of JSON task outputs still apply to those existing artifacts.


 
## Durable execution admission and recovery

F04 preserves QUEUED admissions across a process crash. After the listener binds and all workspaces initialize, the owning runtime loads their immutable definitions and inherited artifacts and starts them once. Previously RUNNING work becomes INTERRUPTED. Committed task results remain available, and incomplete or uncertain work requires explicit continuation subject to the F06 effect ledger and reconciliation rules. Migration 18 stores owner_epoch. Database execution writes compare the active generation while holding a shared row lock, so results from an old runtime cannot commit after ownership transfer.

Overlap defaults to reject. WORKFLOW_OVERLAP_JSON in a self-hosted deployment or workflowOverlap in a shared workspace manifest can select queue for individual workflow IDs. Queued executions wait FIFO. Admission is capped at 64 reservations per workspace and eight waiting runs per workflow. Definition edits retain exclusive admission. Waiting runs can be canceled before they start. Graceful shutdown cancels admitted work. Forced process loss leaves unclaimed work available for startup recovery. Each tenant has an independent task limiter. F08 adds remote worker claims and result leases.



## Runtime boundaries and credentials

cmd/server/workspaces.go now opens either one self-hosted runtime or a shared service selected by WORKSPACES_JSON. A workspace has its own store, executor, agent registry, event bus and supervisor. cmd/server/runtime.go owns startup and shutdown. Shared routing uses the configured HTTPS origin host and rejects unknown hosts with 421. Global provider and workflow-trigger keys are excluded from shared execution. Each configured workspace consumes a pool and requires a separately provisioned database/schema and restricted database role.


## Workspace access (F02)

Migration 16 adds workspace_members. The server validates DEPLOYMENT_MODE at startup. Production requires PostgreSQL, a 32-character or longer owner key, an HTTPS UI origin, and disabled Compose editing and memory fallback.

## Workspace ownership (F01)

The server now resolves WORKSPACE_ID at boot. It defaults to default. A runtime owns one workspace and its own executor, store and event bus. Self-hosted mode opens one runtime. Shared hosting routes configured origin hosts to independent runtimes, each with a separate database or schema and dedicated database role.

This document is a durable, code-verified architectural reference for `llm-orchestrator` (`github.com/AniruthKarthik/llm-orchestrator`). Every claim about runtime behavior, interfaces, schemas, endpoints, and tests is derived directly from inspecting the repository source files and running local checks, rather than trusting existing READMEs or prose docs unverified.

---

## 1. Project Inventory

### 1.1 Entry Points & Executables

| Path | Kind | Purpose & Current Wiring |
|---|---|---|
| `cmd/server/main.go` | Go main binary (`server`) | Primary HTTP/WebSocket server, static UI host (`ui/dist` if present), startup PostgreSQL migrations/advisory-lock ownership/interrupted-run reconciliation, provider registration, supervisor, buffered audit logger, graceful shutdown. |
| `cmd/server/browser_smoke_test.go` | Build-tagged Go test (`//go:build browser_smoke`) | Starts `run()` with a fake `browser-smoke` provider for Playwright Chromium smoke testing (`ui/smoke/workflow.mjs`). |
| `cmd/orch/main.go` | Go main binary (`orch`) | Local CLI runner for YAML/JSON workflows using in-memory `MemoryStore`, `EventBus`, `Supervisor`, interactive stdin/auto-approve prompt loop, plus subcommand dispatch (`commands.go`) and legacy agent shim (`legacy_agents.go`). |
| `cmd/orch/commands.go` | CLI subcommands | Implements `lint`, `scaffold`, `trace`, and `replay` subcommands. |
| `cmd/orch/legacy_agents.go` | CLI compatibility shim | Registers hardcoded `researcher-1` and `comedian-1` agents when referenced by legacy YAML workflows. |
| `cmd/testgroq/main.go` | Standalone diagnostic | Minimal Go program wiring an ad-hoc `LLMWorker` directly to `groq.NewGroqProvider` using `GROQ_API_KEY`. |
| `ui/src/main.tsx` | React SPA entry | Mounts `App` (`ui/src/App.tsx`) with React Router, `SessionGate`, `DashboardLayout`, `ErrorBoundary`, `WsContext`, and `Toaster`. |

### 1.2 Internal Go Packages (`internal/`)

| Package | Files (Non-Test) | Architectural Responsibility |
|---|---|---|
| `internal/config` | `config.go`, `providers.go` | `.env` loading (`godotenv`), server/DB env parsing, shared provider registration (`GROQ_API_KEY`, `OPENAI_API_KEY`, `ANTHROPIC_API_KEY`, `GEMINI_API_KEY`). |
| `internal/secrets` | `manager.go` | `SecretManager` interface and `EnvSecretManager` (`os.Getenv`). |
| `internal/core` | `workflow.go`, `task.go`, `artifact.go`, `checkpoint.go`, `execution_options.go`, `retry.go`, `memory.go`, `tool.go`, `utils.go` | Core domain entities, state machines, schema validation, run-scoped artifact views, versioned checkpoints, branching/iteration/context/image options, deep-copy helpers, plus un-wired `Memory` and `Tool`/`ToolPolicy` interfaces/registries. |
| `internal/dag` | `definition.go`, `validator.go`, `topo.go`, `execution_plan.go`, `errors.go` | Definition limits/validation, DFS cycle/reference validator, Kahn-style topological stage planner with sorted deterministic frontiers. |
| `internal/dsl` | `dsl.go` | Strict YAML (`gopkg.in/yaml.v3` `KnownFields`) and JSON (`DisallowUnknownFields`) parsers + `Compiler` to `*core.Workflow`. |
| `internal/agents` | `agents.go`, `request.go` | `Agent`, `AgentRegistry`, `AgentExecutor` (LLM call + JSON/text parsing + token usage emission), and `prepareRequest` (UTF-8-byte context budgeting, `{{...}}` prompt interpolation, direct dependency & run artifact assembly, inline image pass-through). |
| `internal/providers` | `provider.go`, `registry.go`, `types.go`, `errors.go`, `messages.go` | Unified `Provider` interface, thread-safe concurrent-refresh model catalog cache, typed error classification (`FailureCanceled`, `FailureConfiguration`, `FailureThrottled`, `FailureTransient`, `FailureResponse`), retry/fallback rules, OpenAI-compatible vision payload helper, default context windows. |
| `internal/providers/{anthropic,gemini,groq,openai}` | `provider.go`, `generate.go`, `mapper.go`, `types.go` | Native HTTP adapters (no third-party provider SDKs) over `internal/httpclient` for Messages/GenerateContent/ChatCompletions and `/models` discovery. |
| `internal/providers/providertest` | `generate.go` | Shared fake-HTTP contract test harness used by all 4 provider adapter suites. |
| `internal/httpclient` | `client.go` | Timeout-bounded `http.Client` wrapper with Bearer auth default and custom header override for `Get`/`Post`. |
| `internal/executor` | `executor.go`, `admission.go`, `runs.go`, `approval.go`, `graph_options.go`, `worker.go`, `router.go`, `middleware.go`, `recover.go`, `limiter.go`, `context.go`, `cost.go`, `result.go` | Workflow reservation & exclusive admission, immutable run preparation & resume, stage worker pool, branching/join/iteration execution, retry & fallback budgets, human approval gates, panic recovery & output validation middleware, `ConcurrencyLimiter`, overdue task `Supervisor`, plus un-wired `CostAwareRouter`/`ModelCostRegistry` and `TokenBucketLimiter`. |
| `internal/events` | `bus.go`, `event.go`, `types.go` | Async buffered `EventBus` (queue cap 1000), panic-isolated `Subscribe`, isolated `SubscribeBuffered` (per-sink cap 256), drop counter, graceful `Shutdown`. |
| `internal/observer` | `audit.go`, `analytics.go`, `logger.go`, `metrics.go`, `event_handler.go`, `tracing.go` | `AuditLogger` (persists non-run events and emits `slog.Info`), `ModelUsage` & `ParseModelPricing` (cost/latency analytics), plus un-wired `EventLogger`, `DefaultMetricsCollector`, `MetricsEventHandler`, `DefaultTracingProvider`. |
| `internal/plugin` | `plugin.go`, `registry.go` | `Plugin`, `ExecutionInterceptor` (`BeforeTask`/`AfterTask`), and `DefaultRegistry`. Only `PluginTypeObserver` interceptors are checked in `Executor.runTask`; no plugins are registered by stock entry points. |
| `internal/store` | `store.go`, `models.go`, `runs.go`, `definition.go`, `json_fields.go`, `listing.go`, `event_page.go`, `metrics.go`, `token_totals.go`, `trace.go`, `memory.go`, `memory_execution.go`, `memory_runs.go`, `postgres.go`, `postgres_execution.go`, `postgres_runs.go`, `postgres_errors.go` | Repository interface (`Store` embedding `RunStore`), record mappers with snapshot isolation, typed errors (`ErrUnavailable`, `ErrNotFound`, `ErrInvalid`, `ErrConflict`), `MemoryStore`, and `PostgresStore` (pgxpool + transactions + migrations + schema advisory lock). |
| `internal/api` | `server.go`, `workflows.go`, `executions.go`, `analytics.go`, `listing.go`, `observability.go`, `resources.go`, `session.go`, `trigger_auth.go`, `websocket.go` | REST router (`net/http` Go 1.22+ method+path patterns), CORS, 1 MiB body limit, API-key / HttpOnly session+CSRF / scoped CI trigger auth middleware, WebSocket live stream with origin checks and heartbeats, optional compose YAML editor, SPA static fallback. |

### 1.3 Migrations, Frontend, Infrastructure, Scripts & Examples

- **SQL Migrations (`migrations/`)**: 34 paired `.up.sql` / `.down.sql` files (`000001` through `000019`) managing PostgreSQL schema evolution from initial tables through durable execution runs, composite artifact foreign keys, audit sequence cursors, keyset pagination indexes, and token total rollups.
- **React Frontend (`ui/`)**:
  - Core: `src/App.tsx`, `src/api/client.ts`, `src/types/index.ts`, `src/store/useWorkflowStore.ts`, `src/store/useToastStore.ts`, `src/context/WsContext.ts`, `src/lib/executionEvents.ts`, `src/lib/utils.ts`.
  - Hooks: `src/hooks/useWebSocket.ts`, `src/hooks/usePagedResource.ts`, `src/hooks/useStorageMode.ts`, `src/hooks/useTheme.ts`.
  - Components: `src/components/layout/SessionGate.tsx`, `DashboardLayout.tsx`, `src/components/builder/TaskNode.tsx`, `src/components/Pagination.tsx`, `src/components/ui/{ErrorBoundary,InMemoryBanner,Toaster}.tsx`.
  - Pages: `DashboardPage.tsx`, `WorkflowsPage.tsx`, `WorkflowBuilderPage.tsx`, `ExecutionsPage.tsx`, `ExecutionHistory.tsx`, `QueuesPage.tsx`, `AgentsPage.tsx`, `ProvidersPage.tsx`, `ArtifactsPage.tsx`, `ConfigPage.tsx`.
  - Tests: `ui/tests/execution-events.test.mjs`, `ui/smoke/workflow.mjs`.
- **Build, Infra & CI**: `Makefile`, `Dockerfile`, `.dockerignore`, `docker-compose.yaml.example`, `.env.example`, `ui/Dockerfile`, `ui/nginx.conf`, `.github/workflows/ci.yml`, `scripts/smoke-server.sh`, `scripts/ci-workflow-pilot.py`.
- **Examples**: `examples/research_workflow.yaml`, `examples/branch_and_iteration.yaml`.
- **Existing Documentation**: `README.md`, `architecture.md`, `plan.md`, `FUTURE_FEAT.md`, `ui/README.md`, and 40+ files under `docs/` and `docs/modules/`.
- **Pre-existing Local Build Outputs (gitignored)**: `/server`, `/orch`, `ui/dist/` exist on disk in the workspace.

---

## 2. Technology Stack

- **Backend Language & Runtime**: Go (`go.mod` declares `go 1.25.9`; local environment runs `go1.27.3`). Standard library `net/http` (method-based ServeMux), `log/slog` (JSON structured logging), `encoding/json`, `image/png` + `image/jpeg` (inline image header/dimension checks).
- **Direct Go Dependencies (`go.mod`)**:
  - `github.com/jackc/pgx/v5 v5.9.2` — PostgreSQL pool, transactions, error codes (`pgconn.PgError`).
  - `github.com/golang-migrate/migrate/v4 v4.19.1` — File-based PostgreSQL schema migrations (`lib/pq` indirect driver).
  - `github.com/gorilla/websocket v1.5.3` — WebSocket upgrade, ping/pong, read/write deadlines (imported directly in `internal/api/websocket.go`, marked `// indirect` in `go.mod`).
  - `gopkg.in/yaml.v3 v3.0.1` — Strict YAML parsing/encoding (`dsl.go`, `commands.go`, `api/server.go`).
  - `github.com/joho/godotenv v1.5.1` — `.env` file loading (`internal/config/config.go`).
- **Database**: PostgreSQL 16 (`docker-compose.yaml.example` & `.github/workflows/ci.yml` use `postgres:16-alpine`), or volatile in-memory `MemoryStore` when `DATABASE_URL` is unset (or on failure with `ALLOW_MEMORY_FALLBACK=true`).
- **Frontend Stack (`ui/package.json`)**:
  - React `^19.2.6`, React DOM `^19.2.6`, TypeScript `~6.0.2`, Vite `^8.0.12`.
  - React Router DOM `^7.15.1` (SPA routing), `@xyflow/react` `^12.10.2` (DAG workflow builder), Zustand `^5.0.13` (client store), Axios `^1.16.1` (HTTP client), Tailwind CSS `^4.3.0` (`@tailwindcss/vite`, `@import "tailwindcss"` in `ui/src/index.css`), `lucide-react` `^1.16.0` (icons), `clsx` + `tailwind-merge`.
  - *Declared in `ui/package.json` but unused in `ui/src/`*: `recharts`, `date-fns`, `class-variance-authority`, `tailwindcss-animate`, `@radix-ui/react-dialog`, `@radix-ui/react-dropdown-menu`, `@radix-ui/react-slot`, `@radix-ui/react-tabs`.
  - Testing/Linting: ESLint `^10.3.0` + `typescript-eslint`, Node built-in `node:test`, `playwright-core 1.65.1` (Chromium smoke).
- **Containerization**: Multi-stage root `Dockerfile` (`golang:1.25.9-alpine` + `node:22-alpine` -> `alpine:3.20` non-root `app` user running `/app/server` with `SERVER_HOST=0.0.0.0` serving `ui/dist` and `migrations/`), plus standalone `ui/Dockerfile` (`nginx:stable-alpine` + `ui/nginx.conf` proxying `/api/` to `orchestrator:8080`).

---

## 3. Architectural Components & Subsystem Interactions

```text
  ┌─────────────────────────┐          ┌──────────────────────────────┐
  │ React SPA (ui/src/)     │          │ CLI (cmd/orch)               │
  │ - SessionGate / Axios   │          │ - YAML/JSON DSL Compiler     │
  │ - React Flow Builder    │          │ - Local Memory Executor      │
  │ - Execution Monitor/WS  │          │ - lint/scaffold/trace/replay │
  └────────────┬────────────┘          └──────┬───────────────┬───────┘
               │ HTTP / Cookie+CSRF / WS      │ REST (trace)  │ In-process
               ▼                              ▼               ▼
  ┌───────────────────────────────────────────────┐   ┌───────────────┐
  │ HTTP & WS API (internal/api)                  │   │ config /      │
  │ - authMiddleware (APIKey / Trigger / Session) │   │ secrets       │
  │ - workflows / executions / analytics /        │   └───────┬───────┘
  │   listing / observability / resources / ws    │           │
  └─────────────────────────┬─────────────────────┘           │
                            │                                 ▼
                            ▼                     ┌───────────────────┐
  ┌───────────────────────────────────────────┐   │ Provider Registry │
  │ Executor & Admission (internal/executor)  │   │ (internal/        │
  │ - Reserve/Release, PrepareRun/Resume      │   │  providers)       │
  │ - DAG ValidateDefinition + TopoPlanner    │   │ - OpenAI/Groq/    │
  │ - Stage workers (max 100) + Concurrency   │   │   Anthropic/Gemini│
  │   Limiter + Approval Gates + Supervisor   │   └─────────▲─────────┘
  └───────┬───────────────┬──────────────┬────┘             │
          │               │              │                  │
          │               │              ▼                  │
          │               │   ┌─────────────────────────┐   │
          │               │   │ AgentExecutor +         │───┘
          │               │   │ Prompt/Budget Assembler │
          │               │   │ (internal/agents)       │
          │               │   └─────────────────────────┘
          ▼               ▼
  ┌──────────────┐  ┌──────────────────────────────────────────┐
  │ EventBus     │  │ Store (internal/store)                   │
  │ (async pub/  │  │ - MemoryStore (RWMutex + deep snapshots) │
  │  sub, 1000q) │  │ - PostgresStore (pgxpool, migrations 1-34│
  └──────┬───────┘  │   advisory locks, projections + runs)    │
         │          └──────────────────────────────────────────┘
         ▼
  ┌──────────────────────────────────┐
  │ Observer & WS Subscribers        │
  │ - AuditLogger (slog + non-run)   │
  │ - WebSocket Hub (256/conn queue) │
  │ - ModelUsage (per-run analytics) │
  └──────────────────────────────────┘
```

### 3.1 Core Domain (`internal/core`), DAG (`internal/dag`), and DSL (`internal/dsl`)
- **`Workflow` & `Task`**: Protected by `sync.RWMutex`. `Workflow` tracks `ID`, `RunID`, `Status` (`PENDING`, `RUNNING`, `COMPLETED`, `FAILED`), `FailurePolicy` (`FAIL_FAST`, `CONTINUE_ON_FAILURE`), `Timeout`, and `Tasks map[string]*Task`. `Task` tracks `Status` (`PENDING`, `RUNNING`, `WAITING_FOR_APPROVAL`, `COMPLETED`, `FAILED`, `SKIPPED`, `CANCELED`), `SkipReason` (`CONDITION`, `DEPENDENCY`), `Attempt`, `OutputSchema`, `RetryPolicy`, `FailurePolicy`, `Options (*ExecutionOptions)`, `AgentID`, `Provider`, `Model`, and `RequiresApproval`.
- **Execution Options (`internal/core/execution_options.go`)**:
  - `When` (`BranchCondition`): inspects a direct prerequisite's output via `OutputReference` (`taskId` + `path` traversing maps and string-indexed slices) with operators `equals`, `not_equals`, `exists`, `not_exists`. Scalar comparisons use JSON serialization + `big.Rat` equality for numeric formats.
  - `Join`: `"all"` (default) or `"any"` (allows `SKIPPED` prerequisites with `SkipReason == CONDITION` as long as ≥1 direct prerequisite `COMPLETED`; fails/blocks on `FAILED` or `CANCELED` prerequisites).
  - `ForEach`: reads a JSON array from a direct prerequisite up to `Limit` (1–100); overall workflow work budget is `MaxWorkflowIterations = 2000`.
  - `Context`: `WindowTokens` (0–2,000,000) and `MaxOutputTokens` (0–64,000, `< WindowTokens`).
  - `Images`: up to 2 inline PNG/JPEG base64 images (`<= 256 KiB` decoded, `1..1024` px per side verified via `image.DecodeConfig`).
- **Validation & Planning (`internal/dag`)**: `ValidateDefinition` checks ID syntax (`ValidID`), non-empty names, limits (`MaxTasks = 1000`, `MaxRetries = 20`, `MaxTimeout = 24h`, `MaxWorkflowIterations = 2000`), reserved input keys (`dep_outputs`, `iteration_item`, `iteration_index`), duplicate dependencies, option validity, supported `OutputSchema` types (`string`, `int`, `bool`, `map`), and delegates to `Validator.Validate` (missing refs, self-edges, DFS cycle detection). `TopologicalPlanner.BuildExecutionPlan` computes Kahn-style stages with sorted zero-indegree frontiers (`ExecutionStage{Level, TaskIDs}`), yielding deterministic plans.
- **Checkpoints (`internal/core/checkpoint.go`)**: Current durable runs emit Version 2 progress checkpoints (`NewRunCheckpoint`: `Version: 2`, SHA-256 `Definition` hash excluding runtime state and `dep_outputs`, `Workflow` ID/status, and `Stage` integer). Legacy Version 0 and Version 1 checkpoints (`CreateCheckpoint`) remain readable by `ValidateCheckpoint` / `RestoreFromCheckpoint`, though active execution uses Version 2 checkpoints + `execution_tasks` / `execution_artifacts`.

### 3.2 Executor & Admission (`internal/executor`)
- **Workflow Reservation (`admission.go`)**: `Executor.Reserve(ctx, workflowID)` grants exclusive single-process ownership per workflow ID (max `64` concurrent workflow reservations), excluding concurrent runs, `PUT`, and `DELETE` via HTTP `409 Conflict`. `StopAdmission` sets `stopping = true` and cancels all active reservations; `Wait(ctx)` blocks on the `drained` channel until all reservations release.
- **Handler Routing Precedence & Middleware (`executor.go`, `router.go`, `middleware.go`)**: Resolves runnable handlers in four strict stages: (1) explicit `task.AgentID` loaded from admission snapshot; (2) inline `task.Provider`+`Model` creating a single-task `Agent`; (3) registered Go `WorkerRegistry` matching `task.Name`; (4) `Router.Route` (`CapabilityAwareRouter` picking `RoleExecutor` agents alphabetically, falling back to first sorted agent). Also supports optional `WorkflowMiddleware` (`UseWorkflowMiddleware`) around full workflow execution alongside `TaskMiddleware`.
- **Run Preparation & Snapshot (`runs.go`)**: `PrepareRun` snapshots the workflow, tasks, in-memory routing agents (`RoutingAgentIDs`), and persisted/registered explicit `AgentID`s into `store.Definition` and persists a `QUEUED` `RunRecord` + `execution_tasks` BEFORE HTTP `202` is returned. `PrepareResume` accepts `FAILED`, `INTERRUPTED`, or `CANCELED` parent runs, validates the latest checkpoint (if present), resets unfinished tasks via `Workflow.ResetForRun(true)` while keeping `COMPLETED` tasks and cloning their parent `ArtifactRecord`s into a new child `RunRecord` (`ParentID = parent.ID`). `Projected` is true only if the current workflow row still points to `parent.ID`.
- **Stage Loop, Task Execution, Retries & Fallback (`executor.go`, `graph_options.go`, `approval.go`)**:
  - `Executor.execute` validates, builds stages, loads snapshotted agents and inherited artifacts into `ExecutionContext`, calls `workflow.Start()` + `store.StartRun`, and iterates stages sequentially.
  - Each stage freezes a stage-start `ArtifactView` (`execCtx.Artifacts.View(wfID, runID)`), emits `STAGE_STARTED`, spawns up to `min(maxStageWorkers=100, len(stage.TaskIDs))` workers pulling tasks via an atomic index.
  - For each non-completed task: sets task deadline (`task.Timeout`), runs `taskGate` (dependency/condition/join/for_each gating), calls `task.Start()` + `store.UpdateTask`, optionally enters `waitForApproval` (creating a one-time `ApprovalRecord`, persisting `WAITING_FOR_APPROVAL`, releasing any semaphore requirement since semaphore acquisition happens *inside* `runAttempt`!), builds temporary `dep_outputs` (keyed by dependency `ID` and unambiguous `Name`), resolves handler (`task.AgentID` -> `task.Provider`/`Model` local agent -> `WorkerRegistry.Get(task.Name)` -> `Router.Route`), and runs `executeTaskBody` (single item or sequential `for_each` array iteration).
  - `executeWithRetry` loops up to `policy.MaxRetries + 1` per item, sharing an `agentCallBudget` of `policy.MaxRetries + 1 + maxFallbackCalls(2)` across retries and fallbacks. Each attempt acquires `ConcurrencyLimiter` (default 100 permits), runs `PluginTypeObserver` `BeforeTask`/`AfterTask` interceptors, executes handler wrapped in `TaskMiddleware` (`PanicRecoveryMiddleware`, `OutputValidationMiddleware`), persists `SaveAttempt` on failure or iteration, and backs off using `RetryPolicy.CalculateDelay` + 10% jitter floored by `providers.RetryDelay` (capped at 1m).
  - On task success, `store.CompleteTask` commits `COMPLETED` state + new `ArtifactRecord` atomically, then updates in-memory `task.Complete`, `execCtx.Artifacts.Register`, and broadcasts `TASK_COMPLETED`.
  - After each stage, writes a Version 2 checkpoint. On errors/cancellation, `finishWorkflow` cancels remaining unfinished tasks, computes `RunFailed` or `RunCanceled`, commits `store.FinishRun`, and broadcasts the terminal run event.
- **Supervisor (`recover.go`)**: Polls every 30s (`ListOverdueWorkflows(ctx, time.Now().Add(-5*time.Second))`) and calls `CancelRun` (or `CancelWorkflow` if `RunID == ""`).

### 3.3 Agents & Provider Layer (`internal/agents`, `internal/providers`, `internal/httpclient`)
- **Prompt Assembly (`internal/agents/request.go`)**:
  - Computes token budget as `min(128 KiB, window - maxOutputTokens - 32 - 2048*len(images))` where 1 UTF-8 byte = 1 conservative token. Default `window` is `128,000` for `openai/gpt-4.1-mini`, `gpt-4.1`, `gpt-4o`, `gpt-4o-mini`, and `8,192` for all other provider/model pairs unless overridden via `options.context.window_tokens`.
  - Reserving half of remaining context for user prompt when dependencies/items/artifacts exist, `interpolatePrompt` replaces `{{item}}`, `{{item.field}}`, `{{index}}`, `{{taskID}}`, `{{taskID.field}}`, and unambiguous `{{artifactNameAlias}}` (trimming `" Output"` suffix).
  - Appends sections to the system message in priority order: iteration item/index -> direct `dep_outputs` -> remaining prior-stage artifacts in `ArtifactView`, clipping cleanly on UTF-8 rune boundaries.
- **Output Parsing (`internal/agents/agents.go`)**: Emits `TASK_TOKEN_USAGE` (with `provider`, `model`, `prompt_tokens`, `completion_tokens`, `total_tokens`, `latency_ms`, `attempt`, optional `iteration`) immediately after `provider.Generate` succeeds (before `OutputValidationMiddleware`!). Strips optional ````json` / ```` fences and merges unmarshaled JSON object keys into `result` alongside `status`, `agent`, `role`; falls back to `result["response"] = resp.Content` and `result["output"] = resp.Content` if non-JSON; stringifies non-string `response` if `OutputSchema["response"] == "string"`.
- **Providers (`internal/providers/`)**: Global registry stores per-provider `catalogEntry` mutexes. `providers.List(ctx)` snapshots entries, launches concurrent background `/models` refreshes (3s timeout, 1m TTL on success, 5s cooldown on error), while `CachedCatalog()` returns cached models without network calls (used by `/metrics`).
  - OpenAI (`/chat/completions`, Bearer), Groq (`api.groq.com/openai/v1/chat/completions`, Bearer), Anthropic (`/v1/messages`, `x-api-key` + `anthropic-version: 2023-06-01`, fallback static model list if `/models` != 200), Gemini (`/v1beta/models/{model}:generateContent`, `x-goog-api-key`, strips `models/` prefix on `/models`).
  - `TextResult` rejects empty/whitespace content; `GenerationError` parses `Retry-After` (capped at 60s); `CanRetry` allows unknown, `FailureTransient`, and `FailureThrottled`; `CanFallback` allows `FailureTransient` and `FailureThrottled`.

### 3.4 Persistence & Schema (`internal/store`, `migrations/`)
- **Dual Model: Projections vs. Immutable Runs**:
  - Editable projection tables: `workflows` (has nullable `run_id` FK to `execution_runs`), `tasks` (PK `(id, workflow_id)`), `agents` (`id` PK), `artifacts` (composite FK `(task_id, workflow_id) REFERENCES tasks(id, workflow_id)`), `checkpoints`.
  - Immutable run history tables (Migration `000010`): `execution_runs` (`id`, `workflow_id`, `parent_id`, `status`, `definition JSONB`, `projected BOOLEAN`), `execution_tasks` (`state JSONB`), `execution_attempts` (`(run_id, task_id, attempt)`), `execution_artifacts` (`data JSONB`), `execution_checkpoints` (`state_data BYTEA`), `execution_approvals` (`state JSONB`), `legacy_execution_artifacts`.
  - Audit & Rollups: `event_logs` (`id` PK, `sequence BIGINT GENERATED ALWAYS AS IDENTITY` from Migration `000012`, `run_id` FK) and `model_token_totals` (Migration `000014`, atomically incremented inside `saveEvent` CTE via `schema-scoped event advisory transaction lock` + `ON CONFLICT (id) DO NOTHING` deduplication).
- **Concurrency & Isolation**:
  - `MemoryStore`: single `sync.RWMutex`, deep-copies maps/slices/pointers/structs (`core.DeepCopyValue`) on writes and reads, verifies JSON serializability via `encodeJSONFields`.
  - `PostgresStore`: 5s query/tx timeouts (except `InterruptRuns`, `AcquireExecutionOwner`, `Ping` using caller ctx), `classifyPostgresError` maps SQLSTATE `23505`/`23P01` -> `ErrConflict`, `23503`/`pgx.ErrNoRows` -> `ErrNotFound`, `22*`/`23*` -> `ErrInvalid`, others -> `ErrUnavailable`. `AcquireExecutionOwner` takes a session-level `pg_try_advisory_lock` on a dedicated `pgx.Conn` per `(database, schema)`.

### 3.5 HTTP API, Security, EventBus & Frontend (`internal/api`, `internal/events`, `internal/observer`, `ui/`)
- **Authentication & Authorization (`internal/api/session.go`, `trigger_auth.go`)**:
  - An empty API_KEY permits anonymous access only in default-workspace development mode. Production requires authentication and PostgreSQL. Shared hosting uses each manifest entry's independent owner key and origin. With authentication configured,
    1. Public endpoints include /api/v1/health, /api/v1/ready, /api/v1/session, configured SSO start/callback routes and static UI assets. SSO callback state, nonce and token identity are separately verified.
    2. Header credentials use X-API-Key or Authorization Bearer. The owner key is compared in constant time. Issued user/service keys are resolved by digest to a current membership, then checked against the matched route permission.
    3. Scoped CI trigger auth (`WORKFLOW_TRIGGER_KEYS_JSON`): SHA-256 lookup restricted to `POST /api/v1/workflows/{id}/execute` (must match scoped workflow ID and include `Idempotency-Key`) and `GET /api/v1/executions/{runID}/status` (masks foreign runs as 404; other routes return 403).
    4. Browser session cookie (`orch_session`, `HttpOnly`, `SameSite=Strict`, `Path=/api/v1`, 12h TTL, HMAC-SHA256 signed with ephemeral per-process `sessionKey`): non-GET/HEAD writes require matching `Origin` (`sameOrigin`) AND `X-CSRF-Token`.
- **Event Delivery & Recovery (`internal/events`, `internal/api/websocket.go`, `observability.go`, `ui/src/lib/executionEvents.ts`)**:
  - Durable transitions (`StartRun`, `FinishRun`, `persistRunTask`, `SaveApproval`, `InterruptRuns`, `publishEvent`) commit to `Store` (`event_logs` / `m.events`) with deterministic IDs (`transitionID`, `approval.ID`, `event.ID`) and then publish to `EventBus` (1000-slot channel, 1 worker in `cmd/server`, 10 workers in `cmd/orch`). Note that `publish` attaches `event.RunID = reservation.run.ID` on active-run stage events (`StageStarted`/`StageCompleted`/`StageFailed`), so `publishEvent` commits them synchronously *before* broadcasting.
  - `AuditLogger` uses `SubscribeBuffered` (256-item isolated channel), logs every subscribed event via `slog.Info`, and writes to `Store` only as a defensive fallback if `event.RunID == ""` (unreserved emissions), avoiding duplicate persistence of run-scoped events.
  - WebSocket `/api/v1/ws` checks origin (empty, `sameOrigin`, or explicit non-`*` `ALLOWED_ORIGIN`), tracks active sockets (`socketsDone`), creates a 256-event channel (overflow increments `Dropped()` and disconnects the client), sends 25s Pings with 60s pong deadline, re-validates session/key on heartbeat, and writes with a 5s deadline.
  - `ExecutionsPage` polls `/api/v1/events?cursor=...` every 5s (using commit-ordered `sequence` with `reset` handling), merges with live WS events in `getExecutionEvents`, and deduplicates by `event.id`.

---

## 4. Feature Classification (Verified Implementation Status)

### 4.1 Fully Implemented Functionality
- **Workflow CRUD & Validation (`POST/GET/PUT/DELETE /api/v1/workflows`, `/plan`, `orch lint`, `orch scaffold`)**: Atomic transaction/mutex replacement, strict unknown-field rejection on JSON/YAML, 1 MiB body limits, keyset-paged workflow & queue filtering (`limit` `1..200`, `search` query), draft creation with incomplete provider/model, execution-time paired provider/model & provider-registration validation (tasks omitting both fields fall through to programmatic worker or router resolution), deterministic Kahn stage planning (`GET /workflows/{id}/plan`).
- **Concurrent DAG Execution, Branching, Joins & Bounded Iteration**: Parallel stage execution (up to 100 stage workers, default 100 global semaphore permits), `FAIL_FAST` and `CONTINUE_ON_FAILURE` at both workflow and task levels, `options.when` (`equals`/`not_equals`/`exists`/`not_exists`), `options.join` (`all`/`any`), `options.for_each` (1–100 items, sequential per-item retry, `items` output array).
- **Prompt Assembly, Context Budgeting & Multimodal Vision**: UTF-8-byte budget calculation, `{{taskID.field}}`/`{{alias.field}}`/`{{item}}`/`{{index}}` interpolation, direct-dependency prioritization, and validated inline PNG/JPEG image payloads mapped to OpenAI, Groq, Anthropic, and Gemini wire formats.
- **Provider Adapters & Catalog Discovery**: OpenAI, Groq, Anthropic, and Gemini generation + `/models` caching with single-flight concurrent refresh, typed error classification, bounded `Retry-After` delays, jittered backoff, and up to 2 eligible fallbacks within a shared `maxRetries + 3` provider-call budget.
- **Human-in-the-Loop Approvals**: One-time `ApprovalRecord`s persisted with `WAITING_FOR_APPROVAL`, permit-free waiting, REST (`GET /approvals`, `POST .../approve`, `.../reject`) and interactive CLI (`y`/rejection/EOF/`-auto-approve`) decision paths, stale/duplicate conflict detection (`409`), expiration on cancel/timeout/restart.
- **Durable Execution History, Idempotency, Cancellation & Explicit Resume**: Immutable `execution_runs` + children, `Idempotency-Key` deduplication scoped by `(operation, resource, key)`, `CancelRun`, startup `InterruptRuns` with schema-scoped PostgreSQL advisory lock, Version-2 checkpoints, and `POST /executions/{runID}/resume` inheriting completed tasks/artifacts into a child run.
- **Observability, Analytics & Replay**: Commit-ordered event cursor backfill, WebSocket live stream, persistent `model_token_totals`, `GET /executions/{runID}/trace` with `ModelUsage` (p50/p95 latency + `MODEL_PRICING_JSON` USD estimation), `orch trace`, and offline-safe `orch replay`.
- **Security & Ops**: Loopback default bind, `API_KEY` header auth, `orch_session` HttpOnly/SameSite=Strict/CSRF browser login (`SessionGate`), `WORKFLOW_TRIGGER_KEYS_JSON` scoped CI triggers + `scripts/ci-workflow-pilot.py`, opt-in atomic `docker-compose.yaml` editing, `/health` vs `/ready`, PostgreSQL migrations `000001`–`000036`.

> **Historical baseline note:** Sections 4.2 and 4.3 below capture the pre-enterprise `1a88a9f` baseline. Governed tools, domain memory, knowledge retrieval, cost/policy routing, MCP/A2A, connectors, scheduling, triggers, templates, published apps, multimodal/audio/voice, and document/video workers have since been implemented; see [01-foundations-phase-f.md](../02-enterprise-platform/01-foundations-phase-f.md) and `02-enterprise-platform/` for the current state at `cf30ec2`.

### 4.2 Partially Implemented / Library-Only (Unwired in Stock Binaries)
- **Tools & Tool Policy (`internal/core/tool.go`)**: `Tool`, `ToolRegistry`, and `ToolPolicy` (`Grant`/`Deny`/`IsAllowed`) exist and are instantiated empty in `cmd/server`, `cmd/orch`, and `cmd/testgroq` and placed on `ExecutionContext`, **but** `AgentExecutor` never exposes tools to providers, `providers.GenerateRequest` has no `Tools` field (despite `Capabilities.SupportsTools: true` on all 4 adapters), and no stock handler executes tool calls. Only custom embedded Go `executor.Worker`s can access `execCtx.Tools`.
- **Agent Memory (`internal/core/memory.go`)**: `Memory`, `ShortTermMemory`, and `MemoryRegistry` exist and are passed to `ExecutionContext`, and `Agent` has a `Memory core.Memory` field, **but** `AgentExecutor.Execute()` never reads or writes `agent.Memory` or `execCtx.Memories`, and `Store` does not persist memory.
- **Plugin System (`internal/plugin/`)**: `Executor.runTask` invokes `BeforeTask`/`AfterTask` on registered `PluginTypeObserver` `ExecutionInterceptor`s, **but** `Plugin.Init()` is never called by `Executor` or `DefaultRegistry`, `PluginTypeWorker` and `PluginTypePersistence` are unused enums, and no plugins are registered in `cmd/server` or `cmd/orch`.
- **Cost-Aware Routing & Token-Bucket Rate Limiting**: `CostAwareRouter` (`internal/executor/router.go`), `ModelCostRegistry` (`internal/executor/cost.go` with 3 hardcoded models), and `TokenBucketLimiter` (`internal/executor/limiter.go`) are implemented and compiled, **but** never instantiated in `cmd/server` or `cmd/orch` (stock `NewExecutor` uses `CapabilityAwareRouter` + `ConcurrencyLimiter`).
- **Observer Metrics & Tracing Primitives (`internal/observer/`)**: `DefaultMetricsCollector`, `MetricsEventHandler`, `EventLogger`, and `DefaultTracingProvider` (mock/no-op span struct) are never wired in `cmd/server` or `cmd/orch`. `cmd/server` serves `/api/v1/metrics` directly from `store.ReadMetrics` + `store.ReadTokenTotals` + `providers.CachedCatalog`, not from `MetricsCollector`.
- **Provider Streaming (`internal/providers/types.go`)**: `StreamChunk` and `Capabilities.SupportsStreaming` exist, **but** `Provider` interface has no `Stream` method and all 4 adapters set `SupportsStreaming: false`.
- **REST/UI Feature Gaps**:
  - `TaskRequest` (`internal/api/workflows.go`) has no `agentId` field (unlike `dsl.TaskDefinition`), so REST/UI workflows cannot reference custom named agents—only auto-generated `generated-<hash>` agents from `provider`+`model`.
  - `WorkflowBuilderPage.tsx` preserves loaded `workflowSettings` (`timeoutMs`, `failurePolicy`), task `failurePolicy`, task `outputSchema`, and task `input` map (`config`), **but** provides NO UI inputs to view or edit task user `prompt` (`input.prompt`), `outputSchema`, task `failurePolicy`, or workflow-level `timeoutMs`/`failurePolicy`! (The Prompt tab only edits `systemPrompt`.) Also, its Model `<select>` offers `"Default for Provider"` (`""`), which saves as a draft but fails execution (`HTTP 400`).
  - `ConfigPage.tsx exposes workspace membership administration to the owner and opt-in infrastructure editing in development. Provider vault grants are managed by API. AgentsPage.tsx remains read-only with no POST /agents API.
- **Legacy Persistence Methods (`Store.PrepareExecution`, `Workflow.ReadyTasks`, `CreateCheckpoint`/`RestoreFromCheckpoint`)**: Retained in `core`/`store` and tested, but superseded in live execution by `CreateRun`/`StartRun` and Version-2 checkpoints.

### 4.3 Planned / Documented in Roadmap but Unimplemented (`FUTURE_FEAT.md`, `docs/r4-deployment-evaluation.md`)
- Dynamic runtime graph mutations (inserting tasks/edges or condition-driven repeat loops during execution).
- Time-travel checkpoint selection or re-running a single task/stage in isolation from recorded inputs.
- Audio input/output, RAG / retrieval corpora, relevance-ranked cross-run context.
- Bounded agent self-refinement and model-driven tool discovery/execution.
- Step-through debugger, editable paused state, pre-run cost forecasting, bottleneck visualization.
- Agent/worker scaffolding templates (`orch scaffold` only emits a single-task workflow template).
- Distributed multi-executor leases/fencing, remote/serverless workers, Kubernetes operator (`AcquireExecutionOwner` explicitly restricts to 1 executor per PostgreSQL schema).
- External chat triggers/notifications (Slack, Discord).

---

## 5. Major Execution Flows (End-to-End Traces)

### 5.1 Server Startup & Shutdown (`cmd/server/main.go`)
1. `config.Load()` loads `.env` (`godotenv.Load`), reads `SERVER_PORT` (`:8080`), `SERVER_HOST` (`127.0.0.1`), `DATABASE_URL`, `MIGRATIONS_PATH` (`migrations`), `ALLOW_MEMORY_FALLBACK`.
2. `api.ParseWorkflowTriggerKeys` validates `WORKFLOW_TRIGGER_KEYS_JSON` against `API_KEY`; invalid config aborts startup.
3. Configures JSON `slog` logger (`info` or `debug`).
4. If `DATABASE_URL != ""`: `OpenWorkspace` applies migrations `000001`–`000036`, opens `pgxpool`, and pings (15s timeout). On error, aborts unless `ALLOW_MEMORY_FALLBACK=true`. On success, calls `pgStore.AcquireExecutionOwner` (session advisory lock) and `s.InterruptRuns` (preserves leftover QUEUED runs for recovery and transitions only RUNNING runs to INTERRUPTED, cancels unfinished tasks/attempts, expires pending approvals, writes `WORKFLOW_INTERRUPTED` events).
5. `config.RegisterProviders` registers configured provider adapters (`groq`, `openai`, `anthropic`, `gemini`).
6. Initializes `EventBus(1)`, `Executor` (with `PanicRecoveryMiddleware` outermost, `OutputValidationMiddleware` inner), `Supervisor(30s)`, buffered `AuditLogger`, and `api.Server` (wiring `MODEL_PRICING_JSON`, `ALLOWED_ORIGIN`, `API_KEY`, `ENABLE_COMPOSE_EDITING`, random `sessionKey`, and HTTP/SPA routes).
7. On `SIGINT`/`SIGTERM` or `ListenAndServe` error: `srv.BeginShutdown()` stops executor admission and cancels `s.ctx` -> `sup.Stop()` -> `httpServer.Shutdown(30s)` -> `srv.Shutdown(30s)` (waits for active reservations and WebSocket handlers) -> `eb.Shutdown(30s)` -> deferred `releaseOwner()` & `pgStore.Close()`.

### 5.2 Workflow Creation, Execution Admission & DAG Run (`internal/api/workflows.go`, `internal/executor/`)
1. **Create/Replace**: `POST /workflows` or `PUT /workflows/{id}` -> `decodeRequest` (1 MiB cap, `DisallowUnknownFields`) -> `makeDefinition` (assigns `wf-<uuid>` / `task-<uuid>` if absent, synthesizes deterministic `generated-<sha256>` `AgentRecord` per provider+model task, calls `dag.ValidateDefinition`) -> (`PUT` acquires `executor.Reserve` + verifies existence) -> `store.SaveDefinition` (single PostgreSQL transaction or MemoryStore mutex write).
2. **Admit Run**: `POST /workflows/{id}/execute` -> trigger scope & `Idempotency-Key` check (`executionRequestID` hashes `operation + "\x00" + scope + "\x00" + key`) -> `replayExecution` checks if run exists -> `executor.Reserve(s.ctx, id)` -> loads workflow & tasks -> `ResetForRun(false)` -> `validateExecutableWorkflow` -> `reservation.PrepareRun` (snapshots `Definition` & agents, inserts `QUEUED` `RunRecord`, `execution_tasks`) -> spawns goroutine calling `reservation.Execute` + `defer reservation.Release()` -> responds `HTTP 202` with `Location` header & `runId`.
3. **Execute Stages**: `Executor.execute` validates & builds `ExecutionPlan` -> loads snapshotted `configuredAgents` / `routingAgents` & inherited artifacts -> `workflow.Start()` + `store.StartRun` (`QUEUED` -> `RUNNING`, updates projected tables if `Projected`) -> broadcasts `WORKFLOW_STARTED` -> loops `plan.Stages` -> `runStage` freezes `ArtifactView`, runs `<=100` workers -> `taskGate` -> `runTask` (`Start`, optional `waitForApproval`, `dep_outputs`, `taskHandler`, `executeTaskBody` / `executeWithRetry` + `ConcurrencyLimiter` + middleware + `SaveAttempt`, atomic `CompleteTask`, broadcast `TASK_COMPLETED`) -> writes Version-2 checkpoint after each stage -> `finishWorkflow` cancels remaining tasks on error/cancel and commits `FinishRun` before broadcasting terminal event.

### 5.3 Human Approval, Cancellation, Resume & CLI Execution
- **Approval**: `waitForApproval` calls `task.WaitForApproval()`, persists `ApprovalRecord` + waiting task + `TASK_WAITING_FOR_APPROVAL` atomically (`SaveApproval`), adds channel to `e.approvals[id]`, broadcasts `ApprovalTransition`, and selects on `ctx.Done()` vs `pending.decision` (outside `ConcurrencyLimiter`). `DecideApproval` (called by `POST .../approve|reject` and CLI `processApprovals`) updates `DecideRunApproval` conditionally (`WHERE status='PENDING' AND run status='RUNNING'`) and signals the channel; cleanup on wait exit expires undecided records.
- **Cancel & Resume**: `POST /executions/{runID}/cancel` verifies `QUEUED`/`RUNNING` and signals `r.cancel()`. `POST /executions/{runID}/resume` (or `Executor.Resume`) reserves the workflow, loads parent `RunDetail`, validates checkpoint via `ValidateCheckpoint`, clones completed parent artifacts to a new `RunRecord` (`ParentID`), and launches execution skipping already-`COMPLETED` tasks.
- **CLI (`cmd/orch`)**: Loads YAML/JSON via `dsl`, registers legacy demo agents if matched, runs `Executor.Execute` against a local `MemoryStore`, prompts stdin for `PendingApprovals` unless `-auto-approve`, drains `EventBus`, and prints task outputs + `observer.ModelUsage` analytics. `trace` and `replay` paginate `GET /api/v1/executions/{runID}/trace` with `after` cursors.

---

## 6. Verification of Existing Documentation vs. Actual Implementation

The repository contains extensive existing documentation (`README.md`, `architecture.md`, `ui/README.md`, `docs/`). Cross-checking claims against actual source code revealed both accurate alignment in the newer `docs/` knowledge base and several concrete inaccuracies in older/root files and specific module docs:

| Document & Claim | Verification Result | Actual Code Reality |
|---|---|---|
| `architecture.md` §2.2: Task statuses are `PENDING`, `RUNNING`, `COMPLETED`, `FAILED`, `WAITING_FOR_APPROVAL` | **Inaccurate (outdated)** | `internal/core/task.go:13-20` defines 7 statuses, also including `SKIPPED` (`TaskSkipped`) and `CANCELED` (`TaskCanceled`). |
| `architecture.md` §5.2: `ContextStitcher` in `internal/agents/stitching.go` manages context windows | **Inaccurate (stale refactor reference)** | `internal/agents/stitching.go` does not exist; prompt assembly, UTF-8-byte context budgeting, and `{{...}}` interpolation live in `internal/agents/request.go` (`prepareRequest`, `interpolatePrompt`, `clipText`). |
| `architecture.md` §4.1: Checkpoints serialize entire workflow state after each stage for `Resume()` | **Inaccurate for active runs** | `Executor.execute` (`internal/executor/executor.go:285,396`) uses `workflow.NewRunCheckpoint()` (Version 2 progress marker with `Stage` index and empty `Tasks`); full snapshots (`CreateCheckpoint` v1) are legacy-only. |
| `architecture.md` §2.4: Tools & Memory provide stateful conversations and tool calling for agents | **Overstated / Unwired** | Interfaces/registries exist in `internal/core/{tool,memory}.go`, but stock `AgentExecutor` (`internal/agents/agents.go`) never invokes `Tools` or `Memory`. |
| `ui/README.md`: "Styling: Vanilla CSS" and "Icons: Custom SVG sprites" | **Inaccurate** | `ui/` uses Tailwind CSS v4 (`@import "tailwindcss"` in `ui/src/index.css`) and `lucide-react` icons (`ui/package.json`). `App.css` is empty (0 bytes). |
| `docs/modules/workflow-builder.md` line 9: Builder "exposes task and workflow timeouts and failure policies" | **Partially inaccurate** | `WorkflowBuilderPage.tsx` preserves loaded workflow `timeoutMs`/`failurePolicy` and task `failurePolicy` on save, and has a task `Timeout (ms)` input, **but** exposes no UI inputs to edit workflow timeout, workflow failure policy, task failure policy, `outputSchema`, or `input.prompt`. |
| `docs/directory-map.md` line 18: References `mds` directory | **Minor stale naming** | `mds` does not exist; the knowledge base is located at `docs/`. |
| `README.md` (storage recovery, auth/CORS, scoped triggers, CLI subcommands, task options) | **Verified accurate** | Matches `internal/config`, `internal/api/{session,trigger_auth,workflows,observability}.go`, `internal/core/execution_options.go`, `cmd/orch/commands.go`, and `migrations/000004` & `000008`. |
| `docs/runtime-contracts.md`, `docs/api-reference.md`, `docs/security.md`, `docs/modules/storage.md` | **Verified accurate** | Accurately describe current implementation limits, transactional guarantees, auth boundaries, cursor paging, and unwired extension boundaries (`modules/executor-primitives.md`, `modules/services-observability.md`). |

---

## 7. Key Engineering Mechanisms & Observed Limitations

### 7.1 Engineering Mechanisms
- **Reservation & Admission Boundary**: Single-process per-workflow `Reservation` map (`maxWorkflowReservations = 64`) prevents concurrent run races and definition edits (`409`).
- **Context & Snapshot Isolation**: `MemoryStore` deep-copies values and timestamps on both input and output (`core.DeepCopyValue`); `PostgresStore` uses `pgx.RepeatableRead` for consistent multi-table `GetRun` and `ReadEventPage` reads and `FOR SHARE OF r` row locking when mutating active run tasks.
- **Commit-Before-Broadcast & Sequence Serialization**: Store transitions write audit rows atomically inside the same DB transaction (`saveEvent` serializes `sequence` allocation using `pg_advisory_xact_lock`), while `EventBus` carries best-effort bounded live delivery and `ModelTotals` deduplicates by event `id`.
- **Two-Layer Backpressure & Permit Hygiene**: Global `ConcurrencyLimiter` semaphore is acquired *only* around active handler/plugin execution (`runAttempt`), never held across approval waits or retry sleeps, preventing deadlocks when `maxConcurrency` is small.
- **Typed Error Propagation**: Storage errors (`ErrNotFound`, `ErrConflict`, `ErrInvalid`, `ErrUnavailable`) and provider errors (`FailureCanceled`, `FailureConfiguration`, `FailureThrottled`, `FailureTransient`, `FailureResponse`) drive deterministic HTTP status mapping and retry/fallback eligibility.

### 7.2 Architectural & Implementation Limitations
1. **Single-Executor Assumption**: `AcquireExecutionOwner` enforces one executor per PostgreSQL schema via a session-level advisory lock. Multi-replica horizontal scaling is unsupported without durable leases/fencing (`docs/r4-deployment-evaluation.md`).
2. **Ephemeral Browser Session Key**: `api.NewServer` generates a random `sessionKey` on startup (`server.go:61`), invalidating all browser session cookies across server restarts.
3. **In-Memory Approval Coordination**: `Executor.approvals` holds Go channels in process memory (`approval.go`); pending approvals expire on server restart (`InterruptRuns`) and require explicit run continuation.
4. **No Agent Management API or REST `agentId`**: Users cannot CRUD standalone agents or assign explicit `agentId`s through REST (`TaskRequest` omits `agentId`), and `WorkflowBuilderPage` cannot edit task user prompts (`input.prompt`), `outputSchema`, or failure policies.
5. **Conservative Token Estimation**: `request.go` counts 1 UTF-8 byte = 1 token capped at 128 KiB and defaults all non-GPT-4o/4.1 models to an `8192` window unless overridden in `options.context.window_tokens`.
6. **Stale Workflow Projection Vocabulary**: `Workflow` status only has 4 states (`PENDING`, `RUNNING`, `COMPLETED`, `FAILED`); canceled or interrupted runs project `FAILED` onto the `workflows` table while keeping `CANCELED`/`INTERRUPTED` on `execution_runs`.
7. **Sequential `for_each` & No Partial Task Artifact**: Iterated items execute sequentially (`0..limit-1`) and fail the whole task if any item exhausts retries.
8. **Unbounded `m.events` / `m.runs` Growth in Memory Mode**: `MemoryStore` retains all runs and run-scoped events in process memory indefinitely (only non-run events for deleted workflows are pruned).

---

## 8. Supporting Repository References & Verification Status

### 8.1 Key Supporting Files
- Entry & Config: `cmd/server/main.go`, `cmd/orch/main.go`, `cmd/orch/commands.go`, `internal/config/config.go`, `internal/config/providers.go`, `Makefile`, `Dockerfile`, `docker-compose.yaml.example`, `.env.example`, `.github/workflows/ci.yml`.
- Domain & Engine: `internal/core/{workflow,task,artifact,checkpoint,execution_options,retry,utils}.go`, `internal/dag/{definition,validator,topo,execution_plan}.go`, `internal/dsl/dsl.go`.
- Execution & Intelligence: `internal/executor/{executor,admission,runs,approval,graph_options,worker,router,middleware,recover,limiter,context}.go`, `internal/agents/{agents,request}.go`, `internal/providers/{provider,registry,errors,messages,types}.go`, `internal/providers/{anthropic,gemini,groq,openai}/*`.
- Persistence, Events & API: `internal/store/{store,models,runs,definition,json_fields,listing,event_page,metrics,token_totals,trace,memory,memory_execution,memory_runs,postgres,postgres_execution,postgres_runs,postgres_errors}.go`, `migrations/000001..000019*.up.sql`, `internal/events/{bus,event,types}.go`, `internal/observer/{audit,analytics}.go`, `internal/api/{server,workflows,executions,analytics,listing,observability,resources,session,trigger_auth,websocket}.go`.
- Frontend: `ui/src/{App,main}.tsx`, `ui/src/api/client.ts`, `ui/src/store/useWorkflowStore.ts`, `ui/src/hooks/{useWebSocket,usePagedResource,useStorageMode}.ts`, `ui/src/lib/executionEvents.ts`, `ui/src/components/layout/{SessionGate,DashboardLayout}.tsx`, `ui/src/pages/*.tsx`.

### 8.2 Verification Performed During Investigation
- **Go Race Test Suite (`go test -v -race -count=1 ./cmd/... ./internal/...`)**: **Passed** across `cmd/orch`, `internal/agents`, `internal/api`, `internal/config`, `internal/core`, `internal/dag`, `internal/dsl`, `internal/events`, `internal/executor`, `internal/providers`, `internal/providers/{anthropic,gemini,groq,openai}`, and `internal/secrets`.
  - `cmd/server`, `cmd/testgroq`, `internal/httpclient`, `internal/observer`, `internal/plugin`, `internal/providers/providertest` had `[no test files]`.
  - In `internal/store`, `TestMemorySnapshotsAndValidation`, `TestMemoryStore_DeepCopy`, `TestCoreTask_DeepCopy`, `TestMemoryStore_ListWorkflows` **passed**; all 5 PostgreSQL tests (`TestPostgresArchitectureProjections`, `TestPostgresStore`, `TestPostgresArtifactMigrations`, `TestPostgresDefinitionAndCompletionAreAtomic`, `TestPostgresDurableRunsAndReconciliation`) **skipped** because `TEST_DB_URL` was not set.
- **UI Unit Tests & Lint (`cd ui && node --test tests/*.test.mjs && npm run lint`)**: **Passed** (2/2 tests in `ui/tests/execution-events.test.mjs` and `eslint .`).

---

## 9. Areas Not Confidently Verified at Runtime

The following areas were inspected in source/configuration only and were **not** dynamically executed or runtime-verified in this environment:

1. **PostgreSQL Integration, Migrations & Query Plans**: The current Phase F implementation was tested with TEST_DB_URL pointing to a local PostgreSQL 16.16 instance. The full race suite exercised migrations, legacy upgrades, scoped persistence, event/query-plan tests, ownership fencing and file lifecycle tests. Live vendor account validation remains separate.
2. **Server Startup Smoke & Scoped CI Pilot**: `scripts/smoke-server.sh` (`make smoke`) and `scripts/ci-workflow-pilot.py` were not executed against a running `./server` binary.
3. **Production UI Build & Playwright Browser Smoke**: `ui` `npm run build` and `npm run test:browser` (`ui/smoke/workflow.mjs` + `cmd/server/browser_smoke_test.go`) were not run; live browser rendering, React Flow canvas interactions, and Nginx proxying (`ui/nginx.conf`) remain verified by code inspection only.
4. **Docker Image Builds & Compose Stack**: `Dockerfile`, `ui/Dockerfile`, and `docker-compose.yaml.example` were not built or launched.
5. **Live External LLM Provider APIs**: No real network calls were made to OpenAI, Anthropic, Gemini, or Groq (`cmd/testgroq` and live `ListModels`/`Generate` wire compatibility beyond fake-HTTP test fixtures are unverified against external endpoints).
6. **Benchmarks & Static Linter**: Go benchmarks (`BenchmarkBuildExecutionPlan`, `BenchmarkPromptAssembly`, `BenchmarkArtifactRunLookup`, `BenchmarkCatalogPolling`) and `golangci-lint` (`make lint`) were not executed.
7. **Inferred/Uncertain Behavior Around Legacy Files**: Pre-existing compiled `/server`, `/orch`, and `ui/dist/` artifacts on disk (dated Dec 16 in workspace) were not inspected to verify which exact commit produced them.

