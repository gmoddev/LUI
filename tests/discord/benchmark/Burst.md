# Discord 0.4.0 burst throughput

**LUI overtook both discord.js configurations on all three original bursts.** On the same Windows worker the median gain was 28–50% over stock discord.js and 20–43% over discord.js with message caching disabled. Upgrading from LUI 0.3.0 improved throughput by 2.66–3.16×. These gains require the new headless host and matching runtime. Check `Bot:GetStats().GatewayDecoder` after `Ready`. It should say `Native`.

[Primary results](measurements/Windows04.md) · [Sharding](measurements/Sharding04.md) · [Varied messages](measurements/Diverse04.md) · [Method](README.md) · [Earlier results](measurements/Windows.md)

## Same messages, end to end

**[Equivalence audit](Equivalence.md)** · The comparison measures delivery to a lightweight listener. Both clients parse the complete payload. LUI defers several resource wrappers that discord.js constructs eagerly. The cache-disabled JS variant still maintains other caches. These rates apply to the tested listener and transport.

Each entry is the median of four fresh client processes. The listener validates every message. An acknowledgment after every eight callbacks bounds the backlog. Each trial sends 4,096 warmup messages followed by 32,768 measured messages. Throughput is in events per second and includes the acknowledgment and peer turnaround.

| Burst | LUI 0.3.0 | LUI 0.4.0 | discord.js | JS with no message cache | LUI lead vs JS | LUI lead vs JS without message cache |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Short | 34,740 | **92,858** | 61,798 | 65,021 | 50.3% | 42.8% |
| Embed | 25,123 | **66,877** | 51,122 | 53,925 | 30.8% | 24.0% |
| Guild | 18,950 | **59,941** | 46,926 | 49,809 | 27.7% | 20.3% |

The smallest short-message run was 74,952/s. Even that exceeded the fastest JS run for the same profile, 65,426/s. The other two profiles also had non-overlapping run ranges. Four runs show the observed spread on this machine. Different hardware, payloads and batching can change the ranking.

| Burst | CPU µs/event, LUI / JS | Working MiB, LUI / JS | Peak MiB, LUI / JS | Handler p95 ms, LUI / JS |
| --- | ---: | ---: | ---: | ---: |
| Short | 11.21 / 16.93 | 16.85 / 92.31 | 16.87 / 104.37 | 0.080 / 0.109 |
| Embed | 14.07 / 22.41 | 16.81 / 96.32 | 17.38 / 117.72 | 0.121 / 0.142 |
| Guild | 16.21 / 25.75 | 16.73 / 98.35 | 17.07 / 132.45 | 0.138 / 0.152 |

These pairs use default discord.js. LUI's median working set grew by 0.46–0.70 MiB over 0.3.0 and remained 82–83% below JS. Private commit was 7.88–8.06 MiB for LUI. It used 34–37% less CPU time per delivered event than JS. CPU utilization in these bursts was about 94–102% of one logical core for LUI and 104–121% for JS, summed over each client's threads. The [summary CSV](measurements/Windows04.csv) includes private commit, cycles, process peaks, p99 and the cache-disabled results.

## What was holding it back

1. **Decoding a complete event.** The portable parser scanned strings and built the full nested object graph in Luau. The [native reader](../../../runtime/network/websocket/Json.cpp) writes directly to Luau tables. On x64 it scans 16 bytes at a time for quotes, escapes and controls. Unescaped strings go straight from frame bytes to the VM. Escaped strings use a VM-managed decode buffer. Each call produces fresh containers. The parser still checks UTF-8, number syntax, duplicate keys, byte count, nesting depth and node count, and preserves JSON null and array/object identity.
2. **Receiving an already buffered frame.** The [WebSocket runtime](../../../runtime/network/websocket/Runtime.inl) previously posted each receive to the I/O worker even when the next complete frame was waiting. The owner now queues the ordinary asynchronous completion directly from the FIFO. Empty reads still go through the worker. The frame remains charged to the queue until delivered and stays at the head if completion allocation fails.
3. **Waiting for the next group.** The benchmark requires a listener acknowledgment after each group. Once parsing and buffered reads are faster, the time between groups is a substantial share of the total. This includes deferred listeners, the second socket and peer scheduling. Changing the group size would change the benchmark. The primary rankings use the original group size of eight.

The [before](measurements/Profile03.json) and [after](measurements/Profile04.json) probes instrument disposable Gateway modules. These are medians of three run averages in microseconds. Decode and dispatch are per event. The inside gap is the time from one dispatch to the next received frame within a group. The boundary gap is measured once between consecutive groups.

| Burst | Decode µs | Dispatch µs | Within group µs | Between groups µs |
| --- | ---: | ---: | ---: | ---: |
| Small | 11.32 → 1.33 | 2.06 → 1.88 | 8.37 → 1.16 | 62.83 → 65.97 |
| Embed | 19.81 → 2.16 | 2.12 → 1.97 | 9.39 → 2.05 | 69.84 → 70.38 |
| Guild | 33.32 → 4.49 | 2.17 → 1.99 | 9.05 → 1.70 | 67.26 → 72.51 |

The probes perturb timing and are excluded from every ranking. The group boundary alone accounts for about 8–9 µs per event in the accelerated probes, including peer time. The [isolated decoder](measurements/Decode04.jsonl) and the [decoder comparison tests](../Decoder.luau) cover the underlying parser separately. These changes keep the public event, message and reply API intact. The accelerated path still creates a complete `Message.Raw`, including fields the benchmark listener never reads.

## Which upgrade matters

We ran both client versions on the [stock host](measurements/Portable04.md), then compared their results on the [updated host](measurements/Transport04.md). They use identical payloads, the same group size and four runs per configuration. These two-client controls ran independently of the primary comparison. The columns show events per second.

| Burst | Stock + 0.3.0 | Stock + 0.4.0 | Updated + 0.3.0 | Updated + 0.4.0 |
| --- | ---: | ---: | ---: | ---: |
| Small | 35,953 | 34,844 | 43,937 | 80,849 |
| Embed | 25,557 | 25,800 | 31,798 | 67,452 |
| Guild | 19,100 | 19,320 | 23,184 | 59,649 |

Changing only the Luau package on the stock host moved the medians by −3.1% to +1.2%. Switching hosts with the old library improved throughput by 21–24%. This measures all runtime differences between the builds. Only 0.4.0 binds the native decoder. On the updated host, upgrading the library multiplied throughput by a further 1.84–2.57×. The diagnostic probes and the same-host comparisons both point to parsing and buffered reads as the main costs.

### Effect of waiting for a receipt

The separate [feedback experiment](measurements/FeedbackSeries04.md) sends the exact same framed guild stream in groups of 1, 4, 8 or 16. All four byte digests equal the original guild digest. It rotates the client and group order over four runs. The results below come from that experiment alone.

| Events per receipt | LUI/s | JS/s | JS without message cache/s | LUI handler p95 ms | LUI working MiB |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 14,381 | 13,755 | 13,808 | 0.053 | 16.61 |
| 4 | 39,459 | 34,646 | 35,884 | 0.096 | 16.55 |
| 8 | 60,421 | 47,719 | 49,579 | 0.140 | 16.68 |
| 16 | 85,117 | 61,529 | 65,165 | 0.222 | 17.07 |

The LUI throughput lead over default JS ranged from 4.55% with a receipt for every message to 38.3% with a receipt for every 16 messages. Larger groups spread the round trip over more events, at the cost of more time waiting behind other events. This is a test-peer control. Applications do not send these receipts to Discord. Keep the group size fixed when comparing versions.

## Fixed-rate and longer tests

* At **500 guild events/s**, all clients kept up. LUI handler p95 fell from 0.337 to 0.160 ms. JS measured 0.225 ms. LUI used about 105,000 cycles/event versus 280,000 for JS.
* At **20 replies/s**, p95 from send to successful HTTP result was 1.152 ms for LUI, 1.178 ms for the previous release and 2.261 ms for JS. The Windows process CPU counter is coarse at low load. LUI's reply CPU-time median increased from 456 to 618 µs/event while its cycles/event were nearly unchanged at 2.01 and 1.99 million. The evidence does not support a reply CPU improvement over 0.3.0.
* With **automatic sharding** at 500 total events/s across four guilds, LUI used 14.52 MiB on one socket and 14.69 MiB on four. Handler p95 was 0.163 and 0.173 ms. JS used 79.30 and 80.21 MiB, with p95 of 0.281 and 0.345 ms. Fixed-rate tests measure overhead at that load and cannot establish maximum throughput.
* The separate [Diverse burst](measurements/Diverse04.md) rotates key order, escaped and literal Unicode, attachment presence, role counts, nicknames and embed fields. Median rates were 11,834/s for 0.3.0, **49,658/s for 0.4.0**, 40,728/s for JS and 42,358/s for JS without message caching. Median LUI working set was 17.34 MiB. Its 0.173 ms handler p95 was close to cache-disabled JS at 0.175 ms.
* The [extended memory check](measurements/SoakSeries04.md) delivered **1,048,576 consecutive guild messages per process** with unique IDs and a receipt for every group of eight. Client order rotated over three runs per client. The two listener arrays remained fixed at 32,768 entries. The medians below use the last 32,768 messages in each run, while process peaks include all messages and startup. The largest peak is the maximum over the three runs. A finite run cannot rule out slower leaks.

| Client | Working MiB in final window | Peak MiB including warmup | Largest observed peak MiB | Private MiB in final window |
| --- | ---: | ---: | ---: | ---: |
| LUI 0.4.0 | 16.94 | 17.21 | 17.43 | 8.26 |
| discord.js | 148.79 | 149.47 | 149.55 | 128.20 |
| discord.js with no message cache | 95.36 | 96.54 | 97.01 | 75.09 |

After warming each client for 1,015,808 guild messages, the timed tail reached 59,831/s for LUI, 53,698/s for default JS and 55,036/s with message caching disabled. The LUI throughput lead narrowed to **11.4% and 8.7%**. Handler p95 was nearly tied at 0.135, 0.133 and 0.134 ms. These long runs show why the 27.7% guild lead with 4,096 warmup messages should not be extrapolated to all long-running bots.

## Scope and validation

Windows 11 x64, Ryzen 9 5900X, Node 22.17.0, discord.js 14.28.1 and Python 3.12.6. The primary and sharding comparisons used the original seven workload definitions, wire hashes and rotating schedules. The prior LUI package is now 0.3.0, the release being optimized. These 104 trials measured 1,776,704 events. The peer and applications ran on loopback, one client process at a time, with uncompressed Gateway frames. No traffic went to Discord. The measurements exclude TLS, Internet delay, voice and peer CPU. The JS clients still build discord.js objects. Disabling the message cache leaves other JS behavior intact.

## Reproduce the additional runs

Run the [primary and sharding commands](README.md) first. The commands below use the same paths and working directory on a separate Windows worker. `Stress.py Soak` prepares about 1 GiB of frames in the Python peer outside the measured processes. It uses the original counters and fixed-size listener arrays. Only the final 32,768 events are timed. Peak working set covers the full process up to the last sample.

```powershell
$Tools = @('--node', $NodePath, '--checker', $CheckerPath)
$Runs = @('--runs', '4', '--idle', '2', '--resume')
python -B Compare.py @Tools @Runs --host $HostPath --previous-host $StockHostPath --previous $EarlierZip `
    --profiles Diverse --clients Previous LUI Default NoMessages --output results/Diverse04.json
python -B Report.py results/Diverse04.json
python -B Compare.py @Tools @Runs --host $HostPath --previous $EarlierZip `
    --profiles Small Embed Guild --clients Previous LUI --output results/Transport04.json
python -B Compare.py @Tools @Runs --host $StockHostPath --previous $EarlierZip `
    --profiles Small Embed Guild --clients Previous LUI --output results/Portable04.json
python -B Report.py results/Portable04.json
python -B Report.py results/Transport04.json --same-workloads results/Portable04.json
python -B Profile.py --host $StockHostPath --previous $EarlierZip --runs 3 --output results/Profile03.json
python -B Profile.py --host $HostPath --runs 3 --output results/Profile04.json
python -B Stress.py Feedback @Tools --host $HostPath --reference results/Windows04.json --output results/FeedbackSeries04.json
python -B Report.py results/FeedbackSeries04.json
python -B Stress.py Soak @Tools --host $HostPath --reference results/Windows04.json --output results/SoakSeries04.json
python -B Report.py results/SoakSeries04.json
```
