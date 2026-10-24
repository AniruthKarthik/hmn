---
name: codebase-reading-guide
description: >-
  Generates an interactive, phased codebase reading guide and text editor bridge
  for any repository. Use this skill whenever the user asks to understand a codebase,
  create a reading roadmap, provide a file reading order, or build an interactive
  browser guide that opens repository files in their default text editor.
---

# Codebase Reading Guide & Editor Bridge Skill

This skill guides the agent through analyzing any unfamiliar codebase, establishing a curated reading order across logical architecture phases, identifying security traps and bugs, and generating an interactive browser dashboard (`reading_guide.html`) backed by a lightweight Python bridge (`serve_guide.py`) that opens files in the user's default text editor with 1 click.

---

## When to Use This Skill

Activate this workflow when the user requests:
- "Explain the entire project" or "How does this repo work?"
- "What order should I read these files in?"
- "Create an interactive reading roadmap / HTML guide for this repository."
- "I want to click file links to open them in my local text editor / IDE."
- "Point out architecture gotchas, security bugs, and extension points."

---

## The 6-Step Execution Workflow

```
┌─────────────────────────┐
│ 1. Tech Stack & Entry   │ Identify language, package manager, CLI/server entrypoints
└───────────┬─────────────┘
            │
┌───────────▼─────────────┐
│ 2. Subsystem Mapping    │ Trace data models, database, routing, business logic, auth
└───────────┬─────────────┘
            │
┌───────────▼─────────────┐
│ 3. Phase Sequencing     │ Organize 30–60 critical files into 6–10 logical reading phases
└───────────┬─────────────┘
            │
┌───────────▼─────────────┐
│ 4. Security & Gotchas   │ Document traps, concurrency limits, auth bypasses per phase
└───────────┬─────────────┘
            │
┌───────────▼─────────────┐
│ 5. Generate UI & Bridge │ Produce reading_guide.html and serve_guide.py
└───────────┬─────────────┘
            │
┌───────────▼─────────────┐
│ 6. Launch & Validate    │ Run server daemon, test /api/ping and /api/open endpoints
└─────────────────────────┘
```

---

### Step 1: Reconnaissance & Entry Point Identification

1. **Examine the manifest**:
   - Go: `go.mod`, `main.go`, `cmd/`
   - Rust: `Cargo.toml`, `src/main.rs`, `src/lib.rs`
   - Node/TypeScript: `package.json`, `tsconfig.json`, `src/index.ts`
   - Python: `pyproject.toml`, `setup.py`, `app.py`, `manage.py`
2. **Find the binary entrypoint**:
   - Locate the function where the process begins (`func main()`, `fn main()`, `if __name__ == '__main__':`).
   - Track flag parsing, config loading, and environment variable initialization.

---

### Step 2: Architectural Subsystem Mapping

Map the project into distinct conceptual tiers:
1. **Core Abstractions & Interfaces**: The contracts everything else implements (e.g., `core.App`, `Repository`, `Engine`).
2. **Data Storage & State**: Database drivers, connection pools, schema definitions, and migration files.
3. **Domain Models & Validation**: Structs, entities, dynamic records, and business validation rules.
4. **Networking & Routing**: Radix trees, HTTP multiplexers, REST endpoints, and middleware stacks.
5. **Security, Auth & Permissions**: Tokens, hashing, session validation, and access control rules.
6. **Async & Realtime Subsystems**: SSE, WebSockets, Pub/Sub message brokers, background cron routines.
7. **Extension Points & Plugins**: Event hooks, script interpreters, custom drivers, and CLI commands.

---

### Step 3: Curating the Phased Reading Sequence

Group files into **6 to 10 progressive phases** (from foundational entrypoints to lower-level utilities). For every file in the sequence, specify:
- **Order Number**: e.g., `#01`, `#02`
- **Relative Path**: e.g., `core/db.go`
- **Importance Badge**: `Must Read`, `Core Architecture`, `Security Critical`, `Extensibility Hook`, `Database Engine`
- **Summary**: Concise explanation of the file's primary responsibility
- **Focus Checklist**: 2 to 3 specific functions, structs, or algorithms to inspect

#### Recommended Universal Phase Layout
- **Phase 1: Entry Point & CLI Lifecycle** (Boots, configs, signals, shutdown)
- **Phase 2: Core Abstractions & Base Architecture** (Primary interfaces, registries)
- **Phase 3: Database Engine, Pools & Concurrency** (Connections, transactions, locks)
- **Phase 4: Schema, Models & Data Layer** (Entities, fields, validations, persistence)
- **Phase 5: Search, Query & Rule Engines** (Parsers, AST, security filters, sanitizers)
- **Phase 6: Auth, Tokens & Access Control** (Hashing, JWTs, sessions, permissions)
- **Phase 7: Network Routing & API Endpoints** (Routers, middlewares, CRUD handlers)
- **Phase 8: Realtime, Streams & Event Brokers** (SSE, WebSockets, broadcast authorization)
- **Phase 9: Extensibility, Plugins & Migrations** (Hooks, user scripts, schema migrations)
- **Phase 10: Tooling, Utilities & Security Primitives** (Crypto, cron, mailers, filesystems)

---

### Step 4: Security & Gotcha Auditing

As you analyze the files for each phase, identify repository-specific traps:
- **Authorization Bypasses**: Do internal methods bypass HTTP collection/route rules?
- **Lock Contention**: Does single-threaded persistence (e.g., SQLite WAL) deadlock if network calls occur inside transactions?
- **Input Sanitization**: How are raw queries constructed? Where could SQL or command injection occur?
- **State Revocation**: How are sessions or tokens invalidated when passwords change?
- **Reverse Proxy Headers**: Does client IP extraction trust spoofable headers (`X-Forwarded-For`)?

---

### Step 5: Generating the Deliverables

Create two coordinated files in the target repository root:

#### 1. `serve_guide.py` (Local HTTP Bridge & Editor Launcher)
A standalone Python 3 script with zero external dependencies:
- Binds to `127.0.0.1:8099` (or next free port).
- Serves `reading_guide.html` at `http://127.0.0.1:8099/`.
- Endpoint `GET /api/ping`: returns `{"status": "ok", "repo_root": "..."}` with CORS headers.
- Endpoint `GET /api/open?file=<rel_path>`:
  - Validates that the path does not traverse outside the repository root.
  - Launches `xdg-open <filepath>` (on Linux/FreeBSD) or `open` (macOS) or `os.startfile` (Windows).
  - Falls back to `$EDITOR` or common CLI editors (`code`, `cursor`, `nvim`, `gedit`, `nano`).
  - Returns `{"success": true, "file": "...", "method": "xdg-open"}` with CORS headers.

#### 2. `reading_guide.html` (Interactive Browser UI)
A self-contained HTML page adhering to modern dark-mode aesthetic standards:
- **Typography**: Inter + JetBrains Mono via Google Fonts.
- **Palette**: Deep slate background (`#090d16`), card containers (`#111827`), cyan accents (`#38bdf8`), emerald success (`#10b981`).
- **Live Status Indicator**: Polls `/api/ping` every 4 seconds to confirm the editor bridge is active.
- **Instant Search / Filter**: Live filtering by filename, keyword, concept, or badge.
- **Persistent Progress Bar**: Checkboxes saving completion state to `localStorage`.
- **Action Buttons for Every File**:
  - `Open in Editor`: Dispatches AJAX call to `/api/open?file=...` to launch the local editor.
  - `file://` Direct Link: Clickable standard anchor link for browser code viewing.
  - `Copy Path`: One-click copy of absolute file path to system clipboard.
  - `Mark as Read`: Checkbox updating progress counter and visually dimming completed cards.

---

### Step 6: Launch & Validation

1. **Launch the bridge server as a background daemon**:
   ```bash
   run_command(CommandLine="python3 serve_guide.py", IsDaemon=true)
   ```
2. **Verify connectivity**:
   ```bash
   curl -s http://127.0.0.1:8099/api/ping
   ```
3. **Test file open bridge**:
   ```bash
   curl -s "http://127.0.0.1:8099/api/open?file=RELATIVE_FILE_PATH"
   ```
4. **Inform the user** with direct clickable links to:
   - `http://127.0.0.1:8099/`
   - `file:///ABSOLUTE_PATH/reading_guide.html`

---

## Template Resources

Refer to the included resource templates when generating files:
- [HTML UI Template](./resources/reading_guide_template.html)
- [Python Server Template](./resources/serve_guide_template.py)
