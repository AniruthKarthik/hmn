# Phase 1 — Repository Investigation & Architectural Dossier

> **Purpose:** Durable, evidence-backed baseline context for all subsequent learning phases (usable in a fresh AI conversation without re-scanning the repository).
> **Investigation Snapshot:** Branch `feat/providers-connection-editor`, commit `2013642` (HEAD), analyzed read-only on `2026-12-25`.
> **Authoritative Ground Truth:** Direct inspection of source code, SQL migrations, build/CI configs, and tests. Claims in `README.md`, `architecture.md`, `docs/*`, `FUTURE_FEAT.md`, `todo.md`, and prior `learn/*` artifacts were cross-verified and discrepancies are explicitly flagged.

---

## Table of Contents

1. [Repository & Project Inventory](#1-repository--project-inventory)
2. [Technology Stack](#2-technology-stack)
3. [Architectural Overview & Internal Dependency Graph](#3-architectural-overview--internal-dependency-graph)
4. [Configuration & Environment Variables](#4-configuration--environment-variables)
5. [Component-by-Component Architecture](#5-component-by-component-architecture)
6. [Database Schema, Migrations & Store Parity](#6-database-schema-migrations--store-parity)
7. [APIs, WebSockets & External Provider Layer](#7-apis-websockets--external-provider-layer)
8. [Core Algorithms & Business Logic](#8-core-algorithms--business-logic)
9. [Major End-to-End Execution Flows](#9-major-end-to-end-execution-flows)
10. [Cross-Cutting Engineering Mechanisms](#10-cross-cutting-engineering-mechanisms)
11. [Implementation Status Classification](#11-implementation-status-classification)
12. [Documentation Accuracy Audit](#12-documentation-accuracy-audit)
13. [Test Suites & Verified Behavior](#13-test-suites--verified-behavior)
14. [Limitations, Security Findings & Technical Debt](#14-limitations-security-findings--technical-debt)
15. [Areas That Could Not Be Confidently Verified](#15-areas-that-could-not-be-confidently-verified)

---

## 1. Repository & Project Inventory

### 1.1 Git State & Pre-Existing Artifacts
- **Repository module:** `github.com/AniruthKarthik/llm-orchestrator` (`go.mod:1`).
- **Branch / HEAD:** `feat/providers-connection-editor` at `2013642` (`test(store): add live PG17 tests for migrations 000043-000045 and fix projection/migration assertions`).
- **Recent commit history:**
  - `3ce21da` — Editable `ProvidersPage` + routing preview (Slice 5 UI)
  - `380cda7` — Pluggable non-generative decision backend + `POST /api/v1/decisions/classify` (Slice 1)
  - `546c92a` — Persistent MCP server registry + `stdio`/`sse`/`streamable_http` transports + dynamic `tools/list` import (Slice 2)
  - `9eaa99a` — LLM boss planner DAG waves + `GET /api/v1/goals` + `/goals` UI (Slice 3)
  - `b3874c5` — Hybrid vector+BM25 RAG, embedding provider, configurable `MAX_FILE_BYTES` (Slice 4)
  - `6a01ab3` — Ollama/OpenRouter provider aliases + agent-infra docs
  - `55e1864` — Docs sync across `README.md`, `.env.example`, and guides
  - `2013642` — Live PG17 tests for migrations `000043`–`000045`
- **Uncommitted working tree changes (untouched during this investigation):**
  - `.gitignore` (+22 lines ignoring `learn/` and `promo-video/` generated outputs).
  - `internal/api/goals_list_test.go`, `ui/src/components/ModelRoutingPanel.tsx`, `ui/src/types/models.ts` (each has 1 trailing blank line appended — whitespace-only).
  - `promo-video/` (untracked isolated Remotion project; out of scope for orchestrator runtime).
- **Pre-existing non-tracked files:**
  - `todo.md` (untracked; excluded via `.git/info/exclude`).
  - `learn/` already contained prior artifacts (`README.md`, `01-core-architecture/01–10`, `02-enterprise-platform/01–07`) anchored to older commit `cf30ec2` (migrations `000001`–`000036`). They were left untouched and treated as **non-authoritative**.
  - Compiled binaries `server` (~18 MiB) and `orch` (~11 MiB) exist at repo root (dated Dec 23 01:32).
  - `.codex-local/` and `.superpowers/` contain local tool/audit artifacts (out of scope).

### 1.2 Quantitative Inventory

| Area | Non-Test Files | Test Files | Total LOC | Role |
|---|---:|---:|---:|---|
| `cmd/server/` | 3 | 4 | — | Production HTTP/WS daemon, multi-workspace host routing, graceful shutdown |
| `cmd/orch/` | 4 | 3 | — | Headless CLI (`run`, `lint`, `scaffold`, `trace`, `replay`, `template`) |
| `cmd/testgroq/` | 1 | 0 | — | Legacy standalone Groq smoke binary |
| `internal/core/` | 12 | 6 | — | Domain models (`Workflow`, `Task`, `Artifact`, `Checkpoint`, `Catalog`, `Template`, `File`, `Memory`, `Tool`, `ExecutionOptions`) |
| `internal/dag/` | 5 | 3 | — | DAG validation, cycle detection, Kahn parallel topological planner |
| `internal/dsl/` | 1 | 1 | — | Strict YAML/JSON workflow parser & compiler |
| `internal/agents/` | 2 | 5 | — | Agent execution loop, prompt interpolation, context budgeting, `<untrusted_data>` fencing |
| `internal/events/` | 3 | 1 | — | Async pub/sub `EventBus` (buffered + unbuffered subscribers, drop accounting) |
| `internal/plugin/` | 2 | 0 | — | Plugin & `ExecutionInterceptor` interface/registry (currently unused/empty at runtime) |
| `internal/secrets/` | 2 | 2 | — | `EnvSecretManager` + AES-256-GCM workspace-scoped `Vault` + `WrapRedacted` |
| `internal/httpclient/` | 1 | 0 | — | Thin `*http.Client` wrapper (no SSRF/redirect guards itself) |
| `internal/config/` | 3 | 4 | — | Env loading, validation, `WORKSPACES_JSON` manifest, provider registration |
| `internal/executor/` | 48 | 54 | — | DAG execution engine, durable queues, scheduler, approvals, actions, planner, coordinator, MCP/A2A, connectors, RAG, memory, research, media/docs/video |
| `internal/store/` | 42 | 25 | — | Composite `Store` (21 domain sub-interfaces) with `PostgresStore` and `MemoryStore` |
| `internal/observer/` | 8 | 2 | — | Structured audit logging, redaction, usage analytics, alerts, in-memory metrics/tracing |
| `internal/api/` | 37 | 53 | — | `http.ServeMux` REST API, WebSocket hub, session/SSO/RBAC/trigger/worker/app auth |
| `internal/providers/` | 25 | 13 | — | Provider abstraction, catalog cache, error classification, embeddings, 4 vendor adapters (`openai`, `anthropic`, `gemini`, `groq`) |
| **Go Total (`cmd/` + `internal/`)** | **199** | **176** | **80,121** | |
| `migrations/` | 45 `.up.sql` | 45 `.down.sql` | — | Schema versions `000001` through `000045` |
| `ui/src/` | 14 pages, 24 components | 4 unit (`ui/tests/`) + 5 smoke (`ui/smoke/`) | **14,798** | React 19 + TypeScript + Vite 8 + Tailwind v4 SPA |
| `scripts/` | 3 | — | 249 | `backup-restore-drill.sh`, `ci-workflow-pilot.py`, `smoke-server.sh` |
| `examples/` | 2 | — | 74 | `branch_and_iteration.yaml`, `research_workflow.yaml` |
| `docs/` | 22 top-level + 19 `modules/` | — | — | Extensive architecture, operations, API, security, and module docs (some stale) |

### 1.3 Root Files & Infrastructure
- **Entry points:** `cmd/server/main.go`, `cmd/server/runtime.go`, `cmd/server/workspaces.go`, `cmd/orch/main.go`, `cmd/orch/commands.go`, `cmd/orch/templates.go`, `cmd/orch/legacy_agents.go`, `cmd/testgroq/main.go`.
- **Build & CI:** `Makefile`, `Dockerfile`, `docker-compose.yaml.example`, `.github/workflows/ci.yml`, `.env.example`, `.dockerignore`, `ui/Dockerfile`, `ui/nginx.conf`, `ui/vite.config.ts`.
- **Root documentation:** `README.md`, `architecture.md` (heavily stale), `FUTURE_FEAT.md`, `todo.md` (untracked roadmap), `LICENSE` (MIT).

---

## 2. Technology Stack

### 2.1 Backend (Go)
- **Language / Runtime:** Go `1.25.9` (`go.mod:3`), static `CGO_ENABLED=0` Linux builds (`Makefile:18-19`, `Dockerfile:16-18`).
- **Direct Dependencies (`go.mod:5-14`):**
  - `github.com/jackc/pgx/v5 v5.9.2` — PostgreSQL driver & connection pooling (`pgxpool`).
  - `github.com/golang-migrate/migrate/v4 v4.19.1` — Automated schema migrations (`lib/pq` indirect driver).
  - `github.com/gorilla/websocket v1.5.3` — Live operator event streaming over WebSocket.
  - `github.com/coreos/go-oidc/v3 v3.17.0` + `github.com/go-jose/go-jose/v4 v4.1.3` + `golang.org/x/oauth2 v0.36.0` — OIDC SSO verification (PKCE S256 + JWKS/ID token validation).
  - `github.com/joho/godotenv v1.5.1` — `.env` loading.
  - `gopkg.in/yaml.v3 v3.0.1` — Strict YAML DSL & template parsing.
- **No third-party HTTP framework, ORM, DI container, Prometheus client library, or OpenTelemetry SDK.** Uses stdlib `net/http` (`http.ServeMux` Go 1.22+ method+path patterns), `log/slog`, `crypto/*`, `encoding/json`, and hand-written SQL.

### 2.2 Frontend (TypeScript / React)
- **Runtime / Bundler:** Node `22.x` (`Dockerfile:24`, `.github/workflows/ci.yml:117`), Vite `^8.0.12`, TypeScript `~6.0.2` (`ui/package.json`).
- **UI Framework:** React `^19.2.6`, React Router DOM `^7.15.1` (`createBrowserRouter`).
- **Styling & Icons:** Tailwind CSS v4 (`@tailwindcss/vite ^4.3.0`), `clsx`, `tailwind-merge`, `lucide-react`, `@fontsource/{fraunces,ibm-plex-mono,ibm-plex-sans}`.
- **Components & Visualization:** `@radix-ui/react-dialog`, `@xyflow/react ^12.10.2` (workflow DAG canvas), `recharts ^3.8.1` (token usage chart).
- **State & HTTP:** `zustand ^5.0.13`, `axios ^1.16.1`, `date-fns ^4.2.1`.
- **Testing & Lint:** ESLint 10, Node built-in test runner (`node --test`), `playwright-core 1.65.1` (Chromium smoke tests).

### 2.3 Storage & External Native Binaries
- **Database:** PostgreSQL 16 & 17 tested in CI (`.github/workflows/ci.yml:16`); `docker-compose.yaml.example:8` defaults to `postgres:17-alpine` with optional comment to swap to `pgvector/pgvector:pg17`. In-memory store (`store.MemoryStore`) is default when `DATABASE_URL` is unset.
- **Native media binaries (installed in `Dockerfile:49-52` and verified by `make test-media`):**
  - `poppler-utils` (`pdftotext`, `pdftoppm`) — PDF text extraction & page rasterization.
  - `tesseract-ocr` + `tesseract-ocr-data-eng` — OCR for images & scanned PDFs.
  - `ffmpeg` + `ffprobe` — Video probing, keyframe extraction, audio track extraction.
  - `font-dejavu` — Font availability for rendering/tests.
- **Reverse proxy / container base:** `alpine:3.23` (non-root user `app`, serves built `ui/dist` directly from the Go server in single-container mode) or `nginx:stable-alpine` (`ui/Dockerfile`, `ui/nginx.conf`).

---

## 3. Architectural Overview & Internal Dependency Graph

The system is a **single-binary modular monolith** (plus headless CLI `orch`) that can run in single-workspace mode or host up to **100 isolated workspaces** inside one process (`WORKSPACES_JSON`), each backed by its own `store.Store` (dedicated PostgreSQL schema with `owner_epoch` fencing), `events.EventBus`, `executor.Executor`, `executor.Scheduler`, `executor.Supervisor`, and `api.Server`, routed strictly by HTTP `Host` header.

```mermaid
flowchart TB
    subgraph Entry["Entry Points"]
        ServerBin["cmd/server (HTTP/WS Daemon)"]
        OrchCLI["cmd/orch (Headless CLI)"]
        UI["ui/dist (React 19 SPA)"]
    end

    subgraph Edge["Transport & Security Edge"]
        API["internal/api (ServeMux, Auth/RBAC, SSO, WS Hub)"]
        Cfg["internal/config (Env, Workspaces, Provider Boot)"]
        Sec["internal/secrets (EnvSecretManager, AES-GCM Vault)"]
    end

    subgraph Engine["Orchestration & AI Engine"]
        Exec["internal/executor (DAG, Queue, Scheduler, Coordinator, MCP, Connectors, Media, RAG)"]
        Agents["internal/agents (Prompt Assembly, Context Budget, Tool Loop, Fencing)"]
        DAG["internal/dag (Validator, Kahn Planner)"]
        DSL["internal/dsl (YAML/JSON Parser & Compiler)"]
        Plugin["internal/plugin (Unused Interceptor Registry)"]
    end

    subgraph Infra["Core Infrastructure"]
        Core["internal/core (Domain Models, Checkpoints, Validation)"]
        Events["internal/events (Async EventBus)"]
        Obs["internal/observer (Audit, Redaction, Analytics, Alerts, In-Memory Metrics/Traces)"]
        Prov["internal/providers (Registry, Errors, Embeddings, OpenAI/Anthropic/Gemini/Groq)"]
        HTTPC["internal/httpclient (Thin HTTP Wrapper)"]
    end

    subgraph Data["Persistence"]
        Store["internal/store (21 Sub-Interfaces: PostgresStore & MemoryStore)"]
        PG[("PostgreSQL 16/17\n(45 Migrations, per-schema isolation)")]
    end

    UI -->|"/api/v1/* + WS"| API
    ServerBin --> Cfg
    ServerBin --> API
    ServerBin --> Exec
    ServerBin --> Store
    ServerBin --> Events
    ServerBin --> Obs
    OrchCLI --> DSL
    OrchCLI --> DAG
    OrchCLI --> Exec
    OrchCLI --> Cfg
    API --> Exec
    API --> Store
    API --> Events
    API --> Obs
    API --> Sec
    API --> Prov
    Exec --> Agents
    Exec --> DAG
    Exec --> Core
    Exec --> Events
    Exec --> Store
    Exec --> Obs
    Exec --> Sec
    Exec --> Prov
    Exec --> Plugin
    DSL --> DAG
    DSL --> Core
    DAG --> Core
    Agents --> Core
    Agents --> Events
    Agents --> Prov
    Sec --> Prov
    Sec --> Store
    Prov --> HTTPC
    Obs --> Store
    Obs --> Events
    Store --> PG
```

### Verified Non-Test Dependency Highlights
- **Zero internal dependencies (leaves):** `internal/core`, `internal/events`, `internal/httpclient`.
- **Single-purpose consumers:**
  - `internal/httpclient` is imported **only** by `internal/providers/{anthropic,gemini,groq,openai}`.
  - `internal/dsl` is imported **only** by `cmd/orch/commands.go`.
  - `internal/plugin` is imported **only** by `internal/executor/executor.go` (never registered anywhere).
- **Important layering rule:** `internal/core` contains no DB, HTTP, or provider code; `internal/store` contains no encryption (delegated to `internal/secrets/vault.go`); `internal/observer` contains no network exporters (Prometheus text formatting is assembled in `internal/api/telemetry.go:118-137`).

---

## 4. Configuration & Environment Variables

Loaded via `godotenv.Load()` + `os.Getenv` in `internal/config/config.go`, `internal/config/workspaces.go`, `internal/config/providers.go`, `cmd/server/runtime.go`, and `internal/api/`.

| Category | Variable | Default | Validation / Behavior |
|---|---|---|---|
| **Server** | `DEPLOYMENT_MODE` | `development` | `""`, `development`, or `production`. Production requires: 32+ char non-space `API_KEY`, single `https://` `ALLOWED_ORIGIN`, non-empty `DATABASE_URL`, `ALLOW_MEMORY_FALLBACK=false`, `ENABLE_COMPOSE_EDITING=false` (`config.go:220-237`). |
| | `SERVER_HOST` / `SERVER_PORT` | `127.0.0.1` / `:8080` | `Dockerfile:62` overrides `SERVER_HOST=0.0.0.0`. Prepends `:` to port if omitted. |
| | `ALLOWED_ORIGIN` | `*` | Used for CORS `Access-Control-Allow-Origin`, cookie `Secure` flag, WS origin check, SSO callback. |
| | `LOG_LEVEL` | `info` | `debug` enables `slog.LevelDebug`; JSON handler to stdout (`cmd/server/main.go:32-38`). |
| | `ENABLE_COMPOSE_EDITING` | `false` | Requires `API_KEY != ""`; forced `false` in shared mode; **mutually exclusive with `VAULT_KEY`** (`credentials.go:19`). |
| **Database & Tenancy** | `DATABASE_URL` | `""` (memory) | Empty uses volatile `MemoryStore`. When set, failure stops startup unless `ALLOW_MEMORY_FALLBACK=true` AND single `default` workspace (`runtime.go:70-82`). |
| | `ALLOW_MEMORY_FALLBACK` | `false` | Only applies to single `default` workspace in non-production; never masks `ErrWorkspace` or ownership lock failures. |
| | `MIGRATIONS_PATH` | `migrations` | Passed to `golang-migrate`. |
| | `WORKSPACE_ID` | `default` | Non-default workspace requires `API_KEY` (`config.go:216-218`). |
| | `WORKSPACES_JSON` | `""` | Shared multi-tenant hosting manifest (1–100 entries, `DisallowUnknownFields`, unique IDs/HTTPS origins/32+ char owner keys). Disables global env provider registration and `WORKFLOW_TRIGGER_KEYS_JSON` (`cmd/server/workspaces.go:47-55`, `runtime.go:205`). |
| **Auth & Triggers** | `API_KEY` | `""` (open dev) | Empty disables operator auth, `/members`, vault, SSO, trigger keys, Compose editing, and causes trigger ingress to return `403`. |
| | `OIDC_ISSUER`, `OIDC_CLIENT_ID`, `OIDC_CLIENT_SECRET` | `""` | Requires `https://` issuer, `API_KEY != ""`, `https://` `ALLOWED_ORIGIN`; discovery reachable at boot (`sso.go`). |
| | `VAULT_KEY` | `""` | Base64-encoded 32 random bytes for AES-256-GCM vault. Requires `API_KEY != ""` and disabled Compose editing. |
| | `WORKFLOW_OVERLAP_JSON` | `""` | Map of `workflowID -> "queue" \| "reject"` (default `"reject"`). |
| | `WORKFLOW_TRIGGER_KEYS_JSON` | `""` | Map of `workflowID -> scoped CI key` (32–256 printable non-space ASCII, no commas). Ignored in shared mode. |
| **LLM Providers** | `GROQ_API_KEY`, `OPENAI_API_KEY`, `ANTHROPIC_API_KEY`, `GEMINI_API_KEY` | `""` | Registered globally in non-shared mode (`config/providers.go:15-27`). |
| | `LOCAL_LLM_URL`, `LOCAL_LLM_API_KEY` | `""` | Registers OpenAI-compatible provider `"local"` with `localOnly=true` (takes precedence over `OLLAMA_BASE_URL`). |
| | `OLLAMA_BASE_URL`, `OLLAMA_API_KEY` | `""` | Auto-appends `/v1`, registers as `"local"` with `localOnly=true` (`config/providers.go:34-43`). |
| | `OPENROUTER_API_KEY`, `OPENROUTER_BASE_URL` | `""` / `https://openrouter.ai/api/v1` | Registers OpenAI-compatible provider `"openrouter"` with `localOnly=false` (`config/providers.go:44-54`). |
| **Agent Infra** | `DECISION_BACKEND_NAME` | `http-classifier` | Label for `HTTPDecisionBackend`. |
| | `DECISION_BACKEND_URL` | `""` | Validated at startup via `ValidateClassifierEndpoint`. |
| | `DECISION_BACKEND_ALLOWED_HOSTS`, `DECISION_BACKEND_CREDENTIAL_ID`, `DECISION_BACKEND_MODEL`, `DECISION_BACKEND_LOCAL_ONLY`, `DECISION_BACKEND_FALLBACK_LLM`, `DECISION_BACKEND_TIMEOUT_MS` | `""` / `false` / `10000` | Optional pluggable non-generative classifier configuration. |
| | `EMBEDDING_URL`, `EMBEDDING_API_KEY`, `EMBEDDING_MODEL`, `EMBEDDING_LOCAL_ONLY`, `EMBEDDING_TIMEOUT_MS` | `""` / `false` / `15000` | Optional OpenAI-compatible `/embeddings` provider for hybrid RAG. |
| | `MAX_FILE_BYTES` | `8388608` (8 MiB) | Must be `1..67108864` (64 MiB hard cap, `config.go:130-139`). Also requires matching reverse-proxy body cap (`ui/nginx.conf:10` defaults to `9m`). |
| **Telemetry & CLI** | `MODEL_PRICING_JSON` | `""` | Map of `provider/model` -> USD-per-million rates (text + optional image/audio rates). |
| | `ORCH_API_URL` | `http://127.0.0.1:8080/api/v1` | Default endpoint for `orch trace`, `orch replay`, and `orch template`. |

> **Deployment Config Drift:** `docker-compose.yaml.example` does **not** forward `LOCAL_LLM_URL`, `OLLAMA_BASE_URL`, `OPENROUTER_API_KEY`, `DECISION_BACKEND_*`, `EMBEDDING_*`, or `MAX_FILE_BYTES` into the `orchestrator` container environment.

---

## 5. Component-by-Component Architecture

### 5.1 Entry Points (`cmd/`)
- **`cmd/server/main.go`:** Loads & validates config, initializes JSON `slog`, binds TCP listener *before* activating runtimes, creates `http.Server` (timeouts: Read 15s, Write 60s, Idle 120s), handles `SIGINT`/`SIGTERM` with 30s graceful shutdown.
- **`cmd/server/workspaces.go`:** `openService` registers global providers only in single-workspace mode (`!shared`). Builds one `workspaceRuntime` per `WORKSPACES_JSON` entry, routes requests by exact lowercase `Host` header (421 Misdirected Request for unknown hosts; loopback-only `/api/v1/health` and `/api/v1/ready` probes aggregate readiness across all runtimes). `activate()` uses **two-phase activation**: prepares queued recovery across all runtimes before starting any queued runs or schedulers/supervisors.
- **`cmd/server/runtime.go`:** `openRuntime` opens PG/memory store → acquires `AcquireExecutionOwner` advisory lock → runs startup reconciliation (`PruneFiles`, `PruneVoiceSessions`, `InterruptRuns`) → builds `EventBus(1)` → wires `Executor` (max file bytes, optional `HTTPEmbeddingProvider`, overlap policies, optional `HTTPDecisionBackend`, `PanicRecoveryMiddleware`, `OutputValidationMiddleware`) → wires `Supervisor(30s)` and `AuditLogger` (buffered subscriber on 23 event types) → builds `api.Server` (vault, trigger keys, OIDC SSO) → creates `Scheduler(15s)`.
- **`cmd/orch/`:**
  - `main.go` runs YAML/JSON workflow locally in memory with `EventBus(10)`, `PanicRecoveryMiddleware`, `OutputValidationMiddleware`, `Supervisor(30s)`, interactive stdin approval loop (or `-auto-approve`), and prints final results + `observer.ModelUsage` summary.
  - `commands.go` handles `lint [-json]`, `scaffold [-id -name -o]`, `trace [-api -json] <run-id>`, `replay [-api -json] <run-id>` (1 MiB definition limit, strict no-redirect HTTP client).
  - `templates.go` handles `template validate|export|import|instantiate`.
  - `legacy_agents.go` registers hardcoded `researcher-1` and `comedian-1` (Groq `llama-3.1-8b-instant`) for backward compatibility with older YAML examples.
- **`cmd/testgroq/main.go`:** Minimal legacy standalone Groq smoke script (unrelated to main server/CLI).

### 5.2 Core Foundation (`internal/core`, `internal/dag`, `internal/dsl`, `internal/events`, `internal/plugin`, `internal/secrets`, `internal/httpclient`)
- **`internal/core/`:**
  - `workflow.go`, `task.go`: Thread-safe (`sync.RWMutex`) `Workflow` and `Task` state machines (`PENDING`, `RUNNING`, `WAITING_FOR_APPROVAL`, `COMPLETED`, `FAILED`, `SKIPPED`, `CANCELED`). `Task.ValidateOutput` supports `string`, `int`, `bool`, `map` (permits extra keys).
  - `artifact.go`: `ArtifactRegistry` indexed by ID, workflowID, and `{workflowID, runID}`; `View()` returns a stage-frozen snapshot via `sync.Once`.
  - `execution_options.go`: `ExecutionOptions` (`Credential`, `ModelPolicy`, `Decision`, `Action`, `When`, `Join`, `ForEach`, `Context`, `Images`), `BranchCondition` (`exists`, `not_exists`, `equals`, `not_equals` using `big.Rat` for numeric equality), `ImageInput` (strict base64 + `image.DecodeConfig` PNG/JPEG ≤ 1024×1024, 256 KiB inline / 5 MiB file, max 2 images).
  - `checkpoint.go`: `CheckpointData` supports v0 (legacy), v1 (full task snapshot), and v2 (stage progress marker without tasks), plus SHA-256 `checkpointDefinitionLocked` (canonical JSON with `Options` `omitempty` for backward compatibility).
  - `catalog.go`: Versioned `SkillSpec`, `AgentSpec`, `FieldSchema` (`string`, `int`, `number`, `bool`, `map`, `array`, `file`; max 64 fields), `RunInput` validation with `inlineSecretPattern` rejection and byte caps (`MaxSkillInstructionsBytes=32KiB`, `MaxRunGoalBytes=16KiB`, `MaxRunInputBytes=128KiB`).
  - `template.go`: `WorkflowTemplateSpec`, `TemplateBundle` (`orch.template/v1`, SHA-256 checksum), recursive `forbiddenTemplateInputKeys` rejection, DFS cycle detection.
  - `retry.go`: `FAIL_FAST` / `CONTINUE_ON_FAILURE`; `IMMEDIATE`, `FIXED`, `EXPONENTIAL` delay calculation.
  - `tool.go`, `file.go`, `memory.go`, `utils.go`: Default-deny `ToolPolicy`, `FileHandle`, `MemoryRegistry` (`NewShortTermMemory` unused), `crypto/rand` `NewID`, cycle-safe reflection `DeepCopyValue`.
- **`internal/dag/`:** `ValidateDefinition` (caps: 1000 tasks, 20 retries, 24h timeout, `core.MaxWorkflowIterations=2000`; reserved inputs `dep_outputs`, `iteration_item`, `iteration_index`), DFS cycle/self-dep/missing-dep `Validator`, Kahn's `TopologicalPlanner` emitting sorted parallel layers. (`ErrDuplicateTask` in `errors.go:7` is declared but unused.)
- **`internal/dsl/`:** Strict `JSONParser` (`DisallowUnknownFields`) and `YAMLParser` (`KnownFields(true)`) with single-document EOF checks; `Compiler.Compile` enforces provider+model pairing & mutual exclusion with `AgentID`. **Quirk:** `WorkflowDefinition.InputSchema` is parsed and discarded without validation; `max_retries > 0` always compiles to `RetryStrategyImmediate`; tag style mismatch (`snake_case` in DSL vs `camelCase` JSON / `snake_case` YAML in `core.ExecutionOptions`).
- **`internal/agents/`:** `AgentExecutor.Execute` resolves provider via `ProviderResolver` or global registry, enforces managed-only mode, runs budget reservation/settlement, loops up to `maxToolRounds = 5` with per-round credential re-verification, extracts JSON/fenced JSON, and publishes token usage. `request.go` handles `{{...}}` interpolation (taskID precedence over alias, ambiguous aliases excluded), fair-cap context budgeting, and `<untrusted_data>` XML-style escaping/fencing.
- **`internal/events/`:** `EventBus` with hardcoded `eventChan` cap `1000`, `max(1, workerCount)` worker goroutines, `Subscribe`/`Unsubscribe` (sync on workers), `SubscribeBuffered` (per-sink cap `256`, drained on shutdown via `consumers.Go`, cannot be unsubscribed), atomic `dropped` counter, panic recovery in `deliver`, and **24** `EventType` constants in `internal/events/types.go` across workflow/stage/task/approval/action/budget/tool/handoff/decision/voice. Both `AuditLogger` (`cmd/server/runtime.go:175-199`) and the WS hub (`internal/api/websocket.go:77-101`) subscribe to **23** of them, omitting `WorkflowInterrupted`.
- **`internal/plugin/`:** Defines `PluginType` (`WORKER`, `OBSERVER`, `PERSISTENCE`), `ExecutionInterceptor`, and mutex-protected `DefaultRegistry`. **Unused extension point:** `Executor` instantiates an empty registry and invokes `BeforeTask`/`AfterTask` only for `PluginTypeObserver`, but no caller in `cmd/` or `internal/` ever calls `WithPluginRegistry` or `Register`.
- **`internal/secrets/`:** `EnvSecretManager` (`os.Getenv`) and AES-256-GCM `Vault` with random nonce (`cipher.NewGCMWithRandomNonce`) and AAD `workspaceID + "\x00" + id`. Scoped actions: `generate`, `tool.invoke` (origin + `ActionRevision` bound via `EnrollToolSecret`), `connector.client`, `connector.oauth` (gated by `store.AppConnectorTokenAllowed`). `WrapRedacted` strips secrets from errors and rejects responses containing secrets across `Generate`, `GenerateImage`, `TranscribeAudio`, `SynthesizeSpeech`.
- **`internal/httpclient/`:** Minimal wrapper over `*http.Client` setting Bearer header if absent. **Zero** built-in SSRF, redirect, or response-size protections; callers must supply hardened `*http.Client` via `NewClientWithHTTP`.

### 5.3 Execution & Orchestration Engine (`internal/executor/`, 48 non-test files)
Organized into 7 internal subsystems:
1. **Engine & Scheduling:** `executor.go`, `graph_options.go`, `admission.go`, `runs.go`, `scheduler.go`, `recover.go`, `approval.go`, `limiter.go`, `middleware.go`, `context.go`, `result.go`, `worker.go`.
   - Built-in worker dispatch (`executor.go:72-171, 748-825`): `file.*`, `tool.invoke`, `mcp.*`, `a2a.invoke`, `audio.*`, `document.*`, `video.process` can be overridden before `NewExecutor`; most others (`decision.*`, Google connectors, `slack.*`, `discord.*`, `whatsapp.*`, `imap.poll`, `smtp.send`, `memory.*`, `knowledge.*`, `research.collect`, `crm.*`, `report.combine`, `social.*`, `automation.invoke`, `sandbox.run`, `image.generate`) use hardcoded `if task.Name == ...` branches and cannot be overridden.
2. **Model Routing, Cost & Decisions:** `model_policy.go` (`ModelPool` with 30s outage cooldown, privacy ceiling, capability check, token buckets, entitlement probing), `router.go` (`CapabilityAwareRouter` is minimal alphabetical sort; `CostAwareRouter` uses `cost.go`), `goal_budget.go`, `decisions.go` (closed-set bool/enum parsing, ABSTAIN, consensus reviewers), `decision_backend.go` (`HTTPDecisionBackend` with HTTPS/allowlist/redaction/fallback).
3. **Planning, Goals & Coordination:** `planner.go` (`LLMGoalPlanner` + Kahn wave validation), `coordinator.go` (`MaxGoalDepth=5`, `MaxGoalTasks=64`, `MaxGoalTimeout=300s`, wave execution, handoffs, voice goal race-safe auth check), `interop.go` (`mcp.call`, `a2a.invoke` v0.2.0 with `SideEffectReconciler`), `remote_worker.go` (leased assignments + `RunIsolatedCommand` helper).
4. **Tools, Actions, MCP & Connectors:** `actions.go` (1431 lines — canonical `ParamDigest`, redacted preview, `act-<sha256>` idempotency key, approval wait + expiry/digest recheck, `SideEffectReconciler`), `tools.go` (declarative HTTP tool invoker with `ActionRevision` approval gate for model-directed writes), `mcp_client.go` (848 lines — HTTP, Streamable HTTP, SSE, stdio transports + `tools/list` schema sanitization), Google Workspace (`gmail.go`, `google_calendar.go`, `google_docs.go`, `google_drive.go`, `google_sheets.go`), `mail.go` (raw TCP/TLS 1.2+ IMAP & SMTP with `UIDVALIDITY` cursor & `MailDestinations` binding), `slack.go`, `discord.go`, `whatsapp.go`, `social.go` (loopback gateway-only!), `business.go` (`crm.lookup`/`crm.upsert` + `report.combine`).
5. **Automation, Knowledge, Memory, Research & Files:** `automation.go` (`automation.invoke` webhook bridge + `sandbox.run`), `cron.go` (5-field DST-safe cron parser), `knowledge.go` (chunking, embedding privacy/redaction, ACL-narrowed hybrid search), `memory.go` (scoped versioned domain memory with TTL & dedupe), `research.go` (bounded web collector with outbound-contact ban & HTML stripping), `files.go` (versioned file workers with `SideEffectReconciler`).
6. **Multimodal & Media:** `media_process.go` (subprocess sandbox: 30s timeout, minimal env, `Setpgid` + process-group `SIGKILL`, `os.OpenInRoot` symlink guard), `audio.go` (STT/TTS + magic bytes + 4096-rune cap), `media.go` (`image.generate` + handle hydration), `documents.go` (1248 lines — pure Go CSV/MD/GDocs/XLSX zip-bomb-safe + `inlineStr`, ASCII Helvetica PDF writer, `pdftotext`/`tesseract`/`pdftoppm` OCR up to 8 pages), `video.go` (`ffprobe`/`ffmpeg` with `-protocol_whitelist file,pipe -max_pixels 35389440`, up to 8 JPEG keyframes + 16kHz mono WAV).
7. **Telemetry:** `telemetry.go` (`executorBudgetHook` bridging `goalTokenBudget` and durable `store.ReserveUsage`/`SettleUsage`/`ReleaseUsage` with `RetainOnFailure: true`).

### 5.4 Persistence & Observability (`internal/store/`, `internal/observer/`)
- **`internal/store/`:** Composite `Store` embedding **21 domain sub-interfaces** (`FileStore`, `RunStore`, `ActionStore`, `BudgetStore`, `WorkerStore`, `CatalogStore`, `ToolStore`, `MCPServerStore`, `HandoffStore`, `ModelConnectionStore`, `ConnectorStore`, `ChannelStore`, `VoiceStore`, `DomainMemoryStore`, `ScheduleStore`, `EventTriggerStore`, `KnowledgeStore`, `TemplateStore`, `AppStore`, `MemberStore`, `CredentialStore`) with dual implementations: `PostgresStore` and `MemoryStore`.
- **`internal/observer/`:** `audit.go` (structured `slog` + persists non-run events to `event_logs`), `redact.go` (regex + key-name scrubbing preserving token counts), `analytics.go` (`ParseModelPricing` + `ModelUsage` with P50/P95 latency & micro-dollar cost), `alerts.go` (in-memory `AlertTracker` for 6 alert codes), `metrics.go` (in-memory unbounded `[]Metric` slice), `tracing.go` (custom `SpanRecorder` ring buffer, default 500 — not OTel), `event_handler.go` (`MetricsEventHandler`, strict `.(int)` assertion), `logger.go` (unstructured `fmt.Printf` without redaction).

### 5.5 Frontend UI (`ui/`)
- **Routing (`ui/src/App.tsx:41-68`):**
  - Public standalone route: `/apps/:slug` → `PublishedAppPage` (raw `fetch()` with `sessionStorage` Bearer token `orch_app_token:${slug}`, polls every 1.5s).
  - Operator shell (`SessionGate` → `DirtyGuardProvider` → `DashboardLayout` → `ErrorBoundary` → `Suspense`): `/` (`DashboardPage`), `/workflows` (`WorkflowsPage`), `/workflows/new` & `/workflows/:id` (`WorkflowBuilderPage`, 1621 lines), `/templates` (`TemplatesPage`), `/executions` (`ExecutionsPage` + `ExecutionHistory`), `/queues` (`QueuesPage`), `/agents` (`AgentsPage`), `/goals` (`GoalsPage`), `/providers` (`ProvidersPage` + `ModelConnectionDialog` + `ModelRoutingPanel`), `/artifacts` (`ArtifactsPage` + `WorkspaceFiles`), `/config` (`ConfigPage` hosting Members, Connectors, Schedules, Triggers, Knowledge, VoiceSessions, conditional Compose editor), `*` (`NotFoundPage`).
- **State, Auth & Realtime:**
  - `SessionGate` fetches `GET /api/v1/session`, populates `SessionContext` (`workspaceId` is read-only server-determined — **no workspace switcher**), sets Axios `X-CSRF-Token` default header, supports SSO link `<a href="/api/v1/sso/start">`.
  - `ui/src/api/client.ts` omits `withCredentials` (relies on same-origin Vite/Nginx proxy).
  - `useWebSocket` opens a single WS in `DashboardLayout` (`MAX_EVENTS = 200`, 3s reconnect, no query-param token).
  - `useWorkflowStore` (Zustand) deduplicates concurrent `/metrics` fetches.
  - `DirtyGuardContext` uses React Router `useBlocker` (registered only by `WorkflowBuilderPage`).
  - `InMemoryBanner` displays when `GET /health` reports memory mode.
- **UI Build & Proxy:** `ui/vite.config.ts` proxies `/api` with `ws: true` to `127.0.0.1:8080`. `ui/nginx.conf` sets `client_max_body_size 9m`, security headers (`nosniff`, `X-Frame-Options: DENY`, `Referrer-Policy`), SPA `try_files`, and WS upgrade headers (`proxy_read_timeout 300s`).
- **Noticeable UI gaps:** No UI for MCP server registry (`/api/v1/mcp/servers`) or Decision Classifier (`/api/v1/decisions/classify`); `ui/src/types/models.ts:75-81` omits `openrouter`; `ui/src/lib/searchCatalog.ts:19-51` omits Slice 1–5 env vars; `ArtifactsPage` is titled "Artifacts & Memory Explorer" but shows no domain memory records; `ProvidersPage`/`GoalsPage`/`ConfigPage` check raw role strings instead of `getCapabilities(role)`.

---

## 6. Database Schema, Migrations & Store Parity

### 6.1 Schema Evolution (All 45 Migrations: `000001`–`000045`)

| Range | Tables / Changes | Purpose & Notable Repairs |
|---|---|---|
| `000001`–`000009` | `workflows`, `tasks`, `checkpoints`, `agents`, `artifacts`, `event_logs` | Core graph, schemas, agents, runtime retry/approval fields, `failure_policy`. `000008` transactionally repairs legacy single-column artifact FK to composite `(task_id, workflow_id)`. |
| `000010`–`000014` | `execution_runs`, `execution_tasks`, `execution_attempts`, `execution_artifacts`, `execution_checkpoints`, `execution_approvals`, `legacy_execution_artifacts`, `model_token_totals` | Durable immutable runs, `options`/`skip_reason` (`000011`), `event_logs.sequence` identity cursor (`000012`), C-collated keyset indexes (`000013`), `event_token_count()` backfill (`000014`). |
| `000015`–`000018` | `workspace_binding`, `workspace_members`, `credentials` | Single-schema workspace binding (`000015`), RBAC/SSO member digests (`000016`), opaque encrypted credential blobs (`000017`), `owner_epoch` fencing (`000018`). |
| `000019`–`000022` | `files`, `file_versions`, `action_effects`, `workspace_budget`, `usage_reservations`, `external_workers`, `worker_assignments` | Versioned binary storage (8 MiB CHECK in `000019`), side-effect idempotency ledger (`000020`), concurrent/daily budgets (`000021`), leased external worker queue (`000022`). |
| `000023`–`000029` | `skill_versions`/`heads`, `agent_versions`/`heads`, `tool_actions`, `coordination_handoffs`, `model_connections`, `connector_grants`, `channel_identities`/`deliveries`, `domain_memories` | Versioned catalog, declarative HTTP tools, parent-child handoffs, model connection policies, OAuth/IMAP-SMTP grants, channel identity/dedup, scoped TTL domain memory. |
| `000030`–`000034` | `schedules`/`deliveries`, `event_triggers`/`deliveries`, `knowledge_documents`/`chunks`, `template_versions`/`heads`/`instances`, `published_apps`/`releases`/`runs` | Durable cron/interval schedules, signed/polling triggers, ACL-gated knowledge corpus, versioned reusable templates, token-gated end-user apps. |
| `000035`–`000042` | Hardening patches | `retain_on_failure` on reservations (`000035`), `voice_sessions` (`000036`), trigger & schedule actor enrollment (`000037`–`000038`), nullable `app_releases.connection_bindings` (`000039`), `tool_actions.action_revision` (`000040`), nullable `connector_grants.mail_destinations` (`000041`), nullable `knowledge_documents.provenance` (`000042`). |
| `000043` | `mcp_servers` | Persistent external MCP server registry (transport, endpoint/command, allowlists, `credential_id`, `read_only_tools`, `revision`). |
| `000044` | `knowledge_chunks.embedding real[]` | **Important:** Runs best-effort `CREATE EXTENSION IF NOT EXISTS vector;` inside `EXCEPTION WHEN OTHERS THEN NULL;` and adds `embedding real[]`. **No `vector(N)` column type, no HNSW/IVFFlat index, and no `<=>` ANN query exist anywhere in the codebase.** |
| `000045` | Drops `file_versions_data_check` | Removes hard 8 MiB DB constraint so runtime `SetMaxFileBytes` (default 8 MiB, hard cap 64 MiB) governs uploads. Down migration restores `CHECK (octet_length(data) <= 8388608)`. |

### 6.2 Confirmed `PostgresStore` vs `MemoryStore` Parity Gaps
1. `FinishRun`: Postgres `terminateRunWork` cancels `QUEUED`/`CLAIMED` `worker_assignments` and bumps `lease_epoch` (`postgres_runs.go:325-328`); `MemoryStore.FinishRun` (`memory_runs.go:192-218`) omits this (only `InterruptRuns` cancels them).
2. `QueuedRuns`: Postgres applies `LIMIT 65` (`postgres_runs.go:593`); memory returns all queued runs unbounded.
3. `ListFiles`: Postgres unmarshals into `FileRecord` where `SourceFile` is `json:"-"` (`files.go:286-306`), losing lineage; memory copies `SourceFile`.
4. `PruneFiles`: Memory deletes empty parent entries and sets `revokedFiles[id] = true`; Postgres deletes only expired `file_versions`.
5. `ReleaseUsage`: Memory returns `ErrNotFound` for missing ID (`budgets.go:235-237`); Postgres silently returns `nil` (`budgets.go:451-458`).
6. `Member*` hydration: Postgres `MemberByID`/`ListMembers` scan only `id, kind, role` (omitting digests); `MemberByDigest`/`MemberBySubject` omit `subject_digest`.
7. `PutMCPServer`: Memory overwrites `created_by` on conflict if non-empty; Postgres never updates `created_by`.
8. `ListEvents`: Postgres tie-breaks by `timestamp DESC, id DESC`; memory sorts by `Timestamp` only.
9. `ListLegacyArtifacts`: Memory always returns empty slice; Postgres queries `legacy_execution_artifacts`.
10. `GetKnowledgeDocument`: Postgres omits `embedding` column on chunk reads (only `SearchKnowledge` loads it); memory returns full chunks.
11. JSON decode errors ignored (`_ = json.Unmarshal`) in Postgres `scanMCPServer`, `scanChannelIdentity`, `scanDomainMemory`, `scanSchedule`.
12. `owner_epoch` fencing (`s.writeTx`) is bypassed on several legacy/admin Postgres writes (`UpdateWorkflow`, `UpdateTask` with empty `RunID`, `DeleteTask`, `SaveAgent`, `SaveCheckpoint` with empty `RunID`, `CreateMember`/`SetMemberRole`/`DeleteMember`, `PutCredential`/`DeleteCredential`, `PutMCPServer`/`DeleteMCPServer`, `SaveTemplateInstance`, `RevokeApp`/`RecordAppRun`), while read-only `CheckRunQuota` unnecessarily takes `s.writeTx`.

---

## 7. APIs, WebSockets & External Provider Layer

### 7.1 HTTP & WebSocket Route Groups (`internal/api/server.go:116-323`)
**RBAC Roles (`internal/api/members.go:22-91`):** `owner` (all), `builder`, `operator`, `approver`, `reader`.
*(Note: Managed MCP registry path is **`/api/v1/mcp/servers`**, not `/api/v1/mcp-servers`.)*

- **Public / Probe / Session / SSO / OAuth / Webhook / App Routes (bypass operator `authMiddleware`):**
  - `GET /api/v1/health`, `GET /api/v1/ready`
  - `GET|POST|DELETE /api/v1/session` (same-origin + API key / CSRF)
  - `GET /api/v1/sso/start`, `GET /api/v1/sso/callback` (registered only if `s.sso != nil`)
  - `GET /api/v1/connectors/callback` (signed cookie + state map)
  - `POST /api/v1/channels/slack/events` (HMAC-SHA256 `v0:`), `POST /api/v1/channels/discord/interactions` (Ed25519), `GET|POST /api/v1/channels/whatsapp/webhook` (verify token / `X-Hub-Signature-256`), `POST /api/v1/channels/voice/webhook` (HMAC-SHA256 `v0:`)
  - `POST /api/v1/triggers/{id}/events` (vault-scoped trigger secret + `API_KEY != ""`)
  - `GET /api/v1/apps/{slug}`, `GET|POST /api/v1/apps/{slug}/runs`, `GET .../runs/{runId}`, `GET .../artifacts/{artifactId}`, `GET .../files/{fileId}/versions/{version}` (`X-App-Token` or Bearer `app_*`)
  - `GET /.well-known/agent.json` (A2A discovery card)
- **Control-Plane Routes (protected by `authMiddleware` when `API_KEY != ""`):**
  - **Members & Credentials & Compose:** `/api/v1/members[/{id}]` (`owner`), `/api/v1/credentials/{id}` (`owner`, requires vault), `/api/v1/config/compose` (`owner`, gated by `ENABLE_COMPOSE_EDITING=true`).
  - **Workflows, Approvals, Effects, Executions:** `/api/v1/workflows[/{id}|/validate|/{id}/plan|/{id}/events|/{id}/execute|/{id}/tasks/{taskID}/approve|reject]`, `/api/v1/approvals`, `/api/v1/effects[/{key}/resolve]`, `/api/v1/executions[/{runID}|/status|/events|/trace|/cancel|/resume]`. Trigger keys are strictly scoped to `POST /workflows/{id}/execute`, `GET /executions/{runID}/status`, and `POST /mcp`.
  - **Models & Providers:** `/api/v1/meta/providers`, `/api/v1/models/connections[/{id}|/{id}/verify]`, `/api/v1/models/route`.
  - **Files, Agents, Catalog, Tools, Artifacts:** `/api/v1/files[/{id}|/{id}/versions/{version}]`, `/api/v1/agents`, `/api/v1/artifacts`, `/api/v1/catalog/{skills|agents}[/{id}/versions[/{version}[/publish]]]`, `/api/v1/tools[/{name}]` (builders restricted to public non-managed tools).
  - **Templates & Published Apps:** `/api/v1/templates[/*]`, `/api/v1/template-instances[/{id}/upgrade|/{id}/pin]`, `/api/v1/published-apps[/{slug}|/rollback|/revoke]`.
  - **MCP & A2A:** `POST /api/v1/mcp` (JSON-RPC 2.0 server, versions `2025-03-26` & `2024-11-05`), `GET|PUT|DELETE /api/v1/mcp/servers[/{id}]` + `POST /api/v1/mcp/servers/{id}/tools`, `/api/v1/a2a/{agent|tasks[/{runID}[/cancel|/resume]]}`.
  - **Goals, Decisions, Connectors, Channels, Voice, Memory, Schedules, Triggers, Knowledge, Social:** `/api/v1/goals[/{runID}[/cancel]]`, `/api/v1/decisions/{classify|evaluate}`, `/api/v1/connectors[/{id}[/connect|/health|/refresh|/revoke]]`, `/api/v1/channels/identities[/{channel}/{externalUserID}]`, `/api/v1/voice/sessions[/{callID}[/cancel|/handoff]|/prune]`, `/api/v1/memories[/{id}|/prune]`, `/api/v1/schedules[/{id}[/pause|/resume|/trigger|/deliveries]]`, `/api/v1/triggers[/{id}[/renew|/test|/deliveries]]`, `/api/v1/knowledge/{documents[/{id}[/status]]|search}`, `GET /api/v1/social/capabilities`.
  - **Observability, Queues, Workers, WS:** `/api/v1/queues`, `/api/v1/events`, `/api/v1/metrics`, `/api/v1/metrics/export[?format=prometheus]`, `/api/v1/alerts`, `/api/v1/budget`, `/api/v1/workers[/{id}]`, `/api/v1/worker/{claim|assignments/{id}/result}` (**worker key only**), `GET /api/v1/ws`.

### 7.2 WebSocket Hub (`internal/api/websocket.go`)
- One hub per workspace; `CheckOrigin` accepts empty, `sameOrigin`, or exact non-`*` `allowedOrigin`.
- Non-owner sockets tracked in `s.memberSockets` and closed on member deletion (role downgrades do **not** disconnect open sockets).
- **No filtering & no replay:** every socket receives all 23 event types via a 256-entry buffered channel. Overflow increments `EventBus.Dropped()` and **disconnects** the slow consumer; clients recover via `GET /api/v1/events?cursor=<n|latest>`.
- Ping every `25s`, read deadline `60s`, write deadline `5s`, 1 MiB read limit, `5s` handshake timeout. Shutdown waits on `s.socketsDone`.

### 7.3 Providers Layer (`internal/providers/`)
- **`Provider` interface (`provider.go:7-17`):** `Generate`, `Capabilities`, `Name`, `ListModels`. **No `Stream` method** exists on `Provider` (only `StreamChunk` in `types.go:141-144` and a mock method in `registry_test.go:17`), and **no `ResponseFormat` / JSON schema field** exists on `GenerateRequest`.
- **Error classification (`errors.go`):** `429` → `FailureThrottled` (retry+fallback); `408`/`5xx` → `FailureTransient` (retry+fallback); other `4xx` → `FailureConfiguration`; empty `200` → `FailureResponse`. Strips raw response bodies; parses `Retry-After` clamped to `[0, 60s]`.
- **Adapter reality matrix:**

| Adapter | Declared `Capabilities` | Actual Implementation & Quirks |
|---|---|---|
| **`openai`** | Tools, Vision, ImageGen, STT, TTS (`Streaming: false`) | **Complete.** Full tool calling (bad JSON wrapped as `_raw_invalid_json`), vision, `gpt-image-*` & legacy `b64_json` images (2m timeout), multipart STT (`verbose_json`), TTS (`mp3`/`wav`/`opus`/`flac`, 4096 runes). |
| **`anthropic`** | Tools, Vision (`Streaming: false`) | **Mismatch:** Declares `SupportsTools: true` (`anthropic/provider.go:34`) but **does NOT map `Tools`, `ToolCalls`, or `ToolCallID`**. Hardcodes 3-model fallback list on non-200 `ListModels`; defaults `max_tokens=1024`; reads only `Content[0].Text`. |
| **`gemini`** | Tools, Vision (`Streaming: false`) | **Mismatch:** Declares `SupportsTools: true` (`gemini/provider.go:35`) but **does NOT map `Tools`, `ToolCalls`, or `ToolCallID`**. Hardcodes response `Model: "gemini"`; reads only `Candidates[0].Content.Parts[0].Text`. |
| **`groq`** | Tools, Vision (`Streaming: false`) | **Mismatch:** Declares `SupportsTools: true` (`groq/provider.go:35`) but **does NOT map `Tools`, `ToolCalls`, or `ToolCallID`**. Casts temperature to `float32`; drops `ID` and `FinishReason`. |
| **`local` / `ollama`** (`config/providers.go:28-43`) | **Empty `Capabilities{}`** | OpenAI-compatible with `localOnlyRoundTripper` (allows `localhost`, `*.local`, loopback, RFC1918) and redirect blocking. |
| **`openrouter`** (`config/providers.go:44-54`) | **Empty `Capabilities{}`** | OpenAI-compatible with `localOnly=false`. |
| **`HTTPEmbeddingProvider`** (`embeddings.go`) | Embeddings | OpenAI-compatible `POST /embeddings`. `local_only` allows only `localhost`/`127.0.0.1`/`::1`/`*.local` (not RFC1918); HTTPS required for remote; redacts secrets/email/SSN/cards via `RedactEmbeddingText`. |

---

## 8. Core Algorithms & Business Logic

1. **Kahn Parallel Stage Planning (`internal/dag/topo.go:17-52`):** Validates graph (DFS cycles, self-deps, missing deps), computes indegrees, and emits lexicographically sorted zero-indegree frontiers per execution stage. Reused for goal wave validation (`ValidateAndWaveGoalPlan` in `internal/executor/planner.go`).
2. **Stage-Frozen Artifact Views (`internal/core/artifact.go:86`):** Before dispatching a stage's concurrent worker goroutines (`min(100, len(stage.TaskIDs))`), `execCtx.Artifacts.View()` snapshots slice length under `RLock` so sibling tasks only observe artifacts from prior stages.
3. **Checkpoint Compatibility Hashing (`internal/core/checkpoint.go:147-180`):** Canonical SHA-256 of workflow definition with `Options` marked `json:",omitempty"`. V2 checkpoints record stage progress without duplicating full task maps.
4. **Fair-Cap Context Budgeting & Prompt-Injection Fencing (`internal/agents/request.go:167-300`):** Estimates tokens conservatively at 1 byte ≈ 1 token (capped at 128 KiB), reserves `MaxTokens`, `messageOverhead=32`, and `imageTokenReserve=2048` per image. Splits remaining budget across active buckets (`iteration_item`, direct deps, artifacts, memory, knowledge) with a 140-byte floor when >1 bucket remains. Wraps untrusted content in `<untrusted_data source="..." citation="...">` with tag-escape neutralization.
5. **Shared Retry & Fallback Budget (`internal/executor/executor.go:228-311`):** Single `agentCallBudget{remaining: MaxRetries + 1 + maxFallbackCalls}` (`maxFallbackCalls=2`) shared across retries and routed fallback agents. Halts immediately on `ErrOutcomeUncertain`, `ErrToolApprovalBlocked`, `errUsageSettlement`, or governed actions lacking `ErrNotApplied`.
6. **Two-Tier Budget Reservation & `retain_on_failure` (`internal/executor/telemetry.go`, `goal_budget.go`, `store/budgets.go`):** In-memory `goalTokenBudget` plus durable `workspace_budget` (`FOR UPDATE` row lock under forced `ReadCommitted` tx). `usage_reservations.retain_on_failure = true` prevents releasing holds on ambiguous/in-flight failures; `SettleUsage` failure locks out further calls (`blockNewCalls=true`). Note: `estimateRequestTokens` in `telemetry.go:57-67` omits images and tools, unlike `goalTokenBudget.reserve`.
7. **Side-Effect Idempotency & Reconciliation (`internal/executor/actions.go`, `store/actions.go`):** Canonical `ParamDigest` SHA-256 + deterministic key `act-<sha256(runRoot, taskID, iter, op, digest)>`. `BeginActionEffect` blocks duplicate execution when `PENDING`/`UNCERTAIN` (`ErrEffectUncertain`), invoking `SideEffectReconciler` (`fileWorker`, `a2aWorker`, `sandboxWorker`) before surfacing an operator resolution alert.
8. **Closed-Set Decisions & Classifier Backend (`internal/executor/decisions.go`, `decision_backend.go`):** Strict `bool`/`enum` parsing, finite confidence `[0,1]`, `ABSTAIN`/`review`/fail policies, multi-reviewer consensus preserving primary `local_only` privacy ceiling, plus optional `HTTPDecisionBackend` with PII redaction for non-local endpoints.
9. **Hybrid Vector + BM25 RAG (`internal/store/knowledge.go:271-395, 853-936`, `executor/knowledge.go`):** Streams authorized chunks (after recursive provenance & ACL verification up to depth 32) in pages of 128 under a `RepeatableRead` snapshot. Computes `0.6 * (BM25 / maxBM25) + 0.4 * max(0, cosine)` in Go when query and chunk vectors share dimensionality; transparently falls back to pure BM25 otherwise.
10. **DST-Safe 5-Field Cron (`internal/executor/cron.go`):** Full lists/ranges/steps, `dow=7→0`, Vixie DOM/DOW OR semantics, skips spring-forward gaps, emits fall-back hour once, 5-year horizon.

---

## 9. Major End-to-End Execution Flows

### 9.1 Workflow Execution (API → Durable Admission → DAG → Completion)
```mermaid
sequenceDiagram
    participant C as Client / UI
    participant A as api.Server
    participant E as executor.Executor
    participant S as store.Store
    participant Ag as agents / workers
    participant P as providers.Provider
    participant EB as events.EventBus / WS

    C->>A: POST /api/v1/workflows/{id}/execute (optional Idempotency-Key)
    A->>E: PrepareRun (snapshot workflow, tasks, agents, skills)
    E->>S: CreateRun (status=QUEUED, dedup idempotency key)
    A-->>C: 202 Accepted {runId} + Location
    E->>E: Reservation.Acquire (reject or FIFO queue max 8/wf, 64/ws)
    E->>S: StartRun (claimRun, quota check)
    E->>EB: WORKFLOW_STARTED
    loop For each topological stage (Kahn plan)
        E->>E: Artifacts.View() snapshot + spawn up to 100 goroutines
        E->>E: taskGate (join: any, when, for_each)
        alt Requires approval / governed write
            E->>S: Save approval (PENDING)
            E->>EB: TASK_WAITING_FOR_APPROVAL
            Note over E: Releases taskAttemptPermit while waiting
        end
        E->>Ag: Execute (context budget, fence untrusted, tool loop <= 5)
        Ag->>P: Generate (bounded shared retry/fallback budget)
        P-->>Ag: Response + TokenUsage
        E->>S: CompleteTask (atomic output + artifact)
        E->>EB: TASK_COMPLETED + TASK_TOKEN_USAGE
        E->>S: Save checkpoint (v2 stage progress)
    end
    E->>S: FinishRun (COMPLETED / FAILED / CANCELED)
    E->>EB: WORKFLOW_COMPLETED / WORKFLOW_FAILED
```

### 9.2 Server Startup, Ownership Fencing & Crash Recovery
1. `config.Load()` + `config.Validate()` (fails fast before opening DB or registering secrets).
2. `net.Listen` binds TCP port early (`cmd/server/main.go:40`).
3. Per workspace in `openRuntime`: `store.OpenWorkspace` binds schema (`workspace_binding`) → `AcquireExecutionOwner` acquires session advisory lock & increments `owner_epoch` → `PruneFiles` → `PruneVoiceSessions` → `InterruptRuns` marks previously `RUNNING` runs `INTERRUPTED` (expires pending approvals, marks `PENDING` effects `UNCERTAIN`, releases non-retained reservations, cancels leased worker assignments in PG).
4. `service.activate()` runs `prepareRecovery()` for all runtimes before launching queued runs (`QUEUED` ordinary runs resume; `QUEUED` goal runs and unowned app runs become `INTERRUPTED`), `Scheduler(15s)`, and `Supervisor(30s)`.
5. On `SIGINT`/`SIGTERM`, `service.beginShutdown()` cancels `s.ctx` (requests return 503, WS sockets close), stops supervisor/scheduler, drains HTTP (`30s` timeout), drains `EventBus` buffered consumers, releases advisory lock, and closes DB pool.

### 9.3 Governed Side-Effect & Approval Flow
1. `executeGovernedItem` builds canonical `ParamDigest` and redacted preview, checks approval requirement (explicit task flag, `ActionPolicy`, model-directed write tool with `ActionRevision`, or connector write).
2. Persists `ApprovalPending` → emits `TASK_WAITING_FOR_APPROVAL` → releases `ConcurrencyLimiter` permit → waits on `decision chan` / `ctx.Done()` / expiry timer.
3. Operator approves/rejects via `POST /workflows/{id}/tasks/{taskID}/approve|reject` (or Slack/Discord/WhatsApp signed interaction or CLI stdin). `DecideApprovalWithOptions` re-verifies `expectedDigest` & expiration.
4. Calls `store.BeginActionEffect`; on `PENDING`/`UNCERTAIN`, invokes `SideEffectReconciler`; on `ErrNotApplied` or non-uncertain failure writes `EffectFailed`; on ambiguous error post-dispatch writes `EffectUncertain` and halts stage without retrying until operator resolves via `POST /api/v1/effects/{key}/resolve`.

### 9.4 Hierarchical Goal Planning & Delegation
`POST /api/v1/goals` → `coordinator.StartGoal` → checks quota & daily token budget → invokes `LLMGoalPlanner` (or `capability` fallback) → `ValidateAndWaveGoalPlan` (unique IDs, no self-delegation, published specialists, Kahn wave plan, `MaxGoalTasks=64`, `MaxGoalDepth=5`) → persists parent run `goal-<id>` & `GoalPlanSnapshot` → executes waves sequentially / steps in parallel, recording `HandoffRecord` before/after each child step and passing `priorOutputs`. *(Caveat: if a step has `RequiresApproval`, downstream steps block and `waitingApproval: true` is recorded, but there is no resume/continuation loop wired into `coordinator.go`, and when `pendingApprovals > 0 && successCount == 0 && firstErr == nil`, the parent finishes as `COMPLETED`.)*

### 9.5 Published App Execution (Isolated from Workflow Edits)
Operator packages a workflow into a versioned template → publishes → instantiates with validated connector bindings (pinned) → publishes app (`published_apps` + `app_releases` snapshotting `connection_bindings` + one-time `app_*` token). End user visits `/apps/{slug}` → submits `POST /api/v1/apps/{slug}/runs` → `CreateRun` atomically checks token digest (`ConstantTimeCompare`), app/release state, and executes from the **pinned template snapshot** (immune to subsequent `PUT /workflows/{id}` mutations). Outputs are filtered through allowlists/forbidden keys; artifact/file downloads enforce `AllowArtifacts`/`AllowFiles` and handle provenance.

### 9.6 Atomic Event/Schedule/Voice/Channel Run Admission
Schedules (`Scheduler` 15s poll, DST-safe `computeDueSlots`, max 24 catch-up slots, max 4 concurrent workflows), event triggers (`POST /api/v1/triggers/{id}/events`, HMAC/Ed25519 verification), and voice webhooks (`POST /api/v1/channels/voice/webhook`) all commit `CreateRun` with an atomic admission struct verifying live member RBAC, `updated_at` optimistic checks, consent (voice), and deterministic deduplication IDs (`sched-<sha256>`, `trg-<sha256>`, `voice-<sha256>`).

### 9.7 External Worker Leased Execution
Owner registers worker (`POST /api/v1/workers` → one-time `wrk-*` key). Task targeting remote action enqueues `WorkerAssignment` with sanitized input. Worker polls `POST /api/v1/worker/claim` (`FOR UPDATE SKIP LOCKED`, increments `lease_epoch`), executes externally within deadline, and submits via `POST /api/v1/worker/assignments/{id}/result` (enforces `worker_id`, `lease_epoch`, revocation, deadline, and output byte limit).

### 9.8 CLI `orch` Workflows
- `orch [-auto-approve] <file>`: strict YAML/JSON parse → `dag.ValidateDefinition` → in-memory `Executor` → stdout results & `observer.ModelUsage`.
- `orch lint [-json] <file>` / `orch scaffold`: fully offline.
- `orch trace|replay <run-id>`: paginates `GET /api/v1/executions/{runID}/trace` with no redirects; `replay` requires terminal run status and makes zero provider calls.
- `orch template validate|export|import|instantiate`: manages `orch.template/v1` bundles.

---

## 10. Cross-Cutting Engineering Mechanisms

### 10.1 Concurrency
- **Single executor per schema:** Enforced via PostgreSQL session advisory lock + `workspace_binding.owner_epoch`.
- **Stage parallelism:** Bounded to `min(100, len(stage.TaskIDs))` goroutines using `sync.WaitGroup.Go` + atomic index counter. `ForEach` iterations run sequentially.
- **Admission & queues:** Per-workflow mutual exclusion, optional FIFO queue (max 8 waiting/workflow, max 64 active+waiting/workspace). Scheduler caps concurrent scheduled workflows at 4.
- **Locking discipline:** Consistent lock ordering (`Workflow.mu` → `Task.mu`; `catalog-writer` → `workflows FOR UPDATE` → `template_instances FOR UPDATE`). `writeTx` takes `workspace_binding FOR SHARE`; `writeBudgetTx` forces `ReadCommitted` under `workspace_budget FOR UPDATE`.
- **Event fanout:** Non-blocking sends with bounded queues (`1000` bus, `256` buffered subscriber, `256` WS client); slow WS consumers are disconnected rather than stalling execution.

### 10.2 Persistence & Consistency
- Connection-level `search_path` pinning per workspace schema (`openPostgres`, `postgres.go:35-55`).
- Transactional advisory locks for event sequence ordering (`'/events'`), catalog/template writes (`'catalog-writer:'`), knowledge writes, and per-call voice transitions (`':voice:'`).
- Keyset cursor pagination everywhere (`workflows_page_idx`, `tasks_queue_page_idx`, `event_logs.sequence`, `(created_at, id)` for runs, `(timestamp, id)` for traces).
- Optimistic concurrency (`expectedVersion` on memories, `If-Match` on files, `updated_at` on connectors/schedules/triggers/voice/apps, `action_revision` on tools, `ETag`/`requiredRevisionId` on Google/CRM connectors).
- Migration timeouts: `connect_timeout<=5s`, `lock_timeout<=5s`, `x-statement-timeout<=15s`, `GracefulStop` wired to `ctx`.

### 10.3 Security
- **Authentication:** Constant-time SHA-256 comparisons for API keys, trigger keys, worker keys, and app tokens. Ephemeral per-process HMAC session cookie (`orch_session`, `HttpOnly`, `SameSite=Strict`, 12h TTL, CSRF token on cookie mutations). OIDC SSO with PKCE S256, HMAC nonce, strict HTTPS discovery/JWKS, subject-digest mapping (never email).
- **Cryptographic Isolation:** AES-256-GCM vault with `workspaceID + "\x00" + id` AAD, exact-struct action scope binding, and `WrapRedacted` output/error scrubbing.
- **Prompt & Tool Safety:** `<untrusted_data>` fencing with tag escaping, default-deny `ToolPolicy`, origin + `ActionRevision` bound credentials, approval parameter digest re-verification, `narrowKnowledgePolicy` preventing ACL widening across derived artifacts/knowledge.
- **Subprocess & Media Hardening:** `media_process.go` (`Setpgid`, `SIGKILL` group kill, 30s timeout, minimal env, `os.OpenInRoot`), `ffmpeg -protocol_whitelist file,pipe -max_pixels 35389440`, XLSX zip-bomb limits + `inlineStr` formula-injection guard, magic-byte validation on audio/video/images/PDF.
- **Webhook Verification:** HMAC-SHA256 (`v0:`, ±5m skew) for Slack & Voice, Ed25519 (±5m skew) for Discord, `X-Hub-Signature-256` for WhatsApp, vault-scoped secret for generic triggers. Authz checked *before* delivery dedupe.

### 10.4 Error Handling & Resilience
- Typed provider failures (`FailureCanceled`, `FailureConfiguration`, `FailureThrottled`, `FailureTransient`, `FailureResponse`) drive retry/fallback decisions.
- `PanicRecoveryMiddleware` + task-level `recover()` with `debug.Stack()` prevent a panicking task from crashing the server.
- `decodeRequest` enforces `DisallowUnknownFields`, rejects trailing tokens, maps `*http.MaxBytesError` to `413`, and suppresses raw errors on sensitive endpoints (`/credentials/`, `/session`, `/members`).
- Uncertain side effects fail closed (`ErrOutcomeUncertain`) without automatic retry.

### 10.5 Observability & Telemetry
- Structured JSON `slog` HTTP request logs (with `workspace_id`, `status`, `latency_ms`) and redacted audit events (`observer.AuditLogger`).
- Prometheus 0.0.4 text export at `GET /api/v1/metrics/export?format=prometheus` (generated on-demand in `internal/api/telemetry.go:118-137` from store aggregates + `EventBus.Dropped()`).
- In-memory `SpanRecorder` (ring buffer, default 500) surfaced via `GET /api/v1/executions/{runID}/trace`.
- In-memory `AlertTracker` for 6 alert codes (`provider_rate_spike`, `stuck_run`, `dropped_live_events`, `budget_exhausted`, `uncertain_actions`, `unpriced_usage`).

### 10.6 Build, Infrastructure & Deployment
- **Docker (single container):** 3-stage `Dockerfile` (`golang:1.25.9-alpine` → `node:22-alpine` → `alpine:3.23` non-root `app` user with `poppler-utils`, `tesseract-ocr`, `ffmpeg`, healthcheck `/api/v1/ready`).
- **Compose:** `docker-compose.yaml.example` configures `postgres:17-alpine` + read-only rootfs `orchestrator` with `/tmp` tmpfs and `no-new-privileges:true`.
- **CI (`.github/workflows/ci.yml`):** 5 jobs — `go` (PG 16 & 17 matrix: `make test` + `make smoke`), `go-lint` (`golangci-lint v2.16.0`, `go mod tidy -diff`, `go mod verify`), `deployment-drill` (`TestDeploymentCrashAndRestore` with `postgresql-client`), `media` (`make test-media` + Docker build & non-root binary check), `ui` (`npm ci`, lint, `node --test`, build, Playwright Chromium `test:browser`).

---

## 11. Implementation Status Classification

### 11.1 Fully Implemented
- Dynamic DAG validation, Kahn parallel stage planner, `when` conditions, `join: any|all`, sequential `for_each` (1–100), context budgeting, inline PNG/JPEG inputs.
- Durable execution runs, v2 stage checkpoints, explicit `resume`, FIFO queueing/rejection, idempotency keys, `owner_epoch` fencing, crash recovery (`InterruptRuns`).
- Multi-workspace hosting (`WORKSPACES_JSON`, up to 100 host-routed isolated schemas), RBAC (5 roles), API key/session/CSRF, OIDC SSO with PKCE S256, scoped CI trigger keys.
- AES-256-GCM workspace vault with AAD & scoped action grants.
- Governed `action_effects` ledger, approvals with parameter digest re-verification, `SideEffectReconciler`, declarative HTTP tools with `action_revision`.
- OpenAI adapter (chat, tool calling, vision, image gen, STT, TTS) + OpenAI-compatible `HTTPEmbeddingProvider`.
- Persistent MCP server registry (`000043`) + client transports (`http`, `streamable_http`, `sse`, `stdio`) + dynamic `tools/list` schema sanitization + server-side `POST /api/v1/mcp` + A2A v0.2.0.
- `ModelPool` policy router (privacy ceiling, latency/cost preferences, rate limiting, 30s outage cooldown, entitlement check).
- `decision.classify` / `decision.evaluate` + `HTTPDecisionBackend` + `POST /api/v1/decisions/classify`.
- `LLMGoalPlanner` + Kahn wave coordinator (`MaxGoalTasks=64`, `MaxGoalDepth=5`), `GET /api/v1/goals`, `/goals` UI.
- Versioned files (configurable `MAX_FILE_BYTES` up to 64 MiB), catalog (skills/agents), templates & bundles (`orch.template/v1`), pinned published apps (`/apps/:slug`), external workers (`SKIP LOCKED` + `lease_epoch`).
- Google Workspace (Gmail, Calendar, Docs, Drive, Sheets), raw TLS IMAP/SMTP (`MailDestinations` binding), Slack, Discord, WhatsApp, generic OAuth CRM, `report.combine`, `research.collect`, `automation.invoke`, `sandbox.run`.
- DST-safe cron/interval schedules, signed/polling event triggers with dry-run test, domain memory (TTL/optimistic locking/dedupe), voice session lifecycle & consent/escalation.
- Media/document/video workers (`pdftotext`, `tesseract`, `pdftoppm`, `ffmpeg`, `ffprobe`, pure-Go CSV/MD/XLSX/PDF).
- React 19 UI (all 14 page modules, live WS updates, workflow builder, editable `ProvidersPage` + routing preview, `GoalsPage`, `PublishedAppPage`).
- Prometheus 0.0.4 export endpoint (`GET /api/v1/metrics/export?format=prometheus`) and `orch` CLI.

### 11.2 Partially Implemented, Minimal, or Gated
- **Hybrid vector RAG (`000044`):** Working end-to-end with ACL isolation and BM25 fallback, **but** uses `embedding real[]` + Go-side cosine similarity over paged rows rather than native pgvector `vector(N)` columns, HNSW/IVFFlat indexes, or SQL `<=>` ANN search. `indexDerivedKnowledge` (`documents.go`/`video.go`) skips embeddings (BM25-only). Embedding failures are silently ignored.
- **Non-OpenAI tool calling:** `anthropic`, `gemini`, and `groq` declare `SupportsTools: true`, **but** none map `Tools`, `ToolCalls`, or `ToolCallID`.
- **OpenRouter & Local/Ollama capabilities:** Registered in `config/providers.go` with empty `Capabilities{}`; `openrouter` is missing from `ui/src/types/models.ts`.
- **MCP write-tool approval wiring:** `WithMCPWriteApproval` (`mcp_client.go:804`) is only called in tests; production callers binding via `BindMCPServerTools` hit `ErrToolApprovalBlocked` on side-effecting MCP tools unless wired externally.
- **Goal step approval continuation:** `coordinator.go:579-605, 752-753` records `waitingApproval: true` and blocks descendants, but lacks resume/continuation wiring; if `pendingApprovals > 0 && successCount == 0 && firstErr == nil`, parent finalizes as `COMPLETED`.
- **`social.read` / `social.publish`:** Gateway/adapter-only — requires an explicit loopback HTTP gateway `baseUrl` (`DefaultBaseURL` is empty for YouTube, Instagram, LinkedIn, X); refuses `video_upload`, `personal_publish`, `personal_feed`, `dm_bulk_broadcast`.
- **`CapabilityAwareRouter` (`router.go:26`):** Minimal placeholder sorting `RoleExecutor` agents alphabetically (no capability matching).
- **`writeSimplePDF` (`documents.go:651`):** ASCII-only single-font Helvetica PDF writer.
- **Observability internals:** `observer/metrics.go` is an unbounded in-memory slice; `observer/tracing.go` is a custom ring buffer (not OpenTelemetry); `observer/alerts.go` lacks TTL/reset for `stuckRuns`/`budgetExhaustions`; no dedicated audit DB table.
- **Session revocation:** `DELETE /api/v1/session` only clears browser cookie; no server-side revocation list; `s.sessionKey` is ephemeral per process.
- **Deployment-gated features:** Compose editing (`ENABLE_COMPOSE_EDITING=true`, no vault, non-shared), SSO (`OIDC_*` + HTTPS), vault (`VAULT_KEY` + `API_KEY`), shared hosting (`WORKSPACES_JSON`).
- **UI coverage gaps:** No UI for MCP server registry (`/api/v1/mcp/servers`) or Decision Classifier (`/api/v1/decisions/classify`); no domain memory viewer on `ArtifactsPage`; no workspace switcher; missing `openrouter` and Slice 1–5 env vars in `searchCatalog.ts`.

### 11.3 Planned, Documented, or Unused (Not Active in Runtime)
- **`internal/plugin` registry:** Defined and instantiated empty in `Executor`, never registered anywhere (`PluginTypeWorker`, `PluginTypePersistence`, `Plugin.Init` unused).
- **Provider streaming:** `StreamChunk` (`providers/types.go:141-144`) and `SupportsStreaming` exist, but `Provider` has no `Stream` method and all adapters report `SupportsStreaming: false`.
- **Provider-level JSON mode / `ResponseFormat`:** Absent from `GenerateRequest` and all 4 adapters.
- **Multi-executor per PostgreSQL schema, Kubernetes operator, serverless tasks, step-through debugging, pre-run cost forecasting, self-refinement loops:** Explicitly proposed in `FUTURE_FEAT.md` and unimplemented.
- **Unused symbols:** `dag.ErrDuplicateTask`, `agents.Agent.Memory`, `core.NewShortTermMemory`, `dsl.WorkflowDefinition.InputSchema` (parsed & discarded), `core.template.go:170` `skillIDs`.
- **Deferred in `todo.md`:** Turnkey HubSpot/Salesforce/social connectors, curated business-ops template gallery, refactoring approval wait channels / 15s scheduler ticker, live WebRTC voice streaming, video generation.

### 11.4 Inferred Behavior / Uncertain Findings
- The exact deployment expectations for `ui/nginx.conf`'s `client_max_body_size 9m` when operators raise `MAX_FILE_BYTES` above 8 MiB (comment acknowledges it, no automated check enforces parity).
- Whether `mcp.call` (`serverId` path) intentionally relies solely on `server.ReadOnlyTools`/`server.DefaultSideEffect` or overlooked forwarding `tools/list` annotations.
- Whether `DELETE /api/v1/credentials` or connector revocation is expected to interrupt active in-flight tasks immediately vs on next tool round/check.

---

## 12. Documentation Accuracy Audit

| Document | Claim | Verified Reality |
|---|---|---|
| `README.md:3` | "Native support for four providers (Groq, OpenAI, Anthropic, and Google Gemini)" | Contradicts `README.md:22` & `config/providers.go`, which also register `local`, `ollama`, and `openrouter`. |
| `README.md:205` | Link text says Build & Deploy covers migrations `000001`–`000042` | `migrations/` contains **45** pairs (`000001`–`000045`); contradicts `README.md:23-24`. |
| `docs/build-and-deploy.md:21,25` | Claims latest migration is `42` and restore drill verifies `42:clean` | Stale; latest migration is `45`. |
| `scripts/backup-restore-drill.sh:16` | Defaults `EXPECTED_MIGRATION_VERSION:-42` | Stale; will fail on a fresh `000045` database unless overridden. |
| `architecture.md` (root) | Claims UI is "Vanilla CSS", tools/memory/tracing require future work, omits `config`/`secrets`/enterprise dirs | Heavily stale; UI uses Tailwind v4 + Radix + Recharts + React Flow; tools/memory/trace are shipped. |
| `docs/m04-benchmark-evidence.md` | Dated 2026-12-21 snapshot referencing v22 and `000001`–`000036` (34 tables) | Historical snapshot, not current `000045` schema. |
| `docs/overview.md:5` | Mentions only OpenAI, Anthropic, Gemini, Groq | Omits `local`, `ollama`, `openrouter`. |
| `FUTURE_FEAT.md:28` | Lists "model-driven tool discovery" under *Proposed extensions* | Dynamic MCP `tools/list` discovery (`POST /api/v1/mcp/servers/{id}/tools`) is already shipped (though not yet bound via UI). |
| `todo.md:8,76` | Says "Next migration is `000043`" and "No `git commit` or `git push` run" | Contradicts its own Handoff Notes and git HEAD `2013642` (commits `3ce21da`..`2013642` exist). |
| `learn/` (prior files) | Based on checkpoint `cf30ec2` (`000001`–`000036`), links to missing `progress.md` / `tasks.md` | Superseded by this `learn/phase1.md`. |
| `docs/agent-infrastructure.md` & `docs/mcp-servers.md` | Matches Slice 1–5 backend code/migrations `000043`–`000045` | Accurate on backend, except UI lacks `openrouter` and new env vars in `searchCatalog.ts`. |

---

## 13. Test Suites & Verified Behavior

- **Go Test Suite (`176` `*_test.go` files across `cmd/` and `internal/`):**
  - **Core/DAG/DSL/Agents/Events/Secrets:** `artifact_test.go`, `catalog_test.go`, `execution_options_test.go`, `policy_options_test.go`, `template_test.go`, `workflow_test.go`, `topo_test.go` (+ 2000-node benchmarks), `validator_test.go`, `dsl_test.go`, `grounding_test.go`, `hardening_test.go`, `memory_context_test.go`, `request_test.go`, `bus_test.go`, `vault_test.go`. *(Gaps: zero tests in `internal/plugin/` and `internal/httpclient/`; missing direct tests for `RetryPolicy.CalculateDelay`, `Task.ValidateOutput`, `RestoreFromCheckpoint`, `JSONParser`, `EventBus` unsubscribe/drop/shutdown, `EnrollToolSecret`, `observer/{analytics,audit,event_handler,metrics,logger}`.)*
  - **Store (`25` test files):** `architecture_test.go` (`EXPLAIN ANALYZE` index proof at 1,000 rows), `fencing_test.go` (stale `owner_epoch` rejection), `infra_postgres_test.go` (live PG17 tests for `000043`–`000045` and `45→42→45` rollback), `knowledge_benchmark_test.go`, `file_retention_test.go`, `postgres_test.go` (`000008`, `000037`–`000042`), plus domain parity tests.
  - **Executor (`54` test files):** Concurrency stress, durable queue, DST cron scheduler, action governance/reconciliation, `ModelPool`, budgets, planner/coordinator hardening, MCP transports (`TestHelperMCPStdioProcess`), all connectors, hybrid RAG + file limits, research, automation, business, audio/media/documents/video, remote workers.
  - **API (`53` test files):** `security_matrix{,_k,_kb,_u}_test.go` (exhaustive 401/403/RBAC/worker/trigger/app/cross-tenant isolation), `hardening_test.go` (OAuth revoke race, pinned app immunity), `sso*_test.go` (PKCE, nonce, RS256, insecure JWKS), `u01_test.go`, `ui_alignment_test.go`, `benchmark_m04_test.go` (end-to-end multi-tenant workload & failure matrix), `docs_test.go`, `architecture_test.go` (shutdown cancellation + 1,105-event overflow cursor recovery).
  - **Server (`4` test files):** `browser_smoke_test.go` (build tag `browser_smoke`), `deployment_drill_test.go` (`TEST_DEPLOYMENT_DRILL=1` + `TEST_DB_URL`), `enterprise_roundtrip_test.go` (`TEST_DB_URL`), `workspaces_test.go`.
- **Conditional Test Skips:**
  - `TEST_DB_URL` required for PG tests in `store/`, `cmd/server/`, and `executor/{coordinator_test,google_connectors_pg_test,text_usage_test}.go`.
  - `TEST_REQUIRE_MEDIA=1` (or binary presence) governs OCR/PDF/video tests in `internal/executor/documents_video_test.go`.
  - `TEST_DEPLOYMENT_DRILL=1` + `postgresql-client` required for `TestDeploymentCrashAndRestore`.
- **Frontend Tests:**
  - 4 Node unit suites (`ui/tests/{download-artifact,execution-events,permissions,workflow-graph}.test.mjs`) — **no `npm test` script** in `ui/package.json` (invoked directly via `node --test`).
  - 5 Playwright Chromium smoke scripts (`ui/smoke/{workflow,u01-operator,u03-app,providers,alignment-check}.mjs`) — only the first 3 have `package.json` scripts.
- **Note:** Tests were **not** re-executed during this read-only investigation. (`todo.md` records a prior passing live PG17 run, which is documented evidence rather than re-run here.)

---

## 14. Limitations, Security Findings & Technical Debt

### 14.1 High-Priority Security Findings
1. **`internal/executor/automation.go:130-143`:** `automation.invoke` resolves connector OAuth tokens **without** checking grant status (`revoked`/`expired`/`pending`), `GrantDelegatedUser` ownership, token expiry, or scopes.
2. **`internal/executor/research.go:38-51` (`isDisallowedPrivateIP`):** Validates only literal IPs and `"localhost"` — **no DNS resolution or dial-time IP check**. A hostname in `allowedHosts` resolving to `127.0.0.1`, RFC1918, or `169.254.169.254` bypasses this guard (shared by `research.go`, `automation.go`, `business.go`, `decision_backend.go`).
3. **Connector redirect policy:** All 5 Google connectors plus `slack.go`, `discord.go`, `whatsapp.go`, and `business.go` use `interopHTTPClient` (permits up to 3 redirects within `allowedHosts`) instead of `interopCredentialHTTPClient` (blocks redirects for credentialed requests).
4. **Delegated ownership bypass when `requestedBy == ""`:** All 11 connector `resolve*Token` helpers skip delegated user ownership check if `execCtx.requestedBy` is empty.
5. **`internal/executor/planner.go:73`:** `req.Goal` is interpolated into `LLMGoalPlanner`'s user prompt without `FenceUntrustedData`.
6. **`internal/executor/mcp_client.go:142-154`:** Stdio MCP inherits control-plane `PATH`/`HOME`/`TMPDIR`/`LANG` without scratch-dir isolation or process-group kill (weaker than `RunIsolatedCommand`).
7. **`internal/api/` missing global middleware:** No global HTTP rate limiter and no global security headers (`HSTS`, `X-Frame-Options`, CSP — only `ui/nginx.conf` sets them). `X-App-Token` is missing from CORS `Access-Control-Allow-Headers`.
8. **`internal/secrets/vault.go:294`:** `redactedError.Unwrap()` returns `*providers.ResponseError` verbatim; `SealConnectorGrant`/`ResolveConnectorGrant` do not enforce `bundle.ExpiresAt` or token whitespace checks.
9. **`internal/core/execution_options.go:437`:** `ImageInput.validate` accepts `FileHandle` without verifying `WorkspaceID`; `internal/agents/request.go:53-70` allows artifacts with empty `workspaceId` and falls back to untrusted `task.Input["workspace_id"]` if `executorWS == ""`.
10. **`internal/observer/logger.go` & `redact.go`:** `EventLogger` prints unredacted payloads via `fmt.Printf`; `RedactPayload` skips typed slices/maps (`[]string`, `map[string]string`), misses keys like `jwt`/`session_id`/`dsn`/`pem`/`otp`, and misses `AKIA...`, `Basic`, raw JWT, `ya29.`, and DB-URL password patterns.

### 14.2 Correctness, Reliability & Architecture Debt
1. **Non-OpenAI providers (`anthropic`, `gemini`, `groq`):** Declare `SupportsTools: true` without mapping tools in requests or responses.
2. **`internal/executor/mcp_client.go:804` & `interop.go:180`:** `WithMCPWriteApproval` is unwired in production; `mcp.call` (`serverId` path) passes `nil` annotations to `isMCPToolSideEffect`. `rpcSSE` (`mcp_client.go:477-498`) leaks `sseRespCh[id]` on HTTP/transport errors.
3. **`internal/executor/coordinator.go:257-262, 579-605, 752-753`:** `PlannerProvider` fallback calls `providers.Get` directly (bypassing `managedProviders`/`providerResolver`); `RequiresApproval` step has no resume path and can finalize parent run as `COMPLETED`.
4. **Go-side vector RAG (`000044`):** Linear scan over paged chunks (128/page) in Go rather than indexed DB-side `pgvector` ANN; `indexDerivedKnowledge` skips embeddings; embedding errors fail silently.
5. **Single-executor scaling ceiling:** No multi-executor coordination per PostgreSQL schema; in-memory approval wait channels (`e.approvals`) and 15s in-process scheduler tie execution to a single process per workspace.
6. **Hardcoded built-in dispatch (`executor.go:748-825`):** Most built-in workers bypass `WorkerRegistry` lookup and cannot be overridden.
7. **Unbounded/ephemeral observability:** `observer.MetricsCollector` grows unbounded in memory; `observer.AlertTracker` never expires `stuckRuns`/`budgetExhaustions`; `MetricsEventHandler` drops `int64`/`float64` token counts; `agents.AgentExecutor.Execute` logs via `fmt.Printf` and silently ignores `ToolDefinitions` / `json.Marshal` errors; `RetryPolicy.CalculateDelay` exponential loop lacks overflow clamping and jitter.
8. **Minor parity & contract bugs:** `Store` parity gaps (Section 6.2); `telemetry.go:57-67` omits images/tools from token estimate; `scripts/backup-restore-drill.sh:16` defaults to migration `42`; `docker-compose.yaml.example` omits new env vars; `ui/src/api/client.ts` omits `withCredentials`; `ui/src/types/models.ts` omits `openrouter`; `ui/package.json` omits `test`, `providers`, and `alignment-check` scripts.

---

## 15. Areas That Could Not Be Confidently Verified

1. **Live runtime behavior against external services:** No live LLM APIs (OpenAI, Anthropic, Gemini, Groq, OpenRouter, Ollama), live OAuth providers (Google Workspace, Slack, Discord, WhatsApp, OIDC IdP), live IMAP/SMTP servers, external HTTP classifiers, embedding endpoints, or external MCP servers were called during this read-only investigation.
2. **Native `pgvector` extension performance & compatibility:** Because `000044_pgvector_knowledge.up.sql` uses a best-effort extension block and `embedding real[]` with Go-side cosine similarity, actual behavior when `pgvector/pgvector:pg17` is installed (vs plain `postgres:17-alpine`) was not tested — and no SQL-level `vector` indexing is implemented in code.
3. **Test suite execution on current working tree:** No tests (`go test -race`, `make test-media`, `TestDeploymentCrashAndRestore`, `ui/tests`, Playwright `ui/smoke`) were executed because this phase is strictly read-only investigation. Prior pass results cited in `todo.md` and `docs/m04-benchmark-evidence.md` were not independently re-run.
4. **Media & OCR edge-case behavior in container:** `pdftotext`, `pdftoppm`, `tesseract`, `ffmpeg`, and `ffprobe` execution inside the production Alpine 3.23 image was verified by reading `Dockerfile` and `.github/workflows/ci.yml`, not by building/running the image.
5. **Production reverse-proxy & TLS configuration:** HSTS, TLS termination, `X-Forwarded-Proto`, rate limiting, and `client_max_body_size` alignment above 8 MiB depend on external deployment infrastructure not present in this repository (aside from `ui/nginx.conf`).
6. **Pre-existing local directories:** `.codex-local/`, `.superpowers/`, `promo-video/`, and prior `learn/` content (`01-core-architecture/`, `02-enterprise-platform/`) were intentionally excluded from deep architectural tracing as non-runtime/historical artifacts.
7. **Full line-by-line audit of all 176 Go test files:** Key security, fencing, migration, benchmark, and integration test files were inspected closely, while repetitive unit test bodies across individual connectors were summarized at file/assertion level.
8. **Static binary provenance:** Pre-built `server` and `orch` binaries in the repo root (Dec 23 01:32) were not verified to match commit `2013642`.
