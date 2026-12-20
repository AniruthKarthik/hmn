# Repository coverage

The diagram evidence is pinned to `072420c4c399c3ad0e26188a3e33d72baf30e349` at [the repository origin](https://github.com/AniruthKarthik/qrtunnel/tree/072420c4c399c3ad0e26188a3e33d72baf30e349). The checkout was clean at the start of exploration. The [79-file inventory](repository-files.txt) includes tracked and non-ignored untracked files before this architecture pack was written.

## Full behavioral reads

| Scope | Files and behavior verified |
| --- | --- |
| Entry points and package | `qrtunnel.py`, `__main__.py`, `__init__.py`, `app.py`, `pyproject.toml`, `requirements.txt`. The shim, console command and module execution reach `app.main`. Lazy package exports remain callable independently. |
| Host setup and terminal | `tui.py`, `keyboard.py`, `browser.py`, `qr.py`, `hotspot.py`, `constants.py`, `config.py`, `utils.py`. Covers argument paths, port selection, browser dispatch, QR rendering, hotspot credentials, platform network discovery and checksum caching. |
| HTTP and session | `server.py`, `sync.py`, `auth.py`, `streams.py`. Covers all registered GET and POST routes, OPTIONS, claims and cookie gates, snapshot and lease acquisition, listener retirement, worker capacity, event coalescing and heartbeat shutdown. |
| File I/O | `downloads.py`, `uploads.py`, `zip_stream.py`. Covers complete and resumed file writes, ZIP64 layout and streaming, multipart framing and parsing, no-clobber publication and best-effort rollback. |
| Stores and providers | `history.py`, `settings.py`, `tunnels.py`. Covers the single SQL migration and all access paths, JSON locking and replacement, ngrok credential precedence, SSH/cloudflared startup and process cleanup, and LAN fallback. |
| Browser behavior | `ui/__init__.py`, `ui/assets.py`, `ui/dashboard.py`, `ui/session.py`, `ui/assets/dashboard.js`, `ui/assets/common.js`, and the functional Python, form markup and browser scripts in `ui/{download,upload,login,success}.py`. |
| Build and diagnostics | `.github/workflows/ci.yml`, `.gitignore`, `.gitattributes`, `.editorconfig`, and both benchmark entry points. HTTP benchmarks construct an isolated loopback recipient and call login, download and upload. The ZIP comparison calls the ZIP engine directly in a child Python process. |

Python paths in the table are relative to `src/qrtunnel/` unless identified as repository-root files. The complete source path index and resolved internal imports are in [call graph](call-graph.md).

## Partial and unread material

- Visual code was inspected where it binds the UI or affects the claims. The complete CSS rule sets in `ui/assets/dashboard.css`, `ui/theme.py` and the four inline portal styles were outside the behavioral read. Standalone dashboard markup was inspected at its controls and script insertion points.
- Tests were indexed by test name. Auth, session and history cases and targeted transfer assertions were examined as corroboration. The implementation establishes each diagram claim. Other test bodies were outside the read.
- Documentation was reviewed for the architectural statements below. Contributor policy, license text, screenshot pixels and documentation unrelated to those claims were outside the behavioral read.
- Git metadata and ignored entries were excluded from file counts. Ignored locations observed were `.codex/`, `.pytest_cache/`, `.ruff_cache/`, `.venv/`, `dist/`, `src/qrtunnel.egg-info/`, the root and nested `__pycache__/` directories, and `uv.lock`. The ignored virtual environment contains installed third-party code. There is no committed vendor or build directory. Git metadata was used for the commit and timeline only.

## Open questions and unavailable evidence

- Provider internals and live transport behavior are outside the checkout. The diagrams stop at the configured launch commands, public URLs and recipient origin.
- No committed request-span trace establishes end-to-end timing. The benchmarks calculate aggregate time, throughput and first-byte latency. They do not emit nested request spans. No waterfall is included.
- No committed Docker, Compose, Kubernetes, Terraform, publishing or deployment workflow was found. The infrastructure artifact describes CI runners and local package verification from the tracked workflow.
- No payments, webhooks or external callbacks, durable job queues, dead-letter queues, or separate worker service were found. Event queues, watchdogs and subprocess stdout readers are in-process mechanisms.

## Docs vs code

| Documentation claim | Code evidence |
| --- | --- |
| [README lines 19–23](../../README.md#L19) says Smart Mode automatically chooses the fastest route. | [Startup](../../src/qrtunnel/app.py#L213-L242) publishes one target URL, LAN for explicit LAN mode and public-first for public modes. [Dashboard connection preparation](../../src/qrtunnel/server.py#L825-L877) selects a target the same way. The browser does not probe or switch routes. |
| [README line 121](../../README.md#L121) says the host dashboard supports directory drops. | The dashboard consumes browser file lists at [dashboard.js lines 134–164](../../src/qrtunnel/ui/assets/dashboard.js#L134-L164) and sends individual parts at [lines 251–281](../../src/qrtunnel/ui/assets/dashboard.js#L251-L281). Explicit directory selection and archival are code-backed through [CLI validation](../../src/qrtunnel/app.py#L421-L433) and [ZIP enumeration](../../src/qrtunnel/zip_stream.py#L73-L125). |
| [README line 248](../../README.md#L248) says the UDP probe replaced DNS lookups and ensures sub-second resolution. | [Network discovery](../../src/qrtunnel/utils.py#L181-L273) tries platform commands first, then a UDP socket, then hostname resolution. The implementation imposes no total sub-second deadline. |
| [DESIGN lines 129–130](../../DESIGN.md#L129-L130) names `/download` and `/upload` as recipient page aliases. | [GET routes](../../src/qrtunnel/server.py#L544-L570) serve the recipient portal at `/` and `/index.html`. File GETs use `/download/...`; [POST routing](../../src/qrtunnel/server.py#L604-L613) consumes uploads at `/upload`. |
| [DESIGN lines 84 and 124](../../DESIGN.md#L84) hard-codes dashboard version 3.8.6 and describes a fixed default port in both tabs. | [Package metadata](../../pyproject.toml#L5-L10) reports 3.9.0. [Dashboard rendering](../../src/qrtunnel/ui/dashboard.py#L34-L47) injects the current package version and session port. CLI defaults to recipient port 6969 and the separate host dashboard uses an OS-assigned loopback port. [CLI defaults](../../src/qrtunnel/app.py#L390-L401) · [Host listener](../../src/qrtunnel/app.py#L83-L95) |
| [README line 28](../../README.md#L28) broadly describes history with SHA-256 integrity verification. | SHA-256 is computed or recovered for individual files, and [history allows a null digest](../../src/qrtunnel/history.py#L43-L49). [ZIP download history](../../src/qrtunnel/server.py#L1272-L1278) writes no SHA-256. [ZIP generation](../../src/qrtunnel/zip_stream.py#L229-L261) writes per-entry CRC-32. |
