# Interview Q&A Compilation

This document contains all unique technical interview questions and answers from the session, excluding introductory questions.

---

## 1. Go Payment Service & Micro-Batching

### Q: For your backend project, imagine a Go service handling 2,000 payment writes per second to a SQL database. You have a hard latency limit of 50 milliseconds, but your database pool is capped at 10 connections. How would you design this to meet all three constraints?

First, looking at the math—with 10 connections handling 2,000 writes a second, each connection has to push 200 writes per second. That means if I did one database round-trip per payment, every write would need to finish in under 5 milliseconds just to avoid queuing up, which usually isn't realistic once you factor in network overhead and disk fsyncs.

So the core idea I’d use is **micro-batching** in Go. Instead of having HTTP handlers grab a connection directly, they’d push the payment payload—along with a small reply channel—into a bounded in-memory queue. Then I’d run a small worker pool matched to those 10 connections—similar to the worker-pool pattern I used for persistence in my LLM Orchestrator—where each worker grabs a batch either when it hits a size limit (say, 50 to 100 writes) or when a short flush timer fires, around 5 to 10 milliseconds. That turns 2,000 separate transactions into roughly 20 to 40 bulk inserts a second, using a single multi-row `INSERT` or `COPY` per transaction.

Since these are **payments**, I wouldn't return a 200 OK until the batch actually commits and signals back on the caller's reply channel—that keeps the data durable and still easily fits inside the 50-millisecond budget (around 10 ms waiting to batch, plus 10–15 ms to commit). I'd also enforce idempotency keys in the table so retries are safe, use a bounded queue to shed load with backpressure if the DB stalls, and handle partial constraint errors cleanly so one bad row doesn't poison an entire batch.

---

### Q: If your latency limit is tightened from 50 milliseconds to 15 milliseconds, how must you adjust your batching window and queue design?

With a 15-millisecond ceiling, you lose almost all your slack—if the database commit and network round-trip take roughly 5 to 10 milliseconds, you only have a few milliseconds left for batching and queuing.

First, I’d shrink the **batching window** from 5–10 milliseconds down to around **1 to 3 milliseconds** max. At 2,000 writes a second, that means batches are much smaller—typically a handful of rows instead of 50 to 100—so I’d also switch from letting all 10 workers run their own timers to having a single lightweight collector pack incoming writes together and hand the batch straight to the next free connection. That avoids splitting traffic across 10 mostly empty batches.

For the **queue design**, I’d make it much tighter and stricter about shedding load:
* Keep the bounded queue small so requests can't sit waiting longer than a few milliseconds—if it fills up, fail fast with backpressure instead of letting requests queue past the 15 ms deadline.
* Pass a deadline with each request so workers can immediately skip anything that's already too close to timing out to survive a database commit.
* Reuse pre-allocated batch buffers and keep allocations minimal so a stray garbage collection pause doesn't blow the latency budget.

Practically, at 15 ms I’d also check whether the database commit itself can be tuned—like using `COPY` or prepared statements and keeping the app in the same availability zone as the DB—because otherwise the storage layer alone eats most of the budget.

---

### Q: Suppose your incoming traffic suddenly spikes 10x to 20,000 writes per second. With your 15 millisecond limit and 10 connections, what breaks first, and how does your design handle this?

The first thing that breaks is **queue wait time and your bounded queue**—closely followed by **database commit latency** pushing past 15 milliseconds.

At 20,000 writes per second, a 1 to 3 millisecond batch jumps from a handful of rows to roughly 20 to 60 rows, and each of your 10 connections suddenly has to push 2,000 rows a second. Typically, the database hits contention pretty quickly—WAL flushes, index updates, and transaction overhead stretch commit times out. The moment commits take longer, all 10 connections stay pinned, the collector can't hand off batches fast enough, and the queue backs up in a matter of milliseconds.

With the design we talked about, it doesn't crash or drag down every in-flight payment:
* **Fail fast with backpressure:** Because the queue is strictly bounded, excess requests get rejected immediately with a `429` or `503` instead of piling up in memory and killing latency for everything already in the pipeline.
* **Cap the max batch size:** Even during a spike, I'd cap how many rows go into one transaction so a single oversized batch doesn't lock up a connection past the 15-millisecond budget.
* **Drop expired requests:** Workers check the request deadline before pulling a batch into a transaction, so we don't waste database capacity committing writes that have already timed out on the client side.

That keeps the service alive and protects the p99 latency of accepted writes. If 20,000 writes per second becomes sustained rather than a brief spike, though, you'd have to shard the database across multiple nodes or decouple ingestion with a fast durable log if the business can tolerate async confirmation.

---

## 2. LLM Workflow & Vector Database Scaling

### Q: For an LLM workflow you built, scale it 10x to 10,000 documents. With a hard limit of 4 gigabytes of memory, how do you balance vector database write latency against memory usage?

Under a 4 GB limit for 10,000 documents, I’d treat it as a streaming pipeline instead of loading everything into RAM. I’d use a bounded worker pool—similar to how my LLM Orchestrator checkpoints runs in PostgreSQL—to chunk, embed, write small batches, and immediately drop the references so memory stays flat. To balance latency and memory, I’d append vectors to disk-backed segments first, handle heavy index building like HNSW in background compaction, and use `int8` quantization to cut memory usage by roughly 4x.

---

## 3. Database Transactions & Deadlock Prevention

### Q: Imagine a database under 5,000 concurrent read-write transactions per second with strict consistency. With an 8 gigabyte RAM limit on the database, how do you prevent deadlocks while keeping latency under 100 milliseconds?

To prevent deadlocks while staying under 100 milliseconds and 8 GB of RAM, I’d start by enforcing a **strict lock ordering**—for example, always updating or locking rows in ascending primary key order so circular wait cycles can’t form in the first place. 

On top of that, I’d keep transactions as short as possible, doing any validation or computation before opening the transaction, and set a tight `lock_timeout` so a blocked transaction fails fast and retries with a tiny jitter instead of stalling past 100 ms. Finally, to respect the 8 GB memory cap, I’d make sure queries hit tight indexes—avoiding full table scans that both thrash the buffer pool and lock way more rows than needed—and put a strict cap on connection pooling so per-connection memory doesn't spike under load.

---

### Q: If those 5,000 concurrent read-write transactions per second suddenly spike to 15,000, which of your limits is reached first, and what is the exact mechanism of that failure?

Typically, the **connection pool cap** hits first, with the **100-millisecond latency limit** failing right behind it.

Because I capped the pool to protect the 8 GB RAM limit, the database doesn't immediately run out of memory. Instead, at 3x the load, row-lock contention and WAL fsyncs stretch transaction times out, pinning every connection in the pool. New requests pile up waiting for a free connection, burning through their 100 ms budget before they even execute. Once `lock_timeout` and pool-acquire timeouts start firing, naive client retries trigger a **retry storm**, which keeps the pool saturated and collapses throughput into cascading timeouts.

---

## 4. Go Log Processing Pipeline

### Q: Consider a Go service processing 10 GB log files with a hard limit of 500 megabytes of RAM. You must handle 10,000 lines per second with under 50 milliseconds of latency. How do you design your concurrency and memory management to balance throughput?

So, uh... for a 10 GB log file on 500 MB of RAM, the main thing is you just... you can't load the file into memory at all, right? I'd treat it as a pure streaming pipeline, so the 10 GB size doesn't even really matter—only whatever's in flight.

For concurrency, I'd probably have, like, one reader goroutine scanning the file in fixed chunks and pushing batches of lines—not single lines, just to avoid channel overhead—into a bounded channel. Then a fixed worker pool matching the CPU count pulls from it and processes things in parallel. And... yeah, because it's bounded, if the workers slow down, backpressure just naturally pauses the reader before memory climbs.

On the memory side, honestly, 10,000 lines a second is pretty comfortable for Go... so the real threat to that 50 ms limit is GC pauses from allocating a bunch of tiny slices or strings. I'd reuse byte buffers with `sync.Pool`, parse straight off `[]byte` slices instead of converting everything to strings, and maybe set `GOMEMLIMIT` to like... 420 or 450 MB, just as a safety net so the GC kicks in proactively.

It's actually pretty similar to what I did in `qrtunnel`—just streaming instead of buffering kept RAM flat around 2 MB even on 10 GB folders. So yeah, that keeps both memory and latency pretty predictable.

---

## 5. Go In-Memory Cache Locking

### Q: Imagine scaling a Go in-memory cache to 10,000 requests per second, limited to 512 megabytes of RAM. How do you design the locking to prevent contention without exceeding this memory limit?

So, uh... if you just slap a single `sync.RWMutex` around one big Go map, even at 10,000 requests a second, any decent mix of writes is going to start causing lock contention—and one huge map isn't great for GC either.

So the first thing I'd do is **shard the cache**. Like, split it into maybe 64 or 256 independent shards—a power of two so hashing a key to a shard is just a cheap bitmask. Each shard gets its own small map and its own `sync.RWMutex`. That way, requests hitting different shards don't block each other at all, and, you know, the actual memory overhead of 256 extra mutexes and map headers is basically negligible—just a few kilobytes.

To actually stay under the **512 MB limit**, I'd give each shard its own byte or entry cap with a simple **eviction policy** like LRU—so eviction only locks that one shard instead of freezing the whole cache. And, uh, on the Go side, I'd probably try to minimize pointers in the values and maybe set `GOMEMLIMIT` a bit under 512 MB, like around 450 MB, just as a safety net so the GC keeps up before we hit the ceiling. That keeps lock contention basically nonexistent while keeping memory pretty predictable.

---

### Q: If 90% of those 10,000 requests hit keys that map to just one of your 256 shards, how does your design change to handle the resulting lock contention?

1. **First, check the hash distribution.**  
   I’d check whether it’s just a bad hash clustering unrelated keys onto one shard. If it is, swapping in a better hash function usually spreads the load right back out.

2. **Second, remove write locks from read operations.**  
   Assuming it’s genuine hot keys... the sneaky killer is usually strict LRU, because moving a node in a linked list turns every read into a *write* lock. So I’d switch to an approximate LRU or Clock policy, or just batch access-time updates asynchronously, so reads only take a shared `RLock`.

3. **Third, add a lock-free fast path for the hottest keys.**  
   If that single shard is still contending on reads, I’d pull the top few hot keys into a tiny immutable map behind an `atomic.Pointer`. Reads hit that with zero locking, and updates just copy that small map and swap the pointer—which barely touches the 512 MB budget.

4. **Fourth, coalesce duplicate writes or misses.**  
   And if the spike is actually concurrent *writes* or cache misses to the same key, I’d wrap that lookup in `singleflight` so only one goroutine does the heavy work while the others just wait for the result.

That way, you’re peeling back the contention one layer at a time without blowing up memory or complexity.

---

## 6. High-Throughput Backend Writes & Durability

### Q: Let's look at your work with Athens or your backend projects. If you had to scale its write throughput 10 times under a strict 5-millisecond latency limit, what breaks first?

So, uh... between the two, Athens is mostly a read-heavy module proxy where my PR was mainly wiring up Redis Sentinel config. On my **LLM Orchestrator**—which is actually doing the heavy write lifting to PostgreSQL—at 10x write throughput under a strict **5-millisecond** ceiling, the first thing that breaks is almost definitely **database commit latency and connection pool contention**.

You know, 5 milliseconds is... it's *really* tight once you're talking to a SQL database over a network. Even before the CPU maxes out, synchronous **WAL fsyncs** and lock contention on the run-history tables are going to stretch individual commits past that 5 ms mark. As soon as writes start hanging even a couple of milliseconds longer, all the connections in the pool stay pinned, and new requests just pile up waiting for a free connection—blowing past the latency limit before the query even runs.

To keep it alive under that constraint, I'd probably have to take synchronous Postgres writes off the hot path completely—like, buffer state updates in memory or push them to an append-only log or Redis first, and then batch-flush them into Postgres asynchronously. Because yeah, trying to force 10x synchronous relational commits through a 5 ms window usually just falls over on disk I/O and pooling first.

---

### Q: If we add a constraint of zero data loss on crash, preventing purely asynchronous in-memory buffering, how does your design change to keep latency under 5 milliseconds?

So, uh... if we can't lose *any* data on a crash, pure in-memory buffering is obviously out. To still stay under 5 milliseconds, I'd swap the in-memory buffer for a **durable append-only write-ahead log (WAL)** on fast local NVMe storage—with **group commit**.

Instead of doing an `fsync` for every single write, you pack incoming writes over like... half a millisecond to a millisecond into one sequential append and do a single `fsync`. Sequential writes on modern NVMe are typically well under a millisecond, so you can return OK right after that flush, and then have a background worker replay the WAL into Postgres asynchronously—idempotently, so crashes during replay are fine too.

And, uh, if we also need to survive the whole host dying—not just the process—I'd synchronously replicate that log entry to one or two replicas in the **same availability zone** before acknowledging. Intra-AZ network hops are usually under a millisecond, so a quorum append plus local WAL flush can still fit inside that 5-millisecond budget. You're basically trading off a single heavy Postgres commit on the hot path for a tiny, sequential, replicated log append.

---

### Q: If the network starts dropping 10% of packets, how does your write latency behave? And how do you prevent the connection pool from exhausting?

So, uh... if the network starts dropping 10% of packets, your **tail latency basically explodes** right away.

Over TCP, 10% loss is... it's actually brutal. A single dropped packet triggers retransmissions, shrinks the congestion window, and causes head-of-line blocking for anything queued behind it on that same connection. So instead of those nice sub-millisecond intra-AZ hops, your p95 and p99 latencies are probably going to jump straight past 5 milliseconds into tens—or even hundreds—of milliseconds waiting on TCP timeouts and retransmits.

To stop that from exhausting your **connection pool**, I’d mainly focus on failing fast instead of letting connections sit pinned:
* **Tight context deadlines:** Put an aggressive timeout on every write—just slightly above your latency budget—so a stalling call gets canceled and frees up the connection right away instead of hanging on a dead ACK.
* **Circuit breakers and load shedding:** If error rates or timeouts spike, trip a circuit breaker and immediately return a `503` or backpressure upstream, so new requests don't pile up fighting for a shrinking pool.
* **Keep retries bounded:** Don't blindly retry on the same degraded connection—that just causes a retry storm and locks the pool up faster. Use a small retry budget with jitter, or better yet, push retries back to the client.
* **Quorum flexibility:** And, you know, if we're replicating across nodes, once a healthy majority ACKs the write, don't let one slow, lossy replica hold the connection open waiting for its response.

---

## 7. PostgreSQL & OS Memory Monitoring

### Q: If you have a Postgres database handling 50,000 read queries per second and your buffer pool is capped at 8 gigabytes, what metrics do you monitor to predict when the system will run out of memory?

So, uh... the main thing to remember with Postgres is that your 8 GB `shared_buffers` cap is usually *not* what's going to sneak up and OOM the box, because that gets allocated up front. What actually catches you off guard—especially at 50,000 reads a second—is **per-backend private memory** multiplying across connections.

On the **Postgres side**, I'd monitor:
* **Active connections and parallel workers**—because `work_mem` isn't per connection or even per query, it's per sort or hash operator, multiplied by any parallel workers and `hash_mem_multiplier`. Even a few heavy queries spiking at once can blow past your memory budget fast.
* **Temp file writes** in `pg_stat_statements` (`temp_blks_written`)—that tells you when sorts and hashes are hitting `work_mem` and spilling to disk instead of eating more RAM.
* **Autovacuum workers**, since multiple workers kicking in at the same time each grab `autovacuum_work_mem`—or inherit `maintenance_work_mem` if it's unset.

On the **OS side**, I'd keep an eye on:
* **Available RAM and swap activity**—if free/available memory is trending down and the box starts swapping or constantly churning the OS page cache, you're usually right on the edge of trouble.
* **Container memory limits** if it's running in Docker or Kubernetes, like watching current usage against cgroup `memory.max`, because hitting that hard limit triggers an immediate kill rather than returning a nice out-of-memory error.
* **Individual backend RSS** (rather than just naively summing every process, which can double-count shared memory without huge pages), so you can spot specific runaway backends eating way more RAM than the rest.

---

## 8. Database Streaming Tool & Bounded Queues

### Q: Let us scale your database streaming tool to process 10 million records. You must run this on a single container limited to 1 gigabyte of RAM while keeping processing latency under 50 milliseconds. How do you design your queue to prevent memory overflow without dropping records?

So, uh... with 10 million records on a 1 GB container, the core rule is you just can't buffer by total count—you have to keep a **strictly bounded queue** and push the pressure somewhere else instead of dropping data.

First, I'd cap the in-memory queue by **bytes, not just record count**—say, like 50 to 100 MB—so even if a few records are unexpectedly huge, memory stays flat. From there, the cleanest way to avoid dropping anything is **blocking backpressure**. When the queue fills up, the reader simply pauses pulling from the source cursor—or blocks on a bounded channel—until workers drain a batch. That's kind of the same flat-memory streaming mindset I used in `qrtunnel`, where keeping only a small window in flight stops the size of the workload from blowing up RAM.

If the upstream producer *can't* pause, then instead of keeping it in RAM, I'd spill overflow batches sequentially to a **local disk-backed append-only log** and read them back in order once workers catch up. Either way, I'd only commit or advance the **checkpoint offset** after a record is actually processed, so if the container restarts, nothing gets lost. And to keep latency under 50 ms without tripping the container's 1 GB limit, I'd reuse buffers and set a soft memory cap a bit below the ceiling—like around 800 to 850 MB—so garbage collection stays proactive instead of stalling or getting OOM-killed.

---

### Q: If we drop the latency limit from 50 milliseconds to 5 milliseconds and local disk writes are too slow, how does your queue design change?

So, uh... if you drop the limit all the way down to **5 milliseconds** and local disk is out of the picture, spilling overflow batches to disk obviously won't work anymore—it just blows straight past the latency budget.

So the queue has to stay **purely in memory**, and instead of buffering huge bursts, I'd switch to a much smaller, lock-free **ring buffer**—fixed capacity, pre-allocated slots, zero allocations on the hot path—so we don't take mutex contention or GC pauses that could eat up those 5 milliseconds.

And because we still **can't drop records** and we're capped at 1 GB of RAM, the only real lever left is pushing **backpressure straight upstream**. The moment that ring buffer hits a high-water mark, I'd immediately signal the producer or pause reading from the source cursor—rather than letting records pile up in memory. Basically, you stop accepting new work until the workers clear space, keeping both the 1 GB cap and the 5 ms latency intact without losing anything.

If the upstream producer *literally* can't pause or slow down, then honestly, a single 1 GB container with no disk just hits a hard wall—you'd have to shift the overflow to an external in-memory store or scale out horizontally with partitioned consumers.

---

### Q: What happens to your 5-millisecond queue design if the network between your container and the upstream producer suddenly starts dropping 30% of packets?

So, uh... at **30% packet loss**, TCP basically falls off a cliff.

Inside my container, the lock-free ring buffer actually stays pretty calm and well under 1 GB of RAM—it mostly just **starves**, because packets aren't making it through. But end-to-end? That 5-millisecond budget is completely gone. With 30% loss, TCP is constantly triggering retransmissions, collapsing its congestion window, and hitting head-of-line blocking—so delivery latency typically spikes straight into the **hundreds of milliseconds, or even seconds**.

The sneakier failure is with my **backpressure signals**. Because the network is dropping packets in both directions, the signal telling the producer to pause can get delayed or lost too. So the producer might keep trying to push data, time out, and retry blindly—which just causes a **retry storm** and duplicate records once packets finally get through.

To keep the container from blowing up when that happens, I'd mainly:
* **Deduplicate with sequence numbers or idempotency keys** so retried batches don't get processed twice.
* **Trip a circuit breaker** with tight timeouts instead of letting connections hang open forever.
* **Keep the producer responsible for buffering or failing over**, because no queue design inside a single container can force a 5 ms latency through 30% packet loss.

---

## 9. Backend Wallet Database & Hot-Wallet Sharding

### Q: Your backend wallet database runs on an 8-core CPU. You must process 10,000 transactions per second with under 10 milliseconds of latency, keeping deadlocks at zero. How do you design the locking mechanism to meet these limits?

So, uh... to hit zero deadlocks on a wallet transfer—where you're usually touching two accounts at once—the cleanest, most reliable trick is **strict canonical lock ordering**. Like, you just always lock the rows in ascending `wallet_id` order. If transaction A wants to go from wallet 5 to wallet 2, and transaction B goes from 2 to 5, both of them grab wallet 2 first and then 5. That breaks the circular wait condition, so deadlocks basically can't form in the first place.

To actually keep latency **under 10 milliseconds** at **10,000 TPS** on 8 cores, I'd keep the locks as fine-grained and short-lived as possible:
* **Row-level locks only**—using `SELECT ... FOR UPDATE` inside the transaction, and doing all validation or idempotency checks *before* taking the lock, so we're only holding it for the balance update itself.
* **Tight connection pooling and timeouts**—sizing the pool to match what an 8-core box can comfortably execute without thrashing CPU, and setting a short `lock_timeout` so a blocked request fails fast and retries instead of stalling past 10 ms.
* **Watch out for hot wallets**—because even with zero deadlocks, if a ton of transactions hit one merchant or platform fee account, lock contention will blow up latency. For those, I'd typically **shard the hot wallet** into a handful of sub-balances (say, 8 or 16 rows) so updates spread across cores, and aggregate them when reading the total balance.

---

### Q: If we reduce the CPU from 8 cores to 2 cores, how would you adjust your sharding of hot wallets to maintain the 10-millisecond latency limit?

So, uh... going from 8 cores down to 2 cores actually changes the math quite a bit. Having 8 or 16 shards for a hot wallet doesn't really help you anymore—you only have 2 cores to actually execute work in parallel, so extra shards mostly just add overhead. More rows to touch, more work when you sum them up for a balance read, and extra context switching if too many transactions run at once.

So I'd probably dial the hot-wallet **shard count down to around 2 to 4 shards**—just enough to avoid two cores blocking each other on the exact same row, without over-fragmenting it. Alongside that, I'd shrink the **connection pool** way down too, so the OS scheduler isn't thrashing 2 cores with dozens of competing threads trying to stay under 10 milliseconds.

And honestly, if you're still pushing that full 10,000 TPS on 2 cores, sharding alone probably won't save the 10-millisecond budget—you'd likely run into raw CPU saturation pretty fast. At that point, I'd either move balance reads off to a read replica or short-lived cache so they aren't fighting writes for those 2 cores, or start micro-batching non-critical updates (like platform fee credits) asynchronously.

---

### Q: If the transaction volume suddenly spikes 10 times to 100,000 transactions per second on this two-core system, what is the very first resource or mechanism that breaks, and how does your design handle it?

So, uh... jumping to 100,000 transactions a second on just **2 cores**, the very first thing that hits a wall is **raw CPU saturation**—and right alongside it, **connection pool exhaustion** as requests pile up waiting for a thread. You just... physically can't run 100,000 transactional row-locked updates a second through 2 CPU cores under 10 milliseconds.

With the design we have, it won't crash or deadlock—canonical lock ordering still holds up even under heavy load—so it mostly just shifts into protecting the database:
* **Bounded pool & fail-fast timeouts:** Because I kept the connection pool tight for 2 cores, excess requests don't get to flood the DB and cause crazy OS context switching. Once the pool is full or `lock_timeout` trips, requests fail fast instead of hanging around.
* **Immediate load shedding:** At the API layer, I'd shed the extra traffic with a `429` or `503` and push backpressure upstream, so the smaller slice of transactions that *do* get accepted can still finish cleanly near that 10-millisecond budget.

Honestly, if 100,000 TPS is just a brief burst, load shedding keeps the box alive and the balances consistent. If it's sustained, though, there's no tuning trick that saves a 2-core SQL node—you'd have to shard the wallet database horizontally across multiple machines.

---

## 10. Research Assistant Application Fit (Abu Dhabi University)

### Q: Is there anything in my resume supporting this Part-time Research Assistant posting (energy & sustainability, Python, GIS, publishing)?

Honestly, on paper your resume matches a couple of the technical skills well, but it misses the main eligibility gates—especially the degree requirement.

**What your resume does support:**
* **Python:** Strong match. It's listed as one of your core languages, backed by `qrtunnel` (shipped on PyPI with 120+ pytest tests) and `Mini Metro AI` (PyTorch/RL). That also easily gives you a strong **code sample**.
* **Careful, well-documented data work:** Good match. Your GIEOM internship covers ingesting, validating, and converting workflow data across JSON, XML, XLSX, and CSV. Your `Supabase GitOps` project (SHA-256 manifests, automated restore drills, migration linting) and open-source PRs to `doltgresql`, `athens`, and `openml-python` (including tests and docs) show solid engineering discipline and written communication.

**What’s missing from your resume:**
* **Degree requirement (likely a hard blocker):** They ask for a completed bachelor's degree plus current or completed master's study. Your resume lists B.Tech expected **July 2028**.
* **GIS (QGIS or ArcGIS):** No mention of GIS tools, spatial mapping, or geospatial data work.
* **Academic publishing:** No papers or publications listed on the resume.
* **Energy/sustainability & location:** No domain projects in energy/sustainability, and the role is hybrid, preferably based in Abu Dhabi (you're listed in Coimbatore).

Since the posting explicitly says only complete applications that meet the eligibility requirements will be considered, the degree and GIS/publishing gaps mean you'd probably get filtered out automatically—though if you have any unpublished research paper drafts or GIS coursework not on this CV, those would be the main things worth mentioning.