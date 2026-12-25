# QRTunnel — Phase 9: Complete Diagram-Based Architecture Learning Guide

> **About This Guide**
> This self-contained guide teaches **QRTunnel** (v3.9.0) visually across **16 focused diagrams** spanning context, high-level and detailed architecture, end-to-end sequences, data flow, entity relationships, state machines, concurrency, async event delivery, networking, failure recovery, deployment, core algorithms, and security trust boundaries.
>
> Every diagram accurately reflects the **implemented v3.9.0 system**. Any deliberate simplifications for readability are explicitly labeled. Meaningful conceptual component names are used throughout—zero source code, file paths, or programming identifiers.

---

## Visual Reading Guide

- **Progressive Detail:** Start with **D1** (one black box), expand into **D2** (two listeners), then **D3** (eleven logical subsystems).
- **Important Legend:** Unless a diagram explicitly labels a node as a *separate process*, *browser*, or *external machine*, assume logical components live inside **one single QRTunnel host process**.
- **Notation:** Rectangles = components/entities; rounded boxes = states; arrows show the direction of data, requests, or control calls. Dashed arrows indicate optional, asynchronous, or fallback paths.

---

## D1. System Context Diagram (Level 0)

**What it represents:** The simplest possible view of QRTunnel as a single black box surrounded by its human actors and external systems.  
**When it is useful:** Opening an architectural explanation, onboarding a new reader in 30 seconds, or framing scope in an interview.  
*(Conceptual simplification: hides all internal listeners, threads, and storage tiers inside one box.)*

```mermaid
flowchart LR
    Owner["Host Owner"]
    Recipient["Recipient Device (Browser)"]
    System["QRTunnel (Host Computer)"]
    Storage["Local Filesystem (Files, Settings, History)"]
    Relay["Optional Public Tunnel Services"]

    Owner -->|"Files / folder, mode, port, PIN confirmation, stop"| System
    System -->|"QR code, 4-digit PIN, live dashboard, terminal logs"| Owner

    Recipient -->|"QR scan, PIN login, download or upload requests"| System
    System -->|"Web pages, file downloads, ZIP streams, upload receipt"| Recipient

    System <-->|"Reads shared files; writes uploads, settings & history"| Storage
    System <-->|"Outbound encrypted tunnel (public modes only)"| Relay
    Relay <-->|"HTTPS relayed requests & bytes"| Recipient
```

**Elements & responsibilities:** *Host Owner* controls the session from the machine running QRTunnel. *Recipient Device* uses any standard browser with zero installation. *QRTunnel* coordinates access, transfers, and lifecycle. *Local Filesystem* holds user files, private settings, history, and temp space. *Optional Public Tunnel Services* (Cloudflare, SSH relays, ngrok) bridge NAT only when explicitly requested.  
**Connections:** Control/UI flows bidirectionally between Owner and QRTunnel; transfer requests/bytes flow directly between Recipient and QRTunnel (LAN) or via the Relay (public mode).  
**Step-by-step:** Owner picks Send or Receive → QRTunnel prepares QR + PIN → Recipient connects via browser → bytes move to/from local storage → Owner closes session.  
**Draw from memory:** Draw one center box. Put two people on the left/top-right (Owner, Recipient). Put Disk below and Cloud on the far right (dashed or labeled optional). Label inputs and outputs on each edge.  
**Interview pitch:** *"QRTunnel is a local file-sharing tool with two actors—the host owner and a zero-install recipient browser—talking to local storage, with optional third-party tunnel relays solely when crossing outside the local network."*

---

## D2. Simplified High-Level Architecture (Level 1: Dual-Listener Split)

**What it represents:** The foundational internal split separating private host controls from externally reachable recipient traffic inside one running process.  
**When it is useful:** Explaining why public internet tunnels cannot expose host dashboard controls.

```mermaid
flowchart TB
    subgraph Host["Host Computer"]
        HostBrowser["Host Browser Window (Separate Process)"]
        subgraph App["Single QRTunnel Process"]
            AdminDoor["Admin Listener (127.0.0.1, ephemeral port)"]
            RecipDoor["Recipient Listener (0.0.0.0, configured port)"]
            Core["Session Coordinator (State, Auth, Locks, Events)"]
        end
        TunnelProc["Optional Tunnel Child Process"]
        Disk["Local Disk"]
    end

    Phone["Recipient Browser (Another Device)"]
    Cloud["Public Relay Edge"]

    HostBrowser <-->|"HTTP + SSE (loopback only)"| AdminDoor
    AdminDoor <-->|"Control calls & state snapshots"| Core
    RecipDoor <-->|"Auth checks, leases & progress"| Core
    Core <-->|"Files, SQLite history & JSON settings"| Disk

    Phone <-->|"Direct LAN HTTP"| RecipDoor
    Phone <-->|"HTTPS"| Cloud
    Cloud <-->|"Encrypted Tunnel"| TunnelProc
    TunnelProc <-->|"Loopback HTTP"| RecipDoor
```

**Elements & responsibilities:** *Admin Listener* accepts private loopback owner requests only. *Recipient Listener* serves login, downloads, and uploads. *Session Coordinator* acts as the single in-memory source of truth. *Host Browser* and *Tunnel Child Process* run as separate OS processes.  
**Connections:** Crucially, the Tunnel Child Process connects **only** to the Recipient Listener—never to the Admin Listener.  
**Step-by-step:** Host opens loopback dashboard → configures share via Admin Listener → Coordinator updates state → Recipient hits Recipient Listener (directly on LAN or through Tunnel) → Coordinator enforces auth and records outcomes.  
**Draw from memory:** Draw a big Host box containing one Process box. Put **two doors** inside it (`127.0.0.1` and `0.0.0.0`) feeding one center Core. Connect Host Browser to the loopback door; connect Phone and Tunnel **only** to the `0.0.0.0` door.  
**Interview pitch:** *"Even though QRTunnel runs as a single modular monolith, it enforces control-plane/data-plane separation using two sockets: a loopback-only admin listener and a network-facing recipient listener. Tunnels only ever forward to the recipient port."*

---

## D3. Detailed Component Architecture (Level 2: 11 Logical Subsystems)

**What it represents:** All eleven logical subsystems inside the single QRTunnel process and their dependency direction.  
**When it is useful:** Walking through internal modularity, boundaries, and responsibility ownership without touching file paths.

```mermaid
flowchart TD
    Orch["1. Entry & Lifecycle Orchestrator"]
    TUI["2. Interactive Terminal Picker"]
    Router["3. Dual-Listener HTTP Router"]
    Core["4. Session Coordinator & Event Broker"]
    Auth["5. Recipient Authentication Gate"]
    Single["6. Single-File Download Engine"]
    Zip["7. Streaming ZIP Engine"]
    Ingest["8. Multipart Upload & Staging Engine"]
    UI["9. Presentation & QR Renderer"]
    Conn["10. Network Discovery & Tunnel Manager"]
    Store["11. Local Persistence & Checksum Cache"]

    Orch -->|"runs picker"| TUI
    Orch -->|"initializes & stops"| Core
    Orch -->|"starts listeners"| Router
    Orch -->|"CLI/TUI tunnel"| Conn
    Orch -->|"prints QR & opens browser"| UI

    Router -->|"state, leases, events"| Core
    Router -->|"PIN & cookie checks"| Auth
    Router -->|"file GET / Range"| Single
    Router -->|"folder / multi ZIP"| Zip
    Router -->|"POST upload / stage"| Ingest
    Router -->|"HTML & QR SVG"| UI
    Router -->|"rebind tunnel"| Conn

    Core -->|"owns & resets"| Auth
    Core -->|"owns history access"| Store
    Core -->|"owns range tracker"| Single
    Core -->|"stops active tunnel"| Conn

    Single -->|"lookup / store SHA-256"| Store
    Ingest -->|"seed SHA-256"| Store
    Conn -->|"read token & hotspot"| Store
    Zip -->|"reuses file-identity opener"| Single
```

**Elements & responsibilities:** Orchestrator owns startup/CLI/shutdown; Terminal Picker handles 5-screen arrow-key selection; HTTP Router enforces framing/concurrency/isolation and dispatches requests; Session Coordinator owns live state, transition lock, leases, SSE queues, and watchdog; Auth Gate handles PIN/rate limits/tokens; Single-File Engine handles `Range`/`sendfile`/range-merging; ZIP Engine streams stored Zip64 archives; Upload Engine handles strict multipart ingest/atomic publish; Presentation Renderer outputs Bauhaus HTML/QR; Tunnel Manager handles LAN discovery and provider subprocesses; Persistence handles locked JSON, SQLite history, and LRU single-flight checksum cache.  
**Connections:** Dependencies flow strictly downward from orchestration → routing → specialized engines → core/persistence, avoiding circular runtime ownership.  
**Step-by-step:** Entry Orchestrator starts Router, Coordinator, and optionally Tunnel Manager; incoming HTTP requests land at Router, which checks Auth/Coordinator, delegates heavy work to one of three transfer engines, updates Coordinator/Persistence, and replies via Presentation Renderer or raw streams.  
**Draw from memory:** Draw 4 horizontal tiers: Top (Orchestrator + Picker), Upper-Middle (HTTP Router), Core Row (Coordinator + Auth + Presentation + Tunnel Manager), Bottom (3 Transfer Engines + Persistence). Wire downward arrows only.  
**Interview pitch:** *"Internally, QRTunnel is cleanly stratified into orchestration, HTTP routing, a central session coordinator, three specialized streaming transfer engines, connectivity management, presentation rendering, and lightweight local persistence—with zero microservice sprawl."*

---

## D4. End-to-End Sequence: Host Web UI Send → Single-File Download

**What it represents:** Complete chronological execution from dragging files into the dashboard to a phone finishing a download.  
**When it is useful:** Tracing how staging, checksum pre-seeding, authentication, reader leases, zero-copy transfer, and SSE telemetry cooperate.

```mermaid
sequenceDiagram
    participant Host as Host Browser
    participant Admin as Admin Handler
    participant Stage as Upload/Staging Engine
    participant Core as Session Coordinator
    participant Cache as Checksum Cache
    participant Tunnel as Tunnel Manager
    participant Phone as Recipient Browser
    participant Recip as Recipient Handler
    participant DL as Download Engine
    participant DB as History Database

    Host->>Admin: 1. Share files (multipart, mode, port)
    Admin->>Core: 2. Check admin guards, slot (16 max) & snapshot revision
    Admin->>Stage: 3. Stream to private staging dir + PID marker
    Stage->>Cache: 4. Cache SHA-256 computed while streaming
    Admin->>Core: 5. Under transition lock: verify revision & open session
    Core->>Tunnel: 6. Resolve LAN URL or start/reuse public tunnel
    Tunnel-->>Core: 7. Active target URL
    Core-->>Host: 8. Publish state + QR SVG + PIN (JSON reply & SSE)

    Phone->>Recip: 9. GET / → receives PIN login page
    Phone->>Recip: 10. POST /login (4-digit PIN)
    Recip-->>Phone: 11. 303 Redirect + HttpOnly session cookie
    Phone->>Recip: 12. GET /download/0/file (optional Range / If-Range)
    Recip->>Core: 13. Recheck auth, snapshot share & acquire reader lease
    Recip->>DL: 14. Stream 1 MiB chunks (Linux sendfile / fallback)
    DL-->>Core: 15. Throttled progress (4 Hz) → SSE to Host Browser
    DL->>Cache: 16. Instant cache hit (no disk re-read!)
    DL->>DB: 17. Insert send record (if full or full range newly covered)
    Recip->>Core: 18. Release reader lease (deletes stage if retired & count=0)
```

**Connections & key insight:** Note step 4 feeding step 16—because Web UI staging computes SHA-256 during initial ingest, downloads never re-read the disk to hash! Note also that CLI/TUI Send skips steps 1–4 and shares original files in place.  
**Draw from memory:** Place Host on left, Recipient/Phone on right, Server components in middle. Draw two acts: **Act I (Prepare)** moves Host → Stage → Cache → Tunnel → QR. **Act II (Deliver)** moves Phone → Login → Lease → Stream → Cache hit → History → Release lease.  
**Interview pitch:** *"Notice the two performance optimizations built right into the sequence: SHA-256 is computed during staging so downloads get an instant cache hit, and the transition lock is held only during the brief admission/lease step—never during the long file stream."*

---

## D5. End-to-End Sequence: Recipient Multi-File Upload (Receive Mode)

**What it represents:** Complete chronological flow when a phone uploads multiple files to the host's destination folder.  
**When it is useful:** Explaining upload safety, all-or-nothing batch validation, atomic publication, and live host notification.

```mermaid
sequenceDiagram
    participant Phone as Recipient Browser
    participant Recip as Recipient Handler
    participant Ingest as Upload & Staging Engine
    participant Disk as Destination Folder
    participant Cache as Checksum Cache
    participant DB as History Database
    participant Core as Session Coordinator
    participant Host as Host Browser

    Phone->>Recip: 1. POST /upload (multipart batch, session cookie)
    Recip->>Core: 2. Verify auth, upload mode, file slot & activity ID
    Recip->>Ingest: 3. Validate strict Content-Length & ASCII boundary
    Ingest->>Disk: 4. Create hidden temp dir inside destination
    loop 256 KiB chunks
        Phone-->>Ingest: 5. Multipart body bytes
        Ingest->>Disk: 6. Write temp file (1 MiB buffer) + update SHA-256
        Ingest-->>Core: 7. Throttled progress → SSE to Host Browser
    end
    Ingest->>Ingest: 8. Verify closing boundary & >= 1 complete file
    Ingest->>Disk: 9. Normalize names; atomic link/rename (suffix on collision)
    alt Any file fails publish
        Ingest->>Disk: 10a. Roll back only this batch (matching dev/inode) & remove temp dir
        Recip-->>Phone: 10b. Error code (400/500/507) → UI enables Retry
    else Batch committed
        Ingest->>Disk: 11. Remove empty temp dir
        Recip->>Cache: 12. Cache computed SHA-256 per file
        Recip->>DB: 13. Append receive row per file (best effort)
        Recip-->>Core: 14. Broadcast received-file event → SSE updates Host list
        Recip-->>Phone: 15. 200 HTML Upload Complete Receipt (Connection: close)
    end
```

**Draw from memory:** Split into 4 phases: **Gate** (auth/framing), **Private Stream** (hidden temp dir + live SHA-256), **Atomic Commit** (boundary check + sanitize + link/rename or rollback), **Notify** (cache + history + SSE + receipt).  
**Interview pitch:** *"Uploads never touch final filenames while bytes are arriving. Everything streams privately on the same filesystem, verifies the closing boundary, sanitizes filenames, and commits atomically with batch rollback if any single file fails."*

---

## D6. Authoritative vs. Derived Data-Flow Diagram

**What it represents:** Where each category of data lives authoritatively versus what is merely a cached, rendered, or ephemeral copy.  
**When it is useful:** Debugging stale-state questions and explaining persistence boundaries.

```mermaid
flowchart LR
    subgraph Auth["Authoritative Homes"]
        Session["Session Coordinator (Live RAM)"]
        AuthStore["Auth Gate (Live RAM)"]
        HistDB["SQLite History DB (Durable Disk)"]
        Settings["Locked JSON Settings (Durable Disk)"]
        FS["Host Filesystem (User Files & Staging)"]
    end

    subgraph Derived["Derived / Transient Copies"]
        DashState["Host Dashboard DOM (Browser RAM)"]
        QRImg["QR SVG / Terminal ASCII"]
        HashLRU["SHA-256 LRU Cache (RAM, max 2,048)"]
        Manifest["Archive Manifest (Per-Request RAM)"]
    end

    Session -->|"Snapshot + SSE deltas"| DashState
    Session -->|"Target URL"| QRImg
    FS -->|"Streamed / lazy SHA-256"| HashLRU
    FS -->|"One-time metadata walk"| Manifest
    HistDB -->|"Cursor-paged JSON"| DashState
    Settings -->|"ngrok token / hotspot QR"| TM["Tunnel & Hotspot Helpers"]
    AuthStore -->|"Allow / Deny"| Handlers["HTTP Handlers"]
```

**Step-by-step:** Every piece of truth has exactly one authoritative home; derived views (dashboard UI, QR graphics, checksum cache, archive manifest) are rebuilt cheaply from their home whenever needed.  
**Draw from memory:** Left column = 5 homes (2 RAM, 2 durable app files, 1 user disk). Right column = 4 derived copies. Draw one-way arrows from left to right.  
**Interview pitch:** *"QRTunnel avoids synchronization drift by never treating UI state or caches as authoritative—the checksum cache invalidates itself via file identity metadata, and every reconnect pulls a fresh state snapshot."*

---

## D7. Conceptual Entity-Relationship Diagram

**What it represents:** The logical data entities managed by QRTunnel and their cardinalities (distinguishing in-memory ownership from durable records).  
**When it is useful:** Explaining what data exists, how entities relate, and why no database foreign keys are needed.  
*(Conceptual simplification: only `HISTORY_RECORD` lives in SQLite; `LOCAL_SETTINGS` lives in JSON; all other entities live in memory or on the filesystem.)*

```mermaid
erDiagram
    TRANSFER_SESSION ||--|| TRANSFER_SNAPSHOT : "publishes"
    TRANSFER_SESSION ||--|| AUTH_STATE : "owns"
    TRANSFER_SESSION ||--|{ EVENT_QUEUE : "fans out to (0..8)"
    TRANSFER_SESSION ||--o{ STAGED_DIRECTORY : "leases & retires"
    TRANSFER_SESSION ||--o{ PROGRESS_ENTRY : "tracks (<=64)"
    TRANSFER_SESSION ||--o{ RANGE_SET : "merges (<=256)"
    TRANSFER_SESSION ||--o| TUNNEL_HANDLE : "manages (0..1)"

    AUTH_STATE ||--o{ FAILURE_ENTRY : "window (<=50)"
    AUTH_STATE ||--o{ SESSION_TOKEN : "issues (<=256)"
    STAGED_DIRECTORY ||--|{ STAGED_FILE : "contains"
    TRANSFER_SESSION ||--o{ HISTORY_RECORD : "appends (no FK)"

    LOCAL_SETTINGS ||--o| NGROK_TOKEN : "stores optional"
    LOCAL_SETTINGS ||--o| HOTSPOT_PROFILE : "stores optional"
```

**Draw from memory:** Put `TRANSFER_SESSION` at the hub radiating to Snapshot, Auth (→ Failures, Tokens), Queues, Staged Dirs (→ Files), Progress, Ranges, Tunnel, and detached History. Put `LOCAL_SETTINGS` off to the side with Token + Hotspot.  
**Interview pitch:** *"Almost all relationships are in-memory session ownership; the single SQLite history table intentionally stores self-contained snapshots without foreign keys so audit rows outlive ephemeral sessions."*

---

## D8. State Machine: Transfer Session & Staged Directory Lifecycles

**What it represents:** Valid states, triggers, and terminal conditions for both an entire session and a Web UI staged directory.  
**When it is useful:** Explaining startup modes, deferred cleanup, and why shutting down is permanent.

```mermaid
stateDiagram-v2
    state "Transfer Session" as Sess {
        [*] --> Idle: Web UI startup
        [*] --> Waiting: CLI / TUI launch
        Idle --> Waiting: Share files / switch to Receive
        Waiting --> Waiting: New share / port / mode (rev++, auth reset)
        Idle --> Stopped: Stop / quit / SIGTERM / expire / 60s watchdog
        Waiting --> Stopped: Stop / quit / SIGTERM / expire / 60s watchdog
        Stopped --> [*]
    }

    state "Web UI Staged Directory" as Stage {
        [*] --> Creating: Share upload starts
        Creating --> Active: Commit succeeds (PID written)
        Creating --> Deleted: Upload / tunnel / rev fails
        Active --> Active: Reader lease ++ / --
        Active --> Retired: Replaced or session stop
        Retired --> Retired: Leases > 0 (wait)
        Retired --> Deleted: Leases == 0 & path guard passes
        Active --> Orphaned: Hard crash (dead PID)
        Orphaned --> Deleted: Next startup GC / clean
        Deleted --> [*]
    }
```

**Draw from memory:** For Session, draw 3 boxes (`Idle → Waiting → Stopped`) with a self-loop on Waiting. For Stage, draw `Creating → Active → Retired → Deleted`, plus `Orphaned → Deleted` from hard crashes.  
**Interview pitch:** *"Retired staged directories never vanish under an active download—they linger in a Retired state until their reader-lease counter hits zero, and hard-crash orphans are swept on the next startup via owner-PID checks."*

---

## D9. State Machine: Uploaded File & Auth Token Lifecycles

**What it represents:** How incoming uploaded files move from raw network bytes to safe user-owned files, and how recipient tokens expire or revoke.  
**When it is useful:** Answering "what happens on truncation?" and "how long does a stolen cookie work?"

```mermaid
stateDiagram-v2
    state "Uploaded File" as Up {
        [*] --> Streaming: Part begins
        Streaming --> TempStaged: Part complete + SHA-256
        Streaming --> Discarded: Drop / limit exceeded
        TempStaged --> Discarded: Bad boundary / bad name
        TempStaged --> Published: Atomic link or rename
        Published --> RolledBack: Later file fails (same dev/inode)
        Published --> UserOwned: Batch complete
        Discarded --> [*]
        RolledBack --> [*]
        UserOwned --> [*]
    }

    state "Recipient Session Token" as Tok {
        [*] --> Active: Valid PIN (tokens < 256)
        Active --> Expired: Age > 24 h
        Active --> Revoked: Share change / mode flip / stop
        Expired --> [*]
        Revoked --> [*]
    }
```

**Draw from memory:** Trace the happy spine (`Streaming → TempStaged → Published → UserOwned`) and hang three exits off it (`Discarded` twice, `RolledBack` once). Below it draw a triangle for Token (`Active → Expired | Revoked`).  
**Interview pitch:** *"An uploaded file is never visible to the user until the entire multipart batch validates and commits. On any failure, only entries created by that exact batch roll back. Auth tokens last 24 hours at most and revoke instantaneously on any share change."*

---

## D10. Concurrency, Bulkhead Channels & Thread Model

**What it represents:** How threads share the single process and how nested semaphores reserve guaranteed capacity for control requests.  
**When it is useful:** Answering scalability questions and proving heavy downloads cannot freeze the Stop button.

```mermaid
flowchart LR
    subgraph Threads["Thread Roles in One Process"]
        Main["Main Thread (Wait Loop / Keys / Cleanup)"]
        Accept["Listener Accept Threads (Admin, Recip, Candidate)"]
        Workers["Per-Request Worker Threads (Bounded by 48)"]
        Watch["Heartbeat Watchdog Thread (0.5 s tick)"]
        Reader["Tunnel Reader Thread (Optional Subprocess)"]
    end

    subgraph Bulkhead["Nested Channel Semaphores (Per Listener)"]
        Cap48["Total Client Cap: 48 Slots (Overflow -> 503)"]
        Cap16["File / Staging Lane: Max 16"]
        Cap8["SSE Event Lane: Max 8"]
        Free24["Guaranteed Headroom: >= 24 Slots (Stop, Login, Status, Heartbeat, History)"]
    end

    Workers --> Cap48
    Cap48 --> Cap16
    Cap48 --> Cap8
    Cap48 --> Free24
```

**Step-by-step:** Incoming socket acquires 1 of 48 client slots (else immediate `503`). Heavy file operations *additionally* claim 1 of 16 file slots; SSE streams *additionally* claim 1 of 8 event slots. Because `16 + 8 = 24 < 48`, at least `24` worker slots always remain free for control calls.  
**Draw from memory:** Draw a big `48` box split into `16` (Files), `8` (SSE), and `24+` (Control Headroom). Beside it list the 5 thread roles.  
**Interview pitch:** *"QRTunnel applies the bulkhead pattern inside a threaded server: capping file transfers at 16 and SSE streams at 8 inside a 48-client pool guarantees at least 24 slots stay open for login, status, heartbeats, and Stop."*

---

## D11. Asynchronous Event Bus, Coalescing Queue & Watchdog

**What it represents:** How live progress and shutdown signals move asynchronously from transfer threads to browsers, and how abandoned dashboards self-terminate.  
**When it is useful:** Explaining real-time telemetry, backpressure, and idle shutdown without race conditions.

```mermaid
flowchart LR
    Producers["Producers (Downloads, Uploads, State Swaps, Close)"]
    Coord["Session Coordinator (Atomic Snapshot + Publish Lock)"]
    Q1["Subscriber Queue 1 (Max 64: Coalesce / Shed / Close-Clear)"]
    Q2["Subscriber Queue 2 (Max 64)"]
    HostSSE["Host Browser SSE (1 s keepalive)"]
    RecipSSE["Recipient Browser SSE (1 s keepalive; UI watches close)"]
    HB["Host Heartbeat (Every 1.5 s)"]
    WD["Watchdog Thread (0.5 s tick; 60 s idle timeout)"]

    Producers -->|"progress (4 Hz), state, received, close"| Coord
    Coord -->|"publish"| Q1
    Coord -->|"publish"| Q2
    Q1 -->|"stream"| HostSSE
    Q2 -->|"stream (recheck auth)"| RecipSSE
    HostSSE -.->|"periodic POST"| HB
    HB -->|"refresh timestamp"| WD
    WD -.->|"timeout & no active work"| Coord
```

*(Note: QRTunnel also includes a 3-second recipient status-poll fallback alongside SSE for shutdown detection; the recipient download page currently ignores emitted `progress` events.)*  
**Draw from memory:** Left = Producers. Center = Coordinator fanning out into small `64`-slot queues (label rules: coalesce key, drop expendable progress, clear on close). Right = Browsers. Bottom loop = `1.5 s` heartbeat feeding `60 s` watchdog back to Coordinator.  
**Interview pitch:** *"Subscribing snapshots state under the same lock that registers a bounded 64-item coalescing queue—no missed updates, no unbounded memory from stalled tabs, and guaranteed close delivery."*

---

## D12. Network Communication Topology (LAN vs. Reverse Tunnel Modes)

**What it represents:** Every network hop, protocol, and port involved in direct LAN sharing versus public tunnel modes.  
**When it is useful:** Explaining NAT traversal, TLS termination, and why loopback forwarding hides remote client IPs.

```mermaid
flowchart LR
    subgraph LAN["LAN Mode (Same Wi-Fi / Ethernet)"]
        PhoneL["Phone (192.168.1.23)"] <-->|"Plaintext HTTP :6969"| HostL["Host (192.168.1.14:6969)"]
    end

    subgraph Pub["Public Modes (Cloudflare / SSH / ngrok)"]
        PhoneP["Remote Phone (Cellular)"] <-->|"HTTPS (TLS)"| Edge["Relay Edge (TLS Terminates Here)"]
        Edge <-->|"Encrypted Outbound Tunnel"| CLI["Tunnel Client (Host Child Process)"]
        CLI <-->|"Plaintext Loopback HTTP (127.0.0.1:6969)"| HostP["Host Recipient Listener"]
    end
```

**Connections:** In LAN mode, traffic never leaves the local router (maximum speed, plaintext HTTP). In public mode, the tunnel child opens an outbound connection through NAT; the relay terminates HTTPS and forwards HTTP to loopback `127.0.0.1:6969` (making every remote user appear as peer `127.0.0.1`).  
**Draw from memory:** Draw two horizontal tracks: Top = Phone ↔ HTTP ↔ Host (direct). Bottom = Phone ↔ HTTPS ↔ Cloud Edge ↔ Encrypted Tunnel ↔ Child CLI ↔ Loopback HTTP ↔ Host. Mark the TLS termination point on the Cloud Edge!  
**Interview pitch:** *"Public modes bypass home NAT via an outbound tunnel, keeping zero router config. The trade-off is that TLS terminates at the relay edge, which forwards plain HTTP to loopback—so relays can technically inspect traffic and all remote peers share the loopback socket identity."*

---

## D13. Failure Handling: Transactional Rebinding & Tunnel Fallback Chain

**What it represents:** The two core resilience workflows side by side: rollback-safe port/mode swaps and ordered tunnel provider fallback.  
**When it is useful:** Answering "what happens if port 8080 is busy?" or "what if Cloudflare is blocked?"

```mermaid
flowchart TD
    subgraph Rebind["Transactional Port / Mode Rebinding"]
        StartR["Admin POST: new port / mode"] --> Bind["Bind Candidate Listener (accepting=false)"]
        Bind -->|"Port busy"| Fail409["Return 409; old share untouched"]
        Bind -->|"OK"| Tun["Start / reuse tunnel"]
        Tun -->|"Fail (or unwanted downgrade on port-only move)"| Roll["Stop new tunnel, retire candidate; old share intact (502)"]
        Tun -->|"OK"| Swap["Commit state, reset auth, rev++, swap & flip accepting=true"]
        Swap --> Drain["Drain old listener → stop old tunnel & close"]
    end

    subgraph Fallback["Tunnel Fallback Chains"]
        CF["Mode: Cloudflare"] -->|"20s / err"| SSH1["SSH: localhost.run (12s)"]
        SSHMode["Mode: SSH"] --> SSH1
        SSH1 -->|"12s / host-key err"| SSH2["SSH: pinggy.io:443 (12s)"]
        SSH2 -->|"12s / err"| CFTry["Cloudflare (if SSH mode)"]
        CFTry -->|"20s / err"| LANF["LAN URL fallback (if LAN IP exists)"]
        SSH2 -->|"if Cloudflare mode"| LANF
        NG["Mode: ngrok"] -->|"fail / no token"| LANF
        LANOnly["Mode: LAN"] -->|"no LAN IP"| FailL["Fail explicitly"]
    end
```

*(Note: Cloudflare mode tries `Cloudflare → SSH → LAN`; SSH mode tries `SSH → Cloudflare → LAN`; ngrok tries `ngrok → LAN`.)*  
**Draw from memory:** Left column = linear `Bind paused → Tunnel → Swap → Drain` with two rollback arrows back to "old share intact." Right column = vertical fallback ladders converging on LAN fallback.  
**Interview pitch:** *"New listeners bind paused and tunnels verify before the old listener is touched. If anything fails—including a port collision or an unwanted mode downgrade—the candidate rolls back leaving the working share completely undisturbed."*

---

## D14. Deployment & Runtime Process Topology

**What it represents:** Physical machines, OS processes, external dependencies, and local filesystem directories in a real deployment.  
**When it is useful:** Clarifying immediately that QRTunnel has **zero containers, zero cloud servers of its own, and zero background daemons**.

```mermaid
flowchart TB
    subgraph M1["Machine 1: Host (Linux / macOS / Windows)"]
        Shell["User Terminal"] --> Py["QRTunnel Python Process (Main + Worker + Watchdog + Reader Threads)"]
        Py -.->|"optional launch"| HBrowser["Host Web Browser"]
        Py -.->|"optional child (public mode)"| TBin["cloudflared / ssh / ngrok"]
        Py --- Home["~/.qrtunnel/ (config.json, config.lock, history.sqlite3, staged/, id_ed25519)"]
        Py --- UserDirs["User Source & Receive Directories"]
    end

    subgraph Ext["Third-Party Internet Infrastructure"]
        Relays["Cloudflare / localhost.run / pinggy.io / ngrok Edge"]
    end

    subgraph M2["Machine 2: Recipient Device"]
        MBrowser["Mobile / Desktop Browser (Zero Install)"]
    end

    MBrowser <-->|"LAN HTTP"| Py
    MBrowser <-->|"HTTPS"| Relays
    Relays <-->|"Tunnel"| TBin
    TBin <-->|"127.0.0.1 HTTP"| Py
```

**Draw from memory:** Draw 3 regions: Machine 1 (Host with Python process, optional Browser, optional Tunnel CLI, two disk areas), Optional Cloud (Third-party relays), Machine 2 (Recipient browser).  
**Interview pitch:** *"Deployment is a single Python package on the user's machine—no Docker, no backend server, no external database. At runtime it spawns only an optional local browser window and an optional tunnel client process."*

---

## D15. Algorithm Diagrams: Stored ZIP Layout & Parallel Byte-Range Merging

**What it represents:** The two signature data-layout/algorithmic ideas inside QRTunnel's transfer engines.  
**When it is useful:** Whiteboard deep dives on streaming algorithms and parallel downloads.

### D15a. Single-Pass Stored ZIP Wire Layout (No Compression, Exact Size Upfront)

```mermaid
flowchart LR
    H1["File 1: Local Header (30+L) + Raw Bytes (S1) + Descriptor (16)"] --> H2["File 2: Local Header (30+L) + Raw Bytes (S2) + Descriptor (16)"]
    H2 --> Dir["Empty Dir: Local Header (30+L) + 0 Bytes + Descriptor (16)"]
    Dir --> CD["Central Directory: 46+L per entry (+28 each if Zip64)"]
    CD --> End["End Footer: 22 B (or 98 B if Zip64)"]
```

*(For Zip64 individual entries >= 4 GiB-1, local header adds 20 B extra and descriptor widens to 24 B = 44 B total overhead instead of 16 B.)*

### D15b. Parallel Byte-Range Interval Merging (Illustrative 100-Byte File)

```mermaid
flowchart LR
    S1["1. Chunk [50,99] → {(50,99)} (50%)"] --> S2["2. Chunk [0,29] → {(0,29), (50,99)} (80%)"]
    S2 --> S3["3. Retry [10,25] → {(0,29), (50,99)} (80%)"]
    S3 --> S4["4. Bridge [30,49] → {(0,99)} (100% -> Log Once!)"]
```

**Draw from memory:** For D15a, draw `[Hdr+Data+Desc] × N → [Central Dir] → [Footer]` and annotate `30+L+S+16`, `46+L`, `22` (plus Zip64 deltas). For D15b, draw a number line `0..99` filling in `50–99`, then `0–29`, then bridging `30–49` to trigger one single completion event.  
**Interview pitch:** *"Stored ZIP method 0 makes total archive size a closed-form sum of metadata so we can send Content-Length immediately with ~1 MB payload memory. For parallel single-file downloads, merging integer intervals guarantees history logs completion exactly once when every byte is covered."*

---

## D16. Security Boundaries & Trust Zones

**What it represents:** Every trust boundary, what crosses it, which defense stands at each border, and where residual risks remain.  
**When it is useful:** Conducting a threat-model walkthrough or security review in an interview.

```mermaid
flowchart TB
    subgraph Z0["Zone 0: Trusted Host Process & Local User"]
        Owner["Host Owner"]
        Dashboard["Host Dashboard (127.0.0.1:0)"]
        CoreSec["Session Core & Private Local Storage (0o700 / 0o600; NOT encrypted at rest)"]
    end

    subgraph Z1["Zone 1: Local Network (LAN — Untrusted Shared Wi-Fi)"]
        LANPeer["LAN Peer / Passive Sniffer"]
    end

    subgraph Z2["Zone 2: Public Relay (External Third Party)"]
        RelayZ["Tunnel Provider (TLS Terminated; Sees Plaintext!)"]
    end

    subgraph Z3["Zone 3: Public Internet (Untrusted)"]
        Remote["Remote Client / Attacker"]
    end

    Owner -->|"Trusted local UI"| Dashboard
    Dashboard -->|"B1: Loopback + Host + SameSite=Strict cookie + Origin on POST"| CoreSec
    LANPeer -->|"B2: 4-digit CSPRNG PIN + 5/60s limit + HttpOnly cookie (HTTP plaintext!)"| CoreSec
    Remote -->|"HTTPS"| RelayZ
    RelayZ -->|"B3: Same PIN/cookie/socket-peer limit (shares 127.0.0.1 bucket); NO forwarding headers trusted"| CoreSec
```

**Defenses at each boundary:**
- **B1 (Control Plane):** Loopback-only bind, `Host` match, `qrtunnel_admin` `HttpOnly` `SameSite=Strict` cookie, exact `Origin` check on `POST` mutations.
- **B2 (LAN Data Plane):** CSPRNG 4-digit PIN, constant-time compare, 5-per-peer / 50-per-share 60 s sliding lockout, 24 h cookie revoked on share change, strict `Content-Length`, filename sanitization, symlink skip, HTML/JSON XSS escaping.
- **B3 (Tunnel Data Plane):** Strict SSH host-key verification, no unverified binary downloads, ignores spoofable proxy headers, conditional `Secure` cookie flag.
- **Residual risks shown honestly:** Open Wi-Fi sees plaintext LAN HTTP; public relays see unencrypted forwarded bytes; saved secrets/history are not encrypted at rest; static reusable session PIN; shared relay lockout; unauthenticated `/ping` GIF endpoint.

**Draw from memory:** Draw 4 concentric/adjacent zones (Host Trusted → LAN → Public Relay → Internet). Put **three labeled gates (B1, B2, B3)** where arrows cross into the Host core, and mark two honest warning notes: *LAN = plaintext HTTP* and *Relay = TLS terminates*.  
**Interview pitch:** *"QRTunnel enforces three distinct trust boundaries—strict loopback + origin/cookie checks for host controls, rate-limited PIN cookies for LAN peers, and spoof-resistant socket-peer limits for relays—while staying honest that it provides convenience security rather than end-to-end encrypted or at-rest encrypted storage."*

---

## Mastery Index: Which Diagram Answers Which Question?

| Question You're Asked | Diagram to Draw |
| :--- | :--- |
| "What does this project do in 30 seconds?" | **D1** (System Context) |
| "Why can't outsiders hit the admin dashboard?" | **D2** (Dual-Listener Split) & **D16** (Trust Zones) |
| "How is the system organized internally?" | **D3** (11 Subsystems) |
| "Trace a file download / upload end to end." | **D4** (Send) / **D5** (Receive) |
| "What survives a crash vs. vanishes?" | **D6** (Authoritative Data) & **D7** (ER Diagram) |
| "How do you avoid deleting files mid-download?" | **D8** (Session & Stage State Machines) |
| "How do uploads stay atomic and tokens revoke?" | **D9** (Upload & Token State Machines) |
| "Why doesn't heavy traffic freeze the Stop button?" | **D10** (Bulkhead Channels) & **D11** (Event Bus) |
| "How does it cross NAT, and what's the trade-off?" | **D12** (Network Topology) |
| "What happens on port collision or Cloudflare outage?" | **D13** (Rebind & Fallback) |
| "What servers/containers does this deploy?" | **D14** (Process Topology) |
| "How does streaming ZIP / parallel range work?" | **D15a / D15b** (Algorithms) |

