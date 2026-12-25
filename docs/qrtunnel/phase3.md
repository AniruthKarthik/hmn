# QRTunnel — Phase 3: Software Architecture From the Ground Up

> **About This Guide**
> This document teaches the complete software architecture of **QRTunnel** through responsibilities, boundaries, communication channels, and information flow—not through source code or folder layouts. Every specialized architectural term is explained on first use so you can build an accurate mental model without inspecting the repository or having prior system-design training.
>
> All file paths, module names, and exact code-level verification anchors are intentionally isolated in **Section 12 (Verification & Repository Mapping)** at the end so the architectural narrative stays uninterrupted.

---

## 1. The Simplest Possible Picture (Level 0: System Context)

Before looking inside the system, step back and treat QRTunnel as a single black box. What goes in, what comes out, who interacts with it, and what outside systems does it depend on?

```mermaid
flowchart LR
    Owner["Host Owner (Person at Computer)"]
    Recipient["Recipient (Person on Phone or Remote Device)"]
    Box["QRTunnel (Running on Host Computer)"]
    Disk["Host Local Storage (User Files, Settings, History, Temp Space)"]
    TunnelNet["Optional External Tunnel Services (Cloudflare, SSH Relays, ngrok)"]

    Owner -->|"Choices, files to share, save folder, PIN, stop command"| Box
    Box -->|"QR code, 4-digit PIN, live dashboard, terminal output"| Owner

    Recipient -->|"QR scan, 4-digit PIN, download request, or uploaded files"| Box
    Box -->|"Login page, file list, single files, ZIP archives, upload receipt"| Recipient

    Box <-->|"Reads shared files; saves received files, settings & history"| Disk
    Box <-->|"Optional outbound encrypted tunnel (public modes only)"| TunnelNet
    TunnelNet <-->|"HTTPS requests & file bytes relayed across internet"| Recipient
```

At this altitude, QRTunnel has only two human actors and two external boundaries:

- **The Host Owner** sits at the computer running QRTunnel. They supply the files to share (or a folder to receive into), pick a connectivity mode and port, read the generated Quick Response (QR) code and four-digit Personal Identification Number (PIN), monitor progress, and decide when to end the session.
- **The Recipient** uses a standard web browser on another device (typically a smartphone). They never install QRTunnel. They scan the QR code, enter the four-digit PIN, and either download files or upload files back.
- **Host Local Storage** holds the user's real files, a small private folder for settings, a local history database, and temporary staging space.
- **Optional External Tunnel Services** participate *only* when the owner explicitly selects a public mode. In local-network mode, no external internet service is touched at all.

Everything inside the rest of this document unpacks what happens inside that central box.

---

## 2. Overall Architecture and Architectural Patterns

QRTunnel is a **modular monolith**—a single running application divided internally into well-defined, single-purpose logical components that collaborate directly in memory, rather than a collection of separate network services (microservices) talking over the network.

Why choose a modular monolith here? A personal file-sharing utility must start in under a second, run with minimal dependencies on Linux, macOS, and Windows, and shut down cleanly without leaving background servers behind. Splitting it into separate deployable services would add deployment complexity, network overhead, and failure modes with zero benefit.

Within that single process, the architecture combines seven recognizable design patterns:

1. **Control Plane / Data Plane Separation (Dual-Listener Architecture):** The system splits traffic into two physically distinct network listeners. The *control plane* handles private owner actions (choosing files, changing ports, viewing history, stopping the session) and listens solely on the computer's loopback address (`127.0.0.1`), which external devices cannot reach. The *data plane* handles recipient traffic (login, file listing, downloads, uploads) and listens on all network interfaces (`0.0.0.0`) so phones or tunnel relays can reach it.
2. **Session-Scoped Shared Context:** Rather than scattering global variables across the program, one central session coordinator owns all live state for a running transfer session—active mode, port, PIN, authentication tokens, staged files, progress metrics, server handles, and history access.
3. **Layered Presentation Separation:** User-facing web pages and dashboard assets are separated from network routing and file transfer mechanics. The transport layer decides *what* to send and *whether* it is allowed; the presentation layer renders *how* it looks.
4. **Publish–Subscribe Event Broadcasting:** Whenever transfer progress, active mode, newly received files, or shutdown state changes, the session coordinator publishes an event into bounded per-subscriber queues. Connected browsers receive those updates through Server-Sent Events (SSE) without repeatedly polling.
5. **Strategy Pattern with Ordered Fallback Chain:** Public connectivity hides three very different tunnel providers behind one unified tunnel manager. Callers simply ask for a mode; the manager executes an ordered fallback chain (for example, trying one provider, then a backup provider, then the local network if reachable) and reports which route actually succeeded.
6. **Stage-Then-Publish (Atomic Commit with Rollback):** Untrusted incoming files (both remote uploads and files dragged into the host dashboard) are never written directly into their final location. They stream into private temporary staging first, pass validation, and then commit atomically—rolling back only the failed batch if anything breaks.
7. **Transactional Rebinding with Drain-and-Retire:** Switching ports or modes builds and verifies the *new* listener and tunnel *before* stopping the old ones. Once committed, the old listener stops accepting new transfers, lets in-flight transfers finish, and only then releases its socket and previous tunnel.

---

## 3. Logical Components vs. Independently Running Processes

A common beginner mistake when reading architecture diagrams is assuming every box represents a separate running program or server. In QRTunnel, **almost every component lives inside one Python process**, while only a few external pieces run as separate operating-system processes or remote machines.

| Thing | Logical Component or Separate Process/Machine? | Where It Runs |
| :--- | :--- | :--- |
| Session Launch & Orchestration, Host Control & Recipient Request Handling, Session Coordinator, Authentication, Single-File Transfer, Streaming Archive, Multipart Upload, Connectivity Manager, Local Persistence, Presentation Renderers, Terminal Interface | **Logical components inside ONE process** (sharing memory via multiple threads) | Host computer (single QRTunnel Python process) |
| Tunnel client executable (OpenSSH client, Cloudflare tunnel client, or ngrok agent) | **Separate child process** (optional, spawned only in public modes) | Host computer (managed by QRTunnel) |
| Host Web Browser (dashboard window) | **Separate desktop process** (optional, launched unless suppressed) | Host computer |
| Recipient Web Browser | **Separate process on another device** | Recipient phone, tablet, or laptop |
| Public Tunnel Relay (`localhost.run`, `pinggy.io`, Cloudflare edge, ngrok cloud) | **External remote infrastructure** (third-party machines on the internet) | Third-party cloud providers |

There are **no Docker containers, no message brokers, no external database servers, and no backend cloud services operated by QRTunnel itself**.

---

## 4. Progressive Internal Architecture (Level 1 → Level 2)

### Level 1: The Two-Listener Runtime Split

Opening the black box slightly reveals why QRTunnel is structured around two separate listening endpoints feeding one shared session core inside a single host process.

```mermaid
flowchart TB
    subgraph HostMachine["Host Computer"]
        BrowserUI["Host Browser Process (Dashboard Window)"]
        subgraph QRProc["Single QRTunnel Process"]
            AdminListener["Admin / Control Listener (127.0.0.1, ephemeral port)"]
            RecipListener["Recipient / Data Listener (0.0.0.0, configured port)"]
            SessionCore["Shared Session Coordinator (State, Auth, Locks, Event Bus)"]
        end
        ChildTunnel["Optional Tunnel Child Process (SSH / cloudflared / ngrok)"]
        Storage["Local Disk (User Files, Config, SQLite History, Staging)"]
    end

    Phone["Recipient Device (Phone Browser)"]
    Relay["Optional Public Relay (Remote Internet Servers)"]

    BrowserUI <-->|"HTTP + SSE (loopback only, admin cookie & origin check)"| AdminListener
    AdminListener <-->|"In-memory control calls & state snapshots"| SessionCore
    RecipListener <-->|"Auth checks, transfer leases, progress updates"| SessionCore
    SessionCore <-->|"File reads/writes, SQLite queries, locked config"| Storage

    Phone <-->|"LAN HTTP (same Wi-Fi)"| RecipListener
    Phone <-->|"HTTPS (public mode)"| Relay
    Relay <-->|"Forwarded HTTP"| ChildTunnel
    ChildTunnel <-->|"Local loopback HTTP"| RecipListener
```

Notice the critical security boundary: **even when a public tunnel exposes the recipient listener to the entire internet, the tunnel points solely at the recipient listener's port**. The admin listener lives on a completely different loopback-only port, making host controls unreachable over both the local network and the public internet.

### Level 2: Major Logical Subsystems and Dependencies

Zooming in one more level shows the 11 major logical subsystems inside the QRTunnel process and how dependencies flow cleanly downward from user-facing orchestration toward transfer engines, connectivity, and storage.

```mermaid
flowchart TD
    Orch["1. Entry & Lifecycle Orchestrator"]
    TUI["2. Interactive Terminal Interface"]
    HTTP["3. HTTP Transport & Request Router (Dual-Listener)"]
    Session["4. Session Coordinator & Event Broker"]
    Auth["5. Recipient Authentication Gate"]
    Single["6. Single-File Download Engine"]
    Archive["7. Streaming Archive (ZIP) Engine"]
    Ingest["8. Multipart Upload & Staging Engine"]
    UI["9. Presentation & QR Rendering Layer"]
    Conn["10. Network Discovery & Tunnel Manager"]
    Store["11. Local Persistence & Audit History"]

    Orch -->|"launches picker"| TUI
    Orch -->|"initializes & governs shutdown"| Session
    Orch -->|"starts admin & recipient listeners"| HTTP
    Orch -->|"starts initial tunnel (CLI/TUI)"| Conn
    Orch -->|"launches browser & prints QR"| UI

    HTTP -->|"reads/mutates state, leases, events"| Session
    HTTP -->|"verifies PIN & cookies"| Auth
    HTTP -->|"delegates file downloads"| Single
    HTTP -->|"delegates folder/multi ZIP"| Archive
    HTTP -->|"delegates uploads & dashboard staging"| Ingest
    HTTP -->|"renders HTML pages & QR SVG"| UI
    HTTP -->|"rebinds tunnels on mode/port change"| Conn

    Session -->|"owns PIN & token state"| Auth
    Session -->|"owns transfer history handle"| Store
    Session -->|"tracks merged byte ranges"| Single
    Session -->|"stops active tunnel on close"| Conn

    Single -->|"reads cached/computed SHA-256"| Store
    Ingest -->|"stores computed SHA-256"| Store
    Conn -->|"reads ngrok token & hotspot config"| Store
    Archive -->|"shares file-identity safety rules"| Single
```

Notice there are **no circular operational loops** at the subsystem level: entry orchestration sets everything up, the HTTP router dispatches incoming requests to specialized engines, the session coordinator acts as the single hub for live state and lifecycle events, and storage sits at the base.

---

## 5. Deep Dive: Every Major Component

Below is a responsibility-by-responsibility profile of all 11 logical subsystems.

### 5.1 Entry & Lifecycle Orchestrator
- **What it is:** The outer shell of the application that interprets how the user invoked QRTunnel and controls its birth and clean death.
- **Why it exists:** Users can run QRTunnel in several ways—default web dashboard, interactive terminal picker, direct send/receive commands, history inspection, temporary-file cleanup, or interactive provider setup. One coordinator must validate inputs early, choose the right startup sequence, handle termination signals, and guarantee cleanup no matter how the program exits.
- **Responsibilities owned:** Command-line parsing (including shorthand port flags and preserving numeric filenames), upfront verification that shared paths exist and upload folders are writable, startup garbage collection of abandoned staging folders, generating the initial four-digit PIN, spawning listeners, launching the local browser when appropriate, printing terminal QR codes or links, waiting for quit keys/expiration timers/shutdown signals, and triggering guaranteed teardown.
- **Information received:** Command-line arguments, environment variables (such as graphics display presence on Linux), terminal keyboard input, and termination signals.
- **What it produces or changes:** An initialized session coordinator, running listener threads, an optional initial tunnel, terminal status banners, and clean shutdown on exit.
- **Interacts with:** Interactive Terminal Interface, Session Coordinator, HTTP Transport, Network Discovery & Tunnel Manager, Presentation & QR Layer, and Local Persistence (for cleanup, history printing, and setup).
- **What happens if removed:** The program has no starting point, cannot parse user intent, cannot verify inputs before opening sockets, and leaves running listeners, child tunnel processes, or temporary files dangling on exit.

### 5.2 Interactive Terminal Interface
- **What it is:** A self-contained, arrow-key-driven terminal workflow spanning five screens (action choice, file picker with live search filter, tunnel mode selector, port selector, and confirmation summary).
- **Why it exists:** Users working inside headless servers, remote Secure Shell (SSH) sessions, or keyboard-first terminals need an intuitive way to browse folders and select multiple files without opening a graphical browser.
- **Responsibilities owned:** Placing Unix terminals into raw single-key mode (and restoring them safely on exit), directory traversal with scrolling, live substring filtering, multi-file and folder selection, mode/port entry validation, and final launch confirmation.
- **Information received:** Raw keystrokes from the terminal and directory listings from the local filesystem.
- **What it produces or changes:** Either a cancellation signal or a confirmed transfer specification (direction, chosen file paths, tunnel mode, and resolved port).
- **Interacts with:** Entry & Lifecycle Orchestrator (which takes its confirmed output and launches the server) and the port-selection helper.
- **What happens if removed:** Users still have the web dashboard and direct command-line flags, but lose interactive terminal browsing and visual file picking.

### 5.3 HTTP Transport & Request Router (Dual-Listener)
- **What it is:** A threaded HTTP/1.1 server framework paired with a single request handler whose routing logic cleanly partitions traffic into two isolated surfaces: the private loopback **admin listener** and the externally reachable **recipient listener**.
- **Why it exists:** All browser and transfer-client interactions speak HTTP. Combining bounded concurrency, socket tuning, strict security checks, and clean routing in one place ensures every request obeys identical framing, timeout, and isolation rules.
- **Responsibilities owned:** Accepting TCP connections with timeouts and `TCP_NODELAY`; enforcing hard concurrency ceilings (48 total clients, 16 file transfer/staging slots, 8 live event stream slots); rejecting excess load with `503 Service Unavailable`; enforcing strict admin-listener host, cookie, and origin checks; dispatching recipient downloads, ZIP streams, login attempts, uploads, and live event streams; executing transactional port/mode rebinding with rollback; and suppressing harmless broken-pipe disconnect noise.
- **Information received:** Incoming HTTP requests (method, path, headers, cookies, query parameters, bodies) from the host browser or recipient devices.
- **What it produces or changes:** HTTP responses (HTML pages, JSON API payloads, Server-Sent Event streams, single-file streams, ZIP archives, cookies, error codes), staged share transitions, and listener lifecycle changes (starting candidates, draining and retiring old listeners).
- **Interacts with:** Session Coordinator, Recipient Authentication Gate, Single-File Download Engine, Streaming Archive Engine, Multipart Upload Engine, Presentation & QR Layer, Tunnel Manager, and Local Persistence.
- **What happens if removed:** No browser—neither the owner's dashboard nor a recipient's phone—can communicate with QRTunnel at all.

### 5.4 Session Coordinator & Event Broker
- **What it is:** The stateful heart of a running session: an in-memory coordinator holding all live configuration, synchronization locks, staging leases, server references, and live event queues.
- **Why it exists:** Multiple threads (HTTP handlers, background tunnel managers, heartbeat watchdogs, terminal keyboard loops) operate simultaneously. Without a single thread-safe owner of session state, concurrent edits would race, deleted staging files would crash active downloads, and different listeners could disagree on what is currently shared.
- **Responsibilities owned:** Tracking immutable snapshots of active transfer settings (shared paths, direction, addresses); incrementing a session revision number to catch conflicting simultaneous changes; serializing share/port/mode transitions; managing staged-directory reader leases and deferred deletion; maintaining per-subscriber bounded coalescing event queues and broadcasting state, progress, received-file, and close events; running the idle heartbeat watchdog (60-second silence timeout when no transfers are active); and coordinating ordered shutdown of tunnels, servers, and staging directories.
- **Information received:** Initialization parameters, heartbeats, transfer progress samples, received-file notifications, close requests (from browser, terminal, or watchdog), and staging registration/lease requests.
- **What it produces or changes:** Consistent state snapshots, monotonic event sequence numbers, live Server-Sent Event messages, shutdown signals, and safe staging cleanup.
- **Interacts with:** Entry Orchestrator, HTTP Router, Recipient Authentication Gate, Single-File Download Engine (range tracker ownership), Tunnel Manager (holding and stopping the active tunnel), and Local Persistence (holding the session's history store).
- **What happens if removed:** Threads lose a single source of truth; authentication, listeners, progress updates, staging cleanup, and clean shutdown all fall out of sync.

### 5.5 Recipient Authentication Gate
- **What it is:** An in-memory access-control guard dedicated to verifying the four-digit PIN and managing recipient session tokens for a single running share.
- **Why it exists:** A short human-friendly PIN has only 10,000 combinations, so it must be protected against rapid guessing, timing leaks, stale reuse across shares, and unbounded memory growth.
- **Responsibilities owned:** Validating that the PIN is exactly four digits; comparing guesses in constant time; tracking failed attempts per socket peer (5 failures per 60 seconds) and across the entire share (50 failures per 60 seconds); generating long random session tokens (capped at 256 active tokens, 24-hour lifetime); verifying incoming cookies; and immediately clearing all failures and tokens whenever the share resets, changes, or closes.
- **Information received:** Active PIN, login attempts paired with the caller's socket peer address, and incoming recipient session cookies.
- **What it produces or changes:** Authorization outcomes (`303` with new token, `403` wrong code, `429` rate-limited/capacity full, `503` no active share) and boolean token validity checks.
- **Interacts with:** Session Coordinator (which owns and resets it) and HTTP Router (which invokes it on login, page views, downloads, uploads, and recipient event streams).
- **What happens if removed:** Anyone who discovers the local IP address or public tunnel URL can immediately download shared files or flood the host's receive folder with uploads without entering any PIN.

### 5.6 Single-File Download Engine
- **What it is:** A specialized file-reading and delivery engine built for safe, high-throughput, resumable transfers of individual regular files.
- **Why it exists:** Streaming a multi-gigabyte file reliably across phones and download accelerators demands safeguards against non-regular files (such as named pipes), mid-transfer file edits, slow sockets, unsupported zero-copy filesystems, and duplicate completion logs during parallel byte-range downloads.
- **Responsibilities owned:** Opening only regular files with non-blocking descriptors; capturing a composite file-identity fingerprint (device, inode, size, modification and metadata timestamps); parsing single HTTP byte-range headers (`bytes=start-end`, suffixes, open ends, unsatisfiable bounds); transferring 1-megabyte chunks via Linux zero-copy `sendfile` with automatic fallback to buffered reads from the exact offset already written; verifying the file did not change during delivery; and tracking merged completed byte ranges per recipient and file version (up to 256 keys, 256 intervals per key, 15-minute lifetime).
- **Information received:** Target file path, optional HTTP `Range` header, socket file descriptor and timeout, and progress callbacks.
- **What it produces or changes:** File bytes streamed straight to the HTTP socket, progress notifications, and completion flags indicating whether a ranged download has covered every byte for the first time.
- **Interacts with:** HTTP Router, Session Coordinator (which stores the range tracker), and Local Persistence/Checksum Cache (for post-download SHA-256 verification).
- **What happens if removed:** Individual file downloads break entirely—or, if replaced with naive whole-file reads, large files exhaust memory, drop zero-copy speed, and lose resume/parallel-download support.

### 5.7 Streaming Archive (ZIP) Engine
- **What it is:** An on-the-fly packager that turns one or more files and nested directories into a standard uncompressed (stored-mode) ZIP stream with exact upfront size calculation.
- **Why it exists:** Browsers expect a single response body per download and display reliable progress only when given an exact `Content-Length`. Building large ZIPs in memory causes out-of-memory crashes and long startup delays.
- **Responsibilities owned:** Enumerating selected roots strictly once while skipping nested symbolic links; preserving empty directories; disambiguating duplicate or platform-unsafe entry names; capturing file-identity metadata (opening descriptors on Windows for metadata consistency); calculating exact archive size including automatic Zip64 extensions past 4 gigabytes or 65,535 entries; and streaming local headers, 1-megabyte payload chunks, live CRC-32 checksums, data descriptors, central directory records, and end-of-central-directory footers while aborting cleanly if any source file changes mid-stream.
- **Information received:** List of shared root paths, output socket stream, and progress callback.
- **What it produces or changes:** An exact archive manifest (entry list, Zip64 flag, byte offsets, total length) and a valid ZIP byte stream written directly to the client socket.
- **Interacts with:** HTTP Router (for full-share, selected-subset, and single-directory downloads) and Single-File Download Engine (reusing regular-file opening and identity-verification primitives).
- **What happens if removed:** Users can no longer download folders, click "Download Selected (.zip)", or bundle multiple shared files in one request.

### 5.8 Multipart Upload & Staging Engine
- **What it is:** A strict streaming ingest pipeline that accepts one or many uploaded files inside a single HTTP `POST` request, stores them privately while verifying framing, and publishes the finished batch atomically.
- **Why it exists:** Both **Receive** mode (remote phone uploading to host) and Web UI **Send** mode (owner's browser staging selected files onto the server) receive untrusted multipart streams that could be truncated, oversized, maliciously named, or collide with existing files.
- **Responsibilities owned:** Enforcing exact single `Content-Length` headers (no chunked transfer encoding, max 64 gigabytes, max 4,096 files) and valid multipart boundaries; streaming file parts in 256-kilobyte read chunks into private temporary files inside the target directory (1-megabyte write buffer) while computing SHA-256 hashes incrementally; validating the closing multipart boundary and rejecting incomplete bodies; normalizing filenames (stripping paths, rejecting illegal/control characters, trailing dots/spaces, overly long names, and Windows reserved device names); committing files atomically via hard-linking on Unix-like systems or renaming on Windows with numbered collision suffixes; and rolling back only the current batch if publication fails.
- **Information received:** HTTP request stream, headers, declared length, destination directory, file-count limit, and optional progress callback.
- **What it produces or changes:** Validated published files on disk (with non-colliding names), computed SHA-256 hex digests, and progress updates; or clean removal of all temp artifacts on error.
- **Interacts with:** HTTP Router (used for both recipient uploads and host dashboard staging) and Local Persistence/Checksum Cache (pre-populating upload/staged SHA-256 digests so no disk re-read is needed).
- **What happens if removed:** QRTunnel loses both Receive mode and the ability to stage files from the web dashboard.

### 5.9 Presentation & QR Rendering Layer
- **What it is:** A zero-framework rendering layer that produces all host dashboard HTML/CSS/JavaScript, recipient web pages (login, download, upload, success receipt, session-closed watcher), terminal QR graphics, and inline SVG QR codes.
- **Why it exists:** Separating visual design, design tokens, escaping rules, and browser-side behavior from HTTP routing keeps server logic readable and guarantees consistent styling and safe text escaping across every screen.
- **Responsibilities owned:** Loading packaged static dashboard assets with in-memory caching; embedding design tokens, icons, escaped workspace metadata, and escaped initial JSON state into the dashboard page; rendering mobile-friendly recipient screens with retry-friendly upload controls and selective ZIP links; rendering the recipient session-closed overlay (SSE `close` listener plus 3-second status-polling fallback); and converting target URLs (or Wi-Fi credentials) into scannable terminal text or inline SVG QR codes.
- **Information received:** Current session state, active URLs, PIN digits, file manifests, error messages, upload receipt lists, and static packaged assets.
- **What it produces or changes:** Complete UTF-8 HTML documents (with embedded CSS/JS) and QR SVG/ASCII output.
- **Interacts with:** Entry Orchestrator (terminal QR & SVG generation, browser opening) and HTTP Router (serving host dashboard and recipient pages).
- **What happens if removed:** Humans cannot visually scan QR codes or interact with either the desktop dashboard or mobile browser pages; only raw programmatic HTTP requests would remain.

### 5.10 Network Discovery & Tunnel Manager
- **What it is:** The connectivity subsystem that identifies usable local network addresses and manages the lifecycle of optional public reverse tunnels across multiple providers.
- **Why it exists:** Crossing from private Wi-Fi to the public internet requires completely different mechanisms depending on available tools, user credentials, and network conditions. Isolating subprocess management, output parsing, timeouts, cancellation, and fallback policies keeps the HTTP server blissfully unaware of how traffic reaches its port.
- **Responsibilities owned:** Discovering physical LAN IPv4 addresses and interface subnet prefixes (ignoring virtual container/VPN interfaces, falling back to a routing probe and hostname lookup); evaluating whether two private addresses share a LAN prefix; spawning and monitoring tunnel child processes (`cloudflared`, OpenSSH) with ANSI-stripping line readers and deterministic terminate-then-kill cleanup; managing reference-counted ngrok agents via `pyngrok`; enforcing strict SSH host-key verification and refusing unverified binary downloads; executing ordered fallback chains (`Cloudflare → SSH → LAN`, `SSH → Cloudflare → LAN`, `ngrok → LAN`); and cancelling pending startups cleanly if the session shuts down.
- **Information received:** Target local port, requested mode, cancellation events, configuration directory (for ngrok tokens), and stdout/stderr lines from tunnel child processes.
- **What it produces or changes:** Discovered LAN IP and URL, optional live public HTTPS URL, active tunnel handle, fallback notices or failure reasons, and clean termination of child processes on stop.
- **Interacts with:** Entry Orchestrator, HTTP Router (during mode/port transitions), Session Coordinator (shutdown cancellation and active-tunnel ownership), and Local Persistence (reading saved ngrok credentials).
- **What happens if removed:** QRTunnel cannot determine its LAN address for local QR codes and cannot establish any public internet tunnels.

### 5.11 Local Persistence & Audit History
- **What it is:** The storage layer managing three small, durable local concerns: private user settings (`ngrok` token and hotspot details), a bounded transactional SQLite transfer history database, and an in-memory single-flight SHA-256 checksum cache (with atomic temp-file replacement and process-aware staging cleanup helpers).
- **Why it exists:** Users need credentials, hotspot configs, and recent transfer records to survive restarts safely across concurrent processes, without running an external database server or corrupting files during crashes.
- **Responsibilities owned:** Cross-process advisory file locking and atomic write-fsync-replace for JSON settings inside a user-only directory; SQLite database creation, versioned one-time migration from legacy JSON history, transactional inserts with 1,000-row retention pruning, cursor-based pagination, and history clearing; thread-safe least-recently-used caching (2,048 entries) and single-flight deduplication of file SHA-256 hashes; and PID-checked garbage collection of orphaned staging directories.
- **Information received:** Credentials/hotspot data, transfer audit rows (timestamp, direction, filename, size, peer address, optional SHA-256), pagination cursors, and file paths/descriptors to hash.
- **What it produces or changes:** Durable local files (`config.json`, `config.lock`, `history.sqlite3`), paginated history records, cached checksum digests, and reclaimed disk space.
- **Interacts with:** Entry Orchestrator (`history`, `clean`, `setup`), Session Coordinator (owns history store), Tunnel Manager (reads ngrok token), Single-File Download Engine (hashes & caches downloads), Multipart Upload Engine (caches upload hashes), and HTTP Router (serves `/api/history` and clears history).
- **What happens if removed:** Every run forgets credentials and hotspot setup, the **History** tab and command vanish, concurrent downloads repeatedly re-hash large files from disk, and orphaned temporary files accumulate forever after crashes.

---

## 6. How Components Communicate and Exchange Information

Inside QRTunnel, five distinct communication mechanisms connect everything—each chosen for the specific boundary it crosses:

| Mechanism | Between Which Components | What Travels Across It | Why This Mechanism? |
| :--- | :--- | :--- | :--- |
| **Direct in-process calls (protected by locks)** | Orchestrator, HTTP Router, Session Coordinator, Auth Gate, Transfer Engines, History Store | Python objects, state snapshots, auth decisions, file manifests, lease counts | Zero serialization cost inside a single modular monolith |
| **Bounded in-memory queues → HTTP SSE** | Session Coordinator → HTTP Router → Host Browser (and Recipient Browser) | Structured JSON events (`state`, `progress`, `received`, `close`) + 1 s keepalives | Instant one-way push with backpressure and coalescing |
| **HTTP/1.1 + Cookies + JSON / HTML / Multipart** | Host Browser ↔ Admin Listener; Recipient Browser ↔ Recipient Listener | HTML pages, API commands, PIN forms, multipart file uploads, binary/ZIP streams | Standard browser protocol; zero client app installation |
| **Subprocess pipes (`stdout`/`stderr`) + OS signals** | Tunnel Manager ↔ child tunnel process (`ssh`/`cloudflared`); OS ↔ Orchestrator | Console log lines (parsed for tunnel URL, readiness, host-key failure), `SIGTERM`/`SIGINT` | Standard cross-platform IPC for external CLI binaries |
| **Filesystem + advisory file locks + SQLite transactions** | Multiple QRTunnel processes ↔ local disk (`config.json`, `history.sqlite3`, `staged/`) | JSON settings, SQLite rows, staged file bytes, `.owner_pid` markers | Safe durability and coordination across restarts and parallel instances |

---

## 7. Complete Data Flows: Where Data Enters, Moves, and Leaves

Tracing the two main directions—**Send** and **Receive**—makes the architecture click immediately.

### 7.1 Outgoing Flow: Host Sends Files to Recipient (Web UI Send → Single File or ZIP Download)

```mermaid
sequenceDiagram
    participant Host as Host Browser (Dashboard)
    participant Admin as Admin Listener (127.0.0.1)
    participant Stage as Upload/Staging Engine
    participant Core as Session Coordinator
    participant Tunnel as Tunnel Manager
    participant Phone as Recipient Browser
    participant Recip as Recipient Listener (0.0.0.0)
    participant DL as Download / ZIP Engine
    participant Hist as SQLite History & Cache

    Host->>Admin: 1. POST files + mode + port (multipart, admin cookie + Origin)
    Admin->>Stage: 2. Stream bytes privately into temp staging folder
    Stage->>Hist: 3. Store on-the-fly SHA-256 digests in cache
    Admin->>Core: 4. Lock transition, prepare listener/tunnel if needed
    Core->>Tunnel: 5. Start/reuse tunnel & resolve target URL
    Tunnel-->>Core: 6. Return LAN or public HTTPS URL
    Core-->>Host: 7. Broadcast new state + QR SVG + PIN (SSE & JSON reply)

    Phone->>Recip: 8. GET / (scan QR) → receives PIN Login Page
    Phone->>Recip: 9. POST /login (4-digit PIN) → Auth Gate verifies
    Recip-->>Phone: 10. 303 Redirect + HttpOnly recipient cookie
    Phone->>Recip: 11. GET /download/... (cookie)
    Recip->>Core: 12. Recheck auth/mode & acquire staging reader lease
    Recip->>DL: 13. Stream file (sendfile / fallback) OR stored ZIP
    DL-->>Phone: 14. File/ZIP bytes straight to browser download
    DL-->>Core: 15. Throttled progress updates → SSE to Host Dashboard
    DL->>Hist: 16. Verify identity, reuse/compute SHA-256 (single-file), record row
    Recip->>Core: 17. Release staging reader lease (triggers cleanup if retired)
```

Notice the subtle difference when sending via **CLI or TUI**: steps 1–3 are skipped completely. The user's original file paths are validated upfront and passed directly into the session coordinator—zero staging copies are made on disk.

### 7.2 Incoming Flow: Recipient Uploads Files to Host (Receive Mode)

```mermaid
sequenceDiagram
    participant Host as Host Browser (Dashboard)
    participant Admin as Admin Listener (127.0.0.1)
    participant Core as Session Coordinator
    participant Phone as Recipient Browser
    participant Recip as Recipient Listener (0.0.0.0)
    participant Ingest as Upload & Staging Engine
    participant Disk as Destination Folder
    participant Hist as SQLite History & Cache

    Host->>Admin: 1. Switch to Receive mode (POST mode + port)
    Admin->>Core: 2. Bind/reuse listener & tunnel, flip to upload mode, reset auth
    Core-->>Host: 3. Update QR SVG, URL & PIN

    Phone->>Recip: 4. Scan QR → Login with 4-digit PIN → GET / (Upload Page)
    Phone->>Recip: 5. POST /upload (multipart files; browser tracks local upload bar)
    Recip->>Core: 6. Verify auth, upload mode & transfer slot
    Recip->>Ingest: 7. Stream parts into hidden temp dir inside destination
    Ingest->>Ingest: 8. Compute SHA-256 on the fly + verify closing boundary
    Ingest->>Disk: 9. Normalize names + atomic link/rename (dedup on collision)
    Ingest->>Hist: 10. Cache SHA-256 + record audit row per file
    Recip-->>Core: 11. Broadcast received-file event → SSE to Host Dashboard
    Recip-->>Phone: 12. Return HTML Upload Complete Receipt
```

### 7.3 Where Data Ultimately Leaves or Persists

- **File payloads** leave over HTTP to the recipient's browser (Send) or land in the host's destination directory (Receive). Web UI staged copies are deleted upon retirement/stop/exit.
- **Metadata (audit history)** persists in the local SQLite database (capped at 1,000 rows).
- **Configuration secrets** (ngrok token, hotspot SSID/password) persist locally in the private locked JSON settings file.
- **Ephemeral session state** (PIN, cookies, active ranges, SSE queues, progress) lives purely in memory and vanishes on share change or shutdown.

---

## 8. How the System Starts and Becomes Operational

QRTunnel supports three operational startup paths plus three short-lived utility commands (`history`, `clean`/`cleanup`, `setup ngrok|hotspot`).

```mermaid
stateDiagram-v2
    [*] --> ParseArgs: User invokes qrtunnel
    ParseArgs --> UtilityCmd: history / clean / setup
    UtilityCmd --> [*]

    ParseArgs --> StartupGC: Default / TUI / send / receive
    StartupGC --> WebUIInit: No subcommand (default)
    StartupGC --> TUIPicker: tui subcommand
    StartupGC --> CLIConfirm: send / receive subcommand

    WebUIInit --> ListenersRunning: Generate PIN, bind 0.0.0.0:port & 127.0.0.1:0
    ListenersRunning --> OpenBrowser: Launch dashboard window (unless --no-browser)
    OpenBrowser --> WaitingLoop

    TUIPicker --> ValidateAndLaunch: User confirms files, mode, port
    CLIConfirm --> ValidateAndLaunch: User confirms [Y/n]
    ValidateAndLaunch --> CheckLAN: Generate PIN & inspect LAN
    CheckLAN --> StartTunnel: LAN present or public mode (+ optional Hotspot wait)
    StartTunnel --> ListenersAndQR: Bind listeners, start tunnel, publish state, print QR
    ListenersAndQR --> WaitingLoop

    WaitingLoop --> CleanShutdown: q / Ctrl+C / SIGTERM / Stop button / --expire / 60s watchdog
    CleanShutdown --> [*]
```

Two practical startup details are worth remembering:

1. **Startup Garbage Collection Always Runs First:** Before launching any transfer mode, QRTunnel checks the staging directory for leftover folders created by dead processes (or older unmarked folders) and reclaims their disk space without touching live concurrent sessions.
2. **Default Web UI vs. CLI/TUI Startup Order:** In default Web UI mode, **both listeners start immediately in idle mode**—no tunnel opens until the owner actually shares files or switches to Receive mode. In CLI/TUI mode, QRTunnel checks LAN connectivity first (aborting immediately if LAN-only has no LAN address, or offering a saved Hotspot QR code while waiting up to 30 seconds in public modes), establishes the tunnel, prints the terminal QR code, and *only then* enters the wait loop. (Note: in default Web UI mode, because the argument parser supplies a default port of `6969`, the fallback random-port call is unreachable unless explicitly redesigned; the interactive terminal picker's *Random* choice *does* pick a free port between `20000` and `60000`.)

---

## 9. Deployment Model: Processes, Machines, and Runtime Topology

QRTunnel is deployed as an **end-user local desktop/CLI package**—distributed via standard Python packaging (wheel and source distribution) and run directly on the user's own operating system. There is **no central QRTunnel backend, no cluster, no container orchestration, and no persistent background daemon**.

```mermaid
flowchart LR
    subgraph HostNode["Machine 1: Host Computer (Linux / macOS / Windows)"]
        UserShell["Terminal / Shell"] --> PyProc["QRTunnel Python Process (Main thread + HTTP worker threads + Watchdog + Reader threads)"]
        PyProc -.->|"optional spawn"| HostBrowser["Local Browser Window"]
        PyProc -.->|"optional spawn (public modes)"| TunnelCLI["ssh / cloudflared / ngrok Child Process"]
        PyProc --- LocalFS["Local Filesystem (~/.qrtunnel/ + user files)"]
    end

    subgraph CloudNode["Optional External Infrastructure (Third-Party)"]
        RelaySvc["Tunnel Provider Edge Servers (TLS termination)"]
    end

    subgraph ClientNode["Machine 2: Recipient Device (Phone / Tablet / PC)"]
        MobileBrowser["Standard Web Browser (No install needed)"]
    end

    MobileBrowser <-->|"Direct HTTP (LAN mode)"| PyProc
    MobileBrowser <-->|"HTTPS (Public mode)"| RelaySvc
    RelaySvc <-->|"Encrypted Tunnel"| TunnelCLI
    TunnelCLI <-->|"Loopback HTTP"| PyProc
```

Within the single QRTunnel process, work divides across **threads**:
- **Main thread:** Runs the terminal wait loop (polling keyboard input or waiting for shutdown/expiration) and owns process-exit cleanup.
- **Listener server threads:** One thread runs the accept loop for each active HTTP listener (admin and recipient; temporarily an extra candidate listener during port changes).
- **Per-request worker threads:** Spawned on demand by the threaded HTTP server, bounded by the 48-client semaphore.
- **Heartbeat watchdog thread:** Wakes every 0.5 seconds to check whether an abandoned browser dashboard has timed out.
- **Tunnel stdout reader thread (optional):** One daemon thread per active subprocess attempt, joined during cleanup.

When QRTunnel stops—whether from clicking Stop, pressing `q` or `Ctrl+C`, receiving `SIGTERM`, hitting `--expire`, or watchdog timeout—shutdown executes in strict fault-isolated order: stop accepting new connections, stop any active tunnel child process, shut down and abort active listener sockets, close server descriptors, delete retired unleased staging folders, and join the watchdog thread briefly.

---

## 10. Key Architectural Trade-Offs (Why It Looks This Way)

| Design Choice | Benefit Gained | Trade-Off Accepted |
| :--- | :--- | :--- |
| **Modular monolith (stdlib HTTP)** | Tiny dependency footprint, instant startup, trivial cross-platform install | Less suited to massive internet-scale traffic or HTTP/2–HTTP/3 multiplexing |
| **Dual listeners (loopback vs. public)** | Hard network-level isolation of admin controls even when tunneling | Two sockets to manage and coordinate during shutdown |
| **Uncompressed (stored) ZIP streaming** | Exact upfront `Content-Length`, tiny flat payload memory, instant first byte | No compression savings on compressible files |
| **Socket-peer rate limiting (ignore forwarding headers)** | Immune to spoofed IP headers | Clients sharing the same public tunnel relay share one failure-limit bucket |
| **Static 4-digit session PIN** | Effortless to read across a room and type on a phone; supports multi-device downloads | Lower entropy than long passwords; reusable for the session until stopped/switched |
| **Staging for Web UI Send; in-place for CLI/TUI Send** | Browser-picked files can be re-read across multiple downloads safely and cleaned automatically | Web UI Send temporarily duplicates selected files on disk inside `~/.qrtunnel/staged/` |
| **Provider-terminated TLS for public tunnels** | Works in any standard browser with zero certificate setup | Third-party relay can technically inspect unencrypted traffic |

---

## 11. Reconstruct It From Memory + Mastery Checklist

### 5-Minute Reconstruction Exercise
Close this document, grab a blank sheet of paper, and draw QRTunnel from memory in four passes:

1. **Pass 1 (Context):** Draw the central QRTunnel box with the two people (Host Owner, Recipient), Host Local Storage, and Optional Tunnel Relay. Label what goes in and out of each arrow.
2. **Pass 2 (Two-Listener Split):** Split the box vertically into the Host Computer (containing the QRTunnel process, optional Browser process, and optional Tunnel child process). Inside QRTunnel, draw **two separate doors**: `127.0.0.1` (Admin) and `0.0.0.0` (Recipient). Show which door the tunnel points to.
3. **Pass 3 (Core & Subsystems):** Place the **Session Coordinator** in the middle. Attach the **Auth Gate** to the Recipient door, the **3 Transfer Engines** (Single-File, Streaming ZIP, Multipart Upload) below the router, **Presentation/QR** beside the doors, **Tunnel Manager** toward the cloud, and **SQLite History / Locked Config / Checksum Cache** at the bottom.
4. **Pass 4 (Trace Two Flows):** Using two colored arrows, trace (a) Host dragging a folder → staging → QR → Phone PIN → streaming ZIP download, and (b) Phone uploading two photos → private temp dir → atomic publish → history + SSE update.

Compare your drawing against the diagrams in Sections 1, 4, and 7.

### Architecture Mastery Checklist
You have mastered QRTunnel's architecture if you can answer every question below without peeking:

- [ ] Why is QRTunnel a modular monolith rather than a microservice system?
- [ ] Which pieces are *logical components inside one process*, and which are *separate processes or remote machines*?
- [ ] What prevents a remote user on a public tunnel from reaching host controls like `/api/sender/share` or `/api/history/clear`?
- [ ] How does Web UI **Send** differ from CLI/TUI **Send** in how files are read and stored on disk?
- [ ] Why does changing a port or mode create and verify the *new* listener/tunnel *before* tearing down the old one?
- [ ] What prevents a download in progress from breaking when the host clicks **Share** with a new set of files?
- [ ] How do bounded channels (`48` clients, `16` transfers, `8` event streams) keep the Stop button responsive under heavy load?
- [ ] Where does a file's SHA-256 hash get computed during (a) upload, (b) Web UI staging, (c) single-file download, and (d) ZIP download?
- [ ] Why does the server ignore `X-Forwarded-For` / `CF-Connecting-IP` headers, and what consequence does that have?
- [ ] What happens when the host closes the browser tab without clicking Stop?
- [ ] Which documented historical features are *not* active in v3.9.0 (Smart Mode auto-routing, client-side download SSE progress bar, random default Web UI port)?

---

## 12. Verification & Repository Mapping

This isolated section maps every conceptual component and architectural claim above to its exact verified repository location (commit `b4ccc63`, v`3.9.0`).

| Conceptual Component / Mechanism | Repository Location(s) | Verified Key Anchors |
| :--- | :--- | :--- |
| Entry & Lifecycle Orchestrator | `src/qrtunnel/app.py`, `src/qrtunnel/__main__.py`, `qrtunnel.py` | `parse_args`, `validate_send_paths`, `validate_receive_destination`, `managed_session` (L47), `wait_for_session` (L62), `start_listener` (L83), `start_host_listener` (L94), `launch_server` (L98), `main` (L436) |
| Interactive Terminal Interface | `src/qrtunnel/tui.py`, `src/qrtunnel/keyboard.py` | `UnixRawMode` (L281), `run_tui` (L309), 5 screens (`SCR_MAIN`–`SCR_CONFIRM`), `read_key`, `stdin_is_terminal` |
| HTTP Transport & Dual-Listener Router | `src/qrtunnel/server.py` | `ThreadingHTTPServer` (L66, `MAX_CLIENTS=48` L68, `MAX_TRANSFERS=16` L69, `MAX_EVENT_STREAMS=8` L70), `FileTransferHandler` (L220), `handle_login` (L331), `run_recipient_transfer` (L481), `do_GET`/`do_POST`, `configure_connection` (L879), `handle_sender_share` (L1130) |
| Session Coordinator & Event Broker | `src/qrtunnel/sync.py` | `EventQueue` (L129), `TransferConfig` (L156), `SenderSync` (L164, `HEARTBEAT_TIMEOUT=60` L165), `retire_server` (L253), `lease_staged_files` (L285), `shutdown_all_servers` (L340), `_start_watchdog` (L584), `cleanup_stale_staging_dirs` (L92) |
| Recipient Authentication Gate | `src/qrtunnel/auth.py` | `RecipientAuth` (L11: `token_lifetime=86400`, `attempt_window=60`, `max_peer_failures=5`, `max_share_failures=50`, `max_tokens=256`) |
| Single-File Download Engine | `src/qrtunnel/downloads.py`, `src/qrtunnel/server.py` | `file_identity`, `open_regular_file`, `parse_byte_range`, `write_file_span`, `ActiveTransferTracker` (L93); `serve_single_file` (`server.py:1309`) |
| Streaming Archive (ZIP) Engine | `src/qrtunnel/zip_stream.py`, `src/qrtunnel/server.py` | `StreamingZipEntry` (L26), `ZipManifest` (L46), `collect_zip_entries`, `prepare_zip_manifest`, `stream_zip_archive`; `stream_zip_response` (`server.py:1233`) |
| Multipart Upload & Staging Engine | `src/qrtunnel/streams.py`, `src/qrtunnel/uploads.py`, `src/qrtunnel/server.py` | `RequestBodyError` (`streams.py:6`), `body_length`, `read_body`; `MultiFileTarget` (`uploads.py:18`), `normalize_filename`, `publish_files`, `receive_and_publish`; `handle_upload` (`server.py:647`) |
| Presentation & QR Rendering Layer | `src/qrtunnel/ui/*`, `src/qrtunnel/ui/assets/*`, `src/qrtunnel/qr.py`, `src/qrtunnel/browser.py` | `render_dashboard`, `render_download_page`, `render_upload_page`, `render_login_page`, `render_upload_success_page`, `render_receiver_session_script`, `generate_qr_code`, `generate_qr_svg`, `open_browser` |
| Network Discovery & Tunnel Manager | `src/qrtunnel/tunnels.py`, `src/qrtunnel/utils.py`, `src/qrtunnel/hotspot.py` | `NgrokAuth` (L96), `NgrokTunnel` (L146), `TunnelOutput` (L230), `ProcessAttempt` (L236), `SubprocessTunnel` (L331), `SSHTunnel` (L371), `CloudflareTunnel` (L434), `TunnelResult` (L487), `TunnelCancellation` (L494), `TunnelManager` (L503); `get_lan_ip`, `is_same_lan`; `HotspotHelper` (`hotspot.py:13`) |
| Local Persistence & Audit History | `src/qrtunnel/config.py`, `src/qrtunnel/settings.py`, `src/qrtunnel/history.py`, `src/qrtunnel/utils.py` | `Config` (`config.py:6`), `HotspotSettings` (`settings.py:12`), `LocalSettings` (`settings.py:18`), `HistoryStore` (`history.py:17`, `retention=1000` L18), `sha256_file` & `store_cached_checksum` (`utils.py`) |
| Packaging & CI Verification | `pyproject.toml`, `.github/workflows/ci.yml` | Hatchling build, `qrtunnel = "qrtunnel.app:main"`, Python `3.8`/`3.12`/`3.14` matrix, wheel/sdist smoke, opt-in Playwright Chromium smoke |
| Confirmed Inactive / Divergent Features | `src/qrtunnel/server.py`, `src/qrtunnel/utils.py`, `src/qrtunnel/app.py`, `src/qrtunnel/ui/session.py` | Dormant Smart Mode helpers (`send_ping_gif` `/ping`, unused `is_request_from_same_lan`, unused `get_public_ip`/`is_same_network`); recipient SSE ignores `progress` events; `app.py` default `cli_port = 6969` bypasses `find_available_port()` |

