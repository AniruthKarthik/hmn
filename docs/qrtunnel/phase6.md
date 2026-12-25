# QRTunnel — Phase 6: Data Architecture, Persistence, and Entity Lifecycles

> **About This Guide**
> This document presents the complete **data architecture** of **QRTunnel** from first principles: what kinds of information exist, which entities represent them, who owns them, where they live, how they change over their lifetimes, how consistency is maintained, and what genuinely survives restarts or crashes—versus what does *not*. No prior database background, SQL knowledge, or source-code inspection is assumed.
>
> All schemas and records are shown as **conceptual tables and concrete examples** rather than raw SQL or programming-language structures.

---

## 1. Foundational Data-Management Concepts

Before examining QRTunnel's data model, let us define the core data-management ideas it relies on—each by the problem it solves and the guarantee it provides.

- **Persistence vs. Volatility:** Data in computer memory (RAM) is fast but *volatile*—it disappears the instant a program stops or loses power. Data written to disk is *persistent*—it survives restarts, though writing it safely takes extra care.
- **Entity and Relationship:** An *entity* is a distinct kind of thing the system tracks (for example, a transfer session, a history entry, or a staged file). A *relationship* describes how entities connect (one session can produce many history entries; one staged folder protects many staged files).
- **CRUD Operations:** The four fundamental ways data changes: **Create** (insert new data), **Read** (retrieve existing data), **Update** (modify data in place), and **Delete** (remove data). Some entities intentionally omit Update (append-only logs) to keep history trustworthy.
- **Primary Key & Sequence Identifier:** A unique label identifying one record inside a collection. A monotonically increasing sequence number (1, 2, 3…) also establishes exact creation order and powers efficient paging.
- **Foreign Key (and When Systems Skip It):** A database rule enforcing that a reference in one table must point to a real row in another table. Simple single-table logs with no parent tables have no need for foreign keys.
- **Indexing:** A sorted shortcut structure (like a book's index) that lets a database find rows by key without scanning every single row from top to bottom.
- **ACID Transactions:** A contract guaranteeing that a group of changes either **all succeed together** (**Atomicity**), preserve valid rules (**Consistency**), do not expose half-finished states to concurrent readers (**Isolation**), and stay safely stored once confirmed (**Durability**).
- **Atomic File Replacement:** Replacing a file safely by writing the complete new version to a temporary sibling file, flushing it to storage, and renaming it over the old file in a single step—preventing half-written files after a crash.
- **Advisory Cross-Process Lock:** A cooperative lock file managed by the operating system so two independent copies of the same program take turns before editing shared data.
- **Schema Versioning & Migration:** Storing a small version number inside a database so newer versions of software can recognize older layouts, upgrade them safely once, and never repeat the upgrade accidentally.
- **Caching & Invalidation:** Keeping a recently computed result in fast memory so future requests skip expensive disk work. *Invalidation* means recognizing when the underlying data changed so stale cached answers are never returned.
- **Least-Recently-Used (LRU) Eviction:** When a cache hits its size limit, removing whichever entry has gone untouched the longest.
- **Bounded Retention & Time-to-Live (TTL):** Automatic upper limits—either by count (keep only the newest 1,000 rows) or by age (expire tokens after 24 hours)—so storage never grows without bound.
- **Reference-Counted Lease:** Tracking how many active readers currently depend on a resource; deletion waits until the count drops to zero.
- **Filesystem Permissions vs. Encryption at Rest:** Operating-system permissions (such as "owner read/write only") stop other local user accounts from reading a file, whereas *encryption at rest* scrambles the file's bytes so even someone who steals the physical disk cannot read them.
- **Keyset (Cursor) Pagination:** Fetching the next page of records by asking for rows *older than the last seen ID*, avoiding duplicates or skipped rows when new records arrive mid-browsing.

---

## 2. The Four Persistence Tiers

QRTunnel intentionally separates information by **how long it should live** and **what happens if power fails**.

```mermaid
flowchart TB
    subgraph T1["Tier 1: User-Owned Files (Permanent — Managed by User)"]
        U1["Source files shared in place (CLI / TUI Send)"]
        U2["Published received files (Receive destination)"]
    end

    subgraph T2["Tier 2: Durable Application Data (Permanent — Survives Restarts)"]
        D1["Local Settings File (ngrok token, hotspot config)"]
        D2["Audit History Database (up to 1,000 recent transfers)"]
        D3["Generated SSH Identity Key (optional, created lazily)"]
    end

    subgraph T3["Tier 3: Temporary Disk Staging (Transient — Should Not Survive Exit)"]
        S1["Web UI Share Staging Folder (with owner PID marker)"]
        S2["In-Flight Upload Temp Folder (inside Receive destination)"]
    end

    subgraph T4["Tier 4: Ephemeral Memory (Volatile — Vanishes on Exit or Crash)"]
        M1["Session State & Transfer Snapshot"]
        M2["Auth Gate (PIN, failure window, session tokens, admin token)"]
        M3["Progress, Event Queues & Active Work"]
        M4["Caches & Trackers (SHA-256 LRU, Byte-Range Tracker, LAN Prefixes)"]
    end
```

The guiding principle is strict minimalism: **only records that genuinely belong across runs reach Tier 2.** Everything tied to a live sharing session stays in Tier 3 (for large byte payloads that do not fit in RAM) or Tier 4 (for fast state, secrets, and coordination).

---

## 3. Major Data Entities and Conceptual Relationships

Because QRTunnel uses a single SQLite table, one small JSON settings file, and rich in-memory state, most relationships exist **logically inside the running process** rather than as database foreign keys.

```mermaid
erDiagram
    TRANSFER_SESSION ||--|| TRANSFER_SNAPSHOT : "publishes active"
    TRANSFER_SESSION ||--|| AUTH_STATE : "owns & resets"
    TRANSFER_SESSION ||--|{ EVENT_SUBSCRIBER : "broadcasts to (0..8)"
    TRANSFER_SESSION ||--o{ STAGED_DIRECTORY : "retains & leases"
    TRANSFER_SESSION ||--o{ ACTIVE_PROGRESS : "tracks (<=64)"
    TRANSFER_SESSION ||--o{ COMPLETED_RANGE_SET : "merges ranges (<=256)"
    TRANSFER_SESSION ||--o{ RECEIVED_SUMMARY : "lists recent (<=256)"
    TRANSFER_SESSION ||--o| TUNNEL_CONNECTION : "manages (0..1)"

    AUTH_STATE ||--o{ FAILURE_RECORD : "sliding window (<=50)"
    AUTH_STATE ||--o{ RECIPIENT_TOKEN : "issues (<=256)"
    STAGED_DIRECTORY ||--|{ STAGED_FILE : "holds"
    STAGED_FILE }o--o| CHECKSUM_ENTRY : "seeded in LRU cache"
    TRANSFER_SESSION ||--o{ HISTORY_RECORD : "appends on completion"

    LOCAL_SETTINGS ||--o| HOTSPOT_CONFIG : "contains optional"
    LOCAL_SETTINGS ||--o| NGROK_CREDENTIAL : "contains optional"
```

*Important distinction:* There are **no database foreign keys** connecting `HISTORY_RECORD` back to `TRANSFER_SESSION`—once a transfer completes, the history entry is a self-contained snapshot that survives long after the session disappears.

### Concrete Example Conceptual Records

**1. Audit History Table (Durable, capped at 1,000 newest records)**

| ID | Timestamp (UTC) | Direction | Filename | Size (bytes) | Peer Address | SHA-256 Digest |
| ---: | :--- | :--- | :--- | ---: | :--- | :--- |
| `41` | `2026-12-22T12:15:08+00:00` | `send` | `deck.pdf` | `18874368` | `192.168.1.23` | `9f86d081884c…` |
| `42` | `2026-12-22T12:16:40+00:00` | `send` | `photos.zip` | `42110920` | `192.168.1.23` | *(none)* |
| `43` | `2026-12-22T12:18:12+00:00` | `receive` | `IMG_0042.jpg` | `3145728` | `127.0.0.1` | `e3b0c44298fc…` |

*Notice two real-world facts visible in the table:* ZIP archive downloads record no SHA-256 checksum, and uploads arriving through a public tunnel record `127.0.0.1` (the actual loopback socket peer) rather than a spoofable forwarding header.

**2. Local Settings Document (Durable, single private JSON document)**

| Section | Illustrative Value | Purpose |
| :--- | :--- | :--- |
| Ngrok credential | `2abc…secret_token` | Authenticates optional ngrok public tunnels (overridden by environment variable if set) |
| Hotspot profile | Name: `PhoneHotspot`, Security: `WPA`, Password: `••••••••` | Generates a Wi-Fi QR code when starting public CLI transfers without local Wi-Fi |

**3. Ephemeral Session Snapshot & Auth Records (Volatile, in memory only)**

| Entity | Illustrative Contents | Owner |
| :--- | :--- | :--- |
| **Transfer Session** | Port `6969`, mode `Cloudflare`, status `waiting`, revision `3`, event version `19`, browser connected `true`, last heartbeat `142.8 s` | Session Coordinator |
| **Transfer Snapshot** | Shared paths `[deck.pdf]`, upload mode `false`, LAN IP `192.168.1.14`, LAN URL, public HTTPS URL | Session Coordinator (immutable snapshot replaced wholesale) |
| **Recipient Auth** | Active PIN `4821`, failure window `[(120.4s, 192.168.1.23)]`, token map `{tok_8f3… → expires 86520.4s}` | Authentication Gate (owned by Session Coordinator) |
| **Checksum Cache Entry** | Key `(resolved path, dev, ino, size, mtime, ctime)` → `9f86d081884c…` | Shared in-memory cache |
| **Completed Byte-Range Set** | Key `(recipient token, path, ETag)` → merged spans `[(0, 499999), (500000, 999999)]` | Session Coordinator's Range Tracker |
| **Event Subscriber Queue** | Bounded list (max `64`) of `(coalesce key, expendable flag, SSE text message)` | One queue per open browser event stream |

---

## 4. CRUD Lifecycle, Ownership & Why Each Storage Mechanism Exists

| Entity | Tier | Owner | Create | Read | Update | Delete | Why This Storage Choice? |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **Local Settings** | Durable disk | Settings helper | First `setup` save | Tunnel start / Hotspot QR | Atomic replace under lock | Manual edit/delete only | Tiny, infrequently written key-value data; JSON + file lock needs zero DB overhead |
| **History Record** | Durable disk | History store | Completed single-file send, ZIP send, or upload | History tab (paged) / CLI | *Never updated* (append-only) | Retention trim (>1,000) or Clear | Frequent concurrent appends across processes benefit from SQLite ACID transactions and primary-key ordering |
| **SSH Identity Key** | Durable disk | Tunnel manager | Lazy first SSH run without existing key | OpenSSH subprocess | Never | Manual delete | Standard file format required by the external OpenSSH binary |
| **Web UI Staged Folder** | Temp disk | Session coordinator | Dashboard Share upload | Download / ZIP engines (under lease) | Never after commit | Deferred reap / shutdown / GC | Too large for RAM; must survive multiple sequential downloads until session closes |
| **In-Flight Upload Folder** | Temp disk | Upload pipeline | Start of multipart upload | Same request during publish | Written chunk by chunk | Deleted on commit, error, or rollback | Must sit on same disk partition as destination for instant atomic commit |
| **Received File** | User disk | Host user (after commit) | Atomic link/rename from temp folder | User / OS apps | Never by QRTunnel | Never by QRTunnel | User's permanent data; QRTunnel relinquishes ownership once published |
| **Session & Progress** | Memory | Session coordinator | Session initialize / activity start | Dashboard / API / SSE | Locked mutations + revision bumps | Process exit (progress capped at 64) | Ultra-fast live telemetry; no value in surviving a restart |
| **Auth Tokens & Failures** | Memory | Authentication gate | First valid/failed PIN login | Every protected request | Evict expired entries | Reset on share change/stop/expiry | Ephemeral security state should *never* linger on disk after shutdown |
| **Checksum Cache** | Memory | Checksum helper | Upload/stage finish or download miss | Single-file download completion | Move to LRU tail on hit | LRU eviction (>2,048) or exit | Pure performance optimization; cheaply recomputable from disk |
| **Range Tracker** | Memory | Session coordinator | First ranged download chunk | Subsequent chunks | Merge intervals | TTL (15 min), cap (256), or reset | Meaningful only while an active share session exists |
| **Event Queues** | Memory | Session coordinator | Browser SSE connect | SSE stream writer | Coalesce in place | Unsubscribe or close-clear | Transient delivery buffer; stale UI updates have no replay value after exit |

---

## 5. Caching, Transactions, Synchronization, and Consistency

### How Consistency Is Maintained Without a Distributed Database
QRTunnel achieves strong practical consistency using **layered, lightweight guarantees**:

1. **Within One Process (Thread Safety):**
   - A **transition lock** serializes every share switch, port change, mode flip, staging retirement, and incoming transfer admission check. This guarantees a download always sees a consistent *(mode, file list, staging lease)* combination.
   - An **internal state lock** protects fast memory reads/writes (progress, subscribers, lease counts, server references).
   - **Immutable transfer snapshots** mean once a download starts, it keeps reading its exact snapshot even if the owner immediately switches to a new share.
   - **Optimistic revision checks** prevent a slow earlier dashboard Share upload from overwriting a newer mode or port change made while it was still uploading.
2. **Across Multiple Processes (Disk Safety):**
   - **Local Settings** uses an operating-system advisory lock around read-modify-write plus atomic temp-file swap with disk flush (`fsync`), so two terminals saving settings never erase each other's updates or leave truncated JSON.
   - **History Database** relies on SQLite's built-in **ACID transactions** (using SQLite's default rollback-journal mode) so inserts, retention pruning, clears, and one-time legacy migrations stay atomic across concurrent processes. (An interrupted migration rolls back completely and retries cleanly on the next run.)
3. **Cache Consistency (Never Serving Stale Hashes):**
   - The **Checksum Cache** avoids manual invalidation bugs by embedding the file's exact metadata fingerprint *(resolved path, device, inode, size, modification timestamp, metadata-change timestamp)* inside the cache key itself. Any edit automatically produces a cache miss.
   - Single-flight deduplication ensures concurrent cache misses compute one authoritative digest and share it cleanly.

---

## 6. Validation and Data Protection

Every piece of data crossing a trust boundary passes explicit validation before storage or display:

- **Upload & Control Framing:** Control bodies cap at `4 KiB`; uploads cap at `64 GiB` and `4,096` files per request; chunked transfer encoding and duplicate length headers are rejected outright.
- **Filename Safety:** Uploaded names strip both Unix and Windows path separators, reject control characters, illegal Windows symbols, trailing dots/spaces, names over `240` UTF-8 bytes, and Windows reserved device names (`CON`, `PRN`, `AUX`, `NUL`, `COM1–9`, `LPT1–9`). Collisions never overwrite existing files.
- **Filesystem Containment:** Both staging cleanup and startup garbage collection verify that neither the staging root nor the target child is a symbolic link and that the resolved path lies strictly inside the staging root.
- **Archive Integrity:** ZIP enumeration skips nested symbolic links; both single-file and ZIP downloads verify file metadata identity before and after reading so silently mutated files abort rather than deliver corrupted bytes.
- **Output Escaping:** Filenames, errors, workspace names, and embedded state JSON are escaped before reaching browser markup, preventing malicious filenames from executing scripts.
- **Operating-System Permissions:** The settings directory and history database directory are created owner-only (`0o700`), and the lock file and SQLite database file are created owner read/write only (`0o600`). *(Minor verified inconsistency: the staging parent directory and the auto-created `~/.qrtunnel` directory during SSH key generation rely on the system's default permission mask rather than explicitly forcing `0o700`, though individual staged temp subdirectories are created `0o700`.)*
- **Important Security Caveat — No Encryption at Rest:** Neither the saved ngrok token, the saved Wi-Fi hotspot password, the auto-generated SSH private key, nor the SQLite transfer history are encrypted by QRTunnel. Their confidentiality relies entirely on operating-system user-account permissions.

---

## 7. Restart & Crash Survival: Actual Guarantees vs. Ideal Assumptions

Being honest about what *actually* survives a crash prevents misplaced trust:

| Scenario | Settings (`config.json`) | History (`history.sqlite3`) | User Received Files | Web UI Staged Files | In-Flight Upload Temp Dir | Session State / PIN / Cookies |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **Normal shutdown** (`Stop`, `q`, `Ctrl+C`, `SIGTERM`, watchdog) | **Survives intact** | **Survives intact** | **Survives intact** | Deleted immediately (once unleased) | Already deleted on commit/abort | Wiped cleanly |
| **Hard crash / Power loss** (`kill -9`) | **Survives intact** (atomic replace + `fsync`) | **Survives intact** (uncommitted tx rolled back by SQLite) | Already-published files survive; partial batch never visible | Remains temporarily on disk as orphan; **reaped on next startup GC** | **Gap:** remains as hidden folder inside receive dir (GC does *not* scan receive dirs) | Lost (must start fresh session with new PIN) |
| **Two simultaneous QRTunnel runs** | Safe (advisory file lock) | Safe (SQLite locking + migration re-check) | Safe (atomic link/rename + numbered dedup) | Safe (`.owner_pid` protects live sibling sessions) | Isolated per-request temp dir | Fully isolated per process/session |
| **Upgrade from legacy JSON history** | Unchanged | Migrated once (newest 1,000 rows); retryable if interrupted | Unchanged | N/A | N/A | N/A |

**Additional honest limitations compared to an ideal system:**
- **No session resumption:** A crashed or stopped share cannot be resumed with the old PIN or cookies; restarting always begins a brand-new session.
- **No legacy cleanup:** After importing `history.json` into SQLite, the old JSON file remains on disk untouched.
- **No history backup, export, or tamper-evidence:** Users can view or clear history, but rows are plain mutable SQLite records with no cryptographic chaining or built-in export.
- **No single-use PINs:** A valid PIN remains reusable for the full share lifetime until explicitly replaced, switched, or stopped.
- **No `fsync` on published directory entries:** While settings files explicitly flush bytes to disk before atomic swap, uploaded files rely on OS filesystem buffering once linked/renamed into place.
- **Default SQLite rollback journal:** Uses SQLite's standard journal mode rather than Write-Ahead Logging (WAL), which is entirely sufficient for QRTunnel's low write rate but serializes writers briefly with a 3-second busy timeout.

---

## 8. Entity Lifecycles and State Machine Diagrams

### 8.1 Transfer Session Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Idle: Process initialized (Web UI)
    [*] --> Waiting: CLI / TUI launches with tunnel & share
    Idle --> Waiting: Host shares files or selects Receive mode
    Waiting --> Waiting: Port changed / new share / mode switched (revision++, auth reset)
    Waiting --> Stopped: Stop button / q / Ctrl+C / SIGTERM / --expire / 60s watchdog
    Idle --> Stopped: Stop / quit / SIGTERM / --expire / 60s watchdog
    Stopped --> [*]
```

*Triggers & terminal behavior:* Note that although internal progress tracks `"transferring"` and `"completed"` per individual transfer, the overall *session* status moves from `idle` → `waiting` → `stopped` and never transitions to a terminal state until explicitly closed or timed out. Once `stopped`, all further transitions and logins are permanently rejected.

### 8.2 Web UI Staged Directory Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Creating: Host clicks Share Files
    Creating --> Active: Publish succeeds (registered + owner PID written)
    Creating --> Deleted: Framing / upload / tunnel / revision failure
    Active --> Active: Recipient acquires/releases reader lease (count > 0)
    Active --> Retired: New share, mode switch, or shutdown
    Retired --> Retired: Waiting for active readers (lease count > 0)
    Retired --> Deleted: Last lease released (count == 0) & boundary checks pass
    Active --> Orphaned: Hard crash (owner PID dies)
    Orphaned --> Deleted: Next startup GC (or manual clean)
    Deleted --> [*]
```

### 8.3 Recipient Uploaded File Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Streaming: Multipart part header starts
    Streaming --> TempStaged: Part finishes & SHA-256 computed
    Streaming --> Discarded: Truncation / parse error / file limit hit
    TempStaged --> Discarded: Whole-batch closing boundary fails / invalid filename
    TempStaged --> Published: Atomic link/rename succeeds (suffix if collision)
    Published --> RolledBack: Later file in same batch fails publication (matching dev/inode)
    Published --> UserOwned: Entire batch committed (temp dir removed)
    Discarded --> [*]
    RolledBack --> [*]
    UserOwned --> [*]
```

### 8.4 Recipient PIN & Session Token Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Unset: Idle session / stopped
    Unset --> ActivePIN: Share published (4-digit CSPRNG PIN set)
    ActivePIN --> ActivePIN: Login attempts (sliding 60s lockout at 5 peer / 50 share fails)
    ActivePIN --> Revoked: Share changed, mode switched, or session closed
    Revoked --> ActivePIN: New share published (fresh token set, failures cleared)
    Revoked --> [*]
```

```mermaid
stateDiagram-v2
    [*] --> Issued: Successful PIN login (token count < 256)
    Issued --> Valid: Requests within 24 h TTL
    Valid --> Expired: Age > 24 h (evicted from front of ordered map)
    Valid --> Revoked: Auth reset (share switch / stop)
    Expired --> [*]
    Revoked --> [*]
```

### 8.5 Active Transfer Progress Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Transferring: First throttled byte update (total > 0, pct < 100)
    Transferring --> Transferring: Progress sampled (speed updated >= 0.2 s)
    Transferring --> Completed: All bytes transferred / forced completion
    Transferring --> Ended: Handler exited before completion (error / disconnect)
    Completed --> Evicted: Displaced past 64-entry map cap or session reset
    Ended --> Evicted: Displaced past 64-entry map cap or session reset
    Evicted --> [*]
```

### 8.6 History Record & Migration Lifecycle

```mermaid
stateDiagram-v2
    [*] --> LegacyJSON: Older version history file (optional)
    LegacyJSON --> Imported: First SQLite open (user_version 0 → 1, newest 1,000)
    [*] --> Recorded: Completed single-file send, ZIP send, or upload
    Imported --> Stored: Persisted in SQLite transfers table
    Recorded --> Stored: Persisted in same tx with retention trim
    Stored --> Pruned: Beyond newest 1,000 rows on subsequent insert
    Stored --> Cleared: User confirms Clear or runs clean --all
    Pruned --> [*]
    Cleared --> [*]
```

### 8.7 Tunnel Connection Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Attempting: Provider spawned / ngrok connect started
    Attempting --> Active: Ready URL (+ Cloudflare edge registration)
    Attempting --> Reaped: Timeout / error / host-key fail / cancel
    Active --> Draining: Replaced during port/mode swap (waiting for old listener)
    Active --> Stopped: Immediate stop / shutdown
    Draining --> Stopped: Last active transfer on old listener completes
    Reaped --> [*]
    Stopped --> [*]
```

---

## 9. How Data Moves Authoritatively Across Components

Think of each piece of data as having **one authoritative home** and zero or more **derived copies**:

```mermaid
flowchart LR
    subgraph AuthHomes["Authoritative Homes"]
        A1["Session Coordinator (live state, leases, progress)"]
        A2["Authentication Gate (PIN, tokens, failure window)"]
        A3["SQLite History DB (completed audit rows)"]
        A4["Locked JSON File (credentials & hotspot)"]
        A5["Filesystem (user files & staged copies)"]
    end

    subgraph Derived["Derived / Read-Only Copies"]
        D1["Dashboard UI State (JSON snapshot + SSE stream)"]
        D2["Checksum Cache (in-memory LRU digest)"]
        D3["Archive Manifest (per-request layout)"]
        D4["QR SVG / ASCII (rendered from URL)"]
    end

    A1 -->|"snapshot + deltas"| D1
    A1 -->|"target URL"| D4
    A5 -->|"streamed hash / lazy read"| D2
    A5 -->|"one-time metadata walk"| D3
    A3 -->|"paginated JSON"| D1
    A4 -->|"read token"| T["Tunnel Manager"]
    A2 -->|"boolean allow/deny"| H["HTTP Request Handlers"]
```

Whenever a derived copy becomes stale (for instance, a file changes on disk or a browser reconnects after sleeping), QRTunnel rebuilds it from the authoritative home rather than trying to repair partial derived state.

---

## 10. Data Lifecycle, Consistency, and Recovery Questions

Test your understanding of QRTunnel's data model against these questions:

1. **Tier Placement:** Why are recipient session tokens and failure counts stored purely in volatile memory rather than in SQLite alongside transfer history?
2. **No Foreign Keys:** Why does the history table intentionally omit foreign keys pointing back to sessions or files?
3. **Crash Reality Check:** Compare what happens after a sudden power loss (`kill -9`) to (a) a Web UI staged share folder and (b) an in-flight multipart upload folder inside `~/Downloads/Inbox`. Which one is automatically cleaned on the next startup, and which one is not?
4. **Atomic Commit Design:** What would go wrong if QRTunnel wrote incoming uploaded files to `/tmp` first and moved them to `~/Downloads/Inbox` when they sit on different disk partitions?
5. **Consistency Under Race:** How does QRTunnel guarantee that a file overwritten *in place* with the exact same byte size never returns a stale SHA-256 hash from the cache?
6. **Security Honesty:** A student says, *"QRTunnel stores my ngrok authtoken and Wi-Fi password safely in an encrypted local database."* Correct this statement accurately.
7. **Pagination & Retention:** If 1,005 transfers occur in one day, which rows remain in the database, and how does cursor pagination guarantee no duplicate rows when browsing while transfer #1,006 arrives?
8. **Lease Lifetime:** Why can a retired staged directory remain on disk *after* the host has already switched to a brand-new share, and what exact event finally deletes it?

### Brief Self-Check Notes
1. Auth tokens and lockouts belong strictly to one live share; keeping them in RAM guarantees they vanish instantly on exit or crash and avoids disk-side token theft.
2. Sessions are ephemeral and user files live independently on disk; each history row is a self-contained historical fact that must remain meaningful after sessions end and files move or are deleted.
3. The Web UI staged folder lives under `~/.qrtunnel/staged/` with an owner PID and is reaped by startup GC. The hidden in-flight upload folder lives inside the chosen receive directory, which startup GC does **not** scan—so a hard crash leaves that temp directory behind until removed manually.
4. Cross-partition moves degrade into slow byte-by-byte copies that are not atomic, risking half-copied files on failure and wasting I/O.
5. The cache key includes inode and nanosecond timestamps (`mtime`, `ctime`), not just filename and size—so an in-place overwrite changes the key and triggers a fresh hash automatically.
6. Incorrect: those secrets live in a plain JSON file (not SQLite) and are **not encrypted at rest**; they are protected solely by OS owner-only file/directory permissions.
7. Rows `6..1,005` remain (oldest `1..5` pruned in the same transactions). Cursor queries filter strictly by `id < cursor`, so newly appended row `1,006` never shifts older page boundaries.
8. Active downloads hold reference-counted reader leases on the old folder. The moment the last reader finishes and releases its lease (count drops to `0`), the folder is reaped immediately.

