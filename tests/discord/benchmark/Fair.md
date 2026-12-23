# Matched Discord workloads

Windows x64 · Ryzen 9 5900X · LUI Discord 0.4.0 with native decoder · discord.js 14.28.1 · Node 22.17.0

**With 800 cached application records, LUI used about one seventh of default discord.js's resident memory.** The median throughput lead narrowed to 5.5% for rich messages and reversed with TLS alone. JS with its own message history disabled beat standard LUI by 1.8% in the plain cache test. The direct LUI listener was 9.5% faster than that JS configuration. Results depend on which fields the listener reads and which transport is used.

## Gateway delivery

Rates are events per second. Paired columns show standard LUI first and default JS second. CPU is microseconds of process time per event. Memory is working set in MiB. Latency is p95 microseconds from group send to callback entry. Each cell is the median of four runs. [All configurations, ranges, CPU utilization, private memory, peak working set and p99](measurements/Fair.csv).

| Workload | LUI | JS default | JS NoMessages | LUI Direct | CPU | Memory | p95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Rich | 45,520 | 42,920 | 45,931 | 53,643 | 20.3 / 27.7 | 15.9 / 111.1 | 179 / 162 |
| Cache | 44,437 | 42,136 | 45,229 | 49,531 | 21.5 / 25.3 | 16.6 / 116.9 | 182 / 166 |
| Mixed | 46,559 | 34,201 | 36,368 | 48,691 | 19.1 / 32.2 | 16.5 / 111.2 | 179 / 202 |
| TLS | 30,018 | 36,545 | 38,465 | 33,432 | 28.4 / 29.6 | 19.1 / 119.8 | 250 / 181 |
| GatewayTLS | 31,148 | 38,271 | 39,992 | 34,656 | 29.3 / 26.0 | 18.9 / 120.2 | 256 / 187 |
| Zlib | 40,263 | 28,701 | 29,851 | 43,240 | 22.9 / 42.2 | 17.0 / 111.8 | 200 / 270 |
| Both | 29,212 | 26,152 | 26,879 | 32,363 | 29.8 / 41.2 | 19.2 / 114.3 | 253 / 286 |
| MixedBoth | 31,001 | 23,214 | 23,942 | 33,107 | 28.8 / 50.5 | 19.3 / 111.7 | 247 / 302 |

Rich uses field-heavy messages. Cache adds matching application history. Mixed uses that history with reactions, commands and presence updates. TLS, GatewayTLS, Zlib and Both repeat Cache on the experimental host. Both combines TLS and compression. MixedBoth changes the event mix too.

### What changes the ranking

* **TLS is the main regression.** Relative to plain Cache, enabling TLS on both sockets reduced LUI throughput by 32.4% and default JS by 13.3%. Keeping the acknowledgment socket plain changed throughput by 3.8% on LUI and 4.7% on JS. LUI still trailed JS by 18.6%. Profile the [TLS read and frame delivery path](../../../runtime/network/websocket/Runtime.inl#L414) next. Separate time waiting for reads, decrypting, parsing frames and resuming the listener. This control cannot isolate OpenSSL from scheduling or peer overhead.
* **Per-message inflation changes the result again.** The experimental LUI adapter reuses a 64 KiB buffer. The JS adapter asks Node for a new output buffer on each synchronous inflate. The relative costs include those choices. Do not use these numbers to select a production compression mode.
* **Latency and throughput can disagree.** In Cache the LUI listener started later at p95 even though its groups finished faster overall. JS NoMessages had the lowest median p95 in that comparison. The mixed result includes the cost of JS maintaining presence state, while LUI forwards the decoded update to a test signal.

## Low-memory optimization trials

The following [separate trials](measurements/FairTune.csv) repeat Cache on the original native host. Channels enables a four-entry channel cache and verifies all four entries at shutdown. IdOnly substitutes `M.ChannelId` for `M.Channel.Id`. Direct also accesses the raw username and first attachment. All variants matched the same checksums, hit counts and eviction counts.

| LUI variant | Events/s | Run range | CPU µs/event | Working MiB | p95 µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| LUI | 42,562 | 41,731–42,930 | 22.41 | 16.46 | 188 |
| Channels | 43,041 | 41,288–43,335 | 22.41 | 16.23 | 187 |
| IdOnly | 43,766 | 41,875–44,697 | 21.46 | 16.20 | 186 |
| Direct | 48,338 | 45,693–49,987 | 19.79 | 16.41 | 171 |

Channels and IdOnly improved the median by 1.1% and 2.8% respectively, with overlapping run ranges. Direct had no overlap with the standard listener. Direct changed throughput by 13.6% and working set by -0.05 MiB. Prefer ChannelId when only an ID is needed. For code that needs a username and a single attachment, a typed scalar accessor could preserve convenience without constructing the entire list. Benchmark that API before adding it. No production library defaults changed.

## Isolated JSON decoding

The [decode results](measurements/FairDecode.csv) show microseconds per packet, using the median of four process means. Each uses 64 distinct JSON strings, 8,192 warmup decodes and 32,768 measured decodes in 128 batches. Each decode materializes the entire document and contributes sequence, event name length and guild ID length to a verified sum. Batch timing excludes I/O and callback scheduling. The CSV percentiles are of batch averages.

| Payload | Native LUI | V8 JSON.parse | LUI time / V8 time |
| --- | ---: | ---: | ---: |
| Small | 1.40 | 1.13 | 1.24× |
| Embed | 2.39 | 2.27 | 1.06× |
| Guild | 4.68 | 3.60 | 1.30× |
| Rich | 5.31 | 4.00 | 1.33× |
| Mixed | 4.70 | 3.44 | 1.37× |

The Luau reader validates UTF-8, rejects duplicate keys, enforces structural limits and preserves table kinds. V8 starts with a JS string. Both parse the same valid JSON text. Node's byte-to-string conversion is outside this microbenchmark. The ratio cannot be subtracted from full delivery time. A useful next experiment is to measure table growth for wide objects in [Reader::Object](../../../runtime/network/websocket/Json.cpp#L207) while retaining duplicate detection and memory bounds.

## How to reproduce the comparison

Run on an isolated Windows x64 build worker with Python 3.12, Node 22.17.0, the [locked dependencies](package-lock.json), a Release headless host with the native decoder and its matching runtime. Follow the [base benchmark setup](README.md). Work in this directory and set the executable paths and an existing output directory. Use the original native host for the plain, tuning and parser trials. For the other trials, first run [FairHost.py](FairHost.py) with the LUI source directory and a new destination. Build LuiHeadlessHost from that disposable tree with the same Release flags. This variant looks for Git for Windows under Program Files. It loads a temporary certificate for the loopback server only in the benchmark process and uses Git's zlib1.dll. Keep this test host separate from any distributed binaries.

```powershell
python -B Fair.py --host $Native --checker $Checker --node $Node --profiles Rich Cache Mixed --output "$Out/FairPlain.json"
python -B Fair.py --host $Experimental --checker $Checker --node $Node --profiles TLS Zlib Both MixedBoth --output "$Out/FairWire.json"
python -B Fair.py --host $Experimental --checker $Checker --node $Node --profiles GatewayTLS --output "$Out/FairControl.json"
python -B Fair.py --host $Native --checker $Checker --node $Node --profiles Cache --clients LUI Channels IdOnly Direct --output "$Out/FairTune.json"
python -B FairDecode.py --host $Native --node $Node --output "$Out/FairDecode.json"
python -B FairReport.py $Out
```

[Peer and workload generator](Fair.py) · [Luau listener](Fair.luau) · [JS listener](Fair.cjs) · [Parser harness](FairDecode.py) · [Reduction and verification](FairReport.py)

## Equivalence and limits

* One client process at a time. Four runs per configuration with rotating launch order. Each process receives 4,096 warmup and 32,768 measured events. The peer prebuilds eight frames per group and waits for a receipt from the eighth callback over a second WebSocket. Both sockets use TLS in the secure runs except GatewayTLS, where only the receipt socket stays plain. Timings exclude connection setup, fixture generation and exporting timestamps. The peer compares every receipt to an independent rolling checksum over the requested fields. Counts, final cache state and clean shutdown are checked. The raw SHA-256 field covers ordered JSON bodies including warmup. WireBytes counts framed application bytes before TLS.
* Rich uses four guilds, one channel per guild and a rotating pool of authors. Both handlers consume author ID and username, channel and guild IDs, member nickname and role, a snowflake timestamp, flags, content, embed description and field, attachment size and filename. Strings used for length checks are ASCII. discord.js resolves member roles via its guild cache. LUI reads member and embed data from the underlying packet and derives time from the snowflake. The standard LUI path accesses author, attachment and channel wrappers. Direct uses the same listener with raw author and attachment fields and ChannelId. It still receives a Message. Neither path skips JSON parsing.
* Cache adds four bounded FIFO histories, each retaining 200 nine-field records, with one hit on the previous record per noninitial insertion and a verified miss on every evicted ID. All four sizes must match. Across warmup and measurement, each client verified 36,860 hits and 36,064 evictions and misses. Mixed verified 23,036 hits and 22,240 evictions and misses. Rich disables the application history. Default JS retains 200 additional messages per channel, verified in all four channels. NoMessages retains zero, while other managers still operate. Both JS runs enable message and reaction partials to support the uncached reaction case. LUI's built-in caches are off unless specified. Equal application results do not imply equal internal object graphs.
* Mixed sends five messages, a reaction, a slash command and a presence update per group. The staged LUI project adds a presence signal using its ordinary dispatch mechanism because the released API lacks that event. discord.js maintains more presence state. These are synthetic packets with small IDs and repeated shapes. They do not represent an observed Discord traffic distribution.
* TLS uses a temporary EC certificate with IP SAN and verification enabled. The compressed runs use independent level-6 zlib packets on binary frames. The test runtime inflates into a bounded thread-local buffer before decoding. The staged Gateway accepts binary frames. JS uses inflateSync before its ordinary text path. Both have a 64 KiB limit. Buffer allocation and binding overhead differ. These measurements describe adapters, not native discord.js zlib-stream or stock LUI compression support. Only measured and warmup data frames are compressed. Loopback omits WAN delay, real session churn and Discord rate limits.
* Throughput measures complete groups including feedback. Handler latency starts before the peer sends a group and ends at listener entry, before the current handler's field reads. CPU includes all client threads. Working set is the median sampled resident size of the client process. Peak is the process high water mark through the measured window. The peer is excluded. Four-run medians are descriptive. Check the min/max columns for overlap before interpreting small differences.

[Plain trials](measurements/FairPlain.json) · [Transport trials](measurements/FairWire.json) · [Receipt control](measurements/FairControl.json) · [Optimization trials](measurements/FairTune.json) · [Parser trials](measurements/FairDecode.json)
