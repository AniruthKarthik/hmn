# QRTunnel — Phase 5: Internal Mechanisms, Algorithms, and Engineering Strategies

> **About This Guide**
> This document opens the hood on the **ten non-trivial internal mechanisms** that power QRTunnel. Rather than walking through source files line by line, it explains each mechanism from computer science first principles: the exact problem, why naive designs fail, the implemented strategy, step-by-step worked traces, edge cases, complexity, and trade-offs. Every section concludes with conceptual questions and a practical engineering scenario so you can verify you could rebuild a simplified version from scratch in any language.
>
> All explanations use descriptive terminology without relying on project-specific code identifiers or repository paths.

---

## Mechanism 1: Single-Pass Streaming Stored ZIP & Exact Size Manifest Calculation

### 1. Specific Problem
Deliver one or more files and nested directories as a single downloadable archive over Hypertext Transfer Protocol (HTTP) while simultaneously satisfying three conflicting demands: keeping payload memory nearly constant regardless of folder size, sending the first byte within milliseconds, and declaring an exact `Content-Length` header *before* reading any file data.

### 2. Underlying CS Concepts
Binary file framing, prefix-free sequential layouts, checksum aggregation via **Cyclic Redundancy Check 32-bit (CRC-32)** (a fast polynomial remainder hash for detecting accidental corruption), **filesystem symbolic links** (directory entries pointing elsewhere), **file identity metadata**, and 32-bit vs. 64-bit integer overflow limits.

### 3. Why a Naive Approach Is Insufficient
Building an archive inside an in-memory buffer forces peak memory to at least twice the folder size (buffer plus output bytes), crashes on multi-gigabyte folders, and delays the first byte until the entire archive finishes building. Using compression (such as DEFLATE) shrinks size but makes the compressed output length unknowable before reading and compressing every byte—forcing either two full passes or omitting `Content-Length` (which breaks browser progress bars).

### 4. Actual Strategy Implemented
Pre-compute an **archive manifest** from filesystem metadata alone using **uncompressed stored entries (ZIP method 0)** paired with **data descriptors** and **UTF-8 name flags**. Because stored entries occupy the exact same byte count in the archive as on disk, the total wire length is a closed-form sum. Then stream the archive sequentially in 1-megabyte chunks, updating CRC-32 incrementally, checking file identity before and after every file read, and widening fields to **Zip64** automatically whenever any 32-bit limit is crossed.

### 5. Step-by-Step Operation
1. **Enumerate safely once:** Resolve each user-selected root path, skip duplicates, verify roots are regular files or directories, and walk directories in sorted order. Skip nested symbolic links and non-regular files (such as pipes). Record empty leaf directories with a trailing slash.
2. **Disambiguate names:** Replace characters disallowed by Windows filesystems (`/` `\` `:` `*` `?` `"` `<` `>` `|`, non-printable characters) with underscores, trim trailing spaces/dots, and append ` (1)`, ` (2)`, etc. on case-insensitive collisions within the same directory.
3. **Capture identity metadata:** Store each file's size and composite identity tuple *(device, inode, size, modification timestamp, metadata-change timestamp)*. On Windows, open the file descriptor first so manifest metadata matches the handle read later.
4. **Compute exact wire layout:**
   - For each entry with UTF-8 name length $L$ and file size $S$:
     - Local header + payload + data descriptor occupies $30 + L + S + (44 \text{ if entry} \ge 2^{32}-1 \text{ else } 16)$ bytes.
     - (Why `44` for a Zip64 entry? A 20-byte Zip64 extra field inside the local header plus a 24-byte 64-bit data descriptor, versus 0 extra + 16-byte standard data descriptor.)
     - Central directory record contributes $46 + L$ bytes initially.
   - Promote the whole archive to **Zip64** if entry count $\ge 65{,}535$, any entry size $\ge 2^{32}-1$, or `central_offset + central_size + 22` $\ge 2^{32}-1$.
   - If Zip64 is active, add $28$ bytes per entry to central directory size (the Zip64 extra block) and use a $98$-byte end footer (56-byte Zip64 End of Central Directory + 20-byte locator + 22-byte standard footer) instead of a $22$-byte standard footer.
5. **Stream sequentially:** Commit HTTP `200` with exact `Content-Length`. For each entry: emit local header (using a fixed DOS epoch timestamp of `1980-01-01` rather than host file timestamps, avoiding metadata leaks and keeping headers deterministic), open regular file and verify identity/path, stream 1-megabyte chunks updating CRC-32, re-verify identity, and emit data descriptor. Then emit all central directory records (one per entry using saved `(CRC-32, offset)` pairs) and the end footer. Finally confirm bytes sent equals manifest total.

### Optional Pseudocode
```text
central_offset = 0; central_size = 0
for each entry in entries:
    L = byte_length_utf8(entry.name)
    entry_zip64 = (entry.size >= 4294967295)
    central_offset += 30 + L + entry.size + (44 if entry_zip64 else 16)
    central_size   += 46 + L
archive_zip64 = (count >= 65535) or (central_offset + central_size + 22 >= 4294967295)
                or any(entry_zip64)
if archive_zip64:
    central_size += 28 * count
total_size = central_offset + central_size + (98 if archive_zip64 else 22)
```

### Worked Manual Trace
Suppose we share one folder containing two files and one empty subfolder:
- `docs/a.txt` ($L = 10$ bytes, $S = 100$ bytes)
- `docs/b.txt` ($L = 10$ bytes, $S = 200$ bytes)
- `docs/empty/` ($L = 11$ bytes, $S = 0$ bytes)

Step 1 — Accumulate offsets (all entries well below Zip64 thresholds):
- `docs/a.txt`: local+data+desc $= 30 + 10 + 100 + 16 = 156$; central $= 46 + 10 = 56$. (Offset starts at `0`.)
- `docs/b.txt`: local+data+desc $= 30 + 10 + 200 + 16 = 256$; central $= 46 + 10 = 56$. (Offset starts at `156`.)
- `docs/empty/`: local+data+desc $= 30 + 11 + 0 + 16 = 57$; central $= 46 + 11 = 57$. (Offset starts at `412`.)

Step 2 — Totals:
- `central_offset` $= 156 + 256 + 57 = 469$.
- `central_size` $= 56 + 56 + 57 = 169$.
- `469 + 169 + 22 = 660 < 4,294,967,295` → standard 32-bit ZIP.
- Exact `Content-Length` sent before reading a single file byte: **`660` bytes**.
- As bytes stream: local sections end at byte `469`, central directory spans bytes `469..637`, and the 22-byte footer spans `638..659`—exactly `660` bytes.

### 6. Information Needed
Root filesystem paths, OS metadata (mode, size, device, inode, timestamps), and UTF-8 relative names.

### 7. Decision Logic
Whether to include/skip an entry (regular file vs. symlink/special), whether to rename on case-insensitive collision, and whether to switch to Zip64.

### 8. Output Produced
An immutable manifest plus a continuous valid ZIP byte stream and per-transfer progress reports.

### 9. Interactions With Other Mechanisms
Reuses regular-file opening and file-identity checks from **Mechanism 2**, runs inside a reader lease from **Mechanism 7**, and publishes throttled progress through **Mechanism 6**.

### 10. Edge Cases & Abnormal Inputs
- **Source file modified or deleted mid-stream:** Identity check fails after headers are already committed; connection closes immediately without appending a second HTTP status so the client detects truncation rather than silent corruption.
- **Name length > 65,535 UTF-8 bytes or negative size:** Rejected during manifest construction before committing headers.
- **Directory swapped with symlink during walk:** Resolved-path check detects mismatch and aborts enumeration.
- **Duplicate root names** (e.g., two folders both named `photos` from different parents): Second becomes `photos (1)`.

### 11. Complexity
- **Time:** $O(N + B)$ where $N$ is entry count and $B$ is total bytes.
- **Space:** Payload memory is $O(1)$ (~1 MB read buffer); metadata memory (entries plus saved `(CRC-32, offset)` pairs) is $O(N)$.

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* Flat payload memory, sub-millisecond Time to First Byte, exact `Content-Length`, safe Zip64 scaling, tamper/race detection.
- *Limitations:* Zero compression (larger transfers for compressible text/logs); entry metadata grows linearly with very high file counts (e.g., 100,000 tiny files).
- *Assumptions:* Source files remain unchanged between enumeration and streaming, and client extractors support UTF-8 and data-descriptor flags (standard in modern tools).

### Self-Check Questions & Scenario
- *Q1:* Why can't this strategy write compressed DEFLATE entries without giving up either single-pass streaming or exact `Content-Length`?
- *Q2:* Why does the writer keep a list of `(CRC-32, offset)` pairs in memory rather than throwing them away after each file finishes?
- *Scenario:* A folder holds `Report.pdf` and `report.pdf` on Linux, and a recipient extracts the ZIP on Windows. How does the naming algorithm prevent one file from silently clobbering the other?

---

## Mechanism 2: Byte-Range Parsing, Zero-Copy Fallback & Interval-Merging Completion Tracker

### 1. Specific Problem
Serve single files at high throughput while correctly supporting partial downloads, resume, and parallel multi-connection download managers—without losing bytes, mixing file versions, corrupting offsets on zero-copy failures, or double-counting completion in transfer history.

### 2. Underlying CS Concepts
HTTP byte ranges (`206`, `416`), strong validators (`ETag` / `If-Range`), operating-system **kernel space vs. user space** (`sendfile` zero-copy), non-blocking descriptor I/O, and **interval merging** on the integer line.

### 3. Why a Naive Approach Is Insufficient
A plain full-file copy loop wastes CPU copying bytes twice through application memory and restarts multi-gigabyte downloads from zero after a Wi-Fi hiccup. Conversely, naively logging "download complete" whenever *any* range finishes causes a 4-connection download accelerator to log four premature completions and jump progress bars backward and forward.

### 4. Actual Strategy Implemented
Combine strict, overflow-safe byte-range parsing with an identity-derived `ETag`, a 1-megabyte Linux `sendfile` loop that seamlessly resumes via buffered reads on unsupported descriptors, and a bounded **interval-merging tracker** keyed by *(recipient session token, file path, ETag)*.

### 5. Step-by-Step Operation
1. **Open safely:** Open with non-blocking flag and verify the descriptor points to a regular file. Capture composite identity *(device, inode, size, mtime, ctime)* and hash its representation into a quoted `ETag`.
2. **Validate `If-Range` and parse `Range`:** If `If-Range` is present and does not match the current `ETag`, ignore `Range` and serve the full file (`200`). Otherwise parse `bytes=<first>-<last>`:
   - Clamp overly long numeric strings safely by comparing `(digit_length, digits)` against the file size string rather than blindly parsing huge integers.
   - Empty file (`size == 0`) with any range → unsatisfiable (`416`).
   - Suffix range (`bytes=-K`) → `[size - min(K, size), size - 1]` (or `416` if `K == 0`).
   - Open range (`bytes=A-`) → `[A, size - 1]`.
   - Closed range (`bytes=A-B`) → `[A, min(B, size - 1)]`, valid iff `A <= end`.
3. **Transfer span:** On Linux with zero-copy support, invoke `sendfile(socket_fd, file_fd, start + sent, chunk)` in 1-megabyte slices. On transient blocking error, wait up to the 30-second socket timeout for socket writability and retry. On an unsupported-filesystem/descriptor error, break out and resume with `seek(start + sent)` + buffered `read`/`write` so zero bytes are duplicated or skipped.
4. **Verify integrity & merge intervals:** Re-check file identity matches the snapshot. For ranged transfers, insert `[start, end]` into the sorted merged interval list for `(cookie, path, etag)`, coalescing adjacent (`prev_end + 1 >= next_start`) or overlapping intervals. Mark completion **only** when total covered bytes equal `size` *and* the previous state was not already `[0, size - 1]`.

### Worked Manual Trace (Interval Merging)
A download manager fetches a **100-byte** file (indices `0..99`) in four out-of-order requests:
1. Request 1 finishes `[50, 99]` → merged: `[(50, 99)]`, covered = `50 / 100`, complete = `False`.
2. Request 2 finishes `[0, 29]` → merged: `[(0, 29), (50, 99)]`, covered = `80 / 100`, complete = `False`.
3. Request 3 retries `[10, 25]` (already covered) → merged: `[(0, 29), (50, 99)]`, covered = `80 / 100`, complete = `False`.
4. Request 4 finishes `[30, 49]` (bridges gap because `29 + 1 >= 30` and `49 + 1 >= 50`) → merged: `[(0, 99)]`, covered = `100 / 100`, previous was `!= [(0, 99)]` → **complete = `True`**! (Logged to history once.)
5. If a late duplicate retry `[0, 10]` arrives → merged stays `[(0, 99)]`, previous *was* `[(0, 99)]` → **complete = `False`** (no duplicate log).

### 6. Information Needed
Open file descriptor, metadata identity, `Range`/`If-Range` headers, socket descriptor, timeout, recipient cookie.

### 7. Decision Logic
Full vs. partial vs. `416`, `sendfile` vs. buffered fallback, retry wait vs. timeout, and whether merged intervals newly cover `[0, size - 1]`.

### 8. Output Produced
Byte stream (`200`/`206`), headers (`Accept-Ranges`, `Content-Range`, `ETag`), progress updates, and a deduplicated completion boolean.

### 9. Interactions With Other Mechanisms
Uses **Mechanism 5** (checksum cache) on completion, runs under **Mechanism 7** (staging lease), and streams progress via **Mechanism 6**.

### 10. Edge Cases & Abnormal Inputs
- **Short `sendfile` / truncated file mid-transfer:** Raises EOF error, closes socket without logging history.
- **Huge numeric range like `bytes=99999999999999999999999-`:** Clamped safely without integer parsing blowup; yields `416`.
- **Fragmented interval-spam attack:** If one key accumulates more than `256` disjoint intervals, the list collapses to `[(start, end)]` to cap memory; total tracked keys cap at `256` with a 15-minute idle expiration (LRU eviction).
- **Empty file (`0` bytes) full GET:** Completes normally without invoking `sendfile`.

### 11. Complexity
- **Transfer:** $O(L)$ time for span length $L$, $O(1)$ space (~1 MB buffer when falling back; kernel-direct with `sendfile`).
- **Range Tracker:** $O(k \log k)$ per range completion where $k \le 256$ intervals per key; bounded memory ($O(256 \times 256)$ worst case).

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* Near-line-speed throughput on Linux, seamless fallback across filesystems/OSes, safe resume, duplicate-free history under parallel downloaders.
- *Limitations:* Only single byte ranges are supported (not HTTP multi-part `bytes=0-10, 20-30`).
- *Assumptions:* Clients retain cookies and `ETag` validators across ranged chunks.

### Self-Check Questions & Scenario
- *Q1:* Why must the buffered fallback seek to `start + sent` rather than `start`?
- *Q2:* Why does the tracker key on `(recipient cookie, path, ETag)` instead of just `path`?
- *Scenario:* Suppose a client sends `Range: bytes=0-999` with an old `If-Range` ETag after the host replaced the file with a new version. What HTTP status does the server return, and why?

---

## Mechanism 3: Strict Multipart Framing, Streaming Ingest & Atomic Batch Publication

### 1. Specific Problem
Accept arbitrary batches of untrusted files inside a single HTTP upload request without buffering them in RAM, without trusting client-supplied lengths or filenames, without exposing partial uploads if the connection drops, and without overwriting existing files.

### 2. Underlying CS Concepts
HTTP request framing, `multipart/form-data` boundary parsing, streaming state machines, cryptographic hashing, filesystem **hard links vs. renames** (same-filesystem atomic directory entries), and transactional rollback.

### 3. Why a Naive Approach Is Insufficient
Accepting chunked transfer encoding or ambiguous duplicate `Content-Length` headers complicates enforcing size ceilings and opens request-smuggling risks. Parsing into memory crashes on large uploads. Writing directly to final filenames leaves corrupt half-files after dropped connections and lets malicious names like `../../config` or `CON` escape or crash the host filesystem.

### 4. Actual Strategy Implemented
Reject everything except a single strictly decimal `Content-Length` within bounds and a valid printable ASCII multipart boundary. Stream 256-kilobyte chunks through a strict multipart parser into a hidden temporary directory *inside* the destination folder (1-megabyte write buffer), hashing each file with SHA-256 as bytes arrive. Confirm the exact closing boundary reached the stream end, sanitize every filename, and commit atomically—rolling back only the newly created entries on error.

### 5. Step-by-Step Operation
1. **Strict framing check:** Reject if `Transfer-Encoding` exists (`400`), if multiple `Content-Length` headers exist (`400`), if missing (`411`), if non-ASCII-digit (`400`), or if lexicographic tuple `(len(stripped_digits), stripped_digits) > (len(ceiling), ceiling)` (`413`, ceiling = 64 GiB). Verify `multipart/form-data` (`415`) and boundary matches 1–70 printable ASCII characters (`400`).
2. **Stream into private staging:** Create a hidden temp directory inside the destination directory. As 256-kilobyte chunks arrive, keep a rolling **tail buffer** of length `len("\r\n--" + boundary + "--") + 2`, feed bytes into the strict parser, enforce the 4,096-file cap per request, write each part to a random `.tmp` file, and update its SHA-256 digest in memory.
3. **Verify completion:** Confirm total declared bytes were read, the tail ends with the closing boundary (with or without final `\r\n`), no file part remains open, and at least one file arrived.
4. **Normalize filenames:** Strip both `/` and `\` directory prefixes, reject empty/whitespace names, trailing dot or space, UTF-8 length > 240 bytes, control or Windows-illegal characters, and Windows reserved device names (`CON`, `PRN`, `AUX`, `NUL`, `CONIN$`, `CONOUT$`, `COM1–9`, `LPT1–9`, including superscript digits).
5. **Atomic commit with collision deduplication & rollback:** For each staged file, try linking (POSIX hard link, guaranteed not to overwrite) or renaming (Windows) to `destination/<name>`. On `FileExistsError`, retry `destination/<stem> (1)<suffix>`, `(2)`, etc. Track each committed path alongside its `(device, inode)`. If any file raises an OS error during commit, unlink *only* previously committed entries whose current `(device, inode)` still match this batch. Clean up the temp directory in all outcomes.

### Worked Example (Tail Verification & Collision Dedup)
Suppose `boundary = "XYZ"`, so closing marker is `\r\n--XYZ--` (9 bytes), and `tail_length = 11`.
- Chunk 1 ends with `...hello\r\n--X` → tail holds `ello\r\n--X` (not yet complete).
- Chunk 2 supplies `YZ--\r\n` → tail becomes `lo\r\n--XYZ--\r\n` → ends with `\r\n--XYZ--\r\n`! Closing boundary verified.
- Suppose `Inbox/` already holds `note.txt` and `note (1).txt`. Uploading `note.txt` tries `note.txt` (exists) → `note (1).txt` (exists) → **`note (2).txt`** (succeeds!).

### 6. Information Needed
HTTP request stream and headers, declared length, destination directory, file-count budget.

### 7. Decision Logic
Header validity, closing-boundary completion, filename safety, collision counter progression, and batch commit vs. rollback.

### 8. Output Produced
Published files with unique safe names, their sizes and SHA-256 digests, or clean deletion of temp artifacts plus structured error codes (`400`/`408`/`411`/`413`/`415`/`507`).

### 9. Interactions With Other Mechanisms
Used identically by recipient uploads and host Web UI Share staging; feeds computed SHA-256 straight into **Mechanism 5** (eliminating post-upload disk re-reads) and logs into **Mechanism 9** (history).

### 10. Edge Cases & Abnormal Inputs
- **Truncated body after part 1 completed:** Closing boundary fails → temp directory removed; part 1 never becomes visible.
- **Race during rollback:** Checking `(device, inode)` before unlinking prevents deleting an unrelated file if another process replaced the path in the same millisecond.
- **Disk full:** Returns `507 Insufficient Storage`.
- **Empty valid file (0 bytes):** Accepted and published with the SHA-256 of empty bytes.

### 11. Complexity
- **Time:** $O(B + F \cdot C)$ where $B$ is total bytes, $F$ is file count, and $C$ is collision attempts on identical names.
- **Space:** $O(1)$ streaming RAM per request (~1 MB write buffer + 256 KB read chunk + tail window), plus temporary disk space equal to the uploaded batch until commit.

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* Memory-flat, eliminates post-upload hashing pass, immune to path traversal and partial-upload corruption, safe under simultaneous identically named uploads.
- *Limitations:* Requires temporary disk space on the destination partition; does not support chunked uploads.
- *Assumptions:* Clients send valid `Content-Length` (all standard browsers do for `FormData` uploads).

### Self-Check Questions & Scenario
- *Q1:* Why does comparing `(len(digits), digits)` beat calling `int(raw)` before checking the size ceiling?
- *Q2:* Why create the hidden temp directory *inside* the destination folder instead of `/tmp`?
- *Scenario:* A user uploads `CON.txt` and `../../secret.txt` in one batch. Describe the exact outcome for both files.

---

## Mechanism 4: Sliding-Window Rate Limiting, Constant-Time Verification & Bounded Token Expiry

### 1. Specific Problem
Protect a human-memorable four-digit PIN (only $10{,}000$ combinations) from automated brute-force guessing, timing side-channel attacks, memory exhaustion via runaway tokens, and cross-share credential leakage.

### 2. Underlying CS Concepts
**Cryptographically Secure Pseudo-Random Number Generator (CSPRNG)**, **sliding time windows** (double-ended queues), **timing attacks & constant-time comparison**, **bearer session tokens**, and bounded eviction.

### 3. Why a Naive Approach Is Insufficient
Checking PINs with plain string equality leaks timing differences across prefixes and allows guessing all 10,000 codes in seconds over LAN. Fixed-window counters reset abruptly at minute boundaries (allowing double bursts right across the seam). Leaving tokens valid across share switches lets an old recipient access newly shared unrelated files.

### 4. Actual Strategy Implemented
Maintain an in-memory authentication guard holding one optional 4-digit PIN, a chronological **sliding-window deque** of `(timestamp, peer)` failures, and an insertion-ordered map of `token → expiry_timestamp`. Use a single lock around every check and update.

### 5. Step-by-Step Operation
1. **Reset on share change/close:** Set PIN (or empty to disable, yielding `503`), clear the failure deque, and wipe all active tokens immediately.
2. **Evict expired failures:** Using a monotonic clock (immune to wall-clock jumps), pop items from the front of the failure deque while `entry_time <= now - 60`.
3. **Check lockouts:** Count failures matching this socket peer. If `peer_failures >= 5` **or** `total_failures >= 50`, reject immediately with `429`.
4. **Verify PIN in constant time:** Validate 4 ASCII digits and run a constant-time byte comparison against the active PIN. On mismatch, append `(now, peer)` to the deque and return `429` if this failure *just* hit the per-peer (5) or share-wide (50) threshold—otherwise `403`.
5. **Expire old tokens & enforce cap:** Because all tokens share a fixed 24-hour lifetime and are appended in chronological order, expired tokens always sit at the front of the map; pop from the front until the head is still valid. If `active_tokens >= 256`, reject with `429`.
6. **Issue token:** Generate a 32-byte URL-safe CSPRNG token, insert with `now + 86400`, and return `303` redirect with `HttpOnly`, `SameSite=Lax` cookie (plus `Secure` when behind matching HTTPS tunnel).

### Worked Timeline Trace
Assume `now` starts at `t = 0`, PIN is `4821`:
- `t = 10`, peer `A`, wrong `0000` → deque `[(10, A)]`, peer fails = `1` → `403`.
- `t = 20..50`, peer `A`, 3 more wrong guesses → deque length `4` → `403` each.
- `t = 55`, peer `A`, 5th wrong guess → appended (`peer_failures` becomes `5`) → returns **`429`** immediately!
- `t = 65`, peer `A`, guesses **right** `4821` → evict `<= 5` (none evicted; `10 > 5`) → peer fails still `5` → **`429`**!
- `t = 71`, peer `A`, guesses **right** `4821` → evict `<= 11` (`(10, A)` evicted!) → peer fails = `4 < 5` → matches constant-time → **token minted (`303`)**!

### 6. Information Needed
Active 4-digit PIN, caller's actual TCP socket peer address, submitted password or cookie token, monotonic clock.

### 7. Decision Logic
Share active vs. disabled (`503`), failure window caps (`429`), constant-time match (`403`/`429`), token cap (`429`), token expiry check.

### 8. Output Produced
HTTP status code (`303`/`403`/`429`/`503`), newly minted session token, or authorization boolean.

### 9. Interactions With Other Mechanisms
Reset by **Mechanism 7** during share transitions/shutdown; queried before downloads (**Mechanism 2**), ZIPs (**Mechanism 1**), uploads (**Mechanism 3**), and recipient SSE streams (**Mechanism 6**).

### 10. Edge Cases & Abnormal Inputs
- **Relay-shared peer address:** Clients behind a public tunnel all arrive from loopback (`127.0.0.1`) and share the 5-failure bucket because forwarding headers are ignored to prevent spoofing.
- **System clock adjustment (NTP jump):** Using a monotonic clock prevents bypassing lockouts or prematurely expiring tokens.
- **Empty or non-numeric PIN attempt:** Fails format check before comparison, still counts as a failed attempt.

### 11. Complexity
- **Time:** Amortized $O(F)$ per login where $F \le 50$ failures; amortized $O(1)$ per cookie check (evicting only expired front entries).
- **Space:** Strictly $O(1)$ bounded (at most 50 failure entries and 256 tokens).

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* Constant memory, immune to timing leaks, clock jumps, and header spoofing; instant cross-share revocation.
- *Limitations:* One person brute-forcing through a shared public tunnel can temporarily lock out other legitimate users behind that same relay (60 seconds).
- *Assumptions:* Recipients keep cookies enabled and the host's screen remains private.

### Self-Check Questions & Scenario
- *Q1:* Why can expired tokens be popped from the *front* of the map without scanning the entire map?
- *Q2:* Why does the guard track both a per-peer cap (`5`) and a global share cap (`50`)?
- *Scenario:* On a shared Wi-Fi network, 12 different laptops each try 4 wrong guesses within 30 seconds (48 total). What happens on the 13th laptop's 2nd wrong guess, and why?

---

## Mechanism 5: Single-Flight Checksum Deduplication & LRU Cache Invalidation

### 1. Specific Problem
Display accurate SHA-256 integrity hashes for downloads without re-reading multi-gigabyte files from disk repeatedly—and without letting 4 concurrent clients stampede the disk computing the exact same uncached hash simultaneously.

### 2. Underlying CS Concepts
**Least-Recently-Used (LRU)** cache eviction, **composite cache keys**, **single-flight (request coalescing)** synchronization using **futures/promises**, and cache invalidation.

### 3. Why a Naive Approach Is Insufficient
Re-hashing on every download doubled I/O in large transfers (measured as over half of total transfer time on 100 MB uploads in project benchmarks). Caching solely by filename serves stale hashes if a file is overwritten or truncated in place. Without single-flight locking, N concurrent cache misses all perform N redundant full-disk scans simultaneously.

### 4. Actual Strategy Implemented
Key an ordered LRU dictionary (capacity `2,048`) by *(resolved path, device, inode, size, mtime_ns, ctime_ns)*. Track currently computing keys in an **in-flight map** holding a shared future/promise. Pre-populate entries straight from upload/staging streaming hashes so uploaded files never suffer even *one* cache miss.

### 5. Step-by-Step Operation
1. Snapshot the initial file-identity tuple from the open file descriptor and construct `key = (resolved path, initial identity)`.
2. Under cache lock:
   - If `key` is in cache → mark most-recently-used and return immediately.
   - Else if `key` is in in-flight map → grab the existing future and release the lock (**follower**).
   - Else → create a new future, store in in-flight map, release the lock (**owner**).
3. Followers simply block on the future's result and return the owner's computed hash (or exception).
4. The owner seeks to byte `0`, reads in 1-megabyte chunks updating SHA-256, and re-verifies that the open descriptor's identity still matches the initial snapshot (aborting if the file mutated mid-hash!).
5. On success, store in cache (evicting oldest key if size > `2,048`) and resolve the future. On error, fail the future so followers don't hang. Always remove `key` from the in-flight map in `finally`.

### Worked 3-Thread Stampede Trace
Three clients finish downloading an uncached 500 MB file `iso.bin` at the exact same millisecond:
- **Thread 1** misses cache & in-flight → becomes **owner**, inserts `Future#1`, releases lock, begins hashing from disk.
- **Thread 2** misses cache, hits `Future#1` in in-flight → becomes **follower**, waits on `Future#1` (zero disk reads!).
- **Thread 3** same as Thread 2 → waits on `Future#1`.
- **Thread 1** finishes hashing → caches `(key → digest)`, sets `Future#1 = digest`, deletes `key` from in-flight.
- Threads 2 & 3 wake up instantly with `digest`. Total disk reads: **1** instead of **3**.

### 6. Information Needed
Resolved path, open file descriptor (or path to open), chunk size (1 MB), cache lock.

### 7. Decision Logic
Cache hit vs. follower wait vs. owner compute; identity unchanged before/after read; LRU eviction when exceeding `2,048`.

### 8. Output Produced
64-character lowercase hex SHA-256 digest (or error propagated to owner and followers).

### 9. Interactions With Other Mechanisms
Populated proactively by **Mechanism 3** (uploads & dashboard staging) and queried by **Mechanism 2** (single-file downloads) before logging to **Mechanism 9** (history).

### 10. Edge Cases & Abnormal Inputs
- **File overwritten in place with same size:** `mtime_ns`/`ctime_ns`/`inode` changes → automatically misses old key and computes fresh hash (no manual invalidation required).
- **Owner crashes / disk read fails:** Exception is published to the shared future so followers wake up with the error instead of deadlocking forever, and the in-flight entry is removed so a later retry starts cleanly.
- **Non-positive chunk size:** Fails loudly rather than infinite-looping.

### 11. Complexity
- **Cache hit:** $O(1)$ time, zero disk I/O.
- **Cache miss:** $O(S)$ disk read once across all concurrent waiters for file size $S$; $O(1)$ space per entry (max `2,048` entries).

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* Eliminates redundant disk reads, stampede-safe, automatic staleness invalidation, strictly bounded memory.
- *Limitations:* In-memory only (lost on restart); does not protect against a caller altering a file without changing metadata (rare sub-nanosecond filesystem edge case).
- *Assumptions:* Filesystem metadata changes whenever file content changes.

### Self-Check Questions & Scenario
- *Q1:* Why must the lock be released *before* reading the file chunks and hashing?
- *Q2:* What happens if the owner encounters an I/O error while two followers are waiting?
- *Scenario:* A user stages a 1 GB file via the web dashboard, then 5 phones download it. How many times does the server read that file just to compute SHA-256? Explain why.

---

## Mechanism 6: Bounded Coalescing Event Queues & Snapshot-Then-Stream Synchronization

### 1. Specific Problem
Push live state, progress bars, received-file alerts, and shutdown signals from busy transfer threads to connected browsers over Server-Sent Events (SSE) without dropping critical events, letting slow clients exhaust server memory, or losing updates during initial connection setup.

### 2. Underlying CS Concepts
**Producer–consumer queues**, **backpressure / load shedding**, **event coalescing**, **atomic snapshot-and-subscribe**, and Server-Sent Events framing.

### 3. Why a Naive Approach Is Insufficient
An unbounded queue grows forever if a browser tab suspends its network reads during a fast transfer. A naive fixed queue that drops *newest* events drops the critical `close` signal or leaves progress stuck at `78%`. Reading initial state *before* subscribing leaves a race window where an event fires between the two steps and is lost forever.

### 4. Actual Strategy Implemented
Attach one bounded **coalescing queue** (capacity `64`) per SSE subscriber. Every event carries a `coalesce` key (`"state"` for state changes, transfer ID for progress, none for `received`) and an `expendable` flag (true only for non-final `progress` updates). Subscribing captures the initial state snapshot *under the exact same lock* that registers the queue.

### 5. Step-by-Step Operation
1. **Atomic subscribe:** Lock coordinator → allocate queue (capacity 64) → append to subscriber list → capture state snapshot → unlock. Immediately emit snapshot as first SSE event.
2. **Publish rules** (given `message`, optional `coalesce`, `expendable`, `close`):
   - If `close`: **clear the entire queue** first, then enqueue `close` (guarantees immediate delivery!).
   - Else if `coalesce` key already sits in queue: **remove the older queued entry** with that same key.
   - If queue is still at capacity:
     - Find and remove the first `expendable` item in the queue.
     - If none exists and the new item *is* `expendable`, silently drop the new item and return.
     - Otherwise pop the oldest item to make room.
   - Append the new item and wake waiting consumer.
3. **Stream loop:** Wait up to `1.0` second for next event; on timeout send `: keepalive\n\n`. For recipient streams, re-verify cookie authorization on every iteration. On `close` event or session shutdown, emit `event: close` and exit cleanly, unsubscribing in `finally`.

### Worked Trace (Queue Capacity = 4)
Suppose subscriber queue currently holds 4 items (full):
1. `[ ("tx1", expendable, "10%"), (None, False, "fileA"), ("tx2", expendable, "20%"), (None, False, "fileB") ]`
2. New event arrives: `("tx1", expendable, "15%")` → matches key `"tx1"`, replaces `"10%"` in place → queue stays length 4 with fresh `"15%"`!
3. New event arrives: `(None, False, "fileC")` → no matching key, queue full → scans for first `expendable` (`"tx2"` at `"20%"`), evicts it, appends `"fileC"` → no `received` event lost!
4. `close` event arrives → clears entire queue → enqueues `[ (None, False, "close") ]` → browser learns immediately.

### 6. Information Needed
Event type, payload JSON, monotonic event version number, optional coalescing key, expendability flag, close flag.

### 7. Decision Logic
Close override vs. key replacement vs. expendable eviction vs. oldest eviction.

### 8. Output Produced
Ordered SSE wire frames (`id:`, `event:`, `data:`) and keepalive comments.

### 9. Interactions With Other Mechanisms
Fed by **Mechanisms 1, 2, 3, 7, and 8**; consumed by host dashboard and recipient SSE streams; works alongside the 60-second heartbeat watchdog.

### 10. Edge Cases & Abnormal Inputs
- **Client drops TCP mid-stream:** Write raises broken pipe → handler unsubscribes cleanly in `finally`, preventing leaked dead queues.
- **Completed progress (`100%`):** Marked *non-expendable* so final completion state isn't shed under load.
- **Slow recipient with invalid cookie after share change:** Next iteration detects revoked cookie and stops sending immediately.

### 11. Complexity
- **Memory:** Strictly bounded at `8 max SSE streams × 64 items`.
- **Publish time:** $O(Q)$ scan over tiny constant $Q \le 64$ per subscriber (effectively constant time).

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* No lost-update race on connect, no OOM from stalled tabs, fresh progress beats stale progress, guaranteed shutdown notification.
- *Limitations:* A paused tab can miss intermediate `received` alerts if > 64 arrive before draining (recovered by re-fetching state snapshot).
- *Assumptions:* Server-to-browser updates are strictly unidirectional.

### Self-Check Questions & Scenario
- *Q1:* Why is a `100%` completion progress event marked *non-expendable* while `45%` is marked *expendable*?
- *Q2:* Why must queue registration and initial state snapshot happen inside the same lock acquisition?
- *Scenario:* Suppose 64 `received` file alerts fill a slow dashboard's queue, and a `50%` progress update arrives. What happens to the progress update, and why?

---

## Mechanism 7: Deferred Staging Deletion via Reader Leases & Transactional Listener Rebinding

### 1. Specific Problem
Allow the host to change shared files, switch Send/Receive modes, change listening ports, or shut down at *any* moment—without breaking downloads already in progress, dropping active state on a failed rebind, or leaking temporary files across crashes.

### 2. Underlying CS Concepts
**Reference counting (reader leases)**, **deferred reclamation**, **optimistic concurrency control (revision numbers)**, **blue-green / candidate swap**, **draining**, and **PID-based orphan garbage collection**.

### 3. Why a Naive Approach Is Insufficient
Deleting temporary staged folders immediately upon clicking **Share** pulls files out from under active downloads. Tearing down the old port before attempting to bind the new port destroys a working share if the new port is occupied or the tunnel fails. Deleting leftover folders blindly at startup wipes active files owned by a second QRTunnel instance running in another terminal.

### 4. Actual Strategy Implemented
Combine four coordinated mechanisms inside the session coordinator:
1. **Staged-directory reader leases:** Reference-counted protection per staged directory.
2. **Deferred retirement:** Retired folders are deleted only once their lease count hits zero and containment checks pass.
3. **Candidate-listener transactional rebinding:** Bind paused candidate listener → start/reuse tunnel → check session revision → swap & unpause candidate → drain old listener → stop old tunnel.
4. **PID-stamped orphan GC:** Each staged folder records `.owner_pid`; startup sweeps only dead owners (or unmarked folders older than 15 minutes).

### 5. Step-by-Step Operation
- **Reader Lease:** Under transition lock, recipient download acquires a lease incrementing the active-reader counter for every staged folder backing its snapshot. In cleanup, it decrements the count; when the count hits `0`, it triggers reaping on retired stages.
- **Reaping:** For every folder in `retired − active_readers`: verify neither staging root nor folder is a symlink and resolved folder is strictly a subpath of staging root (case-insensitive normalized comparison on Windows). Recursively remove (clearing read-only flags on Windows) and remove from `retired` only if deletion succeeded.
- **Transactional Rebinding:**
  1. Acquire transition lock; reject `409` if closed or if request's `revision != current revision`.
  2. If port changed, bind candidate listener on new port with `accepting_transfers = False` and start its thread.
  3. Reuse existing tunnel if same non-LAN mode & port; else start new tunnel (enforcing `keep_mode` for port-only moves).
  4. Generate QR, retire old stage (if not port-only), register new stage, commit state & reset auth, bump `revision`.
  5. Stop old listener accepting transfers, register candidate as current, flip candidate `accepting_transfers = True`.
  6. If anything failed before commit, `finally` stops any *new* tunnel and retires the candidate listener—leaving old listener and state untouched.
  7. After commit, schedule old tunnel shutdown via the old listener's `after_transfers` callback (runs immediately if zero active transfers, else as soon as the last one finishes), and retire the old listener (aborting only idle sockets).

### Worked Timeline Trace
- `t=0`: Share `S1` (port `6969`, Cloudflare) active at `rev=1`. Phone A starts download → `leases[S1] = 1`, `active_transfers[L6969] = 1`.
- `t=5`: Host clicks Share `S2` on port `8080` (LAN). `rev=1` matches! Candidate `L8080` binds (`accepting=false`). `S1` moves to `retired` (NOT deleted because `leases[S1] == 1`). `S2` registered, `rev=2`, `L6969` stops accepting, `L8080` starts accepting.
- `t=6`: Phone B opens new URL on `8080` → immediately gets `S2`. Phone A still reads `S1` on `6969` without interruption!
- `t=12`: Phone A finishes → `leases[S1]` drops `1 → 0` → `S1` deleted immediately! `active_transfers[L6969]` drops `1 → 0` → old Cloudflare tunnel stopped and `L6969` fully closed!

### 6. Information Needed
Active/retired staging path sets, per-path reader counts, active-transfer count per listener, session revision integer, owner PID files, OS process-liveness check.

### 7. Decision Logic
Can delete stage now vs. defer? Commit candidate vs. rollback? Reuse tunnel vs. start new? Skip GC folder (live PID or recent unmarked) vs. reap?

### 8. Output Produced
Atomic session transitions, zero-disruption transfer draining, and verified disk reclamation.

### 9. Interactions With Other Mechanisms
Protects **Mechanisms 1 & 2** during reads, coordinates **Mechanism 8** (tunnel stop/start), resets **Mechanism 4** (auth), and notifies **Mechanism 6** (state SSE).

### 10. Edge Cases & Abnormal Inputs
- **Two concurrent web shares finish staging at different times:** The earlier one sees `revision` mismatch and aborts with `409`, deleting its own new temp stage without overwriting the newer share.
- **Symlink planted inside staging root:** Rejected by both live reaper and startup GC.
- **Missing `.owner_pid` on brand-new folder:** 15-minute grace period prevents racing with a sibling process mid-creation.
- **Forced cleanup command:** Skips PID check for manual recovery (user explicitly asked to purge staged files).

### 11. Complexity
- Lease acquire/release: $O(S)$ over tiny active staging list (usually 1 folder).
- Startup GC: $O(D)$ over direct children of staging root (plus size summation of dead folders).

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* Zero broken downloads on share switch, rollback-safe port/mode edits, safe multi-instance coexistence.
- *Limitations:* Startup GC checks the global default staging directory rather than custom per-session config directories.
- *Assumptions:* Filesystem reports symlink status reliably and OS PID queries accurately reflect live processes (minor theoretical PID-reuse window exists across reboots/long uptime).

### Self-Check Questions & Scenario
- *Q1:* Why does old-listener retirement abort *idle* client sockets immediately while sparing *busy* ones?
- *Q2:* Why is the 15-minute modification-time grace period needed when `.owner_pid` is missing?
- *Scenario:* The owner starts a port change from `6969` to `8080` while running a Cloudflare tunnel, but Cloudflare fails to connect on `8080` and attempts to fall back to SSH. What does QRTunnel do?

---

## Mechanism 8: Subprocess Tunnel Lifecycle, Output Parsing & Ordered Fallback State Machine

### 1. Specific Problem
Establish public HTTPS reverse tunnels reliably across diverse external binaries (`cloudflared`, OpenSSH) and the `ngrok` library agent—without blocking forever on silent hangs, leaking zombie child processes, swallowing errors, or accepting unverified host keys.

### 2. Underlying CS Concepts
**Subprocess pipe IPC**, non-blocking I/O multiplexing (`select`), **regular-expression state extraction**, **cooperative cancellation**, **escalation termination** (`SIGTERM` → `SIGKILL`), and **reference counting** for shared agents.

### 3. Why a Naive Approach Is Insufficient
A blocking `readline()` hangs indefinitely if a provider stalls without printing a newline, preventing user cancellation. Starting a tunnel on the URL line alone fails for Cloudflare before edge registration finishes. Killing only on normal exit leaks orphan tunnel daemons after failed fallback attempts or `Ctrl+C`.

### 4. Actual Strategy Implemented
Wrap every CLI attempt in an isolated **Process Attempt** owning one child process, one daemon reader thread, a condition variable, and an ANSI-stripping line observer. Use a composite **Tunnel Cancellation** object merging local stop and session shutdown events. Execute an explicit ordered fallback sequence, cleaning up failed attempts immediately before trying the next provider.

### 5. Step-by-Step Operation
1. **Build fallback chain:** `Cloudflare → SSH → LAN`, `SSH → Cloudflare → LAN` (inside SSH: `localhost.run → pinggy.io:443`), or `ngrok → LAN`.
2. **Spawn attempt:** Launch executable with `stdin=DEVNULL`, `stdout=PIPE`, `stderr=STDOUT` (merged). Reader thread on Unix polls with `select(..., 0.1)` and `os.read(4096)`, splitting lines and keeping only the trailing `8,192` bytes of any unterminated line (bounds memory against adversarial/binary flood). Strip ANSI escape sequences before feeding the provider's observer.
3. **Wait cooperatively:** Wait on condition variable (100 ms ticks) until: child exits, attempt closed, cancellation event set, deadline expires (20 s Cloudflare / 12 s SSH), *or* readiness predicate holds:
   - *Cloudflare:* matching `trycloudflare.com` URL **AND** edge registration log line.
   - *SSH:* matching `lhr.life` / `localhost.run` / `pinggy` URL.
4. **Accept or reap:** On success (re-checking not stopped/cancelled/exited), keep attempt alive. On failure/cancel/error, close attempt under lock: set closed flag, terminate (`2s` wait), escalate to forced kill if still alive (`2s` wait), and join reader thread (`1s`).
5. **ngrok shared agent:** Protected by a module-wide lock and reference-count map keyed by executable path. Only the final disconnect kills the agent—and only if QRTunnel originally spawned it rather than reusing an already-running system agent.

### Worked Fallback Trace
User selects `Cloudflare` on port `6969` (LAN `192.168.1.14`):
1. `cloudflared` spawns → prints URL at `t=2s` (`url` set, `registered=False`) → prints `"Unable to establish connection"` at `t=4s` (`error` set) → waits/exits → reaped cleanly; reason saved.
2. Manager advances to `SSH` → tries `localhost.run` (`StrictHostKeyChecking=yes`) → host key missing → prints `"Host key verification failed"` → reaped cleanly; tries `pinggy.io:443` → outputs `https://abc.free.pinggy.net` at `t=7s` → accepted!
3. Returns `backend="SSH"`, `public_url="https://abc.free.pinggy.net"`, plus fallback notice combining failure reasons.

### 6. Information Needed
Local port, requested mode, cancellation event, config dir (for ngrok token), child process stdout lines.

### 7. Decision Logic
Line matching for URL/registration/error, deadline vs. cancellation vs. early exit, fallback chain progression, ngrok ownership ref-count.

### 8. Output Produced
Structured result `(backend, public_url, lan_url, failure_reason)` and managed live child handle.

### 9. Interactions With Other Mechanisms
Invoked by **Entry Orchestrator** and **Mechanism 7** (rebinding); cancelled by session shutdown; reads saved ngrok token from **Mechanism 9**.

### 10. Edge Cases & Abnormal Inputs
- **Child ignores graceful terminate:** Escalates to forced kill and waits up to 2 s.
- **Unclosed giant log line with no newline:** Rolling 8,192-byte pending tail bounds memory.
- **Missing `cloudflared` / `ngrok` / SSH binary:** Fails provider cleanly with install hint; never downloads unverified binaries.
- **Session cancelled mid-attempt:** Stops chain immediately without falling back to LAN.

### 11. Complexity
- **Time:** Bounded by provider deadlines (worst case Cloudflare+SSH: ~44 s if every provider hangs full timeout).
- **Space:** $O(1)$ per attempt (4 KB read buffer, 8 KB pending line tail, 1 reader thread).

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* Deterministic subprocess reaping, cooperative instant cancel, safe SSH key verification, no runaway log memory, multi-session ngrok safety.
- *Limitations:* Relies on regex parsing of third-party CLI output text (vulnerable if a provider changes log wording).
- *Assumptions:* User has OpenSSH known-hosts configured for SSH relays and a pre-installed `cloudflared`/`ngrok` binary.

### Self-Check Questions & Scenario
- *Q1:* Why does Cloudflare wait for *both* a URL and an edge-registration line rather than returning as soon as the URL prints?
- *Q2:* Why should stopping one ngrok share *not* kill the ngrok agent if another share is active?
- *Scenario:* The user cancels startup 1 second after launching SSH mode, while `localhost.run` is stalled silently printing nothing. Trace how quickly the system exits and how the subprocess is cleaned up.

---

## Mechanism 9: Transactional Versioned SQLite History & Cursor-Based Pagination

### 1. Specific Problem
Persist recent transfer records and user configuration safely across restarts and concurrent QRTunnel processes—without external database servers, without losing data during JSON-to-SQLite upgrades, without unbounded disk growth, and without duplicate/missing rows while paging.

### 2. Underlying CS Concepts
**Atomic file replacement**, **advisory cross-process file locks**, **ACID transactions**, **schema versioning (`user_version`)**, **keyset (cursor) pagination**, and **bounded retention**.

### 3. Why a Naive Approach Is Insufficient
Rewriting a flat JSON history file on every transfer loses updates under concurrent writes and corrupts the file if power fails mid-write. Traditional `OFFSET`-based pagination skips or duplicates rows whenever a new transfer arrives between page clicks. Unbounded logs grow indefinitely.

### 4. Actual Strategy Implemented
- **Settings** (`config.json`): Guarded by a `0o600` cross-process advisory lock file (`flock` on Unix / `msvcrt.locking` on Windows), written to a sibling temp file, flushed with `fsync`, and atomically swapped via `replace`.
- **History** (`history.sqlite3`, `0o600`): Embedded SQLite database with `user_version = 1` schema migration (including one-time JSON import inside `BEGIN IMMEDIATE`), transactional insert + top-1,000 retention trim, and descending `id` cursor pagination fetching `limit + 1`.

### 5. Step-by-Step Operation
1. **Lazy open:** If neither SQLite DB nor legacy JSON exists, read requests return `([], None)` without touching disk.
2. **Idempotent migration:** If `PRAGMA user_version == 0`: start `BEGIN IMMEDIATE` (blocks rival processes), re-check `user_version`, create `transfers` table, read up to last `1,000` valid dict rows from legacy JSON (coercing invalid/out-of-range sizes to `0`), bulk-insert, set `user_version = 1`, commit.
3. **Record + prune:** Inside one transaction, insert row and delete every row with `id <= (SELECT id ... ORDER BY id DESC LIMIT 1 OFFSET 1000)`.
4. **Cursor page (`limit`, optional `before`):** Clamp `limit` to `[1, retention]`. Query `SELECT ... WHERE id < before ORDER BY id DESC LIMIT (limit + 1)`. If `limit + 1` rows came back, more older rows exist—set `next_before = rows[limit - 1].id` (the oldest row returned on this page!). Reverse the first `limit` rows to chronological order before returning.

### Worked Pagination Trace (`limit = 3`, DB has IDs `1..7`)
- **Page 1 (`before = None`):** Fetches `DESC LIMIT 4` → gets IDs `[7, 6, 5, 4]`. Length `4 > 3` → `next_before = rows[2].id = 5`. Returns `[5, 6, 7]` (dashboard reverses to show `7, 6, 5`).
- **Meanwhile, transfer `8` arrives!** (DB now `1..8`.)
- **Page 2 (`before = 5`):** Fetches `WHERE id < 5 ORDER BY id DESC LIMIT 4` → gets `[4, 3, 2, 1]`. Length `4 > 3` → `next_before = 2`. Returns `[2, 3, 4]`—**zero duplicates, zero skipped rows** despite row `8` arriving mid-browse!
- **Page 3 (`before = 2`):** Fetches `WHERE id < 2 ORDER BY id DESC LIMIT 4` → gets `[1]`. Length `1 <= 3` → `next_before = None` (hide "Load older transfers" button).

### 6. Information Needed
User settings dict, transfer record `(timestamp, direction, filename, size, client_ip, sha256)`, page `limit`, optional `before` cursor.

### 7. Decision Logic
Whether migration is needed (double-checked inside lock), sanitizing legacy rows, whether an extra row exists to emit a cursor, retention cutoff.

### 8. Output Produced
Atomic `config.json`, transactional `history.sqlite3` rows, paginated `(rows, next_before)` tuples.

### 9. Interactions With Other Mechanisms
Settings feed **Mechanism 8** (ngrok token) and hotspot QR; History receives records from **Mechanisms 1, 2, and 3** and serves the dashboard **History** tab and CLI.

### 10. Edge Cases & Abnormal Inputs
- **Two processes migrate simultaneously:** Second blocks on `BEGIN IMMEDIATE`, re-checks `user_version == 1`, and skips migration cleanly.
- **Process crashes mid-migration:** SQLite rolls back uncommitted transaction; next run retries cleanly.
- **Corrupt legacy JSON:** Treated as empty history rather than crashing startup.
- **Invalid `before` cursor (`<= 0` or `> 2^63 - 1`):** API rejects with `400`.

### 11. Complexity
- Insert + prune: $O(1)$ amortized on small bounded 1,000-row table (uses primary-key index).
- Pagination query: $O(\log R + \text{limit})$ where $R \le 1{,}000$.
- Space: Strictly bounded at 1,000 rows (plus small settings JSON).

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* Crash-safe, multi-process-safe, zero external DB server, immune to pagination drift, bounded storage.
- *Limitations:* Legacy `history.json` is left untouched after import (never removed); ZIP downloads record `sha256=None`.
- *Assumptions:* Local filesystem supports SQLite locking and atomic file replacement.

### Self-Check Questions & Scenario
- *Q1:* Why does fetching `limit + 1` rows eliminate the need for a separate `SELECT COUNT(*)` query?
- *Q2:* Why must the migration re-check `user_version` *after* acquiring `BEGIN IMMEDIATE`?
- *Scenario:* Suppose you used `OFFSET 3` instead of `WHERE id < 5` in the worked trace when row `8` arrived. Which exact row would appear duplicated on Page 2?

---

## Mechanism 10: Cross-Platform LAN IP & Subnet-Prefix Discovery

### 1. Specific Problem
Discover the host machine's real physical Wi-Fi/Ethernet private IPv4 address (not loopback, Docker, VPN, or virtual bridges) *and* its actual subnet prefix mask, reliably across Linux, macOS, and Windows—even when offline.

### 2. Underlying CS Concepts
Private IPv4 ranges, **Classless Inter-Domain Routing (CIDR)** subnet prefixes (`/24`, `/16`, etc.), OS network interface tables, virtual network adapter naming, and **non-sending UDP routing probes**.

### 3. Why a Naive Approach Is Insufficient
Naive hostname lookups frequently return `127.0.0.1` or an unreachable Docker bridge (`172.17.0.1`). A UDP routing probe alone yields an IP address *without* telling you whether the LAN subnet is `/24`, `/23`, or `/16`, causing inaccurate same-LAN classification on larger office or campus networks.

### 4. Actual Strategy Implemented
Run OS-specific interface enumeration **first** (filtering out virtual prefixes like `br-`, `docker`, `lo`, `podman`, `tap`, `tun`, `veth`, `virbr`, `vmnet`, `wg`), caching discovered `{ip: subnet_network}` pairs in memory. Fall back to a non-sending UDP `connect("8.8.8.8", 80)` routing probe (which asks the kernel which local interface *would* be used without transmitting any packet), and finally fall back to hostname resolution.

### 5. Step-by-Step Operation
1. **Platform-specific interface query (2 s timeout):**
   - *Linux:* parses `ip -o -4 addr show scope global`, skips ignored prefixes, records `ip/prefix`.
   - *macOS:* parses `ifconfig -a`, keeps `en*` interfaces, converts hex netmask to IPv4 dotted mask, records `ip/mask`.
   - *Windows:* runs PowerShell `Get-NetIPAddress` JSON output, filters ignored aliases, records `ip/prefix`.
2. **Filter usable LAN IPs:** Keep only addresses that are *private*, *not loopback*, and *not link-local* (`169.254.x.x`). Store the exact CIDR network in the in-memory LAN prefix table and return the first usable IP.
3. **Fallback 1 (UDP probe):** Open UDP socket, `connect("8.8.8.8", 80)` (zero network traffic sent), read `getsockname()[0]`, close socket safely even on failure; return if usable private IP.
4. **Fallback 2 (hostname):** Iterate addresses from hostname resolution; return first usable private IP, else `None`.
5. **Same-LAN classification:** Given `(client IP, server IP)`: require both private; identical IP → true; if server IP exists in the cached LAN prefix table, test exact CIDR membership; otherwise (unless strict prefix mode is requested) check exact column match in Linux `/proc/net/arp`, then fall back to `/24`.

### Worked Example (Campus `/16` vs. Home `/24`)
Host laptop sits on a campus Wi-Fi network discovered as `10.42.8.15/16`. Its virtual `docker0` interface (`172.17.0.1/16`) is skipped by prefix filtering. The prefix table stores `10.42.8.15 → 10.42.0.0/16`.
- Phone at `10.42.99.4` connects → exact CIDR test asks `10.42.99.4 ∈ 10.42.0.0/16` → **True** (same LAN, even though a naive `/24` guess would falsely say *False*!).
- Stranger at `192.168.1.50` → not in `10.42.0.0/16` → **False**.

### 6. Information Needed
OS type, command outputs from `ip`/`ifconfig`/PowerShell, optional ARP table on Linux.

### 7. Decision Logic
Ignored interface prefix match, usable private IP predicate, fallback chain progression, exact CIDR vs. strict/fallback same-LAN test.

### 8. Output Produced
Preferred LAN IPv4 string (or `None`), cached `{ip → CIDR network}` lookup table, and same-LAN boolean.

### 9. Interactions With Other Mechanisms
Called at startup and during connection setup (**Mechanism 7** & **Mechanism 8**); used in request logging to label `LAN` vs. `Remote` peers.

### 10. Edge Cases & Abnormal Inputs
- **Completely offline machine (no default route):** UDP probe raises OS error, socket still closes cleanly, falls back to hostname or returns `None` (preventing LAN-only startup cleanly).
- **Multiple physical interfaces:** Picks the first usable interface returned by the OS tool.
- **ARP substring false positives:** Compares exact first column token (`parts[0] == client_ip`), not substring match.

### 11. Complexity
- Interface command: one-time bounded subprocess (2 s timeout); lookup thereafter in the cached prefix table is $O(1)$.
- Space: $O(I)$ for $I$ active IPv4 interfaces.

### 12. Advantages, Limitations, and Assumptions
- *Advantages:* Accurate CIDR subnet awareness, filters container/VPN junk, gracefully handles offline machines.
- *Limitations:* Spawning PowerShell on Windows is noticeably slower than kernel queries; only handles IPv4 LAN URLs.
- *Assumptions:* Primary physical interface names follow OS conventions (`en*` on macOS, non-ignored prefixes on Linux/Windows).

### Self-Check Questions & Scenario
- *Q1:* Why does calling `connect()` on a UDP socket **not** send any packet across the internet?
- *Q2:* Why is comparing the exact ARP IP column necessary instead of checking `if client_ip in line`?
- *Scenario:* A Linux developer has `docker0` (`172.17.0.1/16`), `br-9a1b` (`172.18.0.1/16`), and `wlan0` (`192.168.0.22/24`). Trace which IP is returned and what prefix gets cached.

---

## Cross-Mechanism Mastery Synthesis

Notice how QRTunnel's ten mechanisms form **mutually reinforcing chains**:
- **Flat-memory guarantee:** Mechanism 1 (streaming ZIP) + Mechanism 2 (streaming/zero-copy download) + Mechanism 3 (streaming multipart upload) + Mechanism 6 (bounded coalescing SSE queues) + Mechanism 4 (bounded auth maps) ensure neither huge files nor slow clients exhaust RAM.
- **Zero wasted disk hashing:** Mechanism 3 computes SHA-256 while bytes arrive → seeds Mechanism 5 (LRU + single-flight cache) → feeds Mechanism 9 (SQLite audit history) on completion.
- **Zero torn state under concurrency:** Mechanism 7 (reader leases + revision-checked candidate rebinding) + Mechanism 4 (auth reset under lock) + Mechanism 6 (atomic snapshot-and-subscribe) + Mechanism 9 (atomic replace & SQLite transactions) keep state consistent across threads and processes.
