# QRTunnel — Phase 1 Architectural Investigation (`learn/phase1.md`)

> **Investigation Scope & Provenance**
> - **Repository:** `/home/leomarshall/qrtunnel` (`qrtunnel` v`3.9.0`, commit `b4ccc63` on `master`)
> - **Method:** Direct inspection of source modules, static UI assets, build/CI configuration, tracked documentation, benchmarks, and test definitions. Claims in README, DESIGN, PERFORMANCE, SECURITY, CHANGELOG, SETUP_GUIDE, CONTRIBUTING, and ISSUES were cross-checked against actual code.
> - **Working Tree State Observed:** `deleted: docs/assets/tui-file-selection.png`; untracked generated documentation directories `docs/v1/` (214 files) and `docs/v2/` (93 files). No source code or existing docs were modified during this investigation.
> - **Audience:** Durable architectural context for subsequent learning phases (including fresh AI conversations with no prior transcript).

---

## 1. Executive Summary

**QRTunnel** is a cross-platform, ad-hoc file sharing CLI/TUI/Web utility written in Python (`>=3.8`) using Python's standard library HTTP server (`http.server.HTTPServer` + `ThreadingMixIn`), a custom Bauhaus-styled web UI (no frontend framework or build step), and optional public reverse tunnels (`cloudflared`, OpenSSH, and `ngrok`).

Architecturally, v`3.9.0` enforces a **dual-listener isolation model** centered around a per-session state coordinator (`SenderSync`):
1. **Host Dashboard (Admin) Listener:** Bound strictly to `127.0.0.1:0` with `admin=True`, authenticated via an HttpOnly `SameSite=Strict` cookie (`qrtunnel_admin`) and `Origin` checks on `POST` mutations.
2. **Recipient Listener:** Bound to `0.0.0.0:<port>` (default `6969` via CLI), serving either downloads (individual files with HTTP Range + Linux `os.sendfile`, or stored-mode streaming ZIP archives) or multipart uploads, gated by an in-memory CSPRNG 4-digit PIN (`RecipientAuth`) and HttpOnly `SameSite=Lax` session cookies (`qrtunnel_recipient`).

The codebase is compact and modular: **24 Python files** under `src/qrtunnel/` (15 core modules + 9 UI modules), **4 static dashboard assets** under `src/qrtunnel/ui/assets/`, **25 test files** (180 top-level `def test_` functions), and **2 benchmark scripts**.

---

## 2. Project Inventory

### 2.1 Entry Points & Top-Level Files

| Path | Role | Notes |
| :--- | :--- | :--- |
| `pyproject.toml` | Canonical packaging, dependency, Ruff, and pytest config | Hatchling backend; version `3.9.0`; script `qrtunnel = "qrtunnel.app:main"` |
| `qrtunnel.py` | Root compatibility shim (20 lines) | Re-exports `src.qrtunnel` public API; `main()` delegates to `src.qrtunnel.app:main` |
| `src/qrtunnel/__main__.py` | `python -m qrtunnel` entry point (6 lines) | Calls `.app.main()` |
| `src/qrtunnel/__init__.py` | Public API surface (60 lines) | Eagerly imports core helpers; lazily loads heavy/optional symbols via `__getattr__` |
| `requirements.txt` | Dev-install shim (2 lines) | Contains only `.[dev]` |
| `uv.lock` | Locked dependency graph (gitignored) | Present locally |
| `.github/workflows/ci.yml` | GitHub Actions CI pipeline (94 lines) | Lint, cross-OS/Python test matrix, wheel/sdist smoke, Playwright browser smoke |
| `dist/` | Built artifacts (gitignored) | `qrtunnel-3.9.0-py3-none-any.whl`, `qrtunnel-3.9.0.tar.gz` |

### 2.2 Source Modules (`src/qrtunnel/`)

| Module | Lines | Primary Responsibility |
| :--- | ---: | :--- |
| `app.py` | 590 | CLI argument parsing, path/destination validation, `managed_session`, `launch_server`, `wait_for_session`, `main` |
| `auth.py` | 72 | `RecipientAuth`: in-memory 4-digit PIN auth, rate limiting, session token lifecycle |
| `browser.py` | 69 | Cross-platform browser launcher (`open_browser`, `BrowserLaunch`) with headless Linux guard |
| `config.py` | 14 | `Config` constants (`LOCAL_PORT`, `CONFIG_DIR`, size/count/timeout limits) |
| `constants.py` | 41 | `__version__` loader (from `pyproject.toml` or `importlib.metadata`), ANSI color codes, panel width `W=64` |
| `downloads.py` | 126 | `file_identity`, `open_regular_file`, `parse_byte_range`, `write_file_span` (`sendfile` + fallback), `ActiveTransferTracker` |
| `history.py` | 136 | `HistoryStore`: versioned SQLite persistence (`history.sqlite3`), legacy `history.json` migration, retention & pagination |
| `hotspot.py` | 65 | `HotspotHelper`: interactive Wi-Fi hotspot config & `WIFI:` QR payload formatter |
| `keyboard.py` | 140 | Cross-platform single-key non-blocking input (`_read_key_unix`, `_read_key_win`, `stdin_is_terminal`) |
| `qr.py` | 81 | Terminal ASCII QR printer (`generate_qr_code`) and inline SVG QR generator (`generate_qr_svg`) |
| `server.py` | 1,431 | `ThreadingHTTPServer`, `FileTransferHandler`, routing, listener lifecycle, download/upload/SSE/admin API handlers |
| `settings.py` | 93 | `LocalSettings` & `HotspotSettings`: file-locked atomic private JSON storage (`~/.qrtunnel/config.json`) |
| `streams.py` | 36 | `RequestBodyError`, `body_length`, `read_body` (strict `Content-Length` framing) |
| `sync.py` | 607 | `SenderSync`, `TransferConfig`, `EventQueue`, PID/subpath checks, staging lease/retirement & GC, watchdog |
| `tui.py` | 553 | Interactive arrow-key terminal picker (`run_tui`, `UnixRawMode`, 5 screens) |
| `tunnels.py` | 596 | `TunnelManager`, `SSHTunnel`, `CloudflareTunnel`, `NgrokTunnel`, `NgrokAuth`, `ProcessAttempt`, install hints |
| `uploads.py` | 177 | `MultiFileTarget`, `multipart_boundary`, `normalize_filename`, `publish_files`, `receive_and_publish` |
| `utils.py` | 378 | Size/progress formatters, cached single-flight `sha256_file`, port checks, OS interface IP/prefix discovery, LAN/network helpers |
| `zip_stream.py` | 296 | `StreamingZipEntry`, `ZipManifest`, `collect_zip_entries`, `prepare_zip_manifest`, `stream_zip_archive` |

### 2.3 Presentation Layer (`src/qrtunnel/ui/`)

| File | Lines | Role |
| :--- | ---: | :--- |
| `ui/__init__.py` | 17 | Exports 6 `render_*` functions |
| `ui/assets.py` | 9 | `lru_cache`-backed static asset loader for `ui/assets/` |
| `ui/theme.py` | 134 | `BAUHAUS_CSS` design tokens + `ICONS` inline SVG dictionary (including embedded GitHub QR emblem) |
| `ui/dashboard.py` | 53 | Placeholder substitution renderer (`@@TOKEN@@`, `__INITIAL_STATE__`, `__DEFAULT_TAB__`, `__PORT_VAL__`) |
| `ui/download.py` | 374 | Recipient download page (individual links, checkboxes, selective `.zip` download trigger) |
| `ui/upload.py` | 443 | Recipient upload page (drag/drop, XHR `POST /upload` with client `onprogress` bar, retry handling) |
| `ui/login.py` | 167 | Recipient 4-digit PIN entry page (`POST /login`) |
| `ui/success.py` | 192 | Upload receipt confirmation page |
| `ui/session.py` | 83 | `render_receiver_session_script()` — SSE `close` watcher + `/api/session/status` 3 s polling overlay |
| `ui/assets/dashboard.html` | 383 | 3-tab host dashboard HTML (`Send Files`, `Receive Files`, `History`) |
| `ui/assets/dashboard.css` | 1,065 | Bauhaus layout, `@media (max-width: 820px)` responsive rules |
| `ui/assets/dashboard.js` | 717 | Client state machine, tab ARIA keyboard nav, XHR share dispatch, Receive mode switcher, SSE consumer, History pagination |
| `ui/assets/common.js` | 17 | Shared `formatBytes()` and `requestJson()` helpers |

### 2.4 Documentation, Benchmarks & Tests

- **Tracked Docs:** `README.md`, `DESIGN.md`, `PERFORMANCE.md`, `SECURITY.md`, `CHANGELOG.md`, `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, `ISSUES.md`, `LICENSE`, `docs/SETUP_GUIDE.md`.
- **Untracked Docs:** `docs/v1/` (214 files), `docs/v2/` (93 files) — generated architecture diagram/story HTML/JSON/WebM bundles; excluded as authoritative sources.
- **Benchmarks (`benchmarks/`):**
  - `run_benchmarks.py` (329 lines): End-to-end HTTP loopback benchmarks (10/100/500 MB downloads, 100 MB dir ZIP, 10/100 MB uploads, 4x100 MB concurrent downloads, file-count overhead for 1/100/1000/10000 ZIP entries). Supports `--quick`.
  - `zip_benchmark.py` (107 lines): Subprocess-isolated comparison of legacy `io.BytesIO` + `zipfile.ZipFile(ZIP_STORED)` vs `zip_stream` on memory delta and TTFB.
- **Tests (`tests/`):** 25 files, 3,795 lines, 180 top-level `def test_` functions (see Section 8).

---

## 3. Technology Stack & Dependencies

| Layer | Technology | Version / Constraint |
| :--- | :--- | :--- |
| Language & Runtime | Python | `>=3.8` (CI matrix: `3.8`, `3.12`, `3.14` across Linux/macOS/Windows) |
| Build Backend | Hatchling | `hatchling>=1.27,<2` |
| HTTP Server | Stdlib `http.server.HTTPServer` + `socketserver.ThreadingMixIn` | HTTP/1.1, `wbufsize=65536`, `TCP_NODELAY` |
| Multipart Streaming Parser | `streaming-form-data` | `>=1.15.0` (used with `strict=True`) |
| QR Generation | `qrcode` | `>=7.0` (ASCII terminal + custom SVG matrix renderer) |
| Ngrok Integration | `pyngrok` | `>=7.1.0` (wraps local `ngrok` binary) |
| Local Persistence | Stdlib `sqlite3` (history) + `json` with `fcntl`/`msvcrt` locks (settings) | Zero external DB |
| External Tunnel CLIs (optional) | `ssh` (OpenSSH), `cloudflared`, `ngrok` | Managed via `subprocess.Popen` or `pyngrok` |
| Frontend | Vanilla HTML/CSS/JS, Server-Sent Events (`EventSource`), `XMLHttpRequest`, `fetch` | Zero external fonts, icons, or JS/CSS frameworks |
| Dev & QA Tooling | `ruff>=0.4.0` (target `py38`, line-len `100`, rules `E,W,F,I,B,UP`, ignore `E501`), `pytest>=8.0.0`, `playwright>=1.50` (Python `>=3.10`, optional `browser` extra), `uv`, `twine` | Configured in `pyproject.toml` & `ci.yml` |

---

## 4. Architectural Components & Dependency Graph

```mermaid
flowchart TD
    Entry["Entry Points: qrtunnel CLI / python -m qrtunnel / qrtunnel.py"] --> App["app.py (CLI & Lifecycle)"]
    App --> TUI["tui.py (Interactive Picker)"]
    App --> Keyboard["keyboard.py"]
    App --> Browser["browser.py"]
    App --> Hotspot["hotspot.py"]
    App --> QR["qr.py"]
    App --> Sync["sync.py (SenderSync Context)"]
    App --> Server["server.py (ThreadingHTTPServer & FileTransferHandler)"]
    App --> Tunnels["tunnels.py (TunnelManager & Providers)"]

    Server --> Sync
    Server --> Downloads["downloads.py"]
    Server --> Uploads["uploads.py"]
    Server --> Streams["streams.py"]
    Server --> ZipStream["zip_stream.py"]
    Server --> UI["ui/* (Bauhaus Renderers & Assets)"]
    Server --> Tunnels
    Server --> QR
    Server --> Utils["utils.py"]

    Sync --> Auth["auth.py (RecipientAuth)"]
    Sync --> History["history.py (HistoryStore / SQLite)"]
    Sync --> Downloads
    Sync --> Config["config.py"]

    Tunnels --> Settings["settings.py (LocalSettings)"]
    Hotspot --> Settings
    Settings --> Config
    History --> Config
    Uploads --> Streams
    ZipStream --> Downloads
    Utils --> Downloads
```

### 4.1 Key Subsystem Boundaries
- **Orchestration (`app.py`):** Owns CLI parsing, upfront path validation (`validate_send_paths`, `validate_receive_destination`), `SIGTERM` handling (`managed_session`), listener startup (`start_listener`, `start_host_listener`), and terminal idle wait (`wait_for_session`).
- **Session Context (`sync.py`):** `SenderSync` isolates all mutable runtime state per session (`transfer: TransferConfig`, `recipient_auth: RecipientAuth`, `range_tracker: ActiveTransferTracker`, `history: HistoryStore`, `servers`, `tunnel_manager`, `staged_dirs`, `_stage_readers`, `_retired_stages`, `_subscribers`, `revision`, `event_version`). A module-level singleton `sender_sync` with `atexit.register(sender_sync.shutdown_all_servers)` remains for legacy/embedded callers.
- **HTTP Transport & Routing (`server.py`):** One `FileTransferHandler` class serves **both** admin and recipient listeners, branching on `self.admin_origin` inside `do_GET` / `do_POST` (plus `do_OPTIONS -> 405`).
- **Transfer Engines:**
  - `downloads.py`: Byte-range parsing, regular-file descriptor opening, `os.sendfile`/fallback transfer loop, multi-range completion tracker.
  - `zip_stream.py`: Single-manifest stored ZIP writer with Zip64 and file-identity checks.
  - `streams.py` + `uploads.py`: Strict `Content-Length` framing + private streaming multipart ingest + atomic publication with rollback.
- **Connectivity (`tunnels.py` + `utils.py` + `hotspot.py`):** OS interface IP/prefix enumeration, UDP probe fallback, provider subprocess management (`ProcessAttempt`), fallback chains, and optional Wi-Fi hotspot QR setup.
- **Presentation (`ui/` + `qr.py`):** Server-rendered HTML pages sharing `BAUHAUS_CSS` and `ICONS`. Dashboard assets live as standalone files under `ui/assets/` and are embedded into the HTML response via `render_dashboard()`.

---

## 5. Configuration, Environment Variables & Local Storage

### 5.1 Static Defaults (`src/qrtunnel/config.py`)

| Setting | Value | Where Used |
| :--- | :--- | :--- |
| `Config.LOCAL_PORT` | `8000` | Legacy fallback in `FileTransferHandler.recipient_port` when `bound_session is None` (CLI & `SenderSync` default to `6969`) |
| `Config.OTP` | `None` | Legacy fallback in `generate_qr_code` and `FileTransferHandler.recipient_pin` |
| `Config.CONFIG_DIR` | `Path.home() / ".qrtunnel"` | Default root for settings, SQLite history, SSH key, and staging dirs |
| `Config.CONFIG_FILE` | `CONFIG_DIR / "config.json"` | `LocalSettings` target in `HotspotHelper` and `NgrokAuth` |
| `Config.MAX_CONTROL_BYTES` | `4096` | Max body size for `/login`, `/api/sender/port`, `/api/receiver/mode` |
| `Config.MAX_UPLOAD_BYTES` | `64 * 1024**3` (64 GiB) | Max `Content-Length` for `/upload` and `/api/sender/share` |
| `Config.MAX_UPLOAD_FILES` | `4096` | Max uploaded file parts per multipart request |
| `Config.SOCKET_TIMEOUT` | `30` (seconds) | Accepted client socket timeout in `ThreadingHTTPServer.get_request()` |

### 5.2 Environment Variables

| Variable | Effect | Location |
| :--- | :--- | :--- |
| `NGROK_AUTHTOKEN` | Overrides stored `ngrok_authtoken` in `config.json` | `tunnels.py:113` |
| `DISPLAY`, `WAYLAND_DISPLAY` | On Linux, `open_browser()` returns `BrowserLaunch(False)` if neither is set | `browser.py:20` |
| `QRTUNNEL_BROWSER_TESTS` | Must equal `"1"` to enable Playwright Chromium smoke test | `tests/test_browser_smoke.py:13` |

### 5.3 On-Disk Paths (`~/.qrtunnel/`)

| Path | Format & Permissions | Purpose |
| :--- | :--- | :--- |
| `~/.qrtunnel/config.json` | JSON (`0o700` parent dir, atomic temp replacement) | Stores `ngrok_authtoken` and `hotspot` (`{ssid, password, security}`) |
| `~/.qrtunnel/config.lock` | Lock file (`0o600`) | Cross-process advisory lock (`fcntl.flock` / `msvcrt.locking`) |
| `~/.qrtunnel/history.sqlite3` | SQLite 3 (`0o600`, `PRAGMA user_version = 1`) | Bounded transfer audit log (max `1000` rows) |
| `~/.qrtunnel/history.json` | Legacy JSON | Read once during SQLite migration; not deleted or updated afterward |
| `~/.qrtunnel/staged/<rand>/` | `tempfile.mkdtemp` (`0o700`), contains `.owner_pid` and `files/` | Temporary staging for Web UI Send mode. Note: parent `staged/` uses `mkdir(parents=True, exist_ok=True)` without explicit `0o700` |
| `~/.qrtunnel/id_ed25519` | Unencrypted Ed25519 key | Auto-generated by `get_ssh_key_args()` if no `~/.ssh/id_{ed25519,rsa,ecdsa,dsa}` exists. Parent `~/.qrtunnel` created without explicit `0o700` |
| `<receive_dir>/.qrtunnel-upload-<rand>/` | `tempfile.TemporaryDirectory` inside destination | Private staging for incoming multipart uploads so atomic hardlink/rename stays on the same filesystem |

---

## 6. Database Schema & Migrations (`src/qrtunnel/history.py`)

`HistoryStore` manages `~/.qrtunnel/history.sqlite3` with `sqlite3.connect(..., timeout=3)`:

```sql
CREATE TABLE transfers (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    timestamp TEXT NOT NULL,
    direction TEXT NOT NULL,
    filename TEXT NOT NULL,
    size INTEGER NOT NULL,
    client_ip TEXT NOT NULL,
    sha256 TEXT
);
PRAGMA user_version = 1;
```

- **Migration Logic (`history.py:38-58`):** When `PRAGMA user_version == 0`, acquires `BEGIN IMMEDIATE`, re-checks `user_version` (idempotent under concurrent processes), creates `transfers`, reads up to the last `retention` (`1000`) valid dict entries from `history.json` (coercing invalid/out-of-range sizes to `0`, ignoring corrupt/missing files), bulk-inserts them, and sets `user_version = 1`.
- **Retention:** Every `record()` inserts a UTC ISO-8601 row and deletes older rows beyond `self.retention` (`1000`) in the same transaction (`history.py:92-99`).
- **Pagination:** `page(limit=50, before=None)` clamps `limit` to `[1, retention]`, selects `limit + 1` rows ordered by `id DESC` (filtered by `id < before`), returns rows in ascending chronological order alongside `next_before` cursor (`rows[limit - 1]["id"]` if more exist, else `None`).
- **Lazy creation:** `page()` returns `([], None)` without creating the SQLite file if neither `history.sqlite3` nor `history.json` exists.

---

## 7. APIs, Routing & External Integrations

### 7.1 Admin / Host Dashboard Listener (`127.0.0.1:0`, `admin=True`)

Access guard (`server.py:513-538`, `578-599`):
- Every request must come from socket peer `127.0.0.1` AND have `Host` matching `urlparse(admin_origin).netloc`.
- `GET /api/*` requires valid `qrtunnel_admin` cookie (`hmac.compare_digest`).
- `POST /api/*` requires valid `qrtunnel_admin` cookie **AND** `Origin == admin_origin`.
- Loading any HTML dashboard route sets `Set-Cookie: qrtunnel_admin=<token>; Path=/api; HttpOnly; SameSite=Strict`.

| Method & Path | Channel | Handler | Behavior |
| :--- | :--- | :--- | :--- |
| `GET /`, `/index.html`, `/sender`, `/sender/`, `/sender.html` | — | `send_unified_web_ui` | Renders dashboard (`default_tab="receive"` on `/` if `upload_mode` else `"send"`) |
| `GET /receive`, `/receive/`, `/receive.html` | — | `send_unified_web_ui` | Renders dashboard with `default_tab="receive"` |
| `GET /api/sender/state` | — | `handle_sender_state` | Returns JSON snapshot of `SenderSync.get_state()` (`Cache-Control: no-store`) |
| `GET /api/sender/events` | `events` (max 8) | `handle_sender_events` | SSE stream: initial `state`, live `state`/`progress`/`received`/`close` events, 1 s `: keepalive` |
| `GET /api/history?limit=50&before=<id>` | — | `handle_history` | Returns `{history: [...], next_before: <id|null>}`; `limit` clamped to `1..100` |
| `POST /api/sender/share?mode=...&port=...` | `file` (max 16) | `handle_sender_share` | Parses multipart upload into `~/.qrtunnel/staged/<tmp>/files/`, caches SHA-256, commits connection atomically (guarded by `revision`), returns updated state |
| `POST /api/sender/port` | — | `handle_sender_port` | Accepts JSON or form-encoded `port`; rebinds recipient listener & tunnel while preserving active mode/files (`keep_mode=True`) |
| `POST /api/receiver/mode` | — | `handle_receiver_mode` | Accepts query params and/or JSON body `{mode, port}`; switches to Receive mode (`send=False`), rebinds listener/tunnel as needed |
| `POST /api/sender/heartbeat` | — | `handle_sender_heartbeat` | Sets `browser_connected=True`, refreshes `last_heartbeat_time`, returns `204` |
| `POST /api/sender/stop` / `/api/sender/close` | — | `handle_sender_close` | Replies `204`, then triggers `session.close_from_browser()` |
| `POST /api/history/clear` | — | `handle_history_clear` | Deletes all rows from `transfers`, returns `{"success": true}` |

### 7.2 Recipient Listener (`0.0.0.0:<port>`)

| Method & Path | Auth | Channel | Handler | Behavior |
| :--- | :--- | :--- | :--- | :--- |
| `GET /ping` | Public | — | `send_ping_gif` | Returns 1x1 transparent GIF with `Access-Control-Allow-Origin: *` and `Access-Control-Allow-Private-Network: true` (remnant of Smart Mode) |
| `GET /api/session/status` | Public | — | `handle_session_status` | Returns `{"closed": bool}` (used by client polling fallback) |
| `GET /api/receiver/events` | Cookie | `events` (max 8) | `handle_receiver_events` | SSE stream: initial `status`, `progress` events (re-checks auth), `close`, 1 s `: keepalive` |
| `POST /login` | Public | — | `handle_login` | Validates 4-digit PIN via `RecipientAuth.login(peer, password)`; sets `qrtunnel_recipient` cookie and `303 -> /` |
| `GET /`, `/index.html` | Cookie (else login HTML) | — | `send_download_page` or `send_upload_page` | Serves download manifest (Send mode) or upload portal (Receive mode) |
| `GET /download/all.zip` | Cookie | `file` (max 16) | `serve_zip_archive` | Streams all shared paths as `qrtunnel-files.zip` |
| `GET /download/selected.zip?files=0,2` | Cookie | `file` (max 16) | `serve_selected_zip` | Streams indexed subset as `qrtunnel-selected.zip` |
| `GET /download/<idx>/<name>` or `/download/<name>` | Cookie | `file` (max 16) | `serve_single_file` | Serves single file (with `Range`/`If-Range`/`ETag`/`sendfile`) or directory as `<dir>.zip` |
| `POST /upload` | Cookie + `upload_mode` | `file` (max 16) | `handle_upload` | Streams multipart files privately, publishes atomically, records history + checksum cache, returns HTML receipt (`Connection: close`) |

### 7.3 External Tunnel Integrations (`src/qrtunnel/tunnels.py`)

| Provider | Binary / Library | Command / Invocation | Ready Criteria & Timeout | Fallback Sequence |
| :--- | :--- | :--- | :--- | :--- |
| **LAN** | None | `http://<lan_ip>:<port>` | `lan_ip` discovered | Fails if no LAN IP |
| **Cloudflare** | `cloudflared` (PATH, `~/.local/bin`, `~/.qrtunnel/bin`) | `cloudflared tunnel --no-autoupdate --url http://127.0.0.1:<port>` | `trycloudflare.com` URL **and** edge registration log line (`20s`) | `Cloudflare -> SSH -> LAN` |
| **SSH** | `ssh` (OpenSSH) | `BatchMode=yes`, `StrictHostKeyChecking=yes`, `ExitOnForwardFailure=yes`, `ServerAliveInterval=30`, `ConnectTimeout=10`, `-T`, optional `-i ~/.qrtunnel/id_ed25519` | URL matching `lhr.life` / `localhost.run` / `pinggy` (`12s` per provider) | `localhost.run -> pinggy.io:443 -> Cloudflare -> LAN` |
| **Ngrok** | `pyngrok` + `ngrok` binary | `ngrok.connect(port, pyngrok_config=..., bind_tls=True)` with `startup_timeout=8`, `request_timeout=5`; ref-counted `_ngrok_agents` | Active `https://` `public_url` | `Ngrok -> LAN` |

- `ensure_cloudflared()` does **not** download binaries; it only locates an existing binary and prints install instructions.
- `TunnelCancellation` wraps both a per-manager `local` event and the session's `shutdown_event`.
- `ProcessAttempt` owns one child process and a daemon reader thread (Unix uses `select` + `os.read` with 8,192-byte tail truncation for partial lines; Windows iterates stream lines), strips ANSI codes, and on `close()` sends `terminate()` (`2s` wait), then `kill()` (`2s` wait), and joins the reader thread (`1s`).

---

## 8. Implementation Status Matrix (Verified Against Code)

### 8.1 Fully Implemented

| Feature | Key Evidence |
| :--- | :--- |
| Default Bauhaus Web UI (`qrtunnel`) | `app.py:472-492`, `ui/dashboard.py`, `ui/assets/*` |
| Interactive TUI (`qrtunnel tui`) with dir browsing, `/` search, multi-select, mode/port/confirm | `tui.py:309-553`, `app.py:501-523` |
| CLI `send`, `receive`, `history`, `clean`/`cleanup`, `setup ngrok\|hotspot` | `app.py:436-586` |
| Shared flags on either side of subcommand, `-PORT` shorthand, `--` delimiter | `app.py:268-399` |
| Dual-listener isolation (loopback admin vs recipient listener) | `server.py:72-95`, `513-599`, `app.py:86-95` |
| 4-digit CSPRNG PIN auth with cookie sessions, rate limiting, constant-time compare | `auth.py`, `server.py:329-374`, `app.py:101,475` |
| Single-file downloads with `Range`/`If-Range`/`ETag`, Linux `os.sendfile` + fallback | `downloads.py`, `server.py:1303-1431` |
| Multi-range completion tracking (`ActiveTransferTracker`) | `downloads.py:93-126`, `server.py:1395-1404` |
| Streaming stored ZIP engine (`zip_stream.py`) with Zip64, empty dirs, symlink skip, collision dedup, source-change abort | `zip_stream.py:1-296`, `server.py:1233-1273` |
| Multipart upload streaming, on-the-fly SHA-256, strict framing, reserved-name checks, atomic link/rename, rollback | `streams.py`, `uploads.py`, `server.py:626-678` |
| Cached, single-flight `sha256_file` | `utils.py:57-121` |
| Transactional SQLite history with `history.json` one-time migration, pagination, retention | `history.py:1-136` |
| Locked atomic local JSON settings (`ngrok_authtoken`, `hotspot`) | `settings.py:1-93` |
| Automated staging dir leasing, deferred retirement, shutdown cleanup, startup GC, `qrtunnel clean` | `sync.py:92-127`, `273-355`, `server.py:1148-1174` |
| Public tunnel providers (Cloudflare, SSH `localhost.run`/`pinggy.io`, Ngrok) with fallback chains | `tunnels.py:1-596` |
| Transactional port/mode rebinding with rollback & draining listener retirement | `server.py:878-988`, `sync.py:249-271` |
| Host dashboard live SSE telemetry (`send` stats/speed/ETA/pct, `receive` label/pct/bar) | `sync.py:424-478`, `dashboard.js:583-649` |
| Cross-platform hotspot QR prompt when LAN is absent in non-LAN CLI mode | `app.py:138-167`, `hotspot.py` |

### 8.2 Partially Implemented / Dormant / Divergent

| Feature | Actual State | Details |
| :--- | :--- | :--- |
| **Smart Mode (LAN vs WAN auto-routing)** | **Dormant remnants only** | Documented in README/CHANGELOG, but no active route switching exists. Unused `is_request_from_same_lan()` (`server.py:411`), unused `get_public_ip()`/`get_host_ipv6_subnets()`/`is_same_network()` (`utils.py:308-378`), and public `/ping` GIF endpoint (`server.py:544,616`) remain. |
| **Client download portal SSE progress** | **Server sends, client ignores** | `stream_session_events(admin=False)` emits `progress` events (`server.py:1066-1071`), but `ui/session.py` only registers `event: close`, and `ui/download.py` displays a static message asking users to check browser downloads. |
| **Default Web UI random port** | **Unreachable branch** | `app.py:474` says `port = cli_port if cli_port else find_available_port()`, but `parse_args()` (`app.py:394`) always returns `port = args.port or 6969`, so default Web UI always binds `6969` rather than a random available port. (`qrtunnel tui` Random option *does* call `find_available_port()`.) |
| **Host Receive telemetry detail** | **Minimal vs Send** | `dashboard.js:613-620` only updates label, percentage, and bar for `receive` uploads (no speed, bytes, or ETA, though the backend sends them). |
| **Dashboard `Directory` readout on Send tab** | **Uses `receive_dir`** | `server.py:730` passes `cwd_name = self.receive_dir.name or "workspace"` to both Send and Receive tabs. |
| **`/receive#history` deep link** | **Hash shadowed** | `dashboard.js:592` checks `if (hash === '#receive' || requestedTab === 'receive')`, so visiting `/receive#history` forces the `receive` tab. |
| **Standalone `build_zip_archive`** | **Test-only wrapper** | Exists only as `FileTransferHandler.build_zip_archive` (`server.py:1227-1231`), unused in production code. |
| **Browser "app window" mode** | **Standard `--new-window`** | `browser.py:39` passes `--new-window` (not Chromium `--app=`), or falls back to `os.startfile`/`webbrowser.open`. |
| **Unused security/utility methods** | **Unreferenced in `src/`** | `FileTransferHandler.is_local_request()` (`server.py:315`), `NgrokAuth.verify_token()` (`tunnels.py:118`), `browser.launch_browser_window()` / `close_browser_window()` (`browser.py:62-69`). |

### 8.3 Planned / Documented but Unimplemented

- **UPnP / NAT-PMP direct connection mode** (`ISSUES.md` #21).
- **SSH/ngrok performance tuning (multiplexing, compression, region selection)** (`ISSUES.md` #20).
- **Single-use OTP / invalidation after first login** (`ISSUES.md` — PIN remains valid for the entire share until reset/stop/mode change).
- **Kernel `splice()` raw uploads, HTTP/2, HTTP/3 (QUIC), dynamic MTU/autotuning** (`PERFORMANCE.md` Section 5 roadmap).
- **`setup.cfg` legacy file** (mentioned in `docs/SETUP_GUIDE.md`; absent from repo).
- **TUI progress bars** (mentioned in README & CHANGELOG 3.8.1; `server.py:299-301` prints a single-line ANSI terminal progress bar via `\r\033[K`, while `tui.py` exits before `launch_server` starts — there is no progress view inside the `tui.py` loop itself).

---

## 9. Major Execution Flows (Traced End-to-End)

### 9.1 Default Web UI Startup (`qrtunnel`)
1. `app.main()` parses args (`cli_port = 6969` default), runs `cleanup_stale_staging_dirs(force=False)` to reap orphaned `~/.qrtunnel/staged/` dirs from dead PIDs (or > 900 s without valid `.owner_pid`).
2. Generates 4-digit CSPRNG PIN (`secrets.randbelow(10000)`), creates `SenderSync()`, calls `session.initialize(port, pin, lan_ip=get_lan_ip())` (starts heartbeat watchdog thread).
3. Inside `managed_session(session)` (installs `SIGTERM` handler on main thread; guarantees `session.shutdown_all_servers()` on exit):
   - Starts recipient listener on `("0.0.0.0", port)`.
   - Starts admin listener on `("127.0.0.1", 0)` (`admin=True`, generates `admin_token`).
   - Opens browser via `open_browser(host_server.admin_origin + "/")` unless `--no-browser`.
   - Enters `wait_for_session(expire_seconds, session)` (blocks on `shutdown_event` if non-TTY; polls `read_key()` for `q`/`Ctrl+C` if TTY).
4. Browser loads `/` -> receives HTML with inline CSS/JS, `initialState`, and `qrtunnel_admin` cookie -> opens `EventSource('/api/sender/events')` and starts `1.5s` `POST /api/sender/heartbeat` timer.

### 9.2 Host Web UI Send Dispatch (`POST /api/sender/share`)
1. User drops/picks files, selects mode (`LAN`/`Cloudflare`/`SSH`/`Ngrok`), clicks **Share Files**.
2. `dashboard.js` sends multipart `FormData` via XHR to `/api/sender/share?mode=<mode>&port=<port>`.
3. `server.py` checks `is_admin_host()`, `Origin == admin_origin`, `has_admin_cookie()`, acquires `file` channel slot (`MAX_TRANSFERS=16`), records `activity("stage")`.
4. `handle_sender_share()` snapshots `revision = self.session.revision`, validates `Content-Length` & boundary (`streams.py`, `uploads.py`), checks LAN availability via `connection_lan_ip(mode_name)`.
5. Creates `~/.qrtunnel/staged/<tmp>/` with `.owner_pid` and `files/`, calls `receive_and_publish()` to stream parts privately with on-the-fly SHA-256 and publish into `files/`.
6. Calls `store_cached_checksum(path, checksum)` for each staged file so subsequent downloads skip disk re-hashing.
7. Calls `configure_connection(..., send=True, paths=saved_paths, staging_dir=staging_dir, revision=revision)` under `session.transition_lock`:
   - Rejects with `409` if session closed or `revision` changed concurrently.
   - If `port` changed, binds candidate listener (`accepting_transfers=False`) and starts its `serve_forever` thread first.
   - Starts tunnel via `prepare_connection()` (reuses existing tunnel if same non-LAN mode & same port).
   - Generates SVG QR (`generate_qr_svg(target_url)`).
   - Calls `session.cleanup_staged_files()` (retires old stage without deleting leased files) and `register_staged_dir(staging_dir)`.
   - Calls `session.set_active_transfer(...)` (resets `recipient_auth` with PIN, clears old recipient cookies, broadcasts `state` event over SSE).
   - Swaps `tunnel_manager` and recipient server atomically, enables `candidate.accepting_transfers = True`, bumps `revision`.
   - On failure, `finally` stops any newly created tunnel and retires candidate listener; existing listener/state remain intact.
   - On commit, retires old listener (`stop_accepting_transfers`, abort idle sockets, `shutdown`, `server_close`) and stops old tunnel once old listener's active transfers drain (`after_transfers`).
8. Returns JSON state (`success: True`, optional fallback `notice`); dashboard transitions to active QR + telemetry view.

### 9.3 Recipient PIN Login (`POST /login`)
1. Unauthenticated `GET /` on recipient listener returns `render_login_page()`.
2. Submitting 4-digit code sends `POST /login` (`application/x-www-form-urlencoded`).
3. `handle_login()` reads up to `Config.MAX_CONTROL_BYTES` (4,096 B), extracts `password`, uses socket peer `self.client_address[0]` (`get_real_client_ip()`).
4. `RecipientAuth.login(peer, password)` acquires lock:
   - Returns `503` if `_pin is None`.
   - Evicts failure records older than `attempt_window` (`60s`).
   - Returns `429` if peer failures >= `5` or total share failures >= `50`.
   - Validates `r"[0-9]{4}"` and `hmac.compare_digest(password, self._pin)`. On mismatch, logs `(now, peer)` and returns `429` (if threshold just hit) or `403`.
   - On success, expires old tokens, rejects `429` if active tokens >= `256`, mints `secrets.token_urlsafe(32)` valid for `86400s` (24 h), returns `303`.
5. Sets `qrtunnel_recipient=<token>; Path=/; HttpOnly; SameSite=Lax; Max-Age=86400` (adds `; Secure` if loopback peer + `Host` matches HTTPS `public_url`) and redirects `303 -> /`.

### 9.4 Single-File Download & Parallel Range Tracking
1. `GET /download/<idx>/<name>` enters `run_recipient_transfer(..., share_files=True, direction="send")`:
   - Acquires `file` channel slot and `session.activity("send")`.
   - Under `transition_lock`: re-checks `check_auth()`, verifies not in `upload_mode` (`409`), registers transfer with `server.transfer_request(request)`, snapshots `TransferConfig`, and acquires staged-directory reader lease (`lease_staged_files`).
2. `serve_single_file()` opens target via `open_regular_file()` (`O_NONBLOCK`, verifies `S_ISREG`), computes `file_identity(info)` -> `(st_dev, st_ino, st_size, st_mtime_ns, st_ctime_ns)` and SHA-256 `ETag`.
3. Evaluates `If-Range` / `Range` via `parse_byte_range()`; returns `416` if unsatisfiable, `206` with `Content-Range` if valid range, or `200` for full file. Sends `Content-Disposition` (ASCII fallback + RFC 5987 UTF-8 `filename*`), `X-Content-Type-Options: nosniff`, `Cache-Control: private, no-store`.
4. `write_file_span()` transfers in `1 MiB` chunks: on Linux with `os.sendfile`, calls `os.sendfile` (handling `BlockingIOError` with `select.select(..., timeout=30)` and falling back on `SEND_FILE_FALLBACK` errnos); falls back to `seek` + buffered `read`/`write` from exact `sent` offset.
5. Re-checks `file_identity(os.fstat(source.fileno())) == identity` after sending.
6. If ranged, `range_tracker.record_range((cookie, path, etag), start, end, size)` merges overlapping/adjacent intervals (capped at 256 intervals, 256 keys, 900 s TTL); suppresses completion log/history until the full `[0, size-1]` interval is covered for the first time.
7. Computes/reuses `sha256_file(target_path, source=source)` (cache hit or single-flight compute), logs to terminal and `HistoryStore` (`direction="send"`).

### 9.5 Streaming ZIP Download (`all.zip`, `selected.zip`, or directory)
1. `collect_zip_entries(file_paths)` resolves roots strictly once, deduplicates via `seen`, skips non-regular files and nested symlinks (`resolve(strict=True) != child`), disambiguates Windows-unsafe/colliding names (`unique_component`, case-insensitive), records empty directories with trailing `/`, and captures `file_identity` (on Windows, opens descriptor first via `_file_entry` for metadata consistency).
2. `prepare_zip_manifest(entries)` computes exact `central_offset`, `central_size`, `zip64` flag (`>= 0xFFFF` entries, `>= 0xFFFFFFFF` offset/size/entry), and exact `total_size`.
3. `stream_zip_response()` sends HTTP `200`, `Content-Type: application/zip`, exact `Content-Length`, and `Cache-Control: private, no-store`.
4. `stream_zip_archive()` writes for each entry:
   - Local header (`PK\x03\x04`, method `0` stored, flags `0x0808` UTF-8 + data descriptor, optional Zip64 extra).
   - File bytes in `1 MiB` chunks (verifying identity + resolved path before and after reading), computing `zlib.crc32` incrementally.
   - Data descriptor (`PK\x07\x08`).
   - After all entries: Central Directory headers (`PK\x01\x02`), optional Zip64 EOCD (`PK\x06\x06`) + locator (`PK\x06\x07`), and EOCD (`PK\x05\x06`).
5. Verifies `sent == total_size`. If an error occurs after headers were committed, closes connection cleanly without sending a second HTTP status. Records history (`direction="send"`, `sha256=None`).

### 9.6 Recipient Multipart Upload (`POST /upload`)
1. `run_recipient_transfer(self.handle_upload, direction="receive")` verifies auth, `upload_mode=True`, channel slot, and server acceptance.
2. `upload_framing()` enforces strict single `Content-Length` (`<= 64 GiB`, no `Transfer-Encoding`) and valid ASCII `multipart/form-data` boundary (`1..70` printable chars).
3. `receive_and_publish()` creates `.qrtunnel-upload-<rand>` inside `receive_dir`, registers `MultiFileTarget` on field `"file"` with `StreamingFormDataParser(..., strict=True)`, streams `256 KiB` chunks into `upload_<uuid>.tmp` (`1 MiB` buffer) while updating SHA-256 in memory.
4. Verifies closing boundary (`\r\n--<boundary>--` with optional trailing `\r\n`), no open file descriptor, and at least one file.
5. `publish_files()` normalizes filenames (strips paths, rejects control/illegal chars, trailing dot/space, > 240 UTF-8 bytes, Windows device names `CON`/`PRN`/`AUX`/`NUL`/`CONIN$`/`CONOUT$`/`COM1-9`/`LPT1-9`). Commits via `os.link` (POSIX) or `os.rename` (Windows), appending ` (1)`, ` (2)`, ... on `FileExistsError`. Rolls back only files created in this batch (matching `(st_dev, st_ino)`) if any publish fails.
6. Calls `record_received_file()` (broadcasts `received` SSE event to dashboard), `store_cached_checksum()`, and `record_transfer(..., "receive", checksum)`. Returns HTML receipt (`Connection: close`).

### 9.7 CLI & TUI Mode (`qrtunnel send|receive|tui`)
1. `qrtunnel tui` requires `stdin_is_terminal()`; runs 5-screen loop (`SCR_MAIN`, `SCR_FILES`, `SCR_MODE`, `SCR_PORT`, `SCR_CONFIRM`) under `UnixRawMode`; returns `(is_send, selected_files, mode_name, final_port)` and launches `launch_server(..., no_browser=True)`.
2. `qrtunnel send|receive` validates paths/destination upfront, prints summary, prompts `Proceed? [Y/n]` (defaults `"y"` on `EOFError`), then invokes `launch_server(...)`.
3. `launch_server()` generates PIN, checks LAN IP (exits `1` if `lan_only` and absent; otherwise shows Hotspot QR and polls up to 30 s for LAN IP), starts recipient listener + optional admin listener (`if not no_browser`), starts `TunnelManager`, publishes `TransferConfig`, opens browser if applicable, prints terminal QR (or link with `--no-qr`), and waits in `wait_for_session()`.

---

## 10. Engineering Mechanisms

### 10.1 Concurrency & Backpressure
- **Locks:**
  - `SenderSync.transition_lock` (`RLock`): serializes share/mode/port transitions, staged cleanup, and recipient transfer admission/snapshots.
  - `SenderSync._lock` (`RLock`): protects internal session state, server lists, subscriber list, staging lease counts.
  - `RecipientAuth._lock`, `ActiveTransferTracker._lock`, `_CHECKSUM_LOCK`, `_ngrok_lock`, `_stdout_lock`, `ProcessAttempt.condition` & `_close_lock`, `SubprocessTunnel._lock`, `ThreadingHTTPServer._transfer_lock`.
- **Bounded Resources:**
  - `ThreadingHTTPServer`: `MAX_CLIENTS=48` (overflow replies `503` + close), `MAX_TRANSFERS=16` (`file` channel), `MAX_EVENT_STREAMS=8` (`events` channel). Keeping `file` and `events` below `MAX_CLIENTS` preserves capacity for control/status requests.
  - `EventQueue(maxsize=64)`: coalesces duplicate keys (`state` and per-transfer `id`), drops expendable in-flight `progress` events before older non-expendable events, and clears queue on `close` so shutdown delivery is guaranteed.
  - Bounded trackers: `ActiveTransferTracker` (256 keys, 256 intervals/key, 900 s TTL), `_CHECKSUM_CACHE` (LRU 2,048 entries), `received_files` (last 256), `SenderSync.transfers` (64), `HistoryStore` (1,000 rows).
- **Single-Flight Checksum Deduplication:** `_CHECKSUM_INFLIGHT` maps `(resolved_path, file_identity)` to a `concurrent.futures.Future` so concurrent requests for an uncached file compute SHA-256 only once.
- **Heartbeat Watchdog:** Daemon thread checks every `0.5s`; closes session if `browser_connected`, no `_active_work`, and idle > `60s` since `max(last_heartbeat_time, _last_activity)`.

### 10.2 Security Mechanisms
- **Control-Plane Isolation:** Separate loopback listener (`127.0.0.1:0`), `Host` check, `qrtunnel_admin` HttpOnly `SameSite=Strict` cookie, `Origin` check on `POST` mutations.
- **Recipient Auth:** CSPRNG 4-digit PIN, `hmac.compare_digest`, per-peer (5/60s) and share-wide (50/60s) failure lockouts, max 256 active tokens, tokens revoked immediately on share reset/change/close. Uses socket peer address directly (ignores spoofable `X-Forwarded-For` / `CF-Connecting-IP` / `X-Real-IP` headers).
- **SSH Host Key Verification:** `StrictHostKeyChecking=yes` + `BatchMode=yes`; refuses untrusted host keys.
- **No Unverified Binary Downloads:** `ensure_cloudflared()` only checks local paths.
- **XSS & Header Hardening:** `html.escape` on server-rendered filenames, errors, and workspace labels; JSON embedded in `<script>` escapes `<>&\u2028\u2029` to `\uXXXX`; `escapeHtml()` in `dashboard.js`; `X-Content-Type-Options: nosniff` + RFC 5987 `Content-Disposition` on downloads; `Cache-Control: no-store` on API/auth/SSE responses.
- **Filesystem Safety:** Staged cleanup strictly confined by `is_subpath(child, root)` + symlink checks; upload temp files live privately inside destination and reject Windows reserved names & traversal; ZIP skips nested symlinks and verifies `file_identity` before/after streaming.

### 10.3 Error Handling & Resilience
- Benign disconnects (`BrokenPipeError`, `ConnectionResetError`, `ConnectionAbortedError`, `TimeoutError`, errnos `32`/`104`/`107`) are caught cleanly without tracebacks in `FileTransferHandler.handle()`, `finish()`, and `ThreadingHTTPServer.handle_error()`.
- Failed port/mode/share transitions roll back cleanly without disturbing active listeners, staged files, or tunnels.
- `SenderSync._cleanup_call()` isolates failures during `shutdown_all_servers()` so one failing resource cannot prevent others from closing.
- `dashboard.js` and `ui/upload.py` surface explicit failure/retry states instead of failing silently, and omit `beforeunload`/`pagehide` teardown hooks so refreshes don't kill transfers.

---

## 11. Test Suite Overview (`tests/`, 180 Tests)

| Area | Test Files | Behaviors Verified |
| :--- | :--- | :--- |
| Auth, Security & Isolation | `test_smart_mode.py` (16), `test_session_context.py` (4) | PIN login/expiry/lockout/concurrency, cookie-only auth (rejects URL tokens), admin origin/cookie enforcement, recipient listener blocks control paths, download re-checks auth on snapshot, dual-context isolation, bounded channels, watchdog waits for in-flight transfer, `EventQueue` coalescing |
| Staging & Lifecycle | `test_staging_cleanup.py` (15) | Staging dir registration, reader-lease survival, shutdown cleanup, startup GC & symlink preservation, Windows `is_subpath`/`is_pid_alive`, readonly removal, `qrtunnel clean`, headless dashboard URL reporting |
| Downloads & Performance | `test_performance_features.py` (17), `test_checksum.py` (2), `test_zip_archive.py` (4) | Checksum cache hit/invalidation & single-flight, Zip64 4 GB boundary size parity, `sendfile` fallback & resume offset, short `sendfile` handling, range suffix/416/If-Range, empty file completion, source-change abort in ZIP, empty dirs, duplicate names, nested symlink skip |
| Uploads | `test_upload_deduplication.py` (6), `test_receive_destination.py` (2) | Concurrent dedup, truncated multipart stays private, rollback on publish failure, reserved names, invalid framing rejection, file-count budget |
| UI & Browser | `test_bauhaus_ui.py` (15), `test_sender_ui.py` (20), `test_receive_page.py` (17), `test_browser_smoke.py` (1 opt-in) | Design tokens, HTML/JS XSS escaping, no unload teardown, retry UX, API routes, SSE/status auth split, concurrent port changes, broken pipe suppression, end-to-end Playwright host+mobile flow |
| Tunnels & Networking | `test_tunnel_manager.py` (12), `test_windows_ngrok.py` (2), `test_lan_ip.py` (6), `test_lan.py` (2), `test_ports.py` (3), `test_hotspot.py` (1) | LAN-only check, Cloudflare/SSH regex & fallbacks, edge registration, no unverified download, Pinggy port formatting, non-interactive missing ngrok creds, cancel/kill/reap subprocesses, OS interface IP & prefix matching, ARP exact match |
| CLI, TUI & Packaging | `test_no_qr.py` (5), `test_send_paths.py` (7), `test_keyboard.py` (3), `test_tui_multi_transfer.py` (8), `test_history.py` (5), `test_packaging.py` (3), `test_progress.py` (3) | Flag ordering, `-PORT` numeric filename preservation, named-pipe rejection, non-TTY handling, SQLite migration/interrupted retry/multiprocess writers/retention, `pyproject.toml` version & `requirements.txt` cleanliness |

---

## 12. Verified Documentation-vs-Code Discrepancies

| Document Claim | Actual Code Reality |
| :--- | :--- |
| `README.md` / `CHANGELOG.md` 3.5.0: **Smart Mode** binds LAN+WAN and auto-routes to fastest endpoint | **Not implemented** as active routing; only dormant helpers and `/ping` exist (Section 8.2). |
| `README.md` / `PERFORMANCE.md`: client download page shows live **SSE progress bars** | `ui/session.py` only listens for `event: close`; `ui/download.py` shows static text. |
| `README.md`: `streams.py` is "Chunked stream reader, multipart parser, and upload sinks" | `streams.py` (36 lines) rejects `Transfer-Encoding` and only validates `Content-Length`. Multipart parsing & sinks live in `uploads.py`. |
| `README.md`: Project tree omits `auth.py`, `downloads.py`, `settings.py`, `uploads.py`, `ui/assets.py`, `ui/assets/` | All exist and are core subsystems in v`3.9.0`. |
| `README.md`: Default `qrtunnel` uses auto-assigned port & "isolated app window" | Default Web UI binds `6969` (`find_available_port()` unreachable); `browser.py` uses `--new-window`. |
| `README.md` / `PERFORMANCE.md`: UDP routing probe replaced interface lookups | `get_lan_ip()` runs OS interface commands (`ip`, `ifconfig`, PowerShell) *first* to capture subnet prefixes; UDP probe is fallback #1. |
| `README.md`: Embeds `docs/assets/tui-file-selection.png`; claims "120+ tests" | Image is currently deleted in working tree; there are 180 top-level `def test_` functions. |
| `CHANGELOG.md` 3.8.6: Validates `CF-Connecting-IP`/`X-Forwarded-For`/`X-Real-IP`; introduces `LoginRateLimiter` | v`3.9.0` ignores all forwarding headers (`get_real_client_ip()` returns socket peer) and uses `RecipientAuth` (`auth.py`). |
| `CHANGELOG.md` 3.8.1: "Removed: Cloudflare tunnel backend" | Re-added and fully implemented in `tunnels.py`. |
| `PERFORMANCE.md`: "`build_zip_archive` remains available" in `zip_stream.py` | Only `FileTransferHandler.build_zip_archive` exists in `server.py`. |
| `DESIGN.md`: `v3.8.6`, `max-width: 920px`, breakpoint `768px`, client zip progress bar | Code is `v3.9.0`, `960px` (`dashboard.css:19`), `820px` (`dashboard.css:170`), no client zip progress bar. |
| `ISSUES.md`: "6-digit OTP" | Code generates and validates a 4-digit PIN (still session-static, not single-use). |
| `CONTRIBUTING.md` / `docs/SETUP_GUIDE.md`: Single-file `qrtunnel.py` layout / legacy `setup.cfg` | Repository uses `src/qrtunnel/` layout and has no `setup.cfg`. |

---

## 13. Known Limitations & Minor Implementation Quirks

1. **Static session PIN & relay-shared rate limits:** One 4-digit PIN stays valid for the entire share (reusable across devices until reset/stopped/switched). Behind a reverse-proxy tunnel, all remote clients arrive from loopback (`127.0.0.1`), so they share the per-peer rate limit bucket (5 failures/60 s) because forwarding headers are intentionally untrusted.
2. **Uncompressed ZIPs only:** Method `0` (stored) enables exact `Content-Length` pre-calculation in one pass without buffering, at the cost of zero compression.
3. **Plaintext LAN HTTP & TLS termination at tunnel provider:** Direct LAN traffic uses unencrypted HTTP; public tunnels terminate TLS at the provider.
4. **History gaps:** `FileTransferHandler.record_transfer()` omits `sha256` when `bound_session is None` (`server.py:777-781`). `stream_zip_response()` never computes/records a SHA-256 checksum for ZIP archives (`server.py:1276`).
5. **Minor directory permission inconsistencies:** `~/.qrtunnel/staged` (`server.py:1143`) and `~/.qrtunnel` in `get_ssh_key_args()` (`tunnels.py:82`) call `mkdir(parents=True, exist_ok=True)` without explicit `mode=0o700` (unlike `settings.py:32` and `history.py:27`), relying on umask (`mkdtemp` subdirs are still `0o700`).
6. **Platform-specific publication path:** POSIX uses `os.link` (fails on `FileExistsError`, never overwrites); Windows uses `os.rename` (`uploads.py:128-131`, not dynamically verified on Windows).
7. **Unverified `staged_dirs` root vs `config_dir`:** `cleanup_stale_staging_dirs()` (`sync.py:94`) reads `Config.CONFIG_DIR / "staged"` directly (no `config_dir` parameter), whereas `SenderSync.cleanup_staged_files()` uses `self.config_dir / "staged"`.
8. **Post-publish exception handling:** In `handle_sender_share()`, if an exception occurs after `published = True`, the handler logs the error and sets `self.close_connection = True` without sending an HTTP response (`server.py:1174-1178`). In `uploads.py`, committed files are rolled back only on `OSError` during publication.
9. **Dashboard `dashboard.js` duplication:** Line 330 initializes `currentRecPort` using `__INITIAL_STATE__` inline before `initialState` is declared on line 575 (both work because placeholder substitution emits the JSON object literal in both spots).

---

## 14. Areas Not Confidently Verified

The following items could **not** be dynamically or exhaustively verified in this environment:

1. **Test, Lint, Build & Browser Execution:** `pytest` and `ruff` were not found on `PATH` or in `.venv/bin/` (`.venv` only contains `python`, `ngrok`, `pyngrok`, `qr`, `qrtunnel`), and `uv run` was not executed to avoid modifying environment/files. Test coverage listed in Section 11 is verified statically by reading test files and names, not by executing the suite.
2. **Windows-Specific Code Paths:** `msvcrt.locking`, `msvcrt.kbhit`/`getch`, `SO_EXCLUSIVEADDRUSE`, PowerShell `Get-NetIPAddress` JSON parsing, `ctypes` `OpenProcess`/`GetExitCodeProcess`, `winget` hint, `os.startfile`, `os.rename` race/overwrite semantics on Windows (`uploads.py:129`), and Windows handle-vs-path metadata parity (`zip_stream.py:72`).
3. **macOS-Specific Code Paths:** `ifconfig -a` parsing (filtered to `en*` interfaces only) and `resource.getrusage` byte-vs-KB scaling in benchmarks.
4. **Live Public Tunnel Providers:** Real-world interaction with `localhost.run`, `a.pinggy.io:443`, `cloudflared` quick tunnels, and `pyngrok`/`ngrok` agent spawning/shutdown (no live network tests performed).
5. **Historical Benchmark Numbers:** Throughput/RAM/TTFB numbers quoted in `PERFORMANCE.md` were not re-measured on this host.
6. **`streaming-form-data` Internals:** Exact parser behavior on malformed multipart headers, non-`file` fields, or extreme header sizes was not inspected inside third-party site-packages.
7. **Full CSS Visual Audit:** `src/qrtunnel/ui/assets/dashboard.css` (1,065 lines) was checked for layout header rules, `@media` breakpoints, and absence of external URLs/fonts — not audited rule-by-rule for visual regressions.
8. **Untracked `docs/v1/` and `docs/v2/`:** Deliberately not audited, as they are untracked generated documentation bundles outside the repository's source tree.
