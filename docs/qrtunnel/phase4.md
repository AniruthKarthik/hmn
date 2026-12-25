# QRTunnel — Phase 4: Execution Flows, State Transitions, and Failure Paths

> **About This Guide**
> This document traces every architecturally significant operation in **QRTunnel**—user-initiated workflows, automated transitions, and background processes—from initial trigger to final outcome, including cancellations, timeouts, rejections, retries, and partial failures. Every flow is described strictly through conceptual components, decisions, data movement, and state changes, with zero source code or code identifiers.
>
> Consistent conceptual component names are used throughout: **Entry Orchestrator**, **Terminal Picker**, **Admin Listener / Handler**, **Recipient Listener / Handler**, **Session Coordinator**, **Authentication Gate**, **Download Engine**, **Archive Engine**, **Upload & Staging Engine**, **Tunnel Manager**, **Event Broker**, **Heartbeat Watchdog**, **History Database**, **Checksum Cache**, **Settings Store**, **Cleanup Sweeper**, **Presentation Renderer**, **Host Browser**, and **Recipient Browser**.

---

## Brief Context

QRTunnel runs as one host process containing two isolated web listeners—a private loopback **Admin Listener** (`127.0.0.1`, OS-assigned port) for the computer owner and a network-facing **Recipient Listener** (`0.0.0.0`, configured port) for phones or remote browsers—both governed by a shared, thread-safe **Session Coordinator**. Local transfers happen directly over Wi-Fi/Ethernet; public transfers pass through an optional child tunnel process and third-party relay pointing exclusively at the Recipient Listener.

---

## 1. Startup and Session Initialization

### Concrete Scenario
A user runs QRTunnel with no subcommand on a laptop connected to home Wi-Fi (`192.168.1.14`). Alternatively, they invoke the interactive **Terminal Picker**, a direct **Send** command on a folder (`qrtunnel send ./slides -cloudflare`), a **Receive** command, or a short-lived utility command (`history`, `clean`, or `setup`).

### Execution Diagram

```mermaid
sequenceDiagram
    participant User
    participant Orch as Entry Orchestrator
    participant Sweeper as Cleanup Sweeper
    participant Net as Network / Tunnel Manager
    participant Core as Session Coordinator
    participant Admin as Admin Listener
    participant Recip as Recipient Listener
    participant Browser as Host Browser

    User->>Orch: 1. Invoke command + flags
    Orch->>Orch: 2. Parse options (preserve numeric filenames, validate port/expire)
    alt Utility command (history / clean / setup)
        Orch-->>User: 3a. Print history / sweep staging / save credentials & exit
    else Transfer session
        Orch->>Sweeper: 3b. Scan staging root & reap dead-owner leftovers
        Orch->>Orch: 4. Generate 4-digit CSPRNG PIN & discover LAN IP
        alt Default Web UI (no subcommand)
            Orch->>Core: 5a. Initialize idle session (port 6969, PIN, LAN IP, start Watchdog)
            Orch->>Recip: 6a. Bind 0.0.0.0:6969 (accept loop thread)
            Orch->>Admin: 7a. Bind 127.0.0.1:0 (accept loop thread + admin token)
            Orch->>Browser: 8a. Open dashboard URL (unless suppressed)
            Orch-->>User: 9a. Print URL + PIN; wait for quit / expire / stop
        else TUI or direct CLI send/receive
            Orch->>Orch: 5b. Run picker OR validate paths & prompt Proceed [Y/n]
            Orch->>Net: 6b. Verify LAN (or show Hotspot QR & wait up to 30 s)
            Orch->>Core: 7b. Initialize session & bind listeners
            Orch->>Net: 8b. Establish tunnel (if public mode)
            Orch->>Core: 9b. Publish active transfer, QR SVG & PIN
            Orch-->>User: 10b. Print terminal QR (or link only); wait for stop
        end
    end
```

### Step-by-Step Walkthrough

1. **Trigger & Input:** The user launches QRTunnel from a shell with optional flags (`--port`/`-p` or shorthand `-8080`, `-lan`/`-cloudflare`/`-ssh`/`-ngrok`, `--no-browser`, `--no-qr`, `--expire <seconds>`).
2. **Initial Parsing & Validation:** The **Entry Orchestrator** parses arguments allowing global flags on either side of a subcommand. Before treating `-8080` as a port shorthand, it checks whether a file literally named `-8080` exists on disk (and respects the `--` end-of-options delimiter). Conflicting ports, invalid port ranges (outside `1–65535`), or non-positive expiration times are rejected immediately.
3. **Branch for Short-Lived Utility Commands:**
   - *History:* Reads recent rows from the **History Database**, prints a formatted table, and exits.
   - *Clean:* Instructs the **Cleanup Sweeper** to remove temporary staged directories (and optionally clears transfer history), prints reclaimed bytes, and exits.
   - *Setup:* Requires an interactive terminal; prompts for ngrok token (hidden input) or hotspot network details and saves them atomically in the **Settings Store**.
4. **Automated Pre-Flight Garbage Collection:** For any transfer session, the **Cleanup Sweeper** scans the staging root to delete orphaned directories from previously crashed runs (detailed in Operation 11).
5. **PIN & Network Preparation:** A fresh four-digit access code (for example, `4821`) is drawn from an operating-system cryptographic random generator. Local network discovery inspects active physical interfaces (filtering out virtual container and VPN adapters) to learn both the laptop's private address (`192.168.1.14`) and subnet prefix (`/24`).
6. **Three Session Startup Paths:**
   - **Default Web UI:** Initializes the **Session Coordinator** in idle mode (starting the **Heartbeat Watchdog** thread), binds the **Recipient Listener** on port `6969` (or the user-specified port; notably, the random-port fallback is unreachable in default Web UI mode because argument parsing always supplies `6969`), binds the **Admin Listener** on `127.0.0.1` with an OS-assigned port (say `54321`) and a fresh secret admin token, launches the local browser window (unless suppressed or running headless on Linux without a display), prints the URL and PIN to the terminal, and enters the wait loop. *No tunnel opens yet.*
   - **Interactive Terminal Picker:** Requires a real terminal. Guides the user through five screens (Send/Receive/Exit → File Picker with search → Tunnel Mode → Port [Random `20000–60000` or Custom] → Confirm). Once confirmed, it exits raw terminal mode and launches the server with automatic browser launch suppressed.
   - **Direct CLI (`send` / `receive`):** Validates upfront that every shared path exists and is a regular file or directory (rejecting named pipes or missing files) or that the receive directory exists and is writable. Prints a summary and prompts `Proceed? [Y/n]` (assuming `y` if input reaches end-of-file).
7. **LAN & Hotspot Check (CLI/TUI):** If the user chose LAN-only mode and no LAN IP exists, startup aborts with an error. If a public mode was chosen without a LAN IP and hotspot credentials exist in the **Settings Store**, QRTunnel prints a scannable Wi-Fi QR code and polls for a new LAN address every 2 seconds for up to 30 seconds (skippable via `Ctrl+C`).
8. **Execution Order & Completion:** Listeners bind *before* tunnels open, and their accept loops run concurrently on dedicated daemon threads while the main thread blocks in the wait loop (sleeping on a shutdown signal in non-interactive environments, or polling single-key input for `q` / `Ctrl+C` in a terminal).
9. **Intermediate Failures:**
   - Unbindable port (already in use) → prints error, triggers full session shutdown, exits with failure status.
   - Tunnel failure with no LAN fallback → prints provider failure reason, shuts down listeners, exits with failure status.
   - User presses `Ctrl+C` at confirmation prompt or cancels in the picker → exits cleanly without binding any port.

---

## 2. Sharing Files via the Host Dashboard (Staging & Publishing)

### Concrete Scenario
The owner has the dashboard open at `http://127.0.0.1:54321/`, drops two files (`deck.pdf` at 18 MB and `notes.txt` at 4 KB), keeps **LAN** mode on port `6969`, and clicks **Share 2 Files**.

### Execution Diagram

```mermaid
sequenceDiagram
    participant Host as Host Browser
    participant Admin as Admin Listener / Handler
    participant Core as Session Coordinator
    participant Stage as Upload & Staging Engine
    participant Cache as Checksum Cache
    participant Tunnel as Tunnel Manager
    participant QR as Presentation Renderer

    Host->>Admin: 1. POST share request (multipart files, mode=LAN, port=6969)
    Admin->>Admin: 2. Check loopback peer, Host, admin cookie & exact Origin
    Admin->>Core: 3. Acquire file-channel slot (max 16) & record activity
    Admin->>Core: 4. Snapshot current revision (e.g., rev 1)
    Admin->>Stage: 5. Validate Content-Length & multipart boundary; check LAN IP
    Admin->>Stage: 6. Create private temp stage dir + owner PID marker
    Stage-->>Cache: 7. Stream files to stage & cache on-the-fly SHA-256 digests
    Admin->>Core: 8. Lock transition; verify not closed & revision == 1
    Admin->>Tunnel: 9. Resolve URL (LAN URL or start/reuse public tunnel)
    Admin->>QR: 10. Render inline SVG QR for target URL
    Admin->>Core: 11. Retire old stage, register new stage, publish active share & reset auth
    Core->>Core: 12. Increment revision (rev 2); broadcast state event over SSE
    Admin-->>Host: 13. 200 JSON (state + QR SVG + optional fallback notice)
    Host->>Host: 14. Switch UI to active manifest, QR, 4-digit PIN & telemetry panel
```

### Step-by-Step Walkthrough

1. **Trigger & Input:** Clicking **Share Files** submits an asynchronous multipart upload carrying the chosen files, selected mode (`LAN`, `Cloudflare`, `SSH`, or `Ngrok`), and chosen port (`6969`).
2. **Security & Capacity Gate:** The **Admin Handler** rejects the request with `403` unless the socket peer is `127.0.0.1`, the `Host` header matches the admin port, the `qrtunnel_admin` cookie matches, and the `Origin` header equals the dashboard origin. It then claims one of the 16 file-channel slots (returning `503` if saturated) and registers active work with the **Session Coordinator** so the **Heartbeat Watchdog** will not time out during a large drag-and-drop stage.
3. **Revision Snapshot & Early Validation:** Before reading the potentially gigabyte-sized body, it captures the session's current **revision number** (`rev 1`), validates strict `Content-Length` (rejecting chunked framing, missing length, or > 64 GiB) and multipart boundary, and verifies the requested mode is valid (and that a LAN IP exists if mode is `LAN`, otherwise returning `409`).
4. **Private Staging:** Creates a unique `0o700` staging directory stamped with the process's owner PID and streams both files into its `files/` subdirectory while computing each file's SHA-256 digest in memory. Both digests are immediately saved into the **Checksum Cache** so future downloads never re-read the staged files to hash them.
5. **Atomic Connection Commit:** Under the session's transition lock, the handler verifies the session has not closed and that the revision is still `1`. (If the user switched to Receive mode or changed the port while staging ran, it aborts with `409 Conflict` and discards the newly staged directory.)
6. **Publishing & Broadcast:** Retires any previous staging directory (without breaking active downloads holding leases), registers the new stage, updates the active transfer snapshot, resets the **Authentication Gate** with the current PIN (revoking any prior recipient cookies), bumps the revision to `2`, and broadcasts a `state` event over Server-Sent Events (SSE).
7. **Completion & UI Update:** The HTTP response returns the new state JSON (plus any fallback notice if a public tunnel fell back to another route). The **Host Browser** hides the dropzone, displays the shared manifest, QR SVG, four-digit PIN boxes, copyable link, and live telemetry card.
8. **Failure & Recovery Paths:**
   - Upload truncation, bad filename, disk full (`507`), or framing error → deletes the incomplete staging directory immediately, returns an explicit JSON error, and the **Host Browser** re-enables the Share button with an alert so the user can retry.
   - Requested public tunnel fails to start → deletes the new staging directory, keeps the previous session state intact, and returns `502`.
   - Rare post-publish exception after commit → logs the error and closes the connection cleanly without sending a conflicting response.

---

## 3. Changing Port or Switching to Receive Mode (Transactional Rebinding)

### Concrete Scenario
While sharing on port `6969` in **LAN** mode, the owner either updates the port to `8080` in the **Send** panel or clicks **Cloudflare** in the **Receive Files** tab on port `8080`.

### Execution Diagram

```mermaid
flowchart TD
    Req["Admin POST: new port and/or Receive mode"] --> Lock["Acquire Transition Lock & Validate Session Open"]
    Lock --> SameCheck{"Port-only & same port?"}
    SameCheck -->|"Yes"| ReturnNoop["Return current state unchanged (200)"]
    SameCheck -->|"No"| NeedPort{"Port changed?"}

    NeedPort -->|"Yes"| BindCand["Bind Candidate Listener on 0.0.0.0:new_port (accepting=false)"]
    BindCand -->|"Bind fails (in use)"| Rollback409["Return 409; old listener & state untouched"]
    BindCand -->|"Bind ok"| StartCand["Start candidate accept-loop thread"]
    NeedPort -->|"No"| ReuseTunnel

    StartCand --> NeedTunnel["Start new Tunnel for new port & mode"]
    ReuseTunnel{"Same non-LAN mode & active tunnel?"}
    ReuseTunnel -->|"Yes"| KeepOldTunnel["Reuse existing active Tunnel"]
    ReuseTunnel -->|"No"| NeedTunnel

    NeedTunnel -->|"Fails (or port-only forced fallback)"| Rollback["Stop new tunnel, retire candidate listener, keep old state (502)"]
    NeedTunnel -->|"Succeeds"| Commit["Retire old stage (if mode change), update state & PIN reset, bump revision"]
    KeepOldTunnel --> Commit

    Commit --> Flip["Stop old listener accepting; register candidate; flip candidate accepting=true"]
    Flip --> Drain["After old listener active transfers finish → stop old tunnel & close old listener"]
    Drain --> Reply["Return 200 JSON (new state + optional fallback notice)"]
```

### Key Decisions & Subtle Behaviors

- **Order of Operations Prevents Downtime:** The new *candidate* listener is bound and started in a paused state (`accepting=false`) *before* touching the old listener or shutting down the old tunnel. Only after the tunnel and QR code succeed does QRTunnel atomically swap ownership and enable the candidate listener.
- **Port-Only Moves Reject Silent Mode Downgrades:** When the user only changes the port on an active public share, the transition instructs the **Tunnel Manager** to preserve the active mode. If the provider fails on the new port and tries to fall back to a different mode (say, Cloudflare falling back to SSH), the transition **rolls back** with `502` rather than silently downgrading the user's mode.
- **Tunnel Reuse:** Switching from **Send** to **Receive** on the *same* non-LAN mode and port reuses the already-open public tunnel immediately instead of paying a 10–20 second reconnect penalty.
- **Drain-and-Retire:** Once committed, the old listener stops accepting new transfers and aborts *idle* sockets immediately, but lets *in-flight* downloads/uploads finish before closing down and stopping the old tunnel.
- **Concurrent Changes:** Because transitions serialize under the transition lock, two simultaneous port-change clicks run one after the other; the final surviving listener matches the latest committed revision.

---

## 4. Tunnel Establishment, Fallback Chains, and Cancellation

### Concrete Scenario
The user selects **Cloudflare** mode on local port `6969`, or **SSH** mode when `localhost.run` is unreachable.

### Execution Diagram

```mermaid
sequenceDiagram
    participant Caller as Orchestrator / Admin Handler
    participant TM as Tunnel Manager
    participant Child as Process Attempt (Child + Reader Thread)
    participant Relay as External Provider

    Caller->>TM: 1. Start tunnel (mode=Cloudflare, port=6969, cancel event)
    TM->>TM: 2. Build ordered fallback chain: [Cloudflare, SSH] (+ LAN fallback)
    loop Each provider in chain (until success or cancelled)
        TM->>Child: 3. Spawn CLI process (stdout+stderr merged) + reader thread
        Child->>Relay: 4. Outbound connection attempt
        Relay-->>Child: 5. Stream log lines (ANSI codes stripped)
        alt Ready condition met before timeout (20s CF / 12s SSH)
            Child-->>TM: 6a. Accept active public HTTPS URL
            TM-->>Caller: 7a. Return success + backend + optional fallback notice
        else Exits early, error matched, timeout, or cancelled
            TM->>Child: 6b. Terminate (2s wait) → Kill if stuck (2s wait) → Join reader (1s)
            TM->>TM: 7b. Record failure reason; advance to next provider
        end
    end
    alt All public providers failed
        TM-->>Caller: 8. Fall back to LAN URL if available & not cancelled; else fail
    end
```

### Provider Rules & Failure Paths

- **Fallback Sequences:**
  - `Cloudflare` → `SSH` → `LAN` (if LAN IP exists).
  - `SSH` → `Cloudflare` → `LAN`. Inside `SSH`, it tries `localhost.run` first (12 s), then `pinggy.io` on port `443` (12 s).
  - `Ngrok` → `LAN` (does not fall back to SSH or Cloudflare).
- **Readiness Criteria:**
  - **Cloudflare** refuses to mark itself ready on seeing the URL alone; it waits until *both* a `trycloudflare.com` URL *and* an edge-registration log message appear (20 s deadline). Edge connection-refused errors fail fast.
  - **SSH** runs strictly non-interactively with strict host-key verification. If the provider's host key is not trusted in `known_hosts`, it aborts with a clear message instructing the user to verify the key rather than accepting an unverified relay.
  - **ngrok** checks the `NGROK_AUTHTOKEN` environment variable or the **Settings Store**. Missing credentials fail immediately without prompting. Multiple concurrent shares on the same machine reference-count the shared ngrok agent so stopping one share only disconnects its own tunnel; the agent process itself is killed only when the last user stops and QRTunnel originally started it.
- **No Unverified Downloads:** Missing `cloudflared` or `ngrok` binaries immediately fail this provider with installation hints; nothing is downloaded from the internet.
- **Cancellation & Stubborn Child Cleanup:** If the user shuts down the session mid-connection, the shared cancellation event wakes the wait condition within 100 milliseconds. Cleanup sends graceful termination (waiting up to 2 seconds), escalates to forced kill (2 seconds), and joins the reader thread (1 second) so no zombie subprocess or blocked pipe remains.

---

## 5. Recipient Authentication (PIN Login, Cookies, and Rate Limiting)

### Concrete Scenario
A recipient scans `http://192.168.1.14:6969` on their phone. The active session PIN is `4821`.

### Execution Diagram

```mermaid
flowchart TD
    Req["Phone GET / (or any protected route)"] --> HasCookie{"Valid recipient cookie?"}
    HasCookie -->|"Yes"| Allow["Serve Download Page / Upload Page / File"]
    HasCookie -->|"No"| ShowLogin["Return Security Check HTML (200)"]

    ShowLogin --> Submit["Phone POST /login (password=XXXX)"]
    Submit --> ReadBody["Read body <= 4 KiB (strict Content-Length)"]
    ReadBody --> InvalidBody{"Malformed / oversized?"}
    InvalidBody -->|"Yes"| Err400["Return 400 / 411 / 413"]
    InvalidBody -->|"No"| CheckPin{"Active PIN set?"}
    CheckPin -->|"No"| Err503["Return 503 (No share available)"]
    CheckPin -->|"Yes"| Evict["Evict failure records older than 60 s"]

    Evict --> RateCheck{"Peer failures >= 5 OR share failures >= 50?"}
    RateCheck -->|"Yes"| Err429["Return 429 Too Many Attempts"]
    RateCheck -->|"No"| Compare{"4 digits & constant-time match?"}

    Compare -->|"No"| RecordFail["Append (timestamp, socket peer IP)"]
    RecordFail --> HitLimit{"Just hit 5 peer or 50 share failures?"}
    HitLimit -->|"Yes"| Err429
    HitLimit -->|"No"| Err403["Return 403 Login Page + error banner"]

    Compare -->|"Yes"| TokenCap{"Active tokens >= 256?"}
    TokenCap -->|"Yes"| Err429
    TokenCap -->|"No"| Mint["Mint random token (24 h TTL), set HttpOnly SameSite=Lax cookie (+ Secure if matching HTTPS tunnel), 303 → /"]
```

### Important Security & Edge-Case Paths

- **URL Bearer Tokens Rejected:** Passing a token in a query string has no effect; authentication reads exclusively from the `qrtunnel_recipient` cookie.
- **Socket-Peer Identity:** Rate limiting always keys on the actual TCP socket peer address—never on `X-Forwarded-For`, `CF-Connecting-IP`, or `X-Real-IP`. Remote clients behind the same public relay therefore appear as loopback (`127.0.0.1`) and share the 5-failure/60-second bucket, trading relay-side isolation for immunity against header spoofing.
- **Immediate Revocation:** Changing the share, switching between Send and Receive, or stopping the session resets the **Authentication Gate**, instantaneously invalidating every issued cookie and clearing failure history.
- **Conditional `Secure` Cookie Flag:** The `Secure` attribute is added automatically when the request arrives from loopback with a `Host` header matching an active HTTPS public tunnel URL—keeping HTTPS tunnel cookies off plaintext while allowing direct LAN HTTP logins to work in mobile browsers.

---

## 6. Single-File Download (Zero-Copy, Byte Ranges, Parallel Streams, and Checksum Caching)

### Concrete Scenario
An authenticated recipient (or download manager such as `aria2c`) downloads `deck.pdf` (18 MB) using either one full `GET` or two parallel range requests (`bytes=0-9437183` and `bytes=9437184-18874367`).

### Execution Diagram

```mermaid
sequenceDiagram
    participant Client as Recipient / Download Manager
    participant Recip as Recipient Handler
    participant Core as Session Coordinator
    participant DL as Download Engine
    participant Cache as Checksum Cache
    participant Hist as History Database

    Client->>Recip: 1. GET /download/0/deck.pdf (cookie, optional Range / If-Range)
    Recip->>Core: 2. Acquire file slot (max 16) + activity ID
    Recip->>Core: 3. Under transition lock: recheck auth, verify Send mode, register active transfer, snapshot & lease staged dir
    Recip->>DL: 4. Open regular file (O_NONBLOCK), capture identity & compute ETag
    DL->>DL: 5. Parse Range (honoring If-Range against ETag)
    alt Unsatisfiable range
        DL-->>Client: 6a. 416 Range Not Satisfiable (Content-Range: bytes */size)
    else Valid full or partial request
        DL-->>Client: 6b. 200 OK or 206 Partial Content (exact Content-Length, Accept-Ranges, ETag, attachment, nosniff, no-store)
        DL->>Client: 7. Stream 1 MiB chunks (Linux sendfile; on fallback errno, seek + buffered read/write)
        DL-->>Core: 8. Throttled progress updates (max 4 Hz) → SSE to Host Dashboard
        DL->>DL: 9. Re-verify file identity unchanged since open
        alt Partial (ranged) transfer
            DL->>Core: 10a. Merge [start, end] into Range Tracker (cookie, path, ETag)
            Note over DL,Core: Only proceed to step 11 when full [0, size-1] is newly covered
        end
        DL->>Cache: 11. Reuse cached SHA-256 or compute single-flight across concurrent callers
        DL->>Hist: 12. Record send row (filename, size, peer IP, SHA-256)
    end
    Recip->>Core: 13. Release staging lease, active-transfer count, activity ID & file slot
```

### Alternative & Failure Paths

- **Stale `If-Range` Validator:** If the file changed on disk since the client's first chunk, the ETag mismatch causes the server to ignore `Range` and return the complete fresh file (`200 OK`) instead of corrupting the download with mixed halves.
- **Zero-Copy Fallback:** On Linux filesystems that reject `sendfile` (for example, certain network/encrypted mounts), the **Download Engine** catches the fallback error code, seeks to the exact byte offset already sent, and continues seamlessly with buffered reads. If the socket temporarily blocks, it waits up to the 30-second timeout for writability before aborting.
- **Mid-Transfer File Edit or Truncation:** If the file ends early or its metadata identity (size, inode, timestamps) changes before completion, the connection closes abruptly rather than logging success or writing a bogus history entry.
- **Parallel Range Merging:** Multiple concurrent range requests for the same recipient and file version merge overlapping/adjacent intervals in the bounded range tracker (max 256 keys, 256 intervals per key, 15-minute TTL). If the tracker sees a heavily fragmented attack (> 256 disjoint intervals), it resets the interval list to bound memory. Completion and history logging fire *exactly once* when the full byte span is covered.
- **Single-Flight Checksum Deduplication:** If four clients finish downloading an uncached 500 MB file at the same instant, the first thread computes SHA-256 while the other three wait on its in-flight result—eliminating redundant disk reads. (For Web UI staged shares, the hash is already cached from upload time!)
- **Client Disconnect:** Broken pipe / connection reset / abort closes the connection silently with no traceback and skips history recording.

---

## 7. Streaming ZIP Archive Download

### Concrete Scenario
A recipient selects a folder `photos/` (containing 200 images, 1 empty subfolder `raw/`, and 1 nested symbolic link) or clicks **Download Selected (.zip)** for files `0` and `2`.

### Execution Diagram

```mermaid
flowchart TD
    Req["GET /download/all.zip | /download/selected.zip?files=0,2 | /download/photos"] --> Lease["Acquire slot, recheck auth, lease staged dir"]
    Lease --> Enum["1. Enumerate roots strictly once: skip nested symlinks, preserve empty dirs, disambiguate colliding/Windows-unsafe names, record file identities"]
    Enum --> Manifest["2. Build Archive Manifest: compute exact central offset, central size, Zip64 flag & total wire size"]
    Manifest --> Headers["3. Send 200 OK, application/zip, exact Content-Length, attachment, no-store (headers committed)"]

    Headers --> Loop["4. For each entry in manifest"]
    Loop --> FileCheck{"Directory or regular file?"}
    FileCheck -->|"Empty directory"| WriteDir["Write local header + data descriptor"]
    FileCheck -->|"Regular file"| VerifyBefore["Open regular file; verify identity & resolved path match manifest"]
    VerifyBefore --> StreamChunks["Write local header → stream 1 MiB chunks while updating CRC-32 → verify identity after"]
    StreamChunks --> WriteDesc["Write data descriptor (CRC-32, size)"]
    WriteDir --> Loop
    WriteDesc --> Loop

    Loop -->|"All entries done"| CD["5. Write Central Directory records (+ Zip64 EOCD & locator if needed) + EOCD footer"]
    CD --> CheckLen{"Total bytes sent == manifest total_size?"}
    CheckLen -->|"Yes"| Done["Force 100% progress, log terminal & record History (sha256=None)"]
    CheckLen -->|"No / Mid-stream error"| AbortConn["Close connection silently (never emit a second HTTP status)"]
```

### Alternative & Failure Paths

- **Empty Selection:** Calling `selected.zip` with no valid numeric indices returns `400 No files selected` before headers commit.
- **Missing File Before Headers:** If a source vanished during enumeration, returns `404` cleanly.
- **Source Changed Mid-Archive:** Because `Content-Length` is already committed on the wire, any file size/identity mismatch or disappearing file cannot send a valid substitute. The **Archive Engine** raises an error and the handler closes the TCP connection immediately so the client detects an incomplete download instead of receiving a silently corrupted ZIP.
- **Large Archive / Zip64 Trigger:** Automatically promotes headers and footers to 64-bit Zip64 layout if the archive contains `>= 65,535` entries, any single file is `>= 4 GiB - 1`, or the total archive approaches `4 GiB`.
- **Progress Note:** The server throttles ZIP progress updates (`<= 4 Hz`) to the **Host Dashboard** over SSE; it does *not* compute a whole-archive SHA-256 checksum for history.

---

## 8. Recipient Multi-File Upload (Receive Mode)

### Concrete Scenario
In **Receive** mode (saving into `~/Downloads/Inbox`), a recipient chooses `photo.jpg` (3 MB) and `report.pdf` (1.2 MB) on their phone and taps **Upload 2 files**.

### Execution Diagram

```mermaid
sequenceDiagram
    participant Phone as Recipient Browser
    participant Recip as Recipient Handler
    participant Core as Session Coordinator
    participant Ingest as Upload & Staging Engine
    participant Disk as Destination Folder
    participant Cache as Checksum Cache
    participant Hist as History Database

    Phone->>Phone: 1. Validate selection, lock UI, start XHR POST /upload (local upload progress bar)
    Recip->>Core: 2. Check auth (cookie), verify upload mode (else 405), acquire file slot & activity ID
    Recip->>Ingest: 3. Validate single Content-Length (<= 64 GiB) & ASCII multipart boundary
    Ingest->>Disk: 4. Create hidden temp dir inside destination folder
    loop Stream 256 KiB chunks until Content-Length received
        Phone-->>Ingest: 5. Multipart body bytes
        Ingest->>Disk: 6. Write to temp file (1 MiB buffer) & update SHA-256 in memory
        Ingest-->>Core: 7. Throttled Upload progress → SSE to Host Dashboard
    end
    Ingest->>Ingest: 8. Verify closing boundary, no open part, >= 1 file
    Ingest->>Disk: 9. Normalize filenames; commit atomically (link/rename; suffix " (1)" on collision)
    alt Any file fails to publish
        Ingest->>Disk: 10a. Roll back ONLY files committed by this batch (matching dev/inode) & delete temp dir
        Recip-->>Phone: 10b. Error status (400 / 500 / 507); UI enables "Retry upload"
    else Entire batch committed
        Ingest->>Disk: 11. Remove empty hidden temp dir
        Recip->>Cache: 12. Cache computed SHA-256 for each published file
        Recip->>Hist: 13. Record one receive row per file (best-effort; warns if DB fails)
        Recip-->>Core: 14. Broadcast received-file event → SSE updates Host Dashboard list
        Recip-->>Phone: 15. 200 HTML Upload Complete Receipt (Connection: close)
        Phone->>Phone: 16. Replace page with receipt & re-enable session watcher
    end
```

### Alternative & Failure Paths

- **Upload Rejection Before Disk Writes:** Missing `Content-Length` (`411`), chunked/duplicate framing (`400`), oversized request (`413`), non-multipart content type (`415`), or invalid boundary (`400`) all fail before creating any temporary directory.
- **Truncated / Malformed Multipart Body:** Even if `photo.jpg` finished streaming before the connection cut off mid-`report.pdf`, the closing-boundary check fails and **neither file is published**. Everything stays private inside the temporary directory and is deleted immediately.
- **File Count Budget Exceeded:** Exceeding `4,096` files in one request raises `413 Too many uploaded files` and discards the entire batch.
- **Unsafe Filenames:** Names with path traversal (`../../evil`), control or Windows-illegal characters, trailing dots/spaces, > 240 UTF-8 bytes, or reserved Windows device names (`CON`, `PRN`, `AUX`, `NUL`, `COM1–9`, `LPT1–9`) trigger `400 Invalid file name` before publishing the batch.
- **Collision Protection:** If `photo.jpg` already exists in `Inbox`, the uploaded copy commits as `photo (1).jpg`—never overwriting the original or racing uploads.
- **Disk Full / Timeout / Network Failure:** Out-of-space errors return `507 Insufficient storage`; socket timeouts return `408 Upload timed out`. On the phone, the upload page suppresses the session-closed polling error during upload (`_isUploading`), then restores a **Retry upload** button with the status message on any non-200 or network error.

---

## 9. Background Processes: Live Telemetry, Event Streaming, and Idle Watchdog

Three quiet background mechanisms keep both user interfaces synchronized and protect against abandoned sessions.

### 9.1 Server-Sent Events (Snapshot-Then-Stream)
1. When the **Host Browser** opens the dashboard (or a **Recipient Browser** loads a protected page), it opens a persistent `GET` event stream (occupying 1 of the 8 reserved `events` slots; `503` if full).
2. Under the **Session Coordinator** lock, it atomically creates a bounded **Event Queue** (capacity `64`) *and* reads the current state snapshot—preventing any update from being lost in the gap between reading initial state and subscribing.
3. Immediately emits the initial event (`state` for admin; minimal `status` `{closed, event_version}` for recipient).
4. **Backpressure & Coalescing:** When new events publish:
   - Duplicate `state` updates or duplicate `progress` updates for the same transfer ID replace the older queued copy in place instead of filling the queue.
   - If the queue hits `64` items, an expendable in-flight `progress` event is evicted before any non-expendable event (such as `received` or completed progress).
   - A `close` event clears the entire queue so shutdown notification is guaranteed to arrive.
5. **Keepalive & Shutdown:** Every 1.0 second without events, the stream sends a `: keepalive` comment. For recipient streams, the server re-checks cookie validity each iteration; if revoked (e.g., share changed), the stream exits silently. When the session closes, the stream emits `event: close` and closes the socket.
6. **Recipient Resilience:** The current recipient web page listens for `event: close` on SSE and *also* polls a lightweight public status endpoint every 3 seconds (paused during active uploads). After 10 consecutive failed polls (~30 seconds of unreachable server), it displays the **Session Closed** overlay. *(Note: although the server pushes `progress` events on the recipient SSE stream, the current recipient download page does not subscribe to them.)*

### 9.2 Heartbeat & Idle Watchdog
- Every **1.5 seconds**, the **Host Browser** sends a silent heartbeat `POST` (`204 No Content`). The first heartbeat flips `browser_connected` to true, marking that an interactive dashboard is attached. (CLI/TUI headless sessions never flip this flag, so the watchdog never kills them.)
- A daemon **Heartbeat Watchdog** thread wakes every **0.5 seconds** and checks:
  - *Is a browser connected?* AND
  - *Are zero active transfers or staging operations running?* AND
  - *Has silence exceeded **60 seconds** since the later of the last heartbeat or last completed transfer?*
- If all three hold, the watchdog triggers browser-initiated session close—terminating transfers, revoking auth, cleaning staged files, and shutting down the process cleanly.

---

## 10. Reading, Migrating, and Clearing Transfer History

### Concrete Scenario
A user opens the **History** tab on the dashboard (or runs `qrtunnel history --limit 20`) on a machine upgraded from an older version that still has a legacy JSON history file.

### Execution Flow

1. **Lazy Check:** Reading history when neither the SQLite database nor legacy JSON file exists returns an empty list immediately without creating any file on disk.
2. **Automatic One-Time Migration:** On the first connection where the database schema version (`user_version`) is `0`:
   - Acquires an immediate exclusive SQLite write transaction (`BEGIN IMMEDIATE`) and re-checks `user_version` so two processes starting simultaneously never double-migrate.
   - Creates the `transfers` table (`id`, `timestamp`, `direction`, `filename`, `size`, `client_ip`, `sha256`).
   - Reads up to the last `1,000` valid dict entries from the legacy JSON file (tolerating missing/corrupt files cleanly and clamping invalid sizes to `0`), bulk-inserts them, and sets `user_version = 1`.
   - If the process crashes before setting `user_version = 1`, the transaction rolls back and the next run safely retries migration.
3. **Recording New Rows & Retention:** Every completed upload or single-file download inserts a row with UTC timestamp and optional SHA-256, and in the *same* transaction deletes any rows beyond the newest `1,000`.
4. **Cursor-Based Pagination:** Dashboard requests ask for up to `100` rows (default `50`) optionally older than a sequence cursor (`before=<id>`). The query fetches `limit + 1` rows newest-first, computes `next_before` if an extra row exists, and returns rows oldest-to-newest (the dashboard reverses them for display and prepends older pages when the user clicks **Load older transfers**).
5. **Clearing History:** Clicking **Clear** (after confirmation prompt) or running `qrtunnel clean --all` deletes all rows from `transfers` inside a transaction and resets the dashboard's in-memory pagination state.

---

## 11. Deferred Staging Cleanup, Orphan Garbage Collection, and Shutdown

### Concrete Scenario
Three distinct cleanup triggers keep disk space bounded without ever deleting user source files or interrupting active downloads:

1. **Share Change While Downloading (Reader Lease / Deferred Deletion):**
   - Phone A is halfway through downloading `video.mp4` from staging folder `S1` (holding lease count `1` on `S1`).
   - Host clicks **Share** with a new file `notes.pdf`, staged in `S2`.
   - `S1` is added to the *retired* set and removed from active paths, but **not deleted yet** because its lease count is `1`.
   - Phone A finishes downloading `video.mp4` cleanly and drops its lease (count hits `0`).
   - Immediately inside lease release, the **Session Coordinator** checks retired directories with zero readers, verifies `S1` is a real directory strictly inside the staging root (no symlinks), and deletes `S1`.
2. **Fault-Isolated Session Shutdown:**
   - Triggered by: clicking **Stop Transfer & Close**, pressing `q` or `Ctrl+C`, receiving `SIGTERM`, hitting `--expire`, or the 60-second **Heartbeat Watchdog**.
   - Browser stop replies `204 No Content` and flushes *before* triggering close so the UI sees confirmation immediately.
   - Shutdown executes inside an isolated wrapper (a failure in one resource never skips the remaining steps):
     1. Set closed/shutdown events, stop watchdog timer, wipe authentication PIN & tokens, broadcast `event: close` to all SSE queues, and retire current staging directories.
     2. Stop active tunnel child process.
     3. For every active and draining listener: stop accepting new transfers → shut down accept loop → abort open client sockets → close server socket.
     4. Reap unleased retired staging directories.
     5. Join the watchdog thread (1-second timeout).
3. **Startup Orphan Garbage Collection & Manual Cleanup:**
   - On every startup (non-forced mode), the **Cleanup Sweeper** iterates direct children of the staging root, skipping symbolic links and any resolved path escaping the staging root.
   - Reads the `.owner_pid` file inside each directory:
     - If the PID matches the current process or reports *alive* (POSIX signal 0 or Windows `OpenProcess`/`GetExitCodeProcess`), **skip it** (protects parallel QRTunnel sessions).
     - If `.owner_pid` is missing/corrupt and the directory was modified within the last **15 minutes**, **skip it** (protects an in-progress directory creation race).
     - Otherwise delete recursively (clearing read-only attributes on Windows if needed) and count reclaimed bytes only if the path actually disappeared.
   - Manual `qrtunnel clean` runs the same sweeper in forced mode (ignoring owner PID checks) and prints total reclaimed bytes.

---

## Summary: What Runs Sequentially, Concurrently, and Asynchronously?

| Dimension | Examples in QRTunnel |
| :--- | :--- |
| **Sequential (Ordered)** | Startup GC → bind listeners → open browser; transition lock around port/mode swap; upload chunk ingest → boundary verify → atomic publish; archive enumeration → manifest → headers → entries → central directory → footer; fault-isolated shutdown steps |
| **Concurrent (Parallel Threads)** | Multiple HTTP downloads/uploads up to 16 transfer slots; admin + recipient listener accept loops; parallel byte-range requests merging in Range Tracker; multiple processes writing SQLite history or locked JSON settings |
| **Asynchronous (Decoupled / Event-Driven)** | Host dashboard SSE stream pushing progress/state/received/close; 1.5 s heartbeat pings vs. 0.5 s watchdog thread; tunnel child process stdout reader thread; old-tunnel teardown deferred until old listener transfers drain; staged-dir deletion deferred until last reader lease releases |

---

## Flow-Reconstruction Exercises

Trace each scenario verbally or on paper from trigger to final outcome—including at least one failure branch—without opening the source code.

1. **The Mid-Share Switch:** A phone is downloading a 200 MB file staged from the web dashboard. At 40%, the owner switches to **Receive** mode on the same port using **Cloudflare**. Trace what happens to (a) the active download, (b) the old staged directory, (c) the phone's existing session cookie, and (d) the phone's browser if it was watching the old page.
2. **The Double-Click Port Conflict:** The owner types port `22` (already occupied by SSH) into the dashboard's **Send** panel while actively sharing files on port `6969` via `localhost.run`. Trace exactly what happens to the candidate listener, the active tunnel, the revision number, and the HTTP response shown to the owner.
3. **The Half-Sent Upload:** A phone selects 3 photos (`a.jpg`, `b.jpg`, `c.jpg`) to upload into a folder that already contains `a.jpg`. The Wi-Fi drops halfway through `c.jpg`. Trace what is on disk before, during, and after the failure, what status/UI the phone displays, and whether `a.jpg` or `b.jpg` appears in the **History** tab.
4. **The Relay Guessing Storm:** Two different remote users connect through the same Cloudflare tunnel URL. User 1 enters the wrong PIN 5 times in 20 seconds. Immediately afterward, User 2 enters the *correct* PIN. Trace what happens and explain *why*.
5. **The Disappearing Folder File:** A recipient requests `all.zip` containing 50 files. After `Content-Length` is sent and file #18 begins streaming, someone on the host deletes or edits file #18 on disk. Trace what happens next—why doesn't the server return HTTP `404` or `500`?
6. **The Abandoned Dashboard:** The owner runs `qrtunnel`, drags a file to share, and then force-closes their browser window without clicking Stop. No phone is currently downloading. Trace what happens over the next 60 seconds—and explain how the timeline would change if a phone *were* actively downloading a large file during that window.

### Brief Verification Hints
1. Download keeps reading via its staging lease until done, then triggers deferred cleanup of the old stage; old cookie is immediately revoked by auth reset; recipient SSE drops on failed auth re-check while existing downloads keep their snapshot.
2. Candidate bind fails with `409` before touching the running `6969` listener or `localhost.run` tunnel; revision does not advance.
3. `a.jpg` (existing) is untouched; uploaded `a.jpg` and `b.jpg` stay in the hidden temp dir, fail closing-boundary check, never publish, leave zero new history rows; phone unlocks UI and offers Retry upload.
4. Both arrive from loopback (`127.0.0.1`) with forwarding headers ignored, so User 2 hits the shared 5-failure/60-second peer lockout and receives `429` until the window expires.
5. HTTP status and `Content-Length` are already committed on the wire; the engine detects the identity/size mismatch, aborts, and closes the TCP socket cleanly so the client sees an incomplete download rather than a corrupted archive or malformed second HTTP status.
6. Heartbeats stop; once idle time past the last heartbeat/activity exceeds 60 s with zero active work, the watchdog initiates clean shutdown. An active download suppresses watchdog shutdown until it finishes, restarting the 60 s timer from completion.

