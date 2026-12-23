# LUI and discord.js benchmark

**[0.5.0 results and reproduction](Speed05.md)** cover accelerated TLS, message accessors, native JSON delivery, the original workloads and sustained memory. The [matched raw data](measurements/Speed05/Fair.csv) includes the unmodified listener, typed accessors, raw fields and both discord.js cache settings.

The earlier [0.4.0 matched workloads](Fair.md) cover rich callbacks, bounded retention, mixed events, isolated JSON decoding and experimental TLS and compression. The original lightweight baseline follows.

[Burst analysis](Burst.md) · [Windows measurements](measurements/Windows04.md) · [Summary CSV](measurements/Windows04.csv) · [Raw runs](measurements/Windows04.json) · [Reference notes](../References.md)

The benchmark uses the public message event and reply method of each client. A single Windows worker runs one client process at a time. The loopback peer sends identical uncompressed Discord API v10 JSON frames to each process. The comparison includes the actual client, runtime, scheduler and socket handling. It excludes Internet variability, the Discord service, TLS, voice and cross-shard load.

## Historical comparison of 0.4.0 with 0.3.0

Read the [equivalence audit](Equivalence.md) for the differences in message construction, caching, event delivery and timing boundaries.

The [0.4.0 comparison](Burst.md) reruns the previous five primary and two sharding workloads. A separate [varied burst](measurements/Diverse04.md) changes key order, Unicode representation, array lengths and optional data. It has its own results so it cannot affect the original profile order. The release host delivers buffered reads without a worker round trip and offers a native JSON decoder. The Discord library binds it once per shard. Older hosts use the portable decoder.

## Historical comparison of 0.3.0 with 0.1.0

The [four-run medians](measurements/Windows.md) show where each client has an advantage on this worker.

* LUI processed **1.96×** as many short messages, **2.97×** as many embeds and **4.97×** as many nested guild messages per second as the original LUI archive. For the guild payload the median CPU cost dropped from 251.53 to 50.31 µs per event.
* Default discord.js retained a burst throughput lead of **1.77× to 2.43×** over LUI. In the guild burst it used 25.51 µs of CPU per event and 91.42 MiB of working memory. LUI used 16.41 MiB. Disabling the JS message cache brought that case to 19.07 µs per event and 85.22 MiB.
* At 500 guild events/s, both kept up. LUI and default discord.js used approximately 284,000 and 283,000 cycles per event. Their CPU-time medians differed more than their cycle counts. The p95 time to enter the handler was 0.341 ms for LUI and 0.228 ms for discord.js.
* At 20 replies/s, LUI’s p95 time from Gateway send through the successful REST result was **1.157 ms**, down from 16.479 ms. Default discord.js measured **2.304 ms**. This is local scheduling and HTTP overhead. Internet and Discord processing times normally dominate a real bot’s reply time.
* In the [separate sharding test](measurements/Sharding.md), moving LUI’s four guilds from one to four sockets increased median working set by 0.17 MiB. Handler p95 was 0.334 ms on one shard and 0.333 ms on four. These are fixed-rate observations, with no evidence here that sharding increases single-process throughput.

## Clients

* **LUI 0.4.0** uses the Release x64 headless host built from this checkout. **LUI 0.3.0** uses the archived client on the stock `0.1.0-preview.5-rc.2` host. Both use the staged Discord, Json and Context modules, 1 ms polling, no optional caches and no audio adapter.
* **LUI earlier** in the historical run is the original `DiscordBot.zip` declaring client version 0.1.0. SHA-256 `9a04b4f4029eab6515d9812288ab86bd14f9f5e9bd9512187ecb62b96ab97c43`. For any archived client, the runner verifies the hashes and copies its pinned Discord and Json sources into a disposable project.
* **discord.js** uses the actual `Client` from discord.js 14.28.1, Node 22.17.0, and its standard caches. **NoMessages** changes only `MessageManager` capacity to zero. The listener checks the resulting cache size in both cases. Both JS variants build normal discord.js objects. The implementations expose different internal models even when the application work is identical.

Each listener checks the author, payload and sequence. Both use guild and guild-message intents (513). The peer checks the IDENTIFY payload, wire order, all batch receipts, unique reply references, mention suppression and clean shutdown. A drop, unexpected reconnect or failed reply invalidates the run. All synthetic credentials are local test strings. A disposable staged copy is restricted to loopback.

## Reproduce the 0.4.0 comparison on a separate Windows worker

Use Python 3.12 and a release Windows x64 host with its matching runtime. Supply absolute paths. Set `$HostPath` to the accelerated executable, `$StockHostPath` to the stock executable and `$EarlierZip` to `DiscordBot-0.3.0.zip` (SHA-256 `f3930bb30afd3a8bdf6142c73f554cdb518cbc6ae9c8b7de7c594c5985315d2a`). Run without optimizations that turn off Python assertions. The lockfile installs just the comparison dependencies. The Luau client itself has no npm dependency.

```powershell
Set-Location tests/discord/benchmark
npm ci --ignore-scripts --omit=optional --no-fund --no-audit
$NodePath = (Get-Command node.exe).Source
python -B Compare.py --node $NodePath --host $HostPath --checker $CheckerPath `
    --clients Previous LUI Default NoMessages --previous $EarlierZip --previous-host $StockHostPath `
    --runs 4 --idle 2 --output results/Windows04.json --resume
python -B Report.py results/Windows04.json --same-workloads measurements/Windows.json
python -B Decode.py --host $HostPath --checker $CheckerPath --previous $EarlierZip --previous-host $StockHostPath --output results/Decode04.jsonl
```

Without the earlier archive, omit `--previous`, `--previous-host` and `--same-workloads`, and use `--clients LUI Default NoMessages`. For a harness check, use `--quick --runs 1 --idle 0.2 --profiles Small Reply` with a different output name. Quick results are too short for comparative claims. Each successful run atomically updates its JSON. `--resume` checks the machine, tools, source hashes, profile definitions and run order. Use a fresh output for changed inputs. The optional report check compares the original and new workload definitions, wire digests, trial order, machine, language versions, listeners, peer, counters and dependency lock.

## Workloads

| Profile | Warmup | Measured events per process | Application work |
| --- | ---: | ---: | --- |
| Small | 4,096 | 32,768 | Minimal ID, channel, guild, content and author |
| Embed | 4,096 | 32,768 | Small plus 1,800 ASCII characters in a single embed |
| Guild | 4,096 | 32,768 | Member, roles, flags, timestamps, nulls, nested fields, Unicode and escaped newline |
| Paced | 1,000 | 5,000 | Guild payload in groups of four every 8 ms, 500/s |
| Reply | 40 | 240 | `!ping` to `Message:Reply('Pong!')` or `message.reply('Pong!')` at 20/s with deterministic ±6 ms jitter |

Each of four repetitions rotates the client order. The same precalculated wire buffers and send offsets serve all clients in a workload. For the first three workloads the peer waits for a count on a second WebSocket after every eight events. This bounds outstanding data below the host's inbox limit. The measured throughput includes that feedback trip and is sensitive to the group size. It is a sustainable rate under this particular flow control. Paced clients receive data independently of completion. Their near-identical throughput is expected. Compare latency, drops and CPU at those rates instead.

## Automatic sharding

[One and four shards](measurements/Sharding04.md) · [Summary CSV](measurements/Sharding04.csv) · [Raw runs](measurements/Sharding04.json)

```powershell
python -B Compare.py --node $NodePath --host $HostPath --checker $CheckerPath `
    --profiles OneShard FourShards --clients LUI Default NoMessages `
    --runs 4 --idle 2 --output results/Sharding04.json --resume
python -B Report.py results/Sharding04.json --same-workloads measurements/Sharding.json
```

These trials hold the application workload constant. The peer recommends one or four shards via `/gateway/bot` and permits four simultaneous IDENTIFY buckets. Both libraries discover their own count. Each process handles four guilds, four distinct channels, 1,000 warmup messages and 5,000 measured messages. The sender performs four socket writes every 8 ms, one per guild. It uses the same order and the same message bodies in both cases. The raw wire hashes differ because each Gateway sequence is local to its shard. The runner checks a separate digest over every message body.

The client records entry time by message ID and checks ordering within each guild. The peer checks listener timestamps within each shard. It allows cross-shard reordering, verifies all session starts and waits for every socket to close. These runs retain the original three configurations. The 500/s pace is shared across the whole client. This test measures overhead at a fixed workload.

## Reading the counters

* **Latency** uses the worker's high-resolution monotonic counter. The peer timestamps just before sending a frame group. Each handler records entry using LUI's `PerformanceService:GetTime()` or Node's `process.hrtime.bigint()`. This includes local socket transfer, time behind earlier messages in the group, parsing and dispatch. Reply latency ends when the REST result reaches the callback or promise. The HTTP arrival measurement ends at the peer after header parsing. Event times are buffered in memory and printed only after measurement.
* **Throughput** divides the measured event count by the stream interval including feedback, offer pacing and any handler or reply tail. `ListenerPerSecond` separately measures first-to-last handler entry. p50, p95 and p99 use nearest ranks within a run. The table uses the median of each run-level metric. The min–max columns show the four throughput results’ spread. Four trials are descriptive and do not establish statistical significance.
* **CPU** uses `GetProcessTimes` user plus kernel time for all threads of the client process. The percentage divides by the measured wall interval, so 100% corresponds to one busy logical processor. This can exceed 100%. The first and last process samples bracket the stream. A late handler uses a drain sample. The Windows counter often advances in 15.625 ms increments on this worker. Check `QueryProcessCycleTime` alongside short or low-utilization samples. Its values are process cycles, with no conversion into elapsed time.
* **Memory** uses `GetProcessMemoryInfo` at the boundaries and approximately every 20 ms, aligned to message groups. Working set measures resident memory, including shared pages. Private commit measures private allocations whether resident or paged. Both are medians. Peak working set includes startup. The two-second idle sample starts after an initial heartbeat. Startup includes a fixed 100 ms settling delay. The Python peer, checker and npm install are outside client CPU and memory accounting.

## Decoder microbenchmark

`Decode.py` feeds a representative packet with message ID 10000 to the Gateway decoder in isolation. The host runs 109 groups of 16 decodes per shape, discards the first eight groups and reports the median and p95 of the 101 per-group averages. [Current results](measurements/Decode04.jsonl) compare portable and native decoding. The following [historical results](measurements/Decode.jsonl) cover the earlier Luau implementations. One process per version makes these diagnostic timings.

| Shape | JSON bytes | Earlier median µs | LUI 0.3.0 median µs | LUI 0.3.0 p95 µs |
| --- | ---: | ---: | ---: | ---: |
| Small | 177 | 46.77 | 14.25 | 17.31 |
| Embed | 2,007 | 103.78 | 24.37 | 27.57 |
| Guild | 1,030 | 233.71 | 41.95 | 51.09 |

The shared parser validates UTF-8 once. On compact packets it checks for control bytes, scans strings with plain searches and retains the next quote and escape positions. This avoids rescanning long suffixes after each escape. Whitespace and numbers have short paths. Cooperative decoding retains its checkpoint path. On the client side, events snapshot listeners by reference and REST work can start immediately after the calling event's listeners return. The comparisons measure the combined effect. Use the [JSON and client suites](../README.md) to check semantics before profiling another change.

The [burst analysis](Burst.md) separates decoding, dispatch, buffered delivery and the feedback round trip. Future changes to event batching need to preserve handler order, yielding and subscription changes. Rerun the paced cases as well as the bursts.
