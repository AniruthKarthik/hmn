# LLM Orchestrator Learning Guide

Start here to learn the repository from first principles through the full enterprise platform. All guides reflect branch `enterprise/todo-implementation` at checkpoint `cf30ec2` (PostgreSQL 17 migrations `000001`–`000036` verified).

> **Keep `learn/` local.** This directory is ignored by `.gitignore` and stays outside git commits.  
> **Where truth lives:** [progress.md](../progress.md) (verified checkpoint & commit history) · [todo.md](../todo.md) / [tasks.md](../tasks.md) (remaining production release tasks `R01`–`R25`) · [docs/architecture.md](../docs/architecture.md) (concise repo architecture).

---

## Choose Your Study Path

| Goal | Recommended path |
| --- | --- |
| **Quick orientation (30 min)** | [Core 01: Overview](01-core-architecture/01-repository-overview.md) → [Core 03: Architecture](01-core-architecture/03-system-architecture.md) → [Enterprise 01: Foundations](02-enterprise-platform/01-foundations-phase-f.md) |
| **Deep system mastery (full track)** | Read `01-core-architecture/` **01 → 10**, then `02-enterprise-platform/` **01 → 07** |
| **Interview & revision prep** | [Core 09: Visual Diagrams](01-core-architecture/09-visual-diagrams.md) → [Core 10: Revision & Interviews](01-core-architecture/10-revision-and-interviews.md) |
| **Understand a specific enterprise feature** | Jump straight into the matching guide in `02-enterprise-platform/` below |

```mermaid
flowchart LR
    Start["Start Here<br/>README.md"] --> Core["01-core-architecture<br/>(01 → 10: Core DAG Runtime)"]
    Core --> Ent["02-enterprise-platform<br/>(01 → 07: Enterprise Capabilities)"]
    Ent --> Rel["Release Backlog<br/>todo.md (R01–R25)"]
```

---

## Folder 1: `01-core-architecture/` — Core DAG Runtime (Progressive Track)

Ten numbered lessons explaining the core orchestration engine, algorithms, persistence guarantees, failure modes, diagrams, and interview prep. *(Note: Chapters 01–10 explain the core DAG/runtime architecture in depth; check Track 2 below for newer enterprise subsystems.)*

| # | Guide | Focus |
| --- | --- | --- |
| 01 | [Repository Overview](01-core-architecture/01-repository-overview.md) | Repo layout, entry points, security/API overview, and baseline-vs-enterprise pointer |
| 02 | [Foundational Concepts](01-core-architecture/02-foundational-concepts.md) | Why DAG orchestration exists, core domain ideas, and mental models |
| 03 | [System Architecture](01-core-architecture/03-system-architecture.md) | Component boundaries, trust perimeter, and server boot sequence |
| 04 | [Execution Flows](01-core-architecture/04-execution-flows.md) | End-to-end runtime traces: save, admit, execute, approve, stream, resume |
| 05 | [Algorithms & Mechanisms](01-core-architecture/05-algorithms-and-mechanisms.md) | 3-state DFS, Kahn topological sort, prompt budgeting, rational condition matching |
| 06 | [Data & Consistency](01-core-architecture/06-data-and-consistency.md) | Dual-plane persistence, FSMs, transactional locks, CTE token rollups |
| 07 | [Reliability & Failures](01-core-architecture/07-reliability-and-failures.md) | Retries, fallbacks, approvals, crash recovery, and failure analysis |
| 08 | [Trade-Offs & Critique](01-core-architecture/08-tradeoffs-and-critique.md) | Architectural choices, limitations, and redesign considerations |
| 09 | [Visual Diagrams](01-core-architecture/09-visual-diagrams.md) | Complete architecture, sequence, state, concurrency, and ER diagrams |
| 10 | [Revision & Interviews](01-core-architecture/10-revision-and-interviews.md) | 30-second / 5-minute / deep explanations and 12-area interview Q&A |

---

## Folder 2: `02-enterprise-platform/` — Enterprise Subsystems (Build Order)

Seven guides organized in dependency order (`F → O → G → K → B → U → M`) covering everything built on top of the core runtime.

| # | Guide | Phases | What you'll learn |
| --- | --- | --- | --- |
| 01 | [Foundations](02-enterprise-platform/01-foundations-phase-f.md) | `F01`–`F09` | Workspaces, RBAC/OIDC, vault grants, `owner_epoch` fencing, file handles, approvals/`action_effects`, budgets (`000035`), external workers, deployment |
| 02 | [Interoperability](02-enterprise-platform/02-interoperability-phase-o.md) | `O01`–`O06` | Versioned skills/agents, governed tools, bidirectional MCP/A2A, goal-driven coordination, model policy routing, typed decisions |
| 03 | [Connectors](02-enterprise-platform/03-connectors-phase-g.md) | `G01`–`G10` | OAuth consent/health/refresh fencing, Google Sheets/Drive/Gmail/Docs/Calendar, Slack, Discord, WhatsApp Business, IMAP/SMTP |
| 04 | [Triggers & Memory](02-enterprise-platform/04-triggers-memory-phase-k.md) | `K01`–`K05` | Domain memory (`callerAgent` binding), DST-safe schedules, verified event triggers, snapshot-isolated RAG knowledge, `<untrusted_data>` context fencing |
| 05 | [Business Sources](02-enterprise-platform/05-business-sources-phase-b.md) | `B01`–`B04` | Authorized extraction/research, CRM & combined reporting, social capability matrix, automation bridge & sandbox tasks |
| 06 | [Operator & Apps](02-enterprise-platform/06-operator-apps-phase-u.md) | `U01`–`U03` | Zero-YAML operator UI flows, versioned reusable templates (with rollback), standalone published apps pinned to immutable template snapshots |
| 07 | [Multimodal & Voice](02-enterprise-platform/07-multimodal-voice-phase-m.md) | `M01`–`M04` | Image generation/vision, STT/TTS + inline audio, consent-gated voice sessions (`000036`), docs/spreadsheets/OCR/video, M04 benchmark matrix |

---

## Key Operation Traces (Cheat Sheet)

- **Request → Workspace → Queued Run:** Requests route by public host to an isolated workspace runtime. Header keys or sessions resolve member roles, and admission commits a `QUEUED` snapshot before returning `202`. → [Foundations](02-enterprise-platform/01-foundations-phase-f.md)
- **Webhook → Trigger → Workflow:** Verifies source signature/token and delivery ID before admitting work on the server lifecycle. Atomic cursor/dedup coupling and explicit acting-member binding remain tracked in `R04`. → [Triggers & Memory](02-enterprise-platform/04-triggers-memory-phase-k.md)
- **Connector Write → Approval → Action Ledger:** Builds a redacted action descriptor from live parameters; Gmail sends require explicit approved content, and refresh/revoke serialize under `connOAuthMu` so revoked grants cannot resurrect. → [Foundations](02-enterprise-platform/01-foundations-phase-f.md) · [Connectors](02-enterprise-platform/03-connectors-phase-g.md)
- **Knowledge Search → Grounded Prompt:** Resolves the admitted actor's current membership and evaluates ACLs, connector status, and chunks in one atomic snapshot before rendering `<untrusted_data>` citations. → [Triggers & Memory](02-enterprise-platform/04-triggers-memory-phase-k.md)
- **Published App → Pinned Release → File Delivery:** App credentials isolate strictly from operator APIs, execute against the pinned `(template_id, template_version)` snapshot, filter outputs, and require run provenance for file downloads. → [Operator & Apps](02-enterprise-platform/06-operator-apps-phase-u.md)
- **Multimodal & Voice:** `image.generate`, `audio.transcribe`, `audio.synthesize`, `document.{extract,convert,ocr}`, and `video.process` consume/emit immutable F05 file handles; voice sessions gate transcripts and bounded goals behind consent and retention (`000036`). → [Multimodal & Voice](02-enterprise-platform/07-multimodal-voice-phase-m.md)

---

## Checkpoint History Summary

Baseline before enterprise expansion: `1a88a9f`. Key checkpoints through `cf30ec2` (full log in [progress.md](../progress.md)):

- `45d2adb` — Initial audit fixes across worker scope, knowledge principal, Gmail approval binding, action dispatch, connector creation, tool registration, webhook lifetime, and app file visibility.
- `c6cfd4b` / `d88b29e` / `047d506` / `098b299` — M01 OpenAI image generation, per-revision file expiry fix, larger raster bounds, and image budget metering with `RetainOnFailure` (`000035`).
- `9c28045` / `b14dacc` / `e868317` / `c213cde` — Durable running quotas, spend-cap pricing enforcement, O06 decision/reviewer metering, and workflow agent skill pinning.
- `d670e6f` / `cf63db5` / `fdc3683` / `c491aae` — M02a STT/TTS, M02b voice sessions (`000036`), M03 document/spreadsheet/OCR/video processors, and M04 multi-tenant benchmark matrix.
- `6b37a3b` / `1d290b9` / `43eebca` / `76cfb48` — `go vet` clean, K01/K04/K05/F03 hardening, G01/U03/O04/O06 fencing/shutdown/privacy fixes, U02 rollback, U03 pinned template execution, O02 error wrapping, and live PostgreSQL 17 v36 verification (`36:clean`, 34-table `pg_dump`/`pg_restore` drill).
