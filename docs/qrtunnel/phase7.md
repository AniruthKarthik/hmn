# QRTunnel — Phase 7: Systems Engineering Principles, Failure Modes, and Guarantees

> **About This Guide**
> This document examines **QRTunnel** through the lens of a senior systems engineer across eleven engineering disciplines—concurrency, synchronization, reliability, error handling, crash recovery, scalability, performance, security, networking, observability, and testing. For every implemented mechanism, it explains the underlying problem from first principles, what QRTunnel actually does, what it guarantees, and **where those guarantees end**. Where a common industry mechanism is *absent*, this guide says so plainly rather than inventing it.
>
> No source code, function names, class names, or repository paths appear in this document.

---

## 1. Concurrency and Parallelism

### Fundamental Problem
A file-sharing server must serve multiple slow and fast operations at once: a phone downloading a large video, a laptop polling status, a browser receiving live progress, an idle watchdog checking heartbeats, and a background reader parsing tunnel logs. If one task blocks the entire program, every other user freezes.

### What Would Happen Without It
While one phone takes 40 seconds to download a movie over slow Wi-Fi, the host's Stop button, new PIN logins, and History lookups would hang completely until the movie finished.

### First-Principles Concept
**Concurrency** structures a program so multiple tasks make overlapping progress (for example, switching between waiting tasks during network or disk pauses). **Threads** are separate execution paths inside one process that share the same memory space—making communication fast, though requiring coordination. **Parallelism** runs work simultaneously across multiple CPU cores or separate **processes** (which have isolated memory spaces). In Python's standard implementation, a global interpreter lock limits CPU-bound threads to one core at a time, while **I/O-bound** threads (waiting on sockets, pipes, or disks) overlap freely and scale well.

### How QRTunnel Addresses It
QRTunnel uses a multi-threaded single-process architecture:
- Main thread drives the terminal keyboard/wait loop and orderly exit.
- One dedicated listener thread per active HTTP port (admin, recipient, and briefly a candidate listener during port swaps).
- One worker thread per accepted client connection (bounded by concurrency limits).
- One background daemon thread for the 60-second idle watchdog.
- One daemon reader thread per active tunnel subprocess.
- Independent **processes** are used only for external binaries (`cloudflared`, `ssh`, `ngrok`) and optional multi-process coexistence (for example, two separate QRTunnel terminals sharing the same config/history files).

### Guarantees Provided
- Slow downloads or stalled tunnel negotiations never block control requests, logins, or the terminal wait loop (subject to channel capacity—see Area 6).
- Daemon threads terminate automatically if the process exits unexpectedly, avoiding hung background loops.

### When Guarantees Break Down
- CPU-heavy bursts (such as serving many simultaneous compressed-free ZIP CRC-32 streams on slow CPUs) contend for Python's single interpreter lock; throughput scales with I/O wait overlap rather than linear multi-core CPU scaling.
- Each active client occupies one operating-system thread, making this design ideal for dozens of concurrent devices—not tens of thousands.

---

## 2. Synchronization and Coordination

### Fundamental Problem
When threads share memory—or separate processes share files—overlapping reads and writes produce **race conditions**: corrupted lists, lost updates, half-written files, deadlocks, or deleted files still being read.

### What Would Happen Without It
Clicking **Share** during a download would delete staged bytes mid-stream; two simultaneous dashboard updates would lose progress rows; two terminals saving credentials at once would truncate the settings file; two concurrent port switches would leave an orphaned listener bound to a forgotten port.

### First-Principles Concept
- A **mutual exclusion lock (mutex)** ensures only one thread enters a protected section of code at a time.
- A **re-entrant lock** allows the *same* thread to re-acquire a lock it already holds across nested steps without deadlocking itself.
- **Optimistic concurrency control** checks a version/revision number before committing; if someone else modified state in the meantime, the stale operation aborts cleanly instead of overwriting newer work.
- **Reference counting (reader leases)** tracks how many active users hold a resource and defers deletion until the count reaches zero.
- A **condition variable** lets a thread sleep peacefully until another thread changes state and wakes it—avoiding wasteful busy-spinning.
- **Advisory file locks** coordinate independent processes via the operating system.

### How QRTunnel Addresses It
- A **transition lock** (re-entrant) serializes share changes, port/mode swaps, staging retirement, and recipient transfer admission.
- An **internal state lock** (re-entrant) guards fast in-memory updates (progress, subscribers, server lists, lease counts).
- **Optimistic revision checks** reject stale Web UI Share uploads if the port/mode changed while files were still uploading.
- **Reader leases** defer deleting retired staged directories until active downloads complete.
- Dedicated fine-grained locks protect authentication state, range tracking, checksum caching/single-flight futures, terminal stdout printing, ngrok agent reference counts, and subprocess lifecycle.
- **Cross-process advisory locks** protect settings updates, and SQLite's transaction locking (`BEGIN IMMEDIATE` for migration) protects transfer history.

```mermaid
sequenceDiagram
    participant T1 as Thread A (Host Share Change)
    participant Lock as Transition Lock
    participant T2 as Thread B (Active Download)

    T2->>Lock: Acquire lock (brief admission check)
    T2->>T2: Recheck auth, snapshot share, lease Stage S1 (count=1)
    T2->>Lock: Release lock (long download runs lock-free!)
    T1->>Lock: Acquire lock
    T1->>T1: Retire Stage S1 (deferred; count=1!), publish Stage S2
    T1->>Lock: Release lock
    T2->>T2: Finishes streaming S1 safely
    T2->>Lock: Release lease on S1 (count→0) → reap S1 now!
```

### Guarantees Provided
- Transfers never see half-switched state (such as new file paths paired with old mode flags).
- Active downloads never lose staged files underneath them.
- Concurrent writes to config and history from separate processes never interleave or corrupt bytes.

### When Guarantees Break Down
- **No distributed locking:** If a user mounts their home directory across two different *machines* over a weak network filesystem (like flaky NFS), advisory file locks and SQLite locking may not guarantee mutual exclusion.
- **Long tunnel startups inside transition lock:** While the transition lock is held during a slow port/mode switch (potentially up to ~44 seconds if both Cloudflare and SSH hang), new incoming recipient transfers wait at the admission lock before starting. *(Already-admitted downloads run lock-free!)*

---

## 3. Reliability and Fault Tolerance

### Fundamental Problem
Networks drop packets, users close tabs, disks fill up, external relay services go down, and operating systems differ subtly. Software must stay predictable when any dependency misbehaves.

### What Would Happen Without It
One broken phone connection would print ugly crash tracebacks or wedge a listener; one failed tunnel provider would abort the entire session; a failed port rebind would destroy an already working share; a crashing cleanup step would skip shutting down the remaining sockets and tunnel.

### First-Principles Concept
**Fault tolerance** limits the blast radius of any single failure (**fault isolation**), rolls back incomplete state transitions (**atomicity**), provides alternate routes when a dependency fails (**graceful degradation / fallback**), and bounds the impact of misbehaving peers (**containment**).

### How QRTunnel Addresses It
- **Ordered tunnel fallback:** `Cloudflare → SSH (localhost.run → pinggy.io) → LAN`; `SSH → Cloudflare → LAN`; `ngrok → LAN`.
- **Transactional rebinding with rollback:** Candidate listeners bind paused before retiring the active listener; any failure before commit restores the prior share intact.
- **Fault-isolated shutdown:** Each teardown step (tunnel stop, listener shutdown, socket abort, socket close, staging cleanup) runs inside an isolated wrapper so one failure never skips subsequent steps.
- **Zero-copy fallback:** Unsupported Linux `sendfile` errors seamlessly switch to buffered reads from the exact byte offset already sent.
- **Atomic batch upload rollback:** If publishing file #2 of a batch fails, file #1 is unlinked (verified by device/inode identity) while pre-existing user files are untouched.
- **Benign disconnect suppression:** Broken pipes, resets, and aborted connections close cleanly without tracebacks.
- **Explicit gap — no automatic circuit breaker or process supervisor:** If a tunnel *dies after* successfully connecting, QRTunnel does **not** automatically detect and restart it mid-session; the user must switch/retry manually. Nor is there a circuit breaker remembering a failing provider across calls.

### Guarantees Provided
- Failed share transitions, failed port changes, and interrupted uploads never corrupt the active share or existing destination files.
- Shutdown releases every resource it can reach even if one component raises an error.

### When Guarantees Break Down
- **Mid-session tunnel drop:** Public tunnel disconnection after startup is not auto-healed.
- **Mid-stream ZIP mutation:** If a file changes on disk after ZIP headers are committed, the server cannot repair or resume the archive—it intentionally aborts the TCP socket so the client sees an incomplete download rather than silent corruption.

---

## 4. Error Handling, Retries, and Timeouts

### Fundamental Problem
External calls (sockets, pipes, subprocesses, databases) can fail immediately or hang forever. Without explicit deadlines, a hung peer holds resources indefinitely; without clear retry rules, users either get stuck or accidentally flood failing services.

### What Would Happen Without It
One stalled phone holding an open upload socket would occupy a transfer slot forever; a silent SSH server would freeze startup indefinitely; an un-timed SQLite lock would stall requests forever.

### First-Principles Concept
- A **timeout** puts an upper bound on waiting so no operation hangs permanently.
- A **retry** repeats a transient failure (ideally with *exponential backoff*—waiting progressively longer—when hammering an overloaded service).
- **Clear error classification** separates caller mistakes (`4xx`) from server/dependency failures (`5xx`) and distinguishes retryable faults from permanent ones.

### How QRTunnel Addresses It
QRTunnel enforces concrete, explicit deadlines across every external boundary:

| Boundary | Timeout / Limit | Behavior on Expiry |
| :--- | :--- | :--- |
| Accepted HTTP socket | `30 s` | Disconnects stalled peer; upload returns `408` if caught before close |
| SQLite busy lock | `3 s` | Raises storage unavailable error (best-effort warning on history log) |
| OS interface discovery (`ip`/`ifconfig`/PowerShell) | `2 s` | Treats output as empty; falls through to UDP probe |
| Cloudflare tunnel readiness | `20 s` | Reaps child, records reason, advances to SSH |
| SSH tunnel readiness (`localhost.run`, `pinggy.io`) | `12 s` each | Reaps child, advances to next relay/Cloudflare |
| ngrok connect (`startup` / `request`) | `8 s` / `5 s` | Cleans owned agent, reports failure, falls back to LAN |
| Tunnel subprocess stop (`terminate` / `kill` / join) | `2 s` / `2 s` / `1 s` | Escalates termination so no zombie hangs |
| Idle browser watchdog | `60 s` (checked every `0.5 s`) | Closes session if browser connected & no active transfers |
| SSE idle keepalive | `1.0 s` | Sends `: keepalive` comment |
| CLI Hotspot LAN wait | `15 × 2 s = 30 s` | Continues without LAN IP (skippable via `Ctrl+C`) |
| Optional user `--expire <N>` | User-supplied seconds | Triggers orderly shutdown |

**What QRTunnel intentionally does *not* implement:**
- **No automatic HTTP or tunnel exponential backoff.** Tunnel fallbacks walk the sequence once. Recipient status polling uses a fixed 3-second interval and gives up after 10 consecutive failures (~30 seconds).
- **No idempotency keys** on uploads or dashboard mutations. (Instead, revision checks reject stale Share submissions, range merging prevents duplicate *completion logs* on downloads, and collision numbering prevents duplicate *uploads* from overwriting existing files.)
- **Manual user-driven retries:** On upload, Share, or Stop failures, the web UI re-enables the button with a clear error banner so the user decides when to retry.

### Guarantees Provided
- No single stalled socket, database lock, or silent tunnel subprocess can hang QRTunnel indefinitely.
- Errors map directly to meaningful HTTP codes (`400`, `403`, `404`, `405`, `408`, `409`, `411`, `413`, `415`, `416`, `429`, `500`, `502`, `503`, `507`).

### When Guarantees Break Down
- **Duplicate upload retry:** If a network glitch drops the `200` receipt *after* the server already published `photo.jpg`, tapping **Retry upload** sends it again and produces `photo (1).jpg` because there is no idempotency key.
- **No automatic retry on transient tunnel blip:** A brief 2-second hiccup during a tunnel provider timeout fails that attempt rather than retrying with backoff.

---

## 5. Crash Recovery and Persistence Guarantees

### Fundamental Problem
Programs get killed abruptly (`kill -9`), laptops sleep or lose power, and upgrades happen mid-life. Any system that touches the disk must be clear about what survives and how leftovers are cleaned up.

### What Would Happen Without It
Abrupt crashes would leave corrupted config JSON, half-migrated history databases, or gigabytes of hidden orphaned staged files quietly consuming the user's SSD.

### First-Principles Concept
**Crash-consistent persistence** relies on atomic disk transitions (temp file + flush + rename, or transactional database journals) so a crash at *any* instruction leaves either the old valid state or the new valid state. **Garbage collection of orphans** reclaims temporary artifacts whose creating process no longer exists.

### How QRTunnel Addresses It
- **Config JSON:** Advisory cross-process lock + write to sibling temp file + `fsync` + atomic replace.
- **SQLite History:** ACID transactions (default rollback journal mode); interrupted JSON-to-SQLite migration rolls back automatically and retries cleanly on next start.
- **Staging Orphan GC:** Every Web UI staging folder records its creator's Process Identifier (PID). Startup scans the staging root, skipping live PIDs (and unmarked directories modified within the last 15 minutes) and deleting dead owners' leftovers. Manual cleanup can force-purge the staging root.
- **Explicit gaps:**
  - In-flight upload temp directories live inside the chosen *receive directory*, which startup GC does **not** scan—a hard crash leaves that hidden folder behind.
  - Published uploaded files are not explicitly flushed with directory `fsync` after hard-link/rename.
  - Active sessions, PINs, and tokens never persist; restarting always starts fresh.
  - Legacy `history.json` is not deleted after SQLite migration.

### Guarantees Provided
- Config JSON and SQLite history remain structurally valid across abrupt kills and concurrent launches.
- Orphaned Web UI staged folders are reclaimed automatically on the next startup without harming live sibling sessions.

### When Guarantees Break Down
- **Power loss during final directory metadata update** on an uploaded file could leave filesystem-dependent state (handled by OS journaling filesystems, not application `fsync`).
- **Extreme PID reuse** on long-running machines could theoretically cause startup GC to skip an orphan whose old PID was reassigned to an unrelated live process (safe bias: leaves disk space unused rather than deleting live data).

---

## 6. Scalability and Resource Management

### Fundamental Problem
Every concurrent request consumes threads, sockets, file descriptors, queue entries, and RAM. Without strict ceilings, a spike in traffic or one giant folder can exhaust system memory or crash the process.

### What Would Happen Without It
A 5 GB folder download would crash with out-of-memory; 500 rapid browser connections would spawn 500 threads and starve the Stop button; a paused browser tab would accumulate millions of progress events in memory.

### First-Principles Concept
**Bounded resources** impose hard caps on every pool, cache, queue, and payload. **Channel isolation** (bulkheads) separates heavy transfer traffic from lightweight control traffic so saturation in one lane does not starve another. **Backpressure and load shedding** drop or reject excess work early (`503`) rather than collapsing everything.

### How QRTunnel Addresses It
- **Bulkhead concurrency caps per listener:**
  - Total client sockets: `48` (excess immediately receives `503 Service Unavailable` and closes).
  - File transfer / staging lane: `16` (subset of `48`).
  - Live SSE stream lane: `8` (subset of `48`).
  - *Headroom left for login, status, history, heartbeat, and Stop requests:* **`24` slots** even when every transfer and SSE lane is completely full!
- **Flat-memory streaming everywhere:** 1 MiB chunks for single-file downloads and ZIP archives; 256 KiB read / 1 MiB write buffer for multipart uploads; 8 KiB rolling tail for unterminated tunnel log lines.
- **Hard caps on every in-memory structure:**
  - Event queues: `64` items per subscriber (coalescing + expendable-first shedding).
  - Auth failure window: `50` entries; active tokens: `256`.
  - Checksum LRU cache: `2,048` entries.
  - Range tracker: `256` keys × `256` intervals (15-min TTL).
  - Recent progress map: `64` transfers; received-files UI list: `256` items.
  - History database: `1,000` rows.
  - Upload limits: `64 GiB` max body, `4,096` files per request; control bodies: `4 KiB`.

```mermaid
flowchart LR
    Total["Max Clients Pool: 48 Threads"]
    Total --> File["File / Staging Lane (Max 16)"]
    Total --> SSE["Live Event Streams (Max 8)"]
    Total --> Headroom["Guaranteed Control Headroom (24+ Slots: Stop, Login, Status, Heartbeat, History)"]
```

### Guarantees Provided
- Heavy downloads and stalled SSE tabs can never lock out the owner's Stop button or status checks.
- Memory stays tightly bounded regardless of file size, upload count, or session duration.

### When Guarantees Break Down
- **Designed for ad-hoc personal sharing, not large public broadcasts:** More than `16` simultaneous downloads receive `503`; sharing a viral link with 100 concurrent users will quickly saturate the transfer lane and tunnel relay bandwidth.
- **Very high entry counts in ZIP:** Payload memory stays flat (~1 MB), though entry metadata grows linearly with file count (e.g., tens of thousands of tiny files raise manifest memory and startup time before the first byte).

---

## 7. Performance and Potential Bottlenecks

### Fundamental Problem
Moving gigabytes quickly requires avoiding unnecessary memory copies, redundant disk scans, chatty TCP packets, and connection churn.

### What Would Happen Without It
Sending a 100 MB upload took roughly twice as long when re-reading the disk solely to hash it; disabling HTTP/1.1 keep-alive forced repeated TCP handshakes; Nagle's algorithm delayed small response headers by 40–200 ms; in-memory ZIP buffering delayed the first byte for seconds.

### First-Principles Concept
- **Zero-copy kernel transfer (`sendfile`)** avoids bouncing bytes through user space.
- **Compute-while-streaming** folds hashing (SHA-256 on uploads, CRC-32 on ZIPs) into the single unavoidable I/O pass.
- **Caching + single-flight deduplication** turns repeated reads into O(1) lookups.
- **Protocol tuning:** persistent HTTP/1.1 connections, `TCP_NODELAY` (disabling Nagle delay), 64 KiB output header buffering, and 1 MiB chunk sizes amortize system-call overhead.
- **Throttling:** Sampling progress at 4 Hz (`0.25 s`) avoids spending CPU updating terminals/browsers millions of times per second.

### How QRTunnel Addresses It (and Real Remaining Bottlenecks)
All of the optimizations above are implemented in the active transfer paths (note: the ZIP path *cannot* use `sendfile` because it computes CRC-32 in user space). Local loopback benchmarks reported in the repository show strong throughput, while real-world bottlenecks differ sharply by mode:
1. **LAN Wi-Fi bandwidth** (typically 20–120 MB/s) dominates almost all real-world local transfers—far below loopback speeds.
2. **Third-party tunnel relay bandwidth & latency** dominate public modes (no HTTP/2 or HTTP/3 multiplexing, no compression, provider rate limits).
3. **Uncompressed ZIP wire size** slows transfers of large compressible text/log directories compared to compressed archives.
4. **Windows PowerShell interface probe** adds startup latency compared to fast Linux kernel queries.
5. **Python interpreter lock** can cap throughput under heavy simultaneous ZIP CRC-32 streaming across many cores.

---

## 8. Authentication, Authorization, and Security

### Fundamental Problem
Opening a listening socket on Wi-Fi—or exposing it via a public tunnel—invites unauthorized access, brute-force guessing, header spoofing, cross-site attacks from other browser tabs, malicious filenames, and unverified third-party binaries.

### What Would Happen Without It
Anyone on shared café Wi-Fi could grab private files, inject scripts into the dashboard via a malicious filename, use a hidden form on another website to trigger Stop or Share (Cross-Site Request Forgery, CSRF), or impersonate the host behind a public tunnel.

### First-Principles Concept
Security follows **defense in depth**—layering independent controls so one weakness does not expose everything:
- **Network isolation** removes unnecessary reachability altogether.
- **Authentication** verifies identity (PIN → revocable token); **authorization** restricts what an authenticated actor may do (admin vs. recipient).
- **Rate limiting + constant-time comparison** blunt brute-force and timing attacks against short secrets.
- **Same-origin / cookie attributes** (`HttpOnly`, `SameSite=Strict`/`Lax`, `Secure`) defend against token theft and CSRF.
- **Strict input validation & output escaping** neutralize path traversal, smuggling, and Cross-Site Scripting (XSS).

### How QRTunnel Addresses It
- **Hard dual-listener separation:** Host controls live strictly on `127.0.0.1:0`, requiring matching `Host` header, `qrtunnel_admin` (`HttpOnly`, `SameSite=Strict`) cookie, and exact `Origin` match on `POST` mutations. On Windows, sockets disable address reuse and enable exclusive binding so another local process cannot hijack the same port.
- **Recipient gating:** 4-digit CSPRNG PIN, constant-time compare, 60-second sliding lockout (5 peer / 50 share fails), max 256 tokens (24 h TTL), revoked immediately on share change/stop. URL query tokens rejected.
- **Strict proxy distrust:** Forwarding headers are ignored for peer identity, preventing rate-limit bypass by spoofing `X-Forwarded-For`.
- **Supply-chain & SSH safety:** No unverified binary downloads; OpenSSH enforces strict host-key verification.
- **XSS, header, and filesystem hygiene:** Escaped HTML/JSON, `nosniff`, RFC 5987 download filenames, `no-store` cache headers, strict `Content-Length`, symlink skipping, Windows reserved-name blocking, subpath checks.

### Guarantees Provided & Where They Break Down
- *Provided:* External devices cannot touch admin controls; brute-forcing a PIN online is severely throttled; cookies cannot be stolen by page scripts or sent cross-site; crafted filenames cannot run JavaScript or escape upload/staging roots.
- *Where guarantees end (explicitly documented limits):*
  - **No encryption on LAN HTTP:** Anyone sniffing traffic on an open/unencrypted Wi-Fi network can read transferred files, the PIN on login, and the cookie.
  - **No end-to-end encryption on public tunnels:** The tunnel relay decrypts HTTPS before forwarding HTTP to your laptop and can inspect contents.
  - **Static session PIN:** Re-usable until the session closes or share changes; anyone who learns it retains access for that share.
  - **Relay-shared lockout:** One attacker guessing through a public tunnel locks out *every* legitimate user behind that same relay for 60 seconds.
  - **No encryption at rest** for saved ngrok tokens, hotspot passwords, auto-generated SSH keys, or SQLite history.
  - **Permissive `/ping` endpoint:** Responds with a 1×1 GIF and wildcard CORS/Private-Network headers without auth (harmless Smart Mode remnant, leaks only reachability).

---

## 9. Network Communication and Communication Reliability

### Fundamental Problem
TCP connections travel across heterogeneous Wi-Fi, cellular, NAT, and relay environments where packets reorder, connections drop silently, and proxies time out idle streams.

### What Would Happen Without It
Idle SSE connections would be silently severed by NAT routers or proxies; small headers would stall under Nagle delay; half-open sockets would sit forever.

### First-Principles Concept
- **HTTP/1.1 persistent connections** reuse TCP sockets across sequential requests.
- **`TCP_NODELAY`** disables small-packet coalescing delay.
- **Keepalives & heartbeats** periodically send tiny frames so both endpoints and middleboxes notice dead links quickly.
- **Dual-channel shutdown signaling** combines push (SSE) with fallback polling.
- **Byte-range resumption** lets clients recover dropped large downloads without starting over.

### How QRTunnel Addresses It
- Persistent HTTP/1.1 with 64 KiB output buffer and `TCP_NODELAY` (upload responses explicitly send `Connection: close` so the server finishes cleanly after publishing).
- 1.0-second SSE `: keepalive` comments keep live streams alive across proxies.
- Recipient browsers watch SSE `close` *and* poll `/api/session/status` every 3 seconds (paused during uploads; shows Session Closed after 10 consecutive failures).
- Host dashboard sends 1.5-second heartbeats; watchdog reaps abandoned sessions after 60 seconds of silence.
- Single-file downloads support `Range` / `If-Range` / `ETag` resumption.
- **Absent:** No HTTP/2, no HTTP/3 (QUIC), no automatic chunk resumption for *uploads* (a dropped upload must restart from byte 0), and no outbound connection pooling.

---

## 10. Monitoring, Logging, and Observability

### Fundamental Problem
When a transfer fails, stalls, or takes an unexpected fallback route, users and developers need clear evidence of *what* happened without drowning in noise.

### First-Principles Concept
Production observability rests on three pillars: **logs** (timestamped event records), **metrics** (aggregated counters/timers), and **traces** (end-to-end request correlation IDs), supplemented by **health checks** and **audit trails**.

### How QRTunnel Addresses It (and What Is Intentionally Absent)
Because QRTunnel is an interactive personal utility rather than a cloud service, it keeps observability deliberately minimal:
- **Terminal logs:** Human-readable ANSI-colored status lines (`OK`/`ERR`/`WRN`/`INFO`), request log lines solely for downloads, uploads, and root views (labeled `Local`, `LAN`, `Tunnel`, or `Remote`), and a lock-protected single-line progress bar throttled to 4 Hz. Cleanup failures go to `stderr`.
- **Live UI telemetry:** Host dashboard displays real-time speed, bytes, percentage, and ETA for outgoing sends; label, percentage, and bar for incoming uploads; newly received files; and explicit fallback notices (for example, why Cloudflare switched to SSH).
- **Persistent audit trail:** Bounded 1,000-row SQLite history (with SHA-256 for uploads and single-file downloads).
- **Minimal health endpoint:** `/api/session/status` returns `{"closed": bool}`.
- **What is ABSENT:** No structured JSON log format, no log files or log rotation, no configurable log-level filtering (`DEBUG`/`INFO`/`WARN`), no metrics endpoint (such as Prometheus), no distributed tracing or request correlation IDs, and no external crash reporting.

---

## 11. Testing Strategies and Correctness Guarantees

### Fundamental Problem
Concurrency races, cross-platform filesystem quirks, zero-copy fallbacks, Zip64 boundaries, and security boundaries are notoriously easy to break silently during refactoring.

### What Would Happen Without It
A seemingly harmless refactor could break Windows path checks, leak admin controls onto the recipient listener, truncate Zip64 headers past 4 GiB, or leave zombie tunnel processes behind.

### First-Principles Concept
A balanced **testing pyramid** combines fast isolated **unit tests**, realistic **integration tests** (real sockets, databases, subprocesses), **packaging/smoke tests** (proving the shipped artifact works outside the developer's checkout), **end-to-end browser tests**, and automated **static linting/formatting**.

### How QRTunnel Addresses It
- **25 test modules / 180 automated tests** spanning:
  - *Security & isolation:* PIN login/lockout/concurrency, cookie-only auth, admin origin/cookie guards, dual-context separation, bounded channels, watchdog-waits-for-active-transfer.
  - *Transfer correctness & fault injection:* Simulated `sendfile` `OSError` fallback and exact resume offset, short `sendfile`, Zip64 4 GiB boundary size parity, source-change aborts, empty dirs/symlink skipping, truncated multipart uploads staying private, batch publish rollback, reserved Windows names.
  - *Persistence & lifecycle:* SQLite migration, interrupted-migration retry, multi-process concurrent writers, staging reader leases, symlink-safe GC, Windows PID/subpath checks.
  - *Tunnels & networking:* Fallback chains, edge registration, strict host-key refusal, cooperative cancel/kill/reap, OS interface prefix discovery, ARP exact-IP matching.
  - *UI & XSS:* HTML/JS escaping, design tokens, no unload teardown, retry UX.
- **CI Pipeline (GitHub Actions):**
  - Lint & format verification (target Python 3.8).
  - Test matrix across **Linux, macOS, and Windows** on Python **3.8, 3.12, and 3.14**.
  - Build wheel and source distribution, run strict package metadata checks, install both into isolated virtual environments, and verify CLI version and packaged dashboard assets load from outside the repo.
  - Opt-in **Playwright Chromium** end-to-end workflow test driving both a desktop host tab and a mobile viewport (share → download → arrow-key tab switch → Receive mode → upload → History → close session → Session Closed overlay).
- **Correctness caveat:** Static tests and CI cannot replace live-network testing against external tunnel providers (`localhost.run`, `pinggy.io`, Cloudflare, ngrok), nor were tests executed dynamically in this investigation workspace (because `pytest`/`ruff` were not installed in the active environment).

---

## Real-World Failure Scenario Playbook

| Scenario | Exact System Behavior |
| :--- | :--- |
| **1. Two phones download simultaneously while a third uploads** | Runs cleanly across up to 16 transfer slots. Single-flight deduplication ensures an uncached file hashes only once; uploads commit atomically without colliding; control requests keep 24+ reserved slots. |
| **2. Power loss / `kill -9` halfway through an upload or staged share** | Partial upload never publishes (but its hidden temp dir remains inside the receive folder). Web UI staged folder remains under `~/.qrtunnel/staged/` until next startup GC reaps it. Config JSON and SQLite history remain intact. Active session/PIN/tokens vanish. |
| **3. Cloudflare goes down while starting a public share** | Fails cleanly after edge error or 20 s timeout, reaps `cloudflared`, automatically tries SSH (`localhost.run` → `pinggy.io:443`), and if that fails too, falls back to LAN URL with a notice (or aborts with `502` on Web UI / non-zero exit on CLI if no LAN exists). |
| **4. Duplicate request arrives twice** | *Share button double-click:* revision guard rejects the stale second commit with `409` and cleans its temp stage. *Ranged download retry:* interval tracker ignores already-covered spans and logs history only once. *Duplicate POST upload:* no idempotency key, so the second upload saves safely as `filename (1).ext`. *Double Stop click:* second call is harmlessly idempotent. |
| **5. Network drops mid-transfer** | *Download:* broken pipe closes silently, no bogus history row; client can resume with `Range` + `ETag`. *Upload:* closing boundary check fails, whole batch discarded, phone shows **Retry upload**. *Host dashboard SSE:* browser waits silently without tearing down session (watchdog only fires after 60 s with zero active work). |
| **6. Sudden load spike (60 simultaneous clients)** | First 48 connections acquire thread slots; remaining 12 receive instant `503 Service Unavailable` and close. At most 16 run file transfers and 8 hold SSE streams; control requests stay responsive. Slow SSE dashboards shed expendable progress updates at queue size 64. |
| **7. Unauthorized user probes protected endpoints** | External user cannot even reach `127.0.0.1` admin port. On recipient port, missing cookie yields the PIN login page (`200`) for `GET /` and `GET /download/...` (when in Send mode), or `403` for `GET /api/receiver/events` and `POST /upload`; guessing wrong PIN 5 times locks out that peer for 60 s (`429`); URL bearer tokens are ignored; spoofed `X-Forwarded-For` headers are ignored; hidden cross-site `POST` to dashboard fails `Origin` + `SameSite=Strict` checks. |

---

## Conceptual Troubleshooting & Scenario-Based Questions

1. **Responsive Under Load:** A user says *"16 phones are all downloading big files at once, so I bet the Stop button is blocked until one finishes."* Explain using QRTunnel's channel limits why they are wrong.
2. **Stalled Public Mode:** You switch from LAN to Cloudflare on a strict corporate network that blocks outbound tunnels, and nothing works for ~40 seconds before falling back to LAN. Trace *why* it took roughly 40 seconds.
3. **Mysterious Duplicate File:** A phone user tapped Upload on `receipt.jpg`, lost signal briefly, saw a timeout, and tapped Retry. Afterward the host folder contains both `receipt.jpg` and `receipt (1).jpg`. Explain precisely what happened at the server.
4. **Silent Relay Lockout:** Five wrong PIN attempts come from a stranger on a public Cloudflare link. Why does the host's friend—sitting in another city using the same link—suddenly get `429 Too Many Attempts` even with the right PIN?
5. **No Auto-Heal:** Halfway through a 3-hour session, `localhost.run` drops the SSH tunnel. Will QRTunnel silently reconnect and keep the same URL? Explain what actually happens.
6. **Diagnosing Disk Growth:** After a month of power outages while using **Receive** mode on a laptop, the user finds hidden `.qrtunnel-upload-...` folders inside `~/Downloads/Inbox`, yet `~/.qrtunnel/staged/` is completely empty. Why?
7. **Observability Diagnosis:** An operator asks to ship QRTunnel's structured JSON logs to a central log aggregator and scrape a `/metrics` endpoint. What exists today, and what is missing?
8. **Testing Blind Spot:** Even when all 180 automated tests pass on Linux, macOS, and Windows in CI, what real-world failures could *still* surprise a user in production?

### Brief Self-Check Notes
1. Total clients cap at `48`, while file transfers cap at `16` and SSE streams cap at `8`—reserving at least `24` slots for login, status, heartbeats, history, and Stop.
2. Cloudflare waits up to `20 s` → falls back to `localhost.run` (`12 s`) → falls back to `pinggy.io` (`12 s`) ≈ `44 s` worst case before falling back to LAN.
3. The server actually received and committed the first `receipt.jpg`, and the response was lost on the way back. Because uploads have no idempotency key, the retry treated it as a brand-new upload and deduplicated the filename to `receipt (1).jpg`.
4. All tunneled requests enter from loopback (`127.0.0.1`), and QRTunnel deliberately ignores spoofable forwarding headers—so both remote users share one 5-failure/60-second peer bucket.
5. No. There is no background tunnel supervisor or automatic reconnect; the session stays running locally until the user manually switches/restarts the tunnel mode or stops the session.
6. Startup garbage collection only scans `~/.qrtunnel/staged/` (Web UI Send staging); it does **not** track or scan arbitrary user receive destinations for temp folders left by hard kills.
7. Only ANSI console output, `stderr` warnings, live SSE telemetry, a 1,000-row SQLite history table, and `{"closed": bool}` exist today. There are no structured JSON logs, log files/levels, metrics endpoints, or correlation IDs.
8. Live third-party relay outages or log-format changes, real Wi-Fi/cellular roaming drops, unencrypted LAN sniffing, real multi-gigabyte disk-full hardware behavior, and non-mocked platform quirks across different OS versions.
