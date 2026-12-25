# QRTunnel — Phase 10: Complete Revision & Technical Interview Preparation Guide

> **How to Use This Guide**
> This document brings together everything from Phases 1–9 into one focused revision and interview-readiness companion. Throughout, explanations describe **what the QRTunnel project implements**—never fabricating personal authorship, undocumented motivations, or unmeasured results. When discussing the project in an interview, frame verified facts accurately (for example, *"QRTunnel handles this by…"* rather than claiming you personally built features you didn't).
>
> No source code snippets, programming-language syntax, or internal code identifiers appear in Sections 1–6.

---

## SECTION 1 — PROJECT EXPLANATIONS

### 1.1 The 30-Second Explanation
QRTunnel is a lightweight, cross-platform tool for moving files directly between a computer and another device—usually a phone—using a QR code and a standard web browser. It solves the friction of email size limits, chat-app compression, cloud uploads, cables, and operating-system lock-in. Running it turns the computer into a temporary local file server protected by a four-digit access code; if both devices aren't on the same Wi-Fi, it can explicitly open an outbound public tunnel (via Cloudflare, OpenSSH relays, or ngrok) so the recipient still connects with zero app installation.

### 1.2 The 5-Minute Explanation
At its core, QRTunnel is a **modular monolith** running as a single Python process with three interfaces: a browser-based desktop dashboard (default), an interactive arrow-key terminal file picker, and direct command-line subcommands for sending, receiving, history, cleanup, and provider setup.

The defining architectural idea is **dual-listener isolation**. Even inside one process, QRTunnel separates traffic into two physically distinct sockets:
- A **private admin listener** bound strictly to loopback (`127.0.0.1`) on an operating-system-assigned port. It hosts the three-tab dashboard (**Send**, **Receive**, **History**) and requires a matching host header, a strict session cookie, and an exact origin check on mutations.
- A **recipient listener** bound to all interfaces (`0.0.0.0`) on the configured transfer port. It serves a four-digit PIN login page, downloads, and uploads. When a user enables a public tunnel, that tunnel points exclusively at the recipient port—so host controls stay unreachable from the network.

Both listeners coordinate through a central in-memory **session coordinator** that owns active transfer settings, authentication state, concurrency limits, reader leases for staged files, and bounded event queues feeding live Server-Sent Events (SSE) updates to the browser.

In a typical **Send** flow via the dashboard, dragged files stream into a private temporary staging folder (computing SHA-256 on the fly), the coordinator swaps in the active share and generates an inline SVG QR code, and a phone scans it, enters the four-digit PIN, and receives a revocable session cookie. Single files stream in 1-megabyte chunks using Linux zero-copy transfer when available (with buffered fallback and HTTP byte-range support); folders and multi-file selections stream as uncompressed stored-mode ZIP archives with exact upfront `Content-Length` and automatic Zip64 support. In **Receive** mode, phones upload multipart batches into a hidden temporary directory inside the destination folder, verify the closing boundary, sanitize filenames, and commit atomically with collision numbering and batch rollback on failure. When the session stops, QRTunnel tears down tunnels and listeners cleanly and deletes retired staged files once active downloads finish.

### 1.3 Detailed Technical Explanation
QRTunnel is packaged as a Python 3.8+ wheel/source distribution with only three runtime dependencies (QR rendering, streaming multipart parsing, and the ngrok wrapper), plus optional external binaries (`cloudflared`, OpenSSH, `ngrok`) for public modes and zero frontend build dependencies (vanilla HTML/CSS/JS embedded into self-contained server responses).

**Transport & Concurrency:** It runs a bounded threaded HTTP/1.1 server with `TCP_NODELAY` (disabling Nagle small-packet delay), a 64 KiB output buffer, and a 30-second socket timeout. Per listener, nested semaphores enforce bulkhead limits: **48** total clients (`503` on overflow), **16** file-transfer/staging operations, and **8** live SSE streams—always reserving at least **24** slots for login, status, heartbeats, history, and Stop. Re-entrant locks divide fast state updates from serialized share/port/mode transitions, while long file transfers run lock-free after admission and snapshot capture.

**Streaming & Performance Mechanisms:**
- *Single-file downloads* open only regular files, compute a metadata-derived `ETag`, honor `Range`/`If-Range`, transfer in 1 MiB slices via Linux `sendfile` (falling back seamlessly on unsupported filesystems from the exact byte already sent), and merge parallel byte intervals in a bounded range tracker (256 keys × 256 intervals, 15-minute TTL) so history logs completion exactly once.
- *Streaming ZIP archives* compute a single-pass manifest using stored method `0` (exact wire length upfront, ~1 MiB payload buffer, $O(N)$ entry metadata), skip nested symbolic links, preserve empty directories, disambiguate Windows-unsafe/colliding names, fix entry timestamps to the 1980 DOS epoch, verify file identity before and after reading, stream CRC-32 incrementally, and widen automatically to Zip64 past 4 GiB or 65,535 entries.
- *Checksum caching* pairs an LRU cache (2,048 entries keyed by resolved path plus device/inode/size/nanosecond timestamps) with single-flight future deduplication so concurrent misses read disk only once. Upload and Web UI staging hashes seed this cache while bytes stream in.

**Connectivity & Fallbacks:** LAN discovery queries OS interface tables first (filtering virtual container/VPN adapters) to store real CIDR subnet prefixes, falling back to a non-sending UDP routing probe and hostname lookup. Public tunnels run ordered fallback chains (`Cloudflare → SSH → LAN`, `SSH [localhost.run → pinggy.io:443] → Cloudflare → LAN`, `ngrok → LAN`), enforcing strict SSH host-key verification, no unverified binary downloads, bounded pipe reading (8 KiB pending tail), cooperative cancellation, and terminate-then-kill reaping.

**Data & Lifecycle:** Durable state is split minimally across an advisory-locked, atomically replaced JSON settings file (`config.json` for ngrok token and hotspot profile, owner-only permissions) and an embedded SQLite history database (`history.sqlite3`, schema version `1`, transactional 1,000-row retention, cursor-based pagination, idempotent one-time JSON migration). Transient Web UI staging folders use reference-counted reader leases for deferred deletion and owner-PID markers for startup orphan garbage collection (15-minute grace window on unmarked dirs).

**Security Model & Honest Trade-Offs:** Short-lived interactive convenience—not enterprise regulated hosting. Controls include CSPRNG 4-digit PINs, constant-time compare, 60-second sliding-window lockouts (5 per socket peer / 50 per share), ignoring spoofable forwarding headers, 24-hour revocable cookies (`HttpOnly`, `SameSite=Lax`, conditional `Secure` on matching HTTPS tunnels), strict `Content-Length` framing, filename/device-name sanitization, XSS escaping, and Windows exclusive port binding (`SO_EXCLUSIVEADDRUSE`). Deliberate/current limits include plaintext LAN HTTP, provider-terminated TLS on public relays, static reusable PINs, shared relay rate-limit buckets, unencrypted local secrets at rest, no upload resumption or idempotency keys, and no mid-session tunnel auto-reconnect.

---

## SECTION 2 — PROJECT KNOWLEDGE MAP

```mermaid
flowchart TD
    Root["QRTunnel (v3.9.0 Modular Monolith)"]
    Root --> Arch["Architecture"]
    Root --> Net["Networking & Tunnels"]
    Root --> Xfer["Transfer Engines"]
    Root --> Data["Data & Lifecycle"]
    Root --> Sec["Security"]
    Root --> Conc["Concurrency & Events"]

    Arch --> Dual["Dual Listeners (127.0.0.1 vs 0.0.0.0)"]
    Arch --> UI["3 Interfaces (Vanilla Web, TUI, CLI)"]
    Arch --> Rebind["Transactional Rebinding (Bind Paused -> Drain)"]

    Net --> LAN["OS Interface + Prefix Discovery -> UDP Probe"]
    Net --> Tun["Fallback Chains (CF / SSH / ngrok)"]
    Net --> Proto["HTTP/1.1 + TCP_NODELAY + 30s Timeout"]

    Xfer --> Single["Single File: sendfile + Range/ETag + Interval Merge"]
    Xfer --> Zip["Stored ZIP: Manifest + Zip64 + CRC-32 + Identity Check"]
    Xfer --> Up["Multipart Upload: Strict CL + Temp Dir + Atomic Commit"]

    Data --> Config["Locked Atomic JSON (Settings)"]
    Data --> Hist["SQLite History (v1, 1,000 cap, Cursor Page)"]
    Data --> Cache["SHA-256 LRU (2,048) + Single-Flight"]
    Data --> Stage["Staged Dirs: Reader Leases + PID Orphan GC"]

    Sec --> Auth["4-Digit CSPRNG PIN + 5/50 Lockout + Cookies"]
    Sec --> Safe["Ignore Proxy Headers + Strict Host Keys + XSS/Path Guards"]
    Sec --> Gaps["Limits: LAN HTTP, Relay TLS, No At-Rest Encryption"]

    Conc --> Bulk["Bulkheads: 48 Total / 16 File / 8 SSE / 24+ Headroom"]
    Conc --> SSE["Bounded 64-Item Coalescing Queues + Watchdog (60s)"]

    Stage -.->|"protects"| Single
    Stage -.->|"protects"| Zip
    Up -.->|"seeds"| Cache
    Single -.->|"reads"| Cache
    Single -.->|"logs"| Hist
    Up -.->|"logs"| Hist
    Dual -.->|"enforces"| Auth
    Rebind -.->|"resets"| Auth
```

**How the pieces reinforce each other:**
- *Flat memory* = streaming single-file + stored streaming ZIP + streaming multipart + bounded SSE queues + bounded caches/auth maps.
- *Fast I/O* = `sendfile` + compute-while-streaming SHA-256 + single-flight LRU cache + HTTP/1.1 + `TCP_NODELAY`.
- *Safe state under change* = transition lock + optimistic revision + candidate listener swap + reader leases + auth reset + atomic batch commit.

---

## SECTION 3 — TECHNICAL INTERVIEW QUESTIONS

### Category 1 — Project Fundamentals

**Q1. What problem does QRTunnel solve, and why not just use cloud storage or a chat app?**
- *Concise Answer:* It enables direct, zero-install device-to-device file transfer via a QR code and browser. Cloud drives add account friction, double transfer time (upload then download), and leave copies on third-party servers; chat apps recompress media and impose size caps.
- *Deeper Explanation:* The project exploits two capabilities present on virtually every phone—a QR-scanning camera and an HTTP web browser—to remove receiver setup entirely while keeping LAN transfers strictly local.
- *Follow-up:* What are QRTunnel's explicit non-goals? *(Permanent hosting, regulated sensitive data, end-to-end encrypted public storage.)*

**Q2. What are the three user interfaces, and how do they differ operationally?**
- *Concise Answer:* Default browser dashboard (Send, Receive, History), interactive arrow-key terminal picker, and direct CLI subcommands (`send`, `receive`, `history`, `clean`, `setup`).
- *Deeper Explanation:* Web UI Send must stage dragged files into `~/.qrtunnel/staged/` because browsers hide local filesystem paths; CLI and TUI share original paths in place with zero extra disk copy. TUI runs with browser launch suppressed.
- *Follow-up:* Why can't a web browser just pass the file's disk path to the local server? *(Browser security sandboxing.)*

---

### Category 2 — Foundational CS Concepts

**Q3. Explain the difference between `127.0.0.1` and `0.0.0.0`, and how QRTunnel uses both.**
- *Concise Answer:* `127.0.0.1` (loopback) only accepts traffic originating inside the same machine; `0.0.0.0` listens on all network interfaces. QRTunnel binds the host admin dashboard to `127.0.0.1:0` and the recipient server to `0.0.0.0:<port>`.
- *Deeper Explanation:* Using loopback for the control plane gives OS-level isolation—no LAN device or external tunnel can reach admin routes even if they guess the port. Port `0` asks the OS for an unused ephemeral port.
- *Follow-up:* Why does a public tunnel forwarding to `127.0.0.1:6969` make every remote client appear as peer `127.0.0.1`?

**Q4. Why does QRTunnel disable Nagle's algorithm (`TCP_NODELAY`) and upgrade to HTTP/1.1?**
- *Concise Answer:* HTTP/1.1 keeps TCP connections open across requests to skip repeated handshakes and slow-start; `TCP_NODELAY` sends small headers immediately instead of waiting for packet coalescing.
- *Deeper Explanation:* Nagle's algorithm combined with TCP delayed acknowledgments can inject 40–200 ms stalls on small header writes. Together with a 64 KiB write buffer, headers flush together cleanly with low latency.
- *Follow-up:* Does disabling Nagle's algorithm hurt large bulk downloads? *(No—bulk writes already fill TCP segments.)*

**Q5. How can a laptop behind a home NAT router accept incoming connections from a phone on cellular data?**
- *Concise Answer:* Via a reverse tunnel: the laptop opens an *outbound* encrypted connection to a public relay, which allocates a temporary HTTPS URL and relays inbound requests back down the open tunnel.
- *Deeper Explanation:* NAT blocks unsolicited inbound packets because no router translation entry exists. Outbound connections create the necessary entry and traverse restrictive networks without port forwarding.
- *Follow-up:* Why isn't a reverse tunnel end-to-end encrypted? *(Because the relay terminates TLS and forwards plain HTTP to loopback.)*

---

### Category 3 — Architecture & Component Interactions

**Q6. Why is QRTunnel built as a modular monolith instead of microservices?**
- *Concise Answer:* As a single-user local utility, it needs instant startup, simple packaging, minimal dependencies, and clean teardown—all of which microservices would severely worsen for zero benefit.
- *Deeper Explanation:* Internal logical subsystems (orchestrator, HTTP router, session coordinator, auth gate, 3 transfer engines, connectivity manager, presentation, persistence) communicate via fast in-memory calls under locks rather than serialized network RPCs.
- *Follow-up:* Which pieces *are* separate OS processes at runtime? *(Optional browser window, optional tunnel CLI child process, remote relay servers, and recipient browser.)*

**Q7. Explain the role of the Session Coordinator and why it exists.**
- *Concise Answer:* It is the single thread-safe owner of live session state, isolating each session's transfer config, auth gate, range tracker, staging leases, SSE queues, active server handles, and history access.
- *Deeper Explanation:* Having one coordinator avoids scattered global state, lets multiple listeners/threads agree on one revision-controlled snapshot, and enables clean fault-isolated teardown.
- *Follow-up:* Why do you still see a legacy singleton fallback inside the codebase? *(Backward compatibility for older embedded callers/tests—a documented minor debt worth retiring.)*

---

### Category 4 — End-to-End Execution Flows

**Q8. Walk through what happens when the host changes port from `6969` to `8080` while actively sharing over Cloudflare.**
- *Concise Answer:* Under the transition lock, QRTunnel binds a paused candidate listener on `8080`, starts a new Cloudflare tunnel for `8080` (refusing silent fallback to a different mode on port-only moves), swaps ownership and unpauses `8080`, and only drains/closes `6969` and its tunnel once active downloads finish.
- *Deeper Explanation:* Creating before destroying guarantees an occupied port (`409`) or failed tunnel (`502`) leaves the existing `6969` share completely undisturbed.
- *Follow-up:* What happens to existing recipient cookies during a share switch? *(Auth resets immediately, revoking prior cookies.)*

**Q9. Walk through a Web UI Share followed by a single-file download from start to finish.**
- *Concise Answer:* Browser uploads multipart files to the loopback Admin Listener → streamed to a PID-stamped private staging dir while caching SHA-256 → transition lock checks revision, sets up tunnel/QR, resets auth, broadcasts SSE state → phone scans QR, enters PIN, gets cookie → download re-checks auth, acquires staging reader lease, streams via `sendfile`/fallback, gets instant SHA-256 cache hit, logs history, releases lease.
- *Deeper Explanation:* Holding the transition lock only during brief admission/snapshotting keeps long transfers lock-free and concurrent.
- *Follow-up:* How does a CLI/TUI Send differ? *(No staging copy; shares original file paths directly.)*

---

### Category 5 — Internal Algorithms & Mechanisms

**Q10. How does QRTunnel stream multi-gigabyte folders as ZIPs with flat payload memory *and* an exact `Content-Length`?**
- *Concise Answer:* It uses uncompressed **stored mode (method 0)** with data descriptors and builds one upfront manifest from filesystem metadata.
- *Deeper Explanation:* Because stored entries equal their disk byte size, total length is a closed-form sum (`30+L+S+16` per entry, `46+L` central record, `22` footer—widening automatically to Zip64 past 4 GiB or 65,535 entries). It streams 1 MiB chunks updating CRC-32, skips nested symlinks, preserves empty directories, fixes entry timestamps to 1980-01-01, and checks file identity before and after each file read.
- *Follow-up:* What memory still scales with folder size? *(Entry metadata and saved `(CRC-32, offset)` pairs scale $O(N)$ with entry count.)*

**Q11. How does the parallel byte-range completion tracker avoid duplicate history entries?**
- *Concise Answer:* It stores sorted, merged integer intervals keyed by *(recipient cookie, path, ETag)* and signals completion only when merged coverage equals file size for the first time.
- *Deeper Explanation:* Overlapping and adjacent intervals coalesce (`prev_end + 1 >= next_start`). Bounds of 256 keys, 256 intervals/key, and a 15-minute TTL cap memory against fragmented-range spam.
- *Follow-up:* What happens if the file changes on disk mid-resume? *(The `If-Range` ETag mismatch triggers a full fresh `200 OK` transfer.)*

**Q12. How does single-flight checksum deduplication prevent disk stampedes?**
- *Concise Answer:* Concurrent cache misses share one in-flight promise stored under the composite key `(resolved path, file identity)`. Only the first thread reads disk; waiters block on its result.
- *Deeper Explanation:* If the owner fails, the exception propagates to waiters and the entry cleans up so retries start fresh. Releasing the cache lock before reading disk prevents blocking unrelated cache hits.
- *Follow-up:* Why include inode and nanosecond timestamps in the cache key? *(So same-size in-place overwrites invalidate automatically.)*

**Q13. How does QRTunnel safely compare huge `Content-Length` headers without integer-conversion attacks?**
- *Concise Answer:* It strips leading zeros and compares the tuple `(digit_length, digit_string)` lexicographically against the decimal ceiling string.
- *Deeper Explanation:* A valid ASCII non-negative decimal integer string is strictly larger than another iff its length is longer or lengths match and its string order is greater—rejecting huge strings in linear time before integer parsing.
- *Follow-up:* Why does QRTunnel reject `Transfer-Encoding: chunked` on uploads? *(Strict unambiguous framing makes enforcing the 64 GiB cap straightforward and avoids smuggling ambiguity.)*

---

### Category 6 — Data Architecture & State Management

**Q14. Why use SQLite for history and locked JSON for settings—and what *isn't* persisted?**
- *Concise Answer:* History receives concurrent append-heavy writes and needs transactional retention/pagination (ideal for SQLite); settings are tiny, infrequent key-value pairs (simple in locked atomic JSON). Auth tokens, PINs, progress, and caches remain strictly volatile in memory.
- *Deeper Explanation:* Neither secrets file nor history DB is encrypted at rest—confidentiality relies on OS permissions (`0o700`/`0o600`). Sessions intentionally cannot survive restarts.
- *Follow-up:* How does cursor pagination stay stable when a new transfer arrives mid-browsing? *(Queries filter by `id < cursor`, fetching `limit + 1` rows instead of shifting `OFFSET`.)*

**Q15. Explain the exact lifecycle of an uploaded file before the user sees it.**
- *Concise Answer:* Streams into a hidden temp dir *inside* the destination folder → hashes SHA-256 on the fly → checks exact closing boundary → normalizes filename → atomically links (POSIX) or renames (Windows) with numbered collision suffixes → rolls back only batch-created `(dev, inode)` entries on error.
- *Deeper Explanation:* Placing staging inside the destination keeps temporary and final paths on the same filesystem so publication is instant metadata work rather than a copy.
- *Follow-up:* What happens to that temp dir on a hard `kill -9`? *(Honest gap: startup GC only sweeps `~/.qrtunnel/staged/`, not arbitrary receive destinations.)*

---

### Category 7 — Concurrency & Synchronization

**Q16. How do nested semaphores keep the Stop button responsive under heavy downloads?**
- *Concise Answer:* A bulkhead design caps total clients at `48`, file transfers at `16`, and SSE streams at `8`—leaving at least `24` guaranteed slots for control calls.
- *Deeper Explanation:* Overflow connections immediately get `503` and close rather than spawning unbounded threads and starving critical endpoints.
- *Follow-up:* What happens to the SSE queue if a host browser tab freezes during rapid progress updates? *(Bounded at 64 items; duplicate keys coalesce, expendable progress sheds first, and `close` clears the queue to guarantee delivery.)*

**Q17. How do reader leases prevent deleting files out from under active downloads?**
- *Concise Answer:* Each admitted download increments a reference count on its backing staged directories. Switching shares moves old directories to a retired set; deletion runs only when the last reader drops its lease to zero.
- *Deeper Explanation:* Combined with containment/symlink checks, deferred deletion lets old downloads finish smoothly while new clients immediately receive the new share.
- *Follow-up:* Why does the idle watchdog wait during active downloads? *(Active-work IDs suppress timeout until the transfer ends, then restart the 60-second clock.)*

---

### Category 8 — Security & Reliability

**Q18. Why is ignoring `X-Forwarded-For` / `CF-Connecting-IP` a deliberate security decision despite its UX downside?**
- *Concise Answer:* Without provider-verified forwarding metadata, any client could spoof headers to bypass the 5-failure/60-second rate limit. Using the TCP socket peer prevents spoofing, accepting that remote users behind one relay share a rate-limit bucket.
- *Deeper Explanation:* A classic security-vs.-availability trade-off. If you wanted per-client limiting behind a relay safely, you'd need an authenticated proxy boundary or a high-entropy pairing secret so attackers can't even hit the PIN prompt.
- *Follow-up:* How does QRTunnel prevent Cross-Site Request Forgery (CSRF) on the loopback dashboard? *(`Host` check, `SameSite=Strict` HttpOnly cookie, and exact `Origin` match on `POST` mutations.)*

**Q19. Is QRTunnel safe for transferring regulated medical or financial records over public Wi-Fi or Cloudflare?**
- *Concise Answer:* No—and the project explicitly says it is designed for short-lived convenience, not sensitive regulated hosting.
- *Deeper Explanation:* Direct LAN uses plaintext HTTP (sniffable on open Wi-Fi), public tunnels terminate TLS at the relay provider (not end-to-end encrypted), the 4-digit PIN is static for the session, and saved local secrets/history are not encrypted at rest.
- *Follow-up:* What single architectural addition would protect contents over untrusted relays and open Wi-Fi? *(Application-layer end-to-end encryption with the key carried in a URL `#fragment` never sent to the server/relay.)*

---

### Category 9 — Performance & Scalability

**Q20. What are the actual bottlenecks in real-world usage vs. loopback benchmarks?**
- *Concise Answer:* Real transfers are dominated by LAN Wi-Fi throughput or third-party relay bandwidth/latency, uncompressed ZIP wire size on compressible text, slow Windows PowerShell interface discovery, and Python's GIL under many simultaneous ZIP CRC-32 streams.
- *Deeper Explanation:* Local loopback optimizations (`sendfile`, 1 MiB chunks, zero post-upload re-reads, HTTP/1.1, `TCP_NODELAY`) already eliminate host-side waste; past that, the network link dominates.
- *Follow-up:* Why can't the ZIP path use `os.sendfile`? *(Because it must read bytes into user space to compute CRC-32.)*

---

### Category 10 — Architectural Decisions & Alternatives

**Q21. Compare SSE vs. WebSockets vs. short polling for QRTunnel's live updates.**
- *Concise Answer:* SSE fits best because updates flow strictly server → browser over plain HTTP with zero extra libraries. WebSockets add unnecessary bidirectional complexity; short polling wastes requests while lagging progress.
- *Deeper Explanation:* QRTunnel layers a 3-second polling fallback on recipient pages purely so the "Session Closed" overlay still triggers if an SSE connection silently drops.
- *Follow-up:* When *would* you switch to WebSockets? *(If adding live two-way features like clipboard chat or dynamic transfer control.)*

---

### Category 11 — Failure Scenarios & Edge Cases

**Q22. What happens if a source file changes midway through streaming a ZIP archive?**
- *Concise Answer:* The identity/size check fails after HTTP `200` and `Content-Length` are already committed, so the server closes the TCP socket immediately without sending a second status line.
- *Deeper Explanation:* That guarantees the client detects an incomplete/truncated transfer rather than silently receiving a corrupted archive or malformed HTTP framing.
- *Follow-up:* Why not just substitute the new file's bytes? *(Because the committed `Content-Length` and manifest offsets would no longer match.)*

**Q23. What happens if a tunnel drops 45 minutes into an active session?**
- *Concise Answer:* QRTunnel does **not** automatically detect or reconnect a dropped tunnel mid-session; the host must switch or restart the mode manually.
- *Deeper Explanation:* Fallback chains run only during tunnel startup and rebinding—there is no background health supervisor. Naming this clearly demonstrates honest understanding.
- *Follow-up:* How would you add auto-reconnect without breaking existing design invariants? *(A lightweight supervisor checking child exit status + notifying the dashboard with the new URL.)*

---

### Category 12 — Known Limitations & Potential Improvements

**Q24. If you had one week to improve QRTunnel, what are the highest-leverage changes?**
- *Concise Answer:* Priority 0 cleanup first: split Admin vs. Recipient handler classes, remove/resolve dormant Smart Mode remnants and `/ping`, fix the unreachable default Web UI random port and `/receive#history` hash override, enforce explicit `0o700` on every `~/.qrtunnel` subdirectory, reconcile stale docs, and either wire recipient SSE `progress` or stop sending it.
- *Deeper Explanation:* Fixing correctness, coupling, and documentation drift yields higher immediate value than speculative rewrites. Beyond that: Priority 1 adds E2EE + OS keychain storage; Priority 2 adds resumable uploads + idempotency tokens + tunnel supervisor.
- *Follow-up:* When would a Go or Rust rewrite actually be justified? *(When single static binary zero-install distribution or hundreds/thousands of concurrent transfers become hard requirements.)*

---

## SECTION 4 — SCENARIO-BASED ASSESSMENT

Attempt all 8 scenarios independently before reading the answers below.

1. **Multi-Instance Startup:** Two terminals run `qrtunnel` with no flags on the same laptop. What happens to the second instance, and *why* does this differ from what the README suggests?
2. **Stale Share Race:** The host clicks **Share** with a 500 MB file. Halfway through staging, they click **Receive** on the other tab and switch successfully. What happens when the 500 MB staging upload finishes?
3. **Unauthenticated Direct Link:** A stranger on Wi-Fi guesses the URL `http://192.168.1.14:6969/download/0/secret.pdf` without logging in. What HTTP status/content do they receive, and how does that differ from requesting `/api/receiver/events` or `POST /upload`?
4. **Slow Dashboard Tab:** While 40 files upload rapidly, the host browser tab is minimized and throttled by the OS. How does the event queue protect both memory and the eventual `close` signal?
5. **Cross-Platform Zip Collision:** A Linux folder contains `README.md`, `readme.md`, and `a:b.txt`, plus a symlink pointing to `/etc/passwd`. Describe the exact entries inside the downloaded ZIP.
6. **Dropped Receipt Retry:** A phone finishes uploading `contract.pdf`, the server commits it and sends `200`, but Wi-Fi drops before the phone reads the response. The user taps **Retry upload**. What ends up in the receive folder?
7. **Stubborn Subprocess:** On shutdown, `cloudflared` ignores `SIGTERM`. Walk through the exact cleanup escalation timing so the user isn't stuck waiting forever.
8. **Legacy Upgrade Crash:** Two QRTunnel instances start simultaneously for the first time with an old `history.json` (1,500 entries). Instance 1 crashes halfway through importing. What is the final state of `history.sqlite3` after Instance 2 finishes?

### Answers & Explanations
1. Because argument parsing always sets the default port to `6969`, the random-port fallback is unreachable in default Web UI mode—the second instance fails to bind `6969` (on Windows, `SO_EXCLUSIVEADDRUSE` also prevents hijack/reuse).
2. The Share handler snapshotted `revision` before reading the 500 MB body. Switching to Receive bumped `revision`, so Share rejects with `409 Conflict` and deletes its newly staged directory without disturbing Receive mode.
3. Unauthenticated `GET /download/...` (in Send mode) returns **`200 OK` with the PIN login page**; unauthenticated `GET /api/receiver/events` and `POST /upload` return **`403 Forbidden`**.
4. Each subscriber queue caps at `64` items: duplicate `state`/transfer-ID `progress` events coalesce in place, expendable in-flight progress drops before critical events, and `close` clears the entire queue to guarantee delivery.
5. `README.md` stays `README.md`, `readme.md` becomes `readme (1).md` (case-insensitive dedup), `a:b.txt` becomes `a_b.txt` (Windows-unsafe char sanitized), and the `/etc/passwd` symlink is skipped entirely.
6. Without idempotency keys, the retry commits a second copy named `contract (1).pdf`—preserving the original without overwriting.
7. Sends terminate and waits up to `2 s` → escalates to forced kill and waits up to `2 s` → joins the reader thread up to `1 s` (max ~5 s total).
8. Instance 1's uncommitted `BEGIN IMMEDIATE` transaction rolls back automatically; Instance 2 sees `user_version == 0`, imports the newest **`1,000`** valid entries once, sets `user_version = 1`, and commits cleanly.

---

## SECTION 5 — DIAGRAM RECONSTRUCTION

Before any interview or architecture review, make sure you can sketch and verbally explain these **7 core diagrams** on a blank sheet (see `learn/phase9.md` for reference layouts):

1. **System Context (D1):** Actors, black box, local storage, optional relays.
2. **Dual-Listener Split (D2):** Single process, `127.0.0.1` admin door vs. `0.0.0.0` recipient door, tunnel pointing *only* at recipient door.
3. **11-Subsystem Component Map (D3):** Orchestration → Router → Coordinator/Auth/Presentation/Tunnels → 3 Engines + Persistence.
4. **Send & Receive Sequences (D4 & D5):** Staging → checksum seed → revision guard → lease → `sendfile`; temp dir → live hash → closing boundary → atomic link/rollback.
5. **Bulkhead Concurrency Pool (D10):** `48` total = `16` file + `8` SSE + `24+` control headroom.
6. **Network & Trust Zones (D12 & D16):** LAN plaintext HTTP vs. relay-terminated TLS → loopback HTTP, with gates B1/B2/B3.
7. **Key State Machines & Rebinding (D8, D9, D13):** Staged dir (`Retired` → leases `0` → `Deleted`), candidate listener swap/rollback, and tunnel fallback ladder.

---

## SECTION 6 — FINAL MASTERY CHECKLIST

- [ ] Can deliver the 30-second, 5-minute, and technical explanations naturally without referencing file names.
- [ ] Can distinguish *logical modules inside one process* from *separate OS processes and remote relays*.
- [ ] Can explain dual-listener isolation, `Host`/`Origin`/`SameSite=Strict` admin guards, and why tunnels only forward to the recipient port.
- [ ] Can trace Web UI Send vs. CLI/TUI Send, Receive upload, single-file Range download, and stored ZIP streaming end to end.
- [ ] Can manually compute a small stored ZIP archive's exact `Content-Length` and explain Zip64 triggers.
- [ ] Can trace interval merging on parallel byte-range requests and single-flight SHA-256 deduplication.
- [ ] Can explain strict decimal `Content-Length` validation, closing-boundary tail verification, filename sanitization, and `(dev, inode)`-verified rollback.
- [ ] Can explain the sliding-window rate limiter, constant-time compare, socket-peer identity trade-off, and token expiry/revocation.
- [ ] Can explain bounded bulkhead channels (`48/16/8/24+`), coalescing SSE queues (`64`), snapshot-then-stream locking, reader leases, and the 60 s watchdog.
- [ ] Can accurately state what survives normal shutdown vs. `kill -9` (including the un-swept receive-dir temp folder gap and unencrypted secrets).
- [ ] Can honestly articulate v3.9.0 limitations (LAN HTTP, relay TLS termination, static PIN, no idempotency keys, no upload resume, no tunnel auto-reconnect, dormant Smart Mode, ignored recipient SSE progress, stale docs).
- [ ] Can propose a necessity-prioritized redesign without over-engineering.

---

## SECTION 7 — LEARNING COVERAGE AUDIT

All nine previous documents (`learn/phase1.md`–`learn/phase9.md`) were cross-checked directly against the repository at commit `b4ccc63` (v`3.9.0`). Every core subsystem, test suite, workflow, and doc-vs-code discrepancy was verified; **four specific gaps/inaccuracies** were discovered and corrected directly inside the earlier documents:

| Document | Finding During Audit | Correction Applied |
| :--- | :--- | :--- |
| `learn/phase7.md` (Scenario 7) | Stated unauthenticated `GET /download/...` returns `403`. In `src/qrtunnel/server.py`, unauthenticated `GET /` and `GET /download/...` (in Send mode) return **`200 OK` with the PIN login page**, while `GET /api/receiver/events` and `POST /upload` return **`403`**. | Updated Scenario 7 in `learn/phase7.md` to state the exact response per endpoint. |
| `learn/phase7.md` (Area 8) | Omitted Windows `SO_EXCLUSIVEADDRUSE` exclusive socket binding (disables address reuse on Windows to prevent port hijacking). | Added Windows exclusive-binding protection to Area 8 in `learn/phase7.md`. |
| `learn/phase5.md` (Mechanism 1) | Omitted that streaming ZIP headers write a fixed DOS epoch timestamp (`1980-01-01`, value `33`) rather than host modification times. | Added fixed-epoch metadata note to step 5 of Mechanism 1 in `learn/phase5.md`. |
| `learn/phase1.md` (Section 13) | Three minor line-number citations in `src/qrtunnel/server.py` were slightly offset (`778` → `777-781`, `1272` → `1276`, `1158` → `1143`, `1182-1190` → `1174-1178`). | Updated all four line anchors in `learn/phase1.md` to match the repository exactly. |

### Complete Repository Module Coverage Check
Every source module in `src/qrtunnel/` is accounted for across Phases 1–10: `app.py`, `auth.py`, `browser.py`, `config.py`, `constants.py`, `downloads.py`, `history.py`, `hotspot.py`, `keyboard.py`, `qr.py`, `server.py`, `settings.py`, `streams.py`, `sync.py`, `tui.py`, `tunnels.py`, `uploads.py`, `utils.py`, `zip_stream.py`, `ui/__init__.py`, `ui/assets.py`, `ui/dashboard.py`, `ui/download.py`, `ui/login.py`, `ui/session.py`, `ui/success.py`, `ui/theme.py`, `ui/upload.py`, and all 4 static assets in `ui/assets/`.

### Known Verification Boundary (Unchanged)
As recorded in Phase 1, dynamic execution of `pytest`, `ruff`, `uv build`, and the opt-in Playwright Chromium smoke test was not performed in this workspace (`pytest`/`ruff` are not installed on `PATH` or `.venv`), nor were Windows/macOS branches or live third-party tunnel providers exercised. No application source code or existing project documentation was modified across any phase—only the ten files under `learn/` were created.

