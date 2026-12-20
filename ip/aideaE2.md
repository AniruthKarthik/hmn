# Technical Interview Q&A

---

### 1. Scaling a Real-Time WebSocket Server in Go
**Question:** In your mini-metro project, if your WebSocket server suddenly has to stream real-time agent decisions to 100 concurrent browsers instead of just one, what bottleneck do you predict in your Go backend, and how would you handle it?

**Answer:** 
Right now, the WebSocket server in my Mini Metro setup is mostly built for debugging—it just streams the simulation state to a single viewer so I can watch the agent play. If I suddenly scaled that up to 100 browsers at once, I think the biggest bottleneck would be **slow-consumer blocking and repeated serialization**. 

Basically, if you just loop through 100 connections and write the state directly, one person on slow Wi-Fi will stall that write call and lag the stream for everyone else—or worse, back up the simulation loop itself. On top of that, if every client goroutine is locking the game state and converting it to JSON separately every tick, you're burning a ton of CPU doing the exact same work 100 times and creating a bunch of garbage collection overhead.

To fix that, I'd set up a proper fan-out pattern with a central broadcaster in Go:
1. **Serialize Once:** I'd serialize the game state **once** per tick—ideally switching from JSON to a compact binary format or Protobuf—and then broadcast that exact same byte slice out.
2. **Non-Blocking Dedicated Writers:** I'd give each connected browser its own dedicated writer goroutine with a small buffered channel. When the broadcaster pushes a new frame, it uses a non-blocking `select` statement. If a client's buffer is full because their connection is lagging, I'd just drop that frame for that specific user instead of letting them block the whole pipeline. Since it's a real-time visualization, skipping a frame for a slow client is way better than freezing the entire server.
3. **Decouple Tick and Broadcast Rates:** Because the Go engine and CGO bindings run pretty fast, there's no point pushing hundreds of updates a second to a browser—capping the WebSocket broadcast at something like 30 or 60 FPS would keep the bandwidth and CPU usage totally manageable.

---

### 2. Minimizing Lock Contention on a Shared Bounded Ring Buffer
**Question:** If multiple worker goroutines need to write their decision logs to a single shared bounded in-memory ring buffer, how would you design this to minimize lock contention under high concurrency?

**Answer:** 
If you just slap a single `sync.Mutex` around that ring buffer, every worker goroutine is going to end up sitting in line waiting for the lock, which completely kills your throughput. I actually ran into a pretty similar mindset while building my LLM Orchestrator in Go—when you've got a bunch of agents running in parallel, you really don't want logging or tracking to become the bottleneck that slows down the actual work.

To keep lock contention near zero, I'd avoid locking the buffer during the actual write and instead use **atomic slot reservation**, kind of like how the LMAX Disruptor pattern works:
* **Power-of-Two Buffer & Atomic Index:** Make the ring buffer a fixed slice with a power-of-two size—so wrapping around is just a fast bitwise AND instead of a modulo—and track the write position with an `atomic.Uint64` counter. When a worker goroutine wants to log a decision, it does an atomic add (`Add(1)`) on that counter to "claim" its own index, then writes its log struct directly into that specific slot concurrently without holding any mutex.
* **Per-Slot Sequence Numbers & Cache Padding:** To make sure the reader doesn't read a slot while a worker is still halfway through writing to it, each slot in the array gets its own small `atomic.Uint64` sequence number. Once the worker finishes copying its log data, it updates that sequence number to signal it's ready to read. I'd also pad the atomic counters with unused bytes so they don't sit on the same CPU cache line and cause false sharing across cores.
* **Batching & Overflow Policy:** If workers produce logs at an extreme rate, each worker can batch a few logs locally or pull structs from a `sync.Pool` to avoid GC spikes. Since it's bounded, if the consumer falls behind, I'd either overwrite the oldest logs or drop the write—blocking a worker goroutine just to write a log is usually worse than losing a few log lines.

---

### 3. Handling TCP Stream Framing and Merged Messages
**Question:** A backend reads from a TCP socket and receives two merged messages in a single buffer because of network delay. How would your code reliably detect where the first message ends and the second begins?

**Answer:** 
The main thing with TCP is that it's just a continuous stream of bytes—it doesn't actually know where one message ends and another begins. Because of network delays or how the OS buffers packets, two separate writes can easily show up merged together in a single read, or one big message can get split in half. 

To solve that reliably, I'd use **length-prefix framing**. Basically, before sending the actual data, the sender attaches a small, fixed-size header—usually a 4-byte integer—that states the exact byte length of the message that follows.

On the receiving end, instead of just doing a single raw `Read()` into a buffer and hoping the boundaries line up, your code reads in two steps. In Go, for instance, I'd use `io.ReadFull` to read those first 4 bytes and unpack the length, say $N$. Once I know $N$, I read exactly $N$ bytes from the socket for that first message. If the second message was merged right behind it in the buffer, those remaining bytes just stay untouched in the stream until the loop comes back around to read the next 4-byte header. 

I ran into this exact stream-handling behavior when building `qrtunnel`, since it moves file data over a local TCP server—you have to frame chunks properly so files don't get corrupted. While delimiter framing (like `\n`) works for plain text, length-prefixing is safer because it handles arbitrary binary payloads without delimiter collisions.

---

### 4. Writer Starvation in Read-Write Locks
**Question:** If you protect a highly concurrent shared hash map using a standard read-write lock, in what specific traffic pattern will writers face starvation, and how would you prevent this?

**Answer:** 
Writer starvation typically happens in a **continuous, overlapping read-heavy traffic pattern** when you're using a **reader-preferring** read-write lock. If you have a ton of threads constantly reading from the map, and new readers keep showing up before the current ones finish, the active reader count rarely drops to zero. Because a reader-preferring lock lets new readers jump right in as long as the lock is already in read mode, a waiting writer can get stuck sitting in line indefinitely.

I had to think about this kind of state access while building my LLM Orchestrator in Go, where multiple parallel agent branches are constantly reading shared workflow context while individual stages occasionally need to write state updates or checkpoints.

To prevent writers from starving:
* **Use a writer-preferring lock:** This is how Go's built-in `sync.RWMutex` is designed. The moment a writer calls `Lock()`, it blocks *new* readers from acquiring the read lock, waits for active readers to finish, lets the writer execute, and then reopens reads.
* **Shard the map:** Split the map into 16 or 32 smaller buckets—each with its own lock—and hash the key to pick a bucket so a writer only blocks reads on a tiny fraction of keys.
* **Copy-on-write or specialized maps:** If reads vastly outnumber writes and the map is small, a writer can clone the map, apply the update, and swap the pointer atomically. Alternatively, Go's `sync.Map` works well for append-mostly or read-heavy workloads.

---

### 5. Data Races and Unprotected Concurrent Writes in Go
**Question:** In your multi-agent project, suppose two agent tasks suddenly need to write to the same shared memory log at the exact same millisecond. If you do not use standard locks, what specific data corruption occurs, and how would you diagnose it?

**Answer:** 
In my LLM Orchestrator, since the DAG engine runs parallel agent branches as separate goroutines in Go, having two tasks write to a shared slice or buffer without locks is a classic data race. Usually, you'll see a couple of specific types of corruption happen:
* **Lost updates or torn writes:** If both agents append to a shared log slice at the exact same time, they might read the same current length, write their entry into the exact same index, and overwrite each other. If writing to a raw byte buffer, their messages can interleave mid-stream, mashing Agent A's log into Agent B's.
* **Slice header corruption / Panics:** If one write triggers the underlying array to resize and reallocate while another goroutine reads the slice header, you can end up with a torn pointer and crash the service with a runtime panic.

To diagnose it:
* **Go's Race Detector:** My first move is running the workflow with `go test -race` or `go run -race`. It instruments memory accesses under the hood and immediately flags the exact lines and goroutine stack traces where the concurrent accesses collided.
* **Stress Testing & Output Validation:** I'd write a stress test that spawns around fifty mock agent tasks hammering that shared log in a tight loop, then validate that every output line parses cleanly and the total log count matches the number of messages sent.

---

### 6. Unbuffered Channel Deadlocks and Hung Readers
**Question:** If you replace that shared slice with an unbuffered channel to coordinate the agents, what happens to the writer agents if the reader agent hangs, and how do you prevent this system-wide lock?

**Answer:** 
In Go, an unbuffered channel requires both the sender and the receiver to meet up at the exact same time for a handoff. If the reader agent suddenly hangs or crashes, the very next writer agent that tries to push a log into that channel will completely freeze on that send line, waiting for a handoff that never happens. As the rest of the parallel agents finish their work and try to log their results, they'll all pile up behind it and block too—bringing the whole workflow engine to a grinding halt and causing a goroutine leak.

I kept this exact failure mode in mind while designing stage coordination in my LLM Orchestrator, because one stalled logging step or external API call shouldn't freeze the entire DAG execution.

To prevent a hung reader from locking up the system:
* **Add a buffered channel:** Switching to a buffered channel gives writer agents breathing room to drop their logs and continue working until the buffer fills up.
* **Use a non-blocking `select`:** Wrap the channel send in a `select` block with a `default` branch or a short `time.After` timeout. If the channel is full or the reader is stuck, the writer immediately bails out—falling back to `stderr` or dropping the log—rather than freezing the agent task.
* **Tie everything to `context.Context`:** Passing a cancellation context into the `select` ensures that if the workflow times out or cancels, blocked writer goroutines wake up and exit cleanly.

---

### 7. Asymmetric Packet Loss on TCP ACKs
**Question:** Suppose a client uploads a file over TCP, and suddenly only the acknowledgment packets coming back are dropped at a 20% rate. How does this affect the upload speed, and why?

**Answer:** 
Honestly, it probably affects the upload speed way less than most people expect—as long as the connection already has a decent flow going, the throughput stays almost normal. 

The main reason is that TCP uses **cumulative acknowledgments**. If the server receives packets 1, 2, and 3, and the ACK for packet 1 gets dropped on the way back, the ACK for packet 2 still tells the client that everything up to packet 2 arrived safely. Because of that, the client doesn't think data was lost, so it doesn't trigger unnecessary retransmissions or slam the brakes on its congestion window. I noticed this behavior when testing `qrtunnel` over sketchy WAN links—asymmetric loss on the return path doesn't tank file transfers nearly as hard as dropping forward data packets.

You do still see a couple of subtle effects:
* **Slower ramp-up:** TCP grows its congestion window based on incoming ACKs, so getting 20% fewer ACKs means the window opens up more gradually.
* **Burstier traffic:** When a cumulative ACK finally makes it through after a drop, the client slides its window forward and fires off a small burst of packets at once. Speed only really takes a major hit if the window is tiny (like right at the start) and consecutive ACKs drop, forcing a retransmission timeout.

---

### 8. Delay-Based (TCP Vegas) vs. Loss-Based (TCP Reno) on RTT Spikes
**Question:** Suppose the round-trip time of your TCP connection suddenly spikes tenfold due to a routing change, but absolutely no packets are dropped. How would a delay-based congestion control algorithm like TCP Vegas respond to this change compared to a loss-based algorithm like TCP Reno?

**Answer:** 
The two algorithms react in almost completely opposite ways because they rely on different signals to detect congestion:

* **TCP Vegas (Delay-Based):** Vegas hits the brakes hard. It tracks the lowest observed round-trip time (`BaseRTT`) to compute expected throughput. When RTT jumps tenfold, Vegas sees a huge gap between expected and actual throughput. Even with zero packet loss, it assumes router queues are filling up and shrinks its congestion window. Because the spike came from a route change rather than queue buildup, Vegas holds onto its outdated `BaseRTT` and unnecessarily throttles upload speed.
* **TCP Reno (Loss-Based):** Reno ignores the RTT spike as a congestion signal. As long as ACKs return without triple duplicate ACKs or timeouts, Reno keeps slowly growing its congestion window. However, upload speed still dips temporarily because incoming ACKs clock out new segments—a 10x longer RTT means ACKs return 10x slower, slowing window growth, and a larger bandwidth-delay product takes longer to fill.

I saw hints of this behavior when testing `qrtunnel` over WAN relays where routes shifted mid-transfer—delay-sensitive logic tends to overreact to path changes, while loss-based TCP rides it out and ramps back up.

---

### 9. Database Isolation Levels: Read Committed vs. Repeatable Read
**Question:** Suppose two users try to buy the last remaining item at the same millisecond under the read committed isolation level. What specific concurrency anomaly occurs here, and how would upgrading to repeatable read alter the outcome?

**Answer:** 
Under **Read Committed**, what happens here is a classic **Lost Update** (or write skew, depending on query structure). Because neither transaction has committed yet, both User A and User B read the database simultaneously and see `stock = 1`. Since Read Committed only prevents reading uncommitted data, both proceed—either overwriting `SET stock = 0` (selling one item twice) or decrementing `SET stock = stock - 1` down to `-1`.

Upgrading to **Repeatable Read** changes the outcome significantly—especially in modern MVCC databases like **PostgreSQL**, which I've worked with extensively across my Supabase GitOps workflows and LLM Orchestrator backend.

In Postgres, Repeatable Read implements Snapshot Isolation. Both users start with a snapshot where `stock = 1`. However, the moment User A updates that row and commits first, User B's transaction is immediately blocked and aborted with a `could not serialize access due to concurrent update` error. Postgres detects that the row was modified after User B's snapshot began and prevents the overwrite. Your backend simply catches the serialization error, retries User B's transaction, and informs them the item is out of stock.

---

### 10. OS Thrashing and Doubling Page Size
**Question:** Suppose a process is thrashing heavily, swapping pages to disk. If the operating system doubles the page size from 4 kilobytes to 8 kilobytes, how will this change affect the overall disk I/O load and page fault rate?

**Answer:** 
Doubling the page size when a process is already thrashing usually ends up making things noticeably worse rather than better:

* **Overall Disk I/O Load:** This spikes sharply. Every page fault now reads or writes 8 KB instead of 4 KB—doubling the bytes transferred per swap operation. Larger pages also increase internal fragmentation; if the program accesses memory non-sequentially (such as traversing a graph or pointer chasing), the OS hauls an entire 8 KB block off disk just to read a small object, wasting disk bandwidth.
* **Page Fault Rate:** While sequential access benefits from pulling in more adjacent data per fault, a thrashing process already has a working set larger than physical RAM. Doubling the page size cuts the number of available physical page frames in half. Without tight spatial locality, fewer, bulkier pages evict each other even faster—keeping the page fault rate just as high or pushing it even higher.

I saw a similar memory-locality tradeoff when working on my Mini Metro AI simulation in Go—when data structures are spread out in memory, pulling bulky chunks burns bandwidth without keeping hot data cached.

---

### 11. Transferring Multi-Gigabyte Files on Memory-Constrained Systems
**Question:** In your file transfer tool, if a user transfers a single 10-gigabyte file on a system with only 4 gigabytes of RAM, what resource bottleneck occurs, and how would you design the data flow to prevent it?

**Answer:** 
If you handle a 10-gigabyte file naively on a 4-gigabyte machine, you'll hit a **RAM exhaustion bottleneck** right away. Reading the entire file into memory before sending—or buffering the full incoming stream before writing to disk—quickly exhausts physical RAM, triggers heavy swap thrashing, and gets the process killed by the OS Out-Of-Memory (OOM) killer.

To prevent that in `qrtunnel`, since it transfers files over a local TCP server and SSH tunnels, the data flow uses **constant-memory chunked streaming**:
* **Fixed-Buffer Chunking:** The sender opens a file stream, reads a small fixed-size slice (around 64 KB to 256 KB), writes it straight to the socket, and reuses the same buffer. The receiver flushes each incoming chunk directly to disk as it arrives.
* **Automatic TCP Backpressure:** If the receiver's disk is slower than the network, its receive buffer fills up, shrinking the TCP window and naturally pausing the sender's read loop—keeping RAM usage flat at just a few megabytes regardless of file size. On Linux, `os.sendfile()` can also copy data directly from disk to socket in kernel space, avoiding user-space copies altogether.

---

### 12. Diagnosing `TIME_WAIT` Socket Exhaustion
**Question:** Your file transfer tool runs out of file descriptors because sockets are stuck in the TIME_WAIT state. How do you determine which side initiated the close?

**Answer:** 
The quickest answer comes straight from the TCP state machine—whichever machine has sockets piling up in `TIME_WAIT` **is** the side that initiated the close. Only the side performing the active close (sending the first `FIN` packet) enters `TIME_WAIT` so it can catch stray, delayed packets still in flight. The passive side goes through `CLOSE_WAIT` and `LAST_ACK` instead.

To verify this on the machine running `qrtunnel`:
1. **Check Socket Endpoints:** Run `ss -tan state time-wait` on the affected host and inspect the local ports. If the local address matches the server's fixed listening port, the server initiated the close; if it's an ephemeral high port, the client closed first.
2. **Packet Capture:** Run `tcpdump` on the transfer port to confirm which IP sends the initial `FIN` flag.

In practice, hitting this bottleneck means opening a separate TCP connection per file or chunk and having the sender close immediately. Fixing it involves either letting the receiver initiate the close after verifying checksums or multiplexing chunks over a single persistent connection.

---

### 13. Diagnosing Memory Pressure vs. Slow Disk I/O in `mmap` Page Faults
**Question:** If an application using memory-mapped files experiences a sudden spike in page faults, how would you determine if the bottleneck is physical memory pressure forcing evictions versus slow disk read throughput?

**Answer:** 
Even though both issues cause major page faults to spike, they leave distinct footprints across kernel memory stats and storage metrics:

* **Physical Memory Pressure (Evictions):** Check `vmstat`, `/proc/vmstat`, or `/proc/pressure/memory`. If RAM is tight, the kernel's page scanner (`pgscand` / `pgsteal`) climbs rapidly as it evicts clean file pages from the page cache to free memory, only for the app to immediately fault them back in. Available RAM sits near zero and page refault rates spike.
* **Slow Disk Read Throughput:** Available page cache remains healthy and page-reclaim activity stays near zero—the app is simply faulting in fresh, uncached regions of the mapped file. Checking `iostat -xz` or `/proc/pressure/io` shows disk utilization near 100%, climbing I/O queue depths, and spiking read latency (`await`) while throughput stalls.

I kept a close eye on this interplay between the OS page cache and disk speed while testing `qrtunnel` with multi-gigabyte files—when the drive couldn't keep up with reads, `iowait` shot up immediately even with plenty of free RAM.

---

### 14. Query Optimizer Behavior on Low-Selectivity vs. High-Selectivity Indexes
**Question:** If you have a non-clustered index on a status column, how does the query optimizer decide whether to use this index when 95% of the rows are pending versus when only 1% are pending?

**Answer:** 
The query optimizer relies on table statistics—specifically histograms and most-common-value (MCV) lists—to estimate filter selectivity and weigh random I/O against sequential disk reads:

* **When 1% of rows are pending:** The filter is highly selective. Performing a non-clustered index scan followed by a small number of random heap/clustered lookups to fetch the full rows is far cheaper than reading the entire table, so the optimizer chooses the index.
* **When 95% of rows are pending:** Using the non-clustered index becomes slower. Because the index only holds the `status` key and a row pointer, matching 95% of rows requires millions of random I/O lookups across the main table—repeatedly reading the same data pages. Instead, the optimizer chooses a **full sequential table scan** to sweep disk blocks linearly in one pass.

I saw this exact Postgres planner behavior when working on task state tables for my LLM Orchestrator and testing schema migrations in my Supabase GitOps setup—when querying active or pending jobs where most rows sit in that state, Postgres drops the index in favor of a sequential scan unless an index-only scan covers the query.

---

### 15. TCP Congestion Window Collapse Under 50% Packet Loss
**Question:** Imagine you have a client communicating with a server over TCP, and the network suddenly experiences 50% packet loss. How does TCP's congestion control window react to this, and how does it affect overall throughput?

**Answer:** 
At a 50% packet loss rate, standard TCP goes into survival mode and throughput collapses:

* **Congestion Window Reaction:** TCP treats packet loss as router congestion. When half the packets vanish, any triple duplicate ACKs repeatedly cut the congestion window (`cwnd`) in half until it shrinks to 1 or 2 segments. With so few packets in flight, subsequent drops can't even generate three duplicate ACKs, forcing TCP to rely on **retransmission timeouts (RTO)**. Each timeout resets `cwnd` to 1 segment, enters slow start, and doubles the retransmission timer via exponential backoff.
* **Throughput Impact:** Overall throughput drops to near zero. Instead of streaming smoothly, the sender transmits a single segment, stalls for seconds waiting on backoff timers, retransmits, and repeats. I saw how harsh packet loss is on TCP throughput when testing `qrtunnel` over weak mobile hotspots—once loss exceeds a few percent, loss-based TCP spends more time waiting on timeouts than moving data.

---

### 16. Designing an In-Memory Per-User Rate Limiter in Go
**Question:** Alright, suppose you need to design an in-memory rate limiter in Go that allows up to 100 requests per second per user. If a user suddenly sends a burst of 150 requests in the exact same millisecond, how does your chosen data structure handle this burst, and what is its memory footprint?

**Answer:** 
For this in Go, I'd use a **Token Bucket** per user stored inside a sharded concurrent map—similar to the rate-control approach I used in my Go LLM Orchestrator when routing concurrent requests across OpenAI, Anthropic, Groq, and Gemini without hitting provider limits. Each user gets a lightweight struct containing their token count, a `lastRefill` timestamp, and a mutex or atomic state.

* **Handling the 150-Request Burst:** Assuming the bucket starts full at 100 tokens with a refill rate of 100/sec, all 150 requests arrive within the same millisecond—so elapsed time is effectively zero and no new tokens refill mid-burst. The first 100 goroutines decrement the bucket down to zero and pass through; the remaining 50 immediately see zero tokens and fail fast with `429 Too Many Requests`. (To smooth spikes rather than allow an instant 100-request burst, you'd lower the max bucket capacity, e.g., to 20.)
* **Memory Footprint:** Unlike a sliding-window log that stores up to 100 timestamps per user, a token bucket uses strictly $O(1)$ space per user. The struct is roughly 32–48 bytes, and including Go map entry overhead, each active user takes around 100–150 bytes. For 100,000 active users, the entire limiter uses roughly 10–15 MB of RAM, paired with a periodic background cleanup ticker to evict idle entries.