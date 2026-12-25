# QRTunnel — Phase 8: Architectural Review, Trade-Offs, Limitations, and Redesign Roadmap

> **About This Document**
> This final document conducts an honest, principal-architect review of **QRTunnel** (v3.9.0). It evaluates twelve major design decisions against realistic alternatives, clearly distinguishing **documented design motivations** from **inferred architectural reasoning**. It then examines real limitations, subtle correctness gaps, security weaknesses, and incomplete features—and finishes with a necessity-prioritized redesign roadmap and defense exercises.
>
> No source code snippets or programming-language identifiers appear in this document.

---

## Part I — Significant Design Decisions & Trade-Off Analysis

### Label Key for Rationale Provenance
- **[Documented Motivation]:** Explicitly stated in the project's own documentation (README, design spec, performance report, security policy, or changelog).
- **[Inferred Reasoning]:** Architectural rationale logically deduced from the implementation where no explicit written rationale exists.

---

### Decision 1: Modular Monolith in Python vs. Microservices or Compiled Binary
- **Choice Made:** One single-process Python application (requiring Python 3.8+) organized into focused internal modules with only three lightweight runtime dependencies.
- **Problem Addressed:** Deliver an instant-start, easy-to-install, cross-platform utility without external daemons, containers, or heavy frameworks.
- **How It Works:** All HTTP routing, auth, transfer engines, tunnel management, persistence, and UI rendering run inside one process sharing memory via threads.
- **Rationale Source:** **[Documented Motivation]** cross-platform simplicity and minimal setup via standard Python tooling; **[Inferred Reasoning]** modular monolith chosen over microservices because a personal local tool gains nothing from network-separated internal services.

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **Python Modular Monolith** *(Chosen)* | Single Python process with clear internal subsystem boundaries | Fast to build and maintain; runs on any OS with Python; tiny dependency footprint | Requires Python runtime; GIL caps multi-core CPU-bound work; thread-per-connection scale ceiling |
| **Microservices** | Separate processes communicating over HTTP/RPC/queues | Independent scaling and fault isolation across teams/servers | Massive operational overhead, slow startup, complex packaging—nonsensical for a desktop utility |
| **Compiled Static Binary (Go / Rust)** | Single native executable bundling HTTP, TLS, QR, and SQLite | Zero runtime installation; true multi-core parallelism; tiny memory; lower distribution friction | Higher implementation effort; harder for Python contributors; cross-platform build matrix required |

- **Why Appropriate Now:** Ideal for an open-source, community-maintainable utility installed via Python package managers (`pip`, `uv`, `pipx`).
- **When Alternative Wins:** A compiled Go or Rust binary becomes preferable if non-technical users must run a single zero-install executable on locked-down machines, or if thousands of simultaneous transfers are required.

---

### Decision 2: Dual-Listener Isolation (Admin Loopback vs. Recipient Network)
- **Choice Made:** Two physically separate listening sockets—one bound exclusively to loopback (`127.0.0.1`, OS-assigned port) for host controls, and another bound to `0.0.0.0` for recipients.
- **Problem Addressed:** Ensure external LAN peers and public tunnel traffic can never reach host administrative endpoints (sharing, port switching, history, shutdown).
- **How It Works:** Public tunnels and QR codes point solely to the recipient port; the dashboard talks only to the loopback port with `Host`, `Origin`, and `SameSite=Strict` cookie checks.
- **Rationale Source:** **[Documented Motivation]** (security policy and v3.9.0 changelog: isolate dashboard controls on a separate loopback listener so forwarded tunnel traffic cannot impersonate local host access).

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **Dual Listeners in One Process** *(Chosen)* | Two TCP sockets sharing one session core; handler branches on listener role | Hard network-layer separation; zero IPC serialization; easy state sharing | Must coordinate two socket lifecycles; single handler class creates mild cognitive coupling |
| **Single Listener with Auth Roles** | One port serving both host and recipient; routes checked via cookies/IP | One socket to bind and tear down | One misconfigured route or proxy header bug exposes admin controls publicly |
| **Separate Admin Daemon Process** | Control plane and data plane run as two OS processes communicating over IPC | Process-level crash/memory isolation | Complex startup, IPC protocol, zombie cleanup, and cross-platform packaging |

- **Why Appropriate Now:** Provides strong network isolation without the complexity of multi-process IPC.
- **When Alternative Wins:** If QRTunnel became a multi-tenant hosted service with strict security compliance, separating admin and data planes into isolated processes/hosts would be warranted.

---

### Decision 3: Threaded HTTP/1.1 Standard-Library Server vs. Async Event Loop or External Server
- **Choice Made:** Standard-library threaded HTTP/1.1 server augmented with bounded semaphores (`48` total, `16` transfer, `8` SSE) and `TCP_NODELAY`.
- **Problem Addressed:** Handle overlapping downloads, uploads, control calls, and SSE streams without pulling in a large web framework.
- **How It Works:** Each accepted TCP connection gets a dedicated worker thread; blocking file/socket calls yield to other threads automatically during I/O waits.
- **Rationale Source:** **[Documented Motivation]** HTTP/1.1 persistent connections and `TCP_NODELAY` added for latency/throughput; **[Inferred Reasoning]** standard-library server avoids adding heavy dependencies and works identically across Python 3.8–3.14.

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **Bounded Threaded Stdlib HTTP/1.1** *(Chosen)* | One OS thread per client; hard semaphore caps | Zero extra deps; simple synchronous code; easy `sendfile` integration; great for dozens of clients | Limited to dozens of concurrent sockets; no native HTTP/2, HTTP/3, or TLS termination |
| **Async Event Loop (`asyncio` / ASGI)** | Single thread multiplexing thousands of non-blocking sockets via OS readiness APIs | Scales to thousands of idle/SSE connections with tiny RAM | Harder debugging and file I/O handling; adds external dependencies for HTTP/multipart/static serving |
| **Production Server (e.g., Gunicorn / Caddy / nginx)** | Battle-tested HTTP/2/3 + TLS front end proxying to app | Hardened protocol edge, TLS, HTTP/2 multiplexing, rich metrics | Huge install/config burden incompatible with ad-hoc desktop CLI |

- **Why Appropriate Now:** Personal sharing rarely exceeds a handful of concurrent devices, and bounded thread channels guarantee control responsiveness.
- **When Alternative Wins:** Supporting 200+ simultaneous SSE viewers or high-latency WAN multiplexing strongly favors an async event loop or HTTP/2–HTTP/3 stack.

---

### Decision 4: Server-Embedded Vanilla Web UI vs. Frontend Framework or Native Desktop App
- **Choice Made:** Zero-framework HTML/CSS/JavaScript embedded into Python responses (static dashboard files bundled into the package and substituted server-side).
- **Problem Addressed:** Deliver a responsive desktop dashboard and mobile portals with instant load times, zero external font/CDN requests (works fully offline on LAN), and zero Node.js build pipeline.
- **How It Works:** The server fills placeholders (design tokens, icons, escaped initial state JSON, PIN digits) into cached static assets and serves complete self-contained HTML pages.
- **Rationale Source:** **[Documented Motivation]** (design spec explicitly cites zero third-party CSS/JS frameworks, zero external font downloads, minimal CPU overhead during I/O).

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **Vanilla Server-Embedded HTML/CSS/JS** *(Chosen)* | Native DOM updates + SSE + inline SVG; no build step | Works completely offline; tiny download; instant startup; zero npm supply-chain risk | Manual DOM bookkeeping becomes harder to scale if UI grows much richer |
| **SPA Framework (React / Vue / Svelte)** | Client-side JavaScript app compiled via Node toolchain | Clean component state management for complex interactive UIs | Requires build pipeline, bloats package size, risks stale bundle mismatches |
| **Native Desktop App (Electron / Tauri)** | Dedicated desktop window bundling OS or Chromium webview | OS tray icons, native drag-and-drop file paths without staging copies | Massive installer size (Electron) or complex native toolchains; loses headless SSH support |

- **Why Appropriate Now:** The interface consists of three clean tabs and four simple mobile pages—perfect scope for vanilla web standards.
- **When Alternative Wins:** A Tauri-style native desktop shell would directly solve Web UI file staging (Decision 11) and add system-tray integration if desktop polish ever eclipsed CLI simplicity.

---

### Decision 5: External Reverse Tunnels vs. UPnP/NAT-PMP, WebRTC, or Self-Hosted Relay
- **Choice Made:** Delegate public reachability to user-invoked third-party tunnel tools (`cloudflared`, OpenSSH relays `localhost.run`/`pinggy.io`, `ngrok`) with fallback chains.
- **Problem Addressed:** Let a laptop behind home NAT accept incoming phone connections over cellular networks without asking users to edit routers or paying for relay servers.
- **How It Works:** QRTunnel spawns an outbound encrypted client pointing at the recipient port and parses the assigned public HTTPS URL.
- **Rationale Source:** **[Documented Motivation]** account-free public links and zero-config reachability; **[Inferred Reasoning]** avoiding self-hosted relay servers eliminates ongoing hosting cost, abuse moderation, and single-point-of-failure ownership.

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **Third-Party Reverse Tunnels** *(Chosen)* | Outbound SSH/TLS tunnel to external relay issuing HTTPS URL | Zero hosting cost; works behind restrictive carrier NAT; standard browser URL | Relay terminates TLS (sees traffic); external CLI dependencies; rate limits; brittle stdout parsing |
| **UPnP / NAT-PMP Port Forwarding** | Ask home router to open an inbound port directly to laptop | Direct peer-to-peer speed; no third-party relay sees bytes | Fails behind carrier-grade NAT / corporate Wi-Fi; no free trusted HTTPS certificate; router security risks |
| **WebRTC Peer-to-Peer** | Browser-to-browser encrypted data channels via signaling + STUN/TURN | End-to-end encrypted; direct speed when possible | Complex signaling server needed; TURN relay still costs money; browser memory limits on large files |
| **Self-Hosted QRTunnel Relay** | Project runs its own global edge relay servers | Controlled protocol, HTTP/3, end-to-end encryption possible | Ongoing infrastructure cost, bandwidth bills, DDoS/abuse burden |

- **Why Appropriate Now:** Zero infrastructure cost and works across virtually all consumer and mobile networks.
- **When Alternative Wins:** If privacy requires true end-to-end encryption over the internet, either adding an application-layer encrypted channel *through* existing tunnels or adopting a dedicated E2EE relay/WebRTC model is required.

---

### Decision 6: Uncompressed (Stored) Streaming ZIP vs. Compressed Streaming ZIP or In-Memory Archive
- **Choice Made:** Single-pass streaming ZIP using compression method `0` (stored, no compression) with data descriptors and automatic Zip64.
- **Problem Addressed:** Bundle folders and multi-file selections into one download with ~2 MB payload memory, millisecond first-byte latency, and exact upfront `Content-Length`.
- **How It Works:** Exact archive size is computed purely from filesystem metadata before reading file data; bytes stream in 1 MiB chunks with live CRC-32 checksums.
- **Rationale Source:** **[Documented Motivation]** (performance report & README explicitly justify stored method `0` as what enables exact `Content-Length` without buffering or two-pass compression).

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **Stored (Method 0) Streaming ZIP** *(Chosen)* | Uncompressed entries + manifest pre-sizing | Flat payload RAM; instant TTFB; exact `Content-Length`; low CPU; native browser progress bar | Zero compression (larger transfers for text, code, logs, CSVs) |
| **DEFLATE Streaming ZIP (Compressed)** | Compress chunks on the fly without pre-computing length | Much smaller transfers for compressible folders | Cannot know exact `Content-Length` upfront (breaks browser progress/ETA); higher CPU load |
| **In-Memory ZIP Buffer** | Assemble whole archive in RAM, then send | Simplest 10-line implementation | OOM crashes on large folders; terrible TTFB |
| **Two-Pass Compress Then Serve (Temp Disk)** | Compress to temp file first, then serve with `sendfile` | Small transfers *and* exact `Content-Length` | Doubles disk I/O; delays TTFB enormously; requires extra disk space equal to compressed size |

- **Why Appropriate Now:** Most ad-hoc mobile transfers involve already-compressed media (photos, videos, PDFs, installers) where DEFLATE saves almost nothing anyway—and local Wi-Fi is fast enough that avoiding CPU and delay wins overwhelmingly.
- **When Alternative Wins:** Sending huge text logs or SQL dumps over metered/slow cellular tunnels would benefit from an optional streaming compression mode (accepting unknown `Content-Length`).

---

### Decision 7: Strict `Content-Length` Multipart Uploads vs. Chunked / Resumable Protocols
- **Choice Made:** Accept only strict single `Content-Length` `multipart/form-data` bodies (up to 64 GiB) parsed in a stream into private same-filesystem temp storage with atomic batch commit.
- **Problem Addressed:** Support standard browser `<form>` uploads cleanly while blocking ambiguous HTTP framing, partial corrupt files, and malicious names.
- **How It Works:** Rejects chunked encoding and duplicate length headers, verifies closing boundary before publishing, computes SHA-256 while streaming, and rolls back batch on failure.
- **Rationale Source:** **[Inferred Reasoning]** security hardening in v3.9.0 prioritizes simple, unambiguous framing and atomic publication over upload resumption complexity.

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **Strict `Content-Length` Multipart + Atomic Stage** *(Chosen)* | Standard browser `FormData` upload staged privately | Works natively with HTML forms; zero protocol complexity; atomic all-or-nothing batch commit | Dropped upload restarts from byte 0; temp space needed on destination disk |
| **Resumable Chunk Protocol (e.g., TUS / Custom Slices)** | Client slices file into numbered chunks uploaded independently | Recovers dropped Wi-Fi seamlessly mid-file on multi-GB uploads | Much more complex client JS, server chunk-state storage, cleanup, and expiration logic |
| **Raw Binary `PUT` Upload** | Stream single file directly as request body | Slightly lower parsing overhead (enables Linux `splice()` idea) | One file per request; loses simple multi-file batch semantics |

- **Why Appropriate Now:** Cleanly handles typical mobile photo/document batches with strong correctness guarantees.
- **When Alternative Wins:** Users regularly uploading 5+ GB videos over unstable mobile networks need resumable chunked uploads.

---

### Decision 8: Server-Sent Events (SSE) + Polling Fallback vs. WebSockets
- **Choice Made:** Unidirectional SSE streams for live telemetry and shutdown alerts, paired with a 3-second polling fallback on recipient pages.
- **Problem Addressed:** Push live progress, newly received files, and session-close events to browsers immediately over plain HTTP without extra protocol libraries.
- **How It Works:** One long-lived HTTP response streams formatted text events fed by bounded coalescing queues with 1-second keepalives.
- **Rationale Source:** **[Documented Motivation]** performance report highlights reusing SSE to stream live progress without blob buffering; **[Inferred Reasoning]** SSE chosen over WebSockets because updates flow strictly server → browser over standard HTTP.

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **SSE + Polling Fallback** *(Chosen)* | Standard HTTP `text/event-stream` one-way push | Built into browsers (`EventSource`); zero extra server libraries; simple keepalives; proxy-friendly | One-way only; recipient download page currently ignores `progress` events |
| **WebSockets** | Upgraded bidirectional TCP message channel | Full two-way messaging; lower framing overhead for rapid chat | Requires handshake/framing library; overkill when client commands are rare HTTP POSTs |
| **Pure Short Polling** | Browser requests status JSON every 1–3 s | Stateless and trivially simple | Wastes requests while idle; lags real-time speed/progress display |

- **Why Appropriate Now:** Telemetry and close signals are purely one-way, making SSE the cleanest minimal fit.
- **When Alternative Wins:** Interactive two-way features (such as live clipboard chat, browser-to-browser signaling, or pausing/resuming transfers dynamically) would favor WebSockets.

---

### Decision 9: SQLite for History + Locked Atomic JSON for Settings
- **Choice Made:** Split durable state across two lightweight embedded mechanisms—SQLite (`history.sqlite3`) for transfer logs and advisory-locked atomic JSON (`config.json`) for credentials and hotspot settings.
- **Problem Addressed:** Handle concurrent appends and paginated queries safely in history while keeping user settings trivially simple and human-readable.
- **How It Works:** SQLite manages transactional inserts, 1,000-row retention, cursor pagination, and legacy migration; JSON uses OS file lock + temp file + `fsync` + atomic swap.
- **Rationale Source:** **[Documented Motivation]** (v3.9.0 changelog: persist recent history in SQLite with one-time JSON import and share private configuration storage).

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **SQLite (History) + Locked JSON (Settings)** *(Chosen)* | Right-sized embedded store per access pattern | ACID concurrent logs; cursor paging; readable settings; zero external DB server | Two persistence mechanisms to maintain; neither encrypts secrets at rest |
| **Flat JSON for Everything** | Rewrite full JSON list on every transfer | Zero SQL schema | Slow and race-prone under concurrent writes; harder pagination |
| **SQLite for Everything** | Store settings in a second table inside SQLite | One unified persistence engine and transaction model | Slightly less convenient for manual user inspection of config |
| **External DB (PostgreSQL / Redis)** | Separate database server process | Massive scale, replication, network access | Completely unsuitable for an ad-hoc single-user CLI tool |

- **Why Appropriate Now:** Cleanly matches the tiny, low-churn settings profile against the append-heavy concurrent history profile.
- **When Alternative Wins:** Moving settings into an OS keychain (for secrets) and consolidating non-secret preferences in one SQLite database would eliminate dual-storage maintenance and fix plaintext secret storage.

---

### Decision 10: Short 4-Digit Session PIN + Socket-Peer Rate Limiting
- **Choice Made:** Cryptographically random 4-digit PIN valid for the session, exchanged for a 24-hour cookie, rate-limited by actual TCP socket peer address (ignoring proxy forwarding headers).
- **Problem Addressed:** Stop opportunistic LAN/tunnel eavesdroppers from downloading files immediately while keeping mobile entry effortless (four numeric taps) and resisting spoofed-IP brute force.
- **How It Works:** Constant-time comparison, sliding 60-second failure window (5 peer / 50 share fails), cookie revocation on share switch/close.
- **Rationale Source:** **[Documented Motivation]** (security policy explicitly explains CSPRNG PIN, socket-peer rate limiting, and why clients behind one provider relay share a limit).

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **4-Digit PIN + Revocable Cookie + Socket-Peer Limit** *(Chosen)* | Short human code displayed on host; entered once per device | Effortless mobile UX; immune to header spoofing; works across multi-device shares | Low entropy (`10,000` codes); static across session; shared relay lockout; plaintext on LAN HTTP |
| **High-Entropy Secret Link (Token in URL Path/Fragment)** | Long random unguessable URL embedded in QR code | Zero typing; immune to brute force | Anyone who sees/forwards the QR link or relay logs gets full access (relay sees path tokens unless in `#fragment`) |
| **Single-Use One-Time PIN** | Invalidate PIN immediately after first login | Prevents second unauthorized user reusing leaked code | Breaks multi-device room sharing; awkward if user scans twice |
| **Trusting `X-Forwarded-For` Headers** | Rate-limit each forwarded IP separately | Avoids shared relay lockout | Trivially spoofed unless provider cryptographically guarantees header integrity |

- **Why Appropriate Now:** Strikes a practical convenience-vs.-defense balance for short-lived interactive personal transfers.
- **When Alternative Wins:** Sharing sensitive files over public tunnels demands higher-entropy pairing secrets (or end-to-end encryption keys placed inside URL fragments so the relay never sees them).

---

### Decision 11: Staging Copies for Web UI Send vs. In-Place Sharing for CLI/TUI Send
- **Choice Made:** Files dragged into the web dashboard are uploaded into `~/.qrtunnel/staged/`; files passed via CLI or TUI are shared directly from their original paths.
- **Problem Addressed:** Standard web browsers hide the real local filesystem path of dragged/selected files for security sandboxing, so a browser-based dashboard *cannot* tell the local server where the file lives—it must send the bytes over HTTP.
- **How It Works:** Staging reuses the multipart ingest pipeline, seeds the checksum cache immediately, protects active downloads with reader leases, and sweeps copies on stop/exit/next startup.
- **Rationale Source:** **[Inferred Reasoning]** forced by browser security sandboxing; lifecycle cleanup was explicitly documented in v3.8.5 to reclaim staging disk space safely.

| Approach | How It Works Conceptually | Advantages | Disadvantages |
| :--- | :--- | :--- | :--- |
| **Stage Web UI; Share CLI/TUI In Place** *(Chosen)* | Browser uploads bytes to temp dir; CLI reads original path | Works in any standard browser; staged copies immune to mid-share user edits; CLI uses zero extra disk | Web UI Send temporarily duplicates large files (e.g., 10 GB video needs 10 GB free disk) |
| **Native OS File Picker via Server** | Dashboard button triggers native OS dialog on host process | Zero file duplication even for huge files | Fails on headless/remote sessions; awkward cross-platform dialog threading |

- **Why Appropriate Now:** Works seamlessly in every browser without platform-specific GUI dependencies.
- **When Alternative Wins:** Sharing multi-gigabyte video libraries via the desktop dashboard on space-constrained laptops benefits greatly from CLI/TUI in-place sharing (or a native desktop shell).

---

### Decision 12: Local Python Package Distribution vs. Containers or SaaS
- **Choice Made:** Distributed as a standard Python wheel and source distribution run directly on the user's machine.
- **Problem Addressed:** Give direct access to the host's local Wi-Fi interfaces, filesystem paths, and browser without volume mounts or container networking quirks.
- **Rationale Source:** **[Documented Motivation]** (cross-platform Python package published to PyPI with CI wheel/sdist checks).
- **Trade-Off:** Avoids Docker networking headaches (bridged container IPs break LAN discovery completely!), at the cost of requiring a local Python environment.

---

## Part II — Honest Evaluation of the Current System (v3.9.0)

No honest architecture review pretends every choice is flawless. Below are the concrete weaknesses, gaps, and technical debts verified in the current repository.

### A. Architectural Limitations & Coupling

| Issue | Consequence | Underlying Cause | Realistic Conceptual Improvement |
| :--- | :--- | :--- | :--- |
| **Single handler class serves both admin and recipient listeners** | High cognitive load; a future refactor could accidentally place a privileged route on the wrong branch | Evolved incrementally from a single-listener server into dual listeners | Split into two tiny focused handler classes sharing small response helpers |
| **Legacy singleton & class-attribute fallback path retained** | Dual code paths increase drift risk (already caused subtle checksum-logging omission when session isn't bound) | Backward compatibility for older embedded callers/tests | Migrate remaining tests to isolated session contexts and retire class-level fallbacks |
| **Global staging root in startup GC vs. session-scoped config dir** | Custom config directories aren't swept by startup GC | GC utility reads default global constant instead of accepting a root parameter | Pass explicit staging root into startup/manual GC |
| **Unreachable random-port fallback in default Web UI** | Always collides on `6969` if two dashboards launch without `--port`, contradicting README | Argument parser assigns default `6969` before checking whether to pick a random port | Keep parsed default unset so default Web UI truly selects an available port (or update docs) |
| **Regex parsing of third-party tunnel CLI logs** | Fragile against upstream wording changes in `cloudflared` / `localhost.run` / `pinggy` | External CLIs lack a universal structured RPC API | Prefer machine-readable flags where providers offer them; keep golden-output tests |

### B. Potential Correctness & UX Issues

| Issue | Consequence | Underlying Cause | Realistic Conceptual Improvement |
| :--- | :--- | :--- | :--- |
| **No idempotency keys on upload** | Retrying an upload whose `200` receipt dropped duplicates the file as `name (1).ext` | Each `POST` treated as independent new upload | Generate a per-batch client token so retries return the prior receipt instead of duplicating |
| **History gaps for ZIPs & legacy handler path** | ZIP downloads show no SHA-256; non-bound legacy handler omits SHA-256 | Whole-archive streaming skips SHA-256; fallback branch didn't forward digest arg | Forward digest uniformly; optionally compute archive SHA-256 on the fly during ZIP write (or label explicitly as N/A) |
| **Deep-link `/receive#history` overridden** | Always opens Receive tab instead of History tab | Client initialization prioritizes server-rendered default tab over `#history` hash | Let explicit URL hash take precedence over route default |
| **Send tab displays Receive directory name** | Confusing metadata label when sharing staged files from elsewhere | Dashboard renderer reuses `receive_dir.name` for both tabs | Show `"Temporary stage"` or `"In-place CLI"` on the Send tab |
| **Hard-crash temp dirs left in receive directory** | Repeated power outages leak hidden `.qrtunnel-upload-*` folders in user folders | Startup GC only scans `~/.qrtunnel/staged/` | Maintain a lightweight ledger of active upload temp paths (or delete stale `.qrtunnel-upload-*` explicitly in `clean`) |

### C. Security & Reliability Weaknesses

| Issue | Consequence | Underlying Cause | Realistic Conceptual Improvement |
| :--- | :--- | :--- | :--- |
| **Plaintext HTTP on LAN Wi-Fi** | Passive eavesdroppers on open/shared Wi-Fi can capture files, PIN, and cookies | Browsers reject untrusted self-signed HTTPS certs with scary warnings | Layer optional browser-compatible encryption or clearly warn users on untrusted Wi-Fi |
| **Provider-terminated TLS on public tunnels** | Third-party relay can technically inspect traffic | Relay terminates HTTPS before forwarding plain HTTP to local port | Add optional end-to-end encrypted envelope (key passed via URL `#fragment`, never sent to relay) |
| **No encryption at rest for local secrets** | Any process running as the user (or disk backup) can read ngrok token, hotspot password, and SSH key | Plain JSON file and unencrypted Ed25519 key | Use OS keychain/credential manager when available; explicitly enforce `0o700` on *all* `~/.qrtunnel` paths |
| **No mid-session tunnel auto-reconnect** | If an SSH/Cloudflare relay drops mid-session, remote access silently breaks | No background tunnel health probe/supervisor | Add lightweight health check + optional auto-reconnect (notifying dashboard via URL update) |
| **Shared lockout behind public relays** | One attacker guessing 5 wrong PINs locks out all legitimate remote users for 60 s | Deliberate choice to ignore untrusted forwarding headers | Pair longer secret URL fragment (or device confirmation) with PIN so remote attackers cannot even reach the PIN prompt |
| **Static reusable session PIN** | Anyone who obtains the PIN retains access for the full share lifetime | Convenience for multi-device sharing | Offer an optional single-use PIN or short expiration window flag |
| **No `fsync` on published uploaded files** | Theoretical risk of metadata/data loss on sudden power cut before OS flush | Relies on OS journaling filesystem defaults | Flush file descriptor (and parent dir on POSIX) before confirming upload receipt |
| **Legacy `history.json` kept after migration** | Stale plaintext copy of historical filenames lingers on disk | Migration reads without deleting or archiving source | Prompt user or remove/rename legacy file once migration verifies cleanly |

### D. Incomplete / Dormant Features & Documentation Drift

- **Smart Mode (LAN + WAN auto-routing):** Documented as active in README/CHANGELOG, yet only dormant helpers remain (unused LAN/public/IPv6 network probes, unused same-LAN handler method, and unauthenticated `/ping` GIF endpoint with wildcard CORS/Private-Network headers).
- **Client download SSE progress:** Server emits `progress` events to authenticated recipients, but the client download page ignores them (displays a static browser-downloads notice).
- **Host Receive telemetry:** Backend transmits speed, byte counts, and ETA for incoming uploads; the Receive dashboard card renders only label, percentage, and progress bar.
- **Unreferenced helpers:** Unused local-request check, unused ngrok token verifier, and legacy browser wrapper functions linger in the codebase.
- **Documentation drift:** README, DESIGN, PERFORMANCE, CHANGELOG (3.8.6), ISSUES (6-digit vs. 4-digit PIN), CONTRIBUTING, and SETUP_GUIDE contain stale claims, and the README TUI screenshot is missing from the working tree.

### E. Unnecessary Complexity Check
Overall, QRTunnel is **remarkably disciplined and low-bloat** for what it accomplishes. The only pockets of avoidable complexity are:
1. The **dual legacy + isolated session paths** (carrying backward compatibility inside the core request handler).
2. **Dormant Smart Mode remnants** (creating confusion for new contributors and exposing an unneeded `/ping` endpoint).
3. **Dual persistence formats** (both JSON and SQLite inside the same `~/.qrtunnel/` directory, plus leftover legacy JSON).

---

## Part III — Necessity-Prioritized Redesign Roadmap

If QRTunnel needed to evolve toward substantially greater usage or stronger engineering guarantees, improvements should follow **concrete necessity**, not hype:

### Priority 0 — Immediate High-Value Cleanup *(Low Effort, High Clarity)*
1. Split the single request handler into dedicated **Admin Handler** and **Recipient Handler** classes sharing small helper utilities.
2. Delete dormant Smart Mode code (or explicitly ship it as an opt-in tested feature) and remove the unused legacy singleton fallback path.
3. Align every document with v3.9.0 reality, fix `/receive#history` precedence, fix the Send tab directory label, fix the unreachable default Web UI random port, and enforce explicit `0o700` on every `~/.qrtunnel` subdirectory.
4. Either wire recipient SSE `progress` events into the download UI or stop emitting unused traffic.

### Priority 1 — Stronger Security & Privacy Guarantees *(If Sharing Sensitive Data)*
1. **End-to-end encryption over untrusted relays & open Wi-Fi:** Encrypt file payloads using a symmetric key encoded in the QR URL's `#fragment` (which browsers never transmit to HTTP servers or relays). The relay and network sniffers see only opaque ciphertext.
2. **OS Keychain integration:** Move ngrok tokens and hotspot passwords out of plaintext JSON into platform keychains where available.
3. **Optional single-use PIN & confirmation prompt:** Let users choose stricter one-shot sessions for sensitive documents.

### Priority 2 — Higher Reliability on Flaky Networks & Huge Files *(If Usage Intensifies)*
1. **Resumable chunked uploads + client idempotency tokens:** Eliminate wasted restarts on multi-GB mobile uploads and eliminate duplicate `file (1).ext` artifacts on lost receipts.
2. **Tunnel supervisor with health probes:** Detect mid-session relay drops and automatically re-establish or clearly alert the host.
3. **Optional streaming compression toggle:** Let users pick compressed streaming (accepting unknown `Content-Length`) when pushing huge text/log trees across slow WAN links.
4. **Explicit durability flush (`fsync`)** on committed uploads and optional garbage-collection ledger for upload temp dirs.

### Priority 3 — Major Scale or Enterprise Multi-User Shift *(Only If Product Scope Changes)*
*Do **not** adopt these for a personal CLI utility—only if QRTunnel becomes a fleet/company transfer platform:*
1. **Native single-binary rewrite (Go or Rust)** or **async HTTP/2–HTTP/3 server** to remove Python runtime prerequisites, eliminate GIL contention, and scale to hundreds/thousands of concurrent sockets.
2. **Self-hosted relay / WebRTC TURN cluster** to remove third-party relay bandwidth caps and trust dependencies.
3. **Structured JSON logging, metrics, and audit forwarding** for compliance and operations teams.

---

## Part IV — Architecture Defense Questions & Hypothetical Redesign Scenarios

### Architecture Defense Questions
Use these to practice critically defending—*and honestly critiquing*—QRTunnel's design:

1. **Defending the Monolith:** *"Why didn't the authors split QRTunnel into a separate authentication service, transfer service, and UI backend?"*
2. **Critiquing the PIN:** *"A 4-digit PIN only has 10,000 combinations. Is QRTunnel insecure, or is that trade-off defensible given its layered controls and stated threat model? What single threat breaks it completely?"*
3. **Defending Stored ZIP:** *"Compressing files saves bandwidth—why on earth would a file-sharing tool intentionally disable compression?"*
4. **Critiquing Dual Persistence:** *"Why does QRTunnel use both JSON and SQLite? Would you keep that split or unify it?"*
5. **Defending Socket-Peer Rate Limiting:** *"Your current rate limiter lets one stranger lock out legitimate remote users on the same Cloudflare tunnel. Why did the authors deliberately accept that flaw?"*
6. **Spotting Doc-vs-Code Risk:** *"Why is keeping dormant Smart Mode code and outdated README claims an architectural problem—not just a cosmetic typo?"*

### Hypothetical Redesign Scenarios
For each scenario below, propose the **minimal justified changes** to QRTunnel's architecture (resist over-engineering!):

1. **Scenario A — Hospital Transferring Regulated Patient Records:**
   A clinic wants doctors to share sensitive PDFs between tablets and workstations over hospital Wi-Fi and occasional remote connections. Which **current guarantees fail compliance**, and which Priority 1 changes are mandatory before use?
2. **Scenario B — University Professor Sharing a 2 GB Dataset to 120 Students Simultaneously:**
   The professor scans QRTunnel's QR code onto a lecture-hall projector. What breaks **immediately** at `t = 10 seconds` with the current architecture (list at least 3 exact bottlenecks/limits), and how would you redesign delivery?
3. **Scenario C — Field Journalists Uploading 4 GB Raw Videos Over Flaky Satellite Wi-Fi:**
   Connections drop every 3 minutes. Why does QRTunnel's **Receive** pipeline frustrate them right now, and what specific protocol/storage additions solve it?
4. **Scenario D — Non-Technical Corporate Users on Locked-Down Laptops:**
   Users cannot install Python, `cloudflared`, or `ngrok`, and IT forbids external unverified relays. Which deployment, packaging, and tunneling decisions from Part I must change?

### Brief Guidance Notes
- *Scenario A:* Plaintext LAN HTTP, provider-terminated TLS, static reusable PIN, unencrypted local secrets, and lack of tamper-evident audit logging all fail. Mandatory changes: true E2EE, strong auth/single-use codes, OS keychain, encrypted/verified audit trail (or a managed clinical solution instead).
- *Scenario B:* `48` total client cap (`503`), `16` transfer lane cap (`503`), shared 5-fail relay lockout if tunneled, single Wi-Fi AP / relay bandwidth saturation, GIL contention on simultaneous ZIP CRC-32, and one 4-digit PIN shared across 120 people. Redesign: async/compiled HTTP server, higher/horizontal distribution (CDN/object storage signed URLs or multicast/local mirror), no 16-transfer ceiling.
- *Scenario C:* No resumable uploads (every drop restarts from byte `0`), no idempotency tokens (lost receipts duplicate multi-GB videos), no background tunnel reconnect. Redesign: sliced resumable upload protocol with server-side chunk assembly, idempotency token, and tunnel health supervisor.
- *Scenario D:* Replace Python package with a signed static native binary (Go/Rust), eliminate third-party CLI dependencies, and replace public third-party relays with an IT-approved internal relay server with corporate TLS/identity.

