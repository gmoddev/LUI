# Discord 0.5.0 performance

Windows 11 x64 · Ryzen 9 5900X · Node 22.17.0 · discord.js 14.28.1 · Release LUI with OpenSSL 3.5.9

**Standard LUI finished ahead of both discord.js settings in all eight matched Gateway bursts.** On this worker it processed 9.1–66.3% more events per second than default JS and 5.9–59.8% more than JS with its message cache disabled. It used 16.0–19.3 MiB of working memory, including the application history where enabled. No changes to bot code are required for these numbers.

The closest p95 difference was only 1.15 µs. The [million-message TLS runs](#sustained-tls-and-memory) put Standard and warmed-up NoMessages within 1% on throughput. Typed led both JS clients there. The [TLS follow-up](#tls-follow-up), parser tails and paced runs matter when interpreting that result. This is local delivery through real client code and synthetic traffic. It does not measure performance on the public Discord network.

## Gateway throughput

Values are medians of four fresh processes in events/s. **Standard** uses the [original public listener](Fair.luau) unchanged. **Typed** reads `AuthorUsername`, `ChannelId` and `GetAttachment()`. **Direct** reads raw author and attachment fields on the delivered message. **NoMessages** disables the discord.js message manager cache only. The last column compares Standard with NoMessages. The older column is the [previous campaign](Fair.md), measured separately on this worker.

| Workload | 0.4.0 | Standard | Typed | JS default | NoMessages | Direct | Standard lead |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Rich | 45,520 | 51,420 | 55,582 | 43,845 | 46,578 | 59,572 | 10.4% |
| Cache | 44,437 | 48,449 | 52,825 | 42,415 | 44,713 | 55,919 | 8.4% |
| Mixed | 46,559 | 49,408 | 52,257 | 34,080 | 35,965 | 54,606 | 37.4% |
| TLS | 30,018 | 41,354 | 43,589 | 36,099 | 38,144 | 46,484 | 8.4% |
| GatewayTLS | 31,148 | 42,450 | 45,624 | 38,906 | 40,092 | 49,557 | 5.9% |
| Zlib | 40,263 | 42,174 | 42,428 | 28,555 | 29,832 | 46,867 | 41.4% |
| Both | 29,212 | 37,279 | 38,450 | 26,019 | 27,194 | 40,335 | 37.1% |
| MixedBoth | 31,001 | 37,823 | 38,564 | 22,745 | 23,664 | 40,114 | 59.8% |

Even the lowest observed standard LUI throughput exceeded the highest JS throughput in each of these eight four-run sets. That observation applies to this sample. The groups have a shared feedback delay and the clients retain different internal resources.

* **Rich** reads author, channel, role, nickname, timestamp, content, flags, attachment and embed data from messages in four guilds.
* **Cache** adds the same 200-entry FIFO per channel on each client. **Mixed** changes each group to five messages, a reaction, a command and a presence update.
* **TLS** repeats Cache over two verified TLS connections. **GatewayTLS** keeps the receipt socket plain. **Zlib** compresses each message separately. **Both** combines both TLS connections with compression. **MixedBoth** does the same for Mixed.

## CPU, memory and handler latency

Each cell lists **Standard / Typed / NoMessages**. CPU is total client process time divided by events. Working set is median sampled resident memory. Latency runs from the peer sending a group to entry into the callback. [All clients, rate ranges, CPU utilization, cycles, p50, batch p95, private bytes and peak working set](measurements/Speed05/Fair.csv).

| Workload | CPU µs/event | Working MiB | p95 µs | p99 µs |
| --- | ---: | ---: | ---: | ---: |
| Rich | 18.12 / 16.69 / 20.74 | 16.0 / 15.8 / 85.0 | 146.9 / 137.9 / 153.5 | 180.2 / 167.6 / 213.7 |
| Cache | 19.79 / 17.17 / 23.13 | 16.4 / 16.4 / 89.0 | 157.7 / 145.3 / 162.1 | 192.8 / 177.2 / 218.7 |
| Mixed | 20.03 / 17.88 / 32.66 | 16.6 / 16.6 / 95.3 | 160.4 / 148.8 / 191.8 | 197.7 / 178.9 / 272.7 |
| TLS | 20.27 / 18.36 / 25.75 | 19.1 / 19.0 / 91.8 | 172.3 / 164.7 / 173.5 | 204.3 / 193.1 / 236.8 |
| GatewayTLS | 21.46 / 19.31 / 23.60 | 19.0 / 19.0 / 91.9 | 175.6 / 166.1 / 180.7 | 206.8 / 198.0 / 244.3 |
| Zlib | 22.65 / 20.98 / 34.09 | 16.9 / 16.6 / 96.0 | 190.8 / 187.6 / 265.7 | 231.3 / 223.3 / 368.3 |
| Both | 23.36 / 22.41 / 39.10 | 19.1 / 19.0 / 98.6 | 206.3 / 203.8 / 276.4 | 243.0 / 242.0 / 374.2 |
| MixedBoth | 22.65 / 20.98 / 46.49 | 19.3 / 19.4 / 102.4 | 207.9 / 201.6 / 305.9 | 244.7 / 239.3 / 412.8 |

In the four-run sample Standard used 9.1–51.3% less CPU time per event and 79.2–82.6% less resident memory than NoMessages. Both JS settings had higher median p95 and p99 in each workload. Windows process CPU time advances in coarse increments. Cycle counts cover all client threads and agree on the direction of these comparisons.

## What changed

### TLS

The old Windows build disabled OpenSSL assembly even on capable machines. [CMake](../../../cmake/OpenSsl.cmake) now selects optimized implementations when it finds NASM 2.09 or newer and keeps separate caches for accelerated and portable builds. OpenSSL selects instructions supported by the running CPU. No machine-wide installation, certificate exception or bot flag is required. [Build options](../../../docs/TLS-DEPENDENCY.md).

A [separate control](measurements/Speed05/TlsComparison05.json) used the 0.4.0 library, its original decoder, the same two fixture adaptations and the same OpenSSL version. We alternated the order of the two builds over four rounds. Paired values show portable / accelerated. [Control summary](measurements/Speed05/FairProviders.csv).

| Transport | Portable /s | Accelerated /s | Change | CPU µs/event | p95 µs | Working MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Cache | 42,489 | 42,611 | 0.3% | 22.65 / 21.70 | 189.8 / 188.8 | 16.8 / 16.8 |
| TLS | 29,882 | 36,890 | 23.5% | 29.80 / 23.36 | 251.7 / 203.5 | 18.9 / 19.3 |
| GatewayTLS | 31,081 | 38,134 | 22.7% | 29.80 / 24.32 | 252.7 / 203.9 | 19.0 / 19.3 |

With both connections encrypted the provider change alone saved 6.44 µs of CPU time per message for about 0.32 MiB of added working memory. Moving the receipt socket back to plaintext left a similar gain. The combined changes improved standard TLS throughput by 37.8% from the 0.4.0 campaign. The control and full-run deltas have separate baselines and cannot be added.

### JSON and receive

The [Gateway](../../../libraries/Discord/Gateway.luau) detects `ReceiveJsonAsync` once per connection. The owner decodes a validated text message directly from the queued payload, saving a whole-packet Luau string, a wrapper table and a second UTF-8 pass. Older native hosts use separate receive and decode calls. Hosts without a native decoder use the Luau implementation.

The [reader](../../../runtime/network/websocket/Json.cpp) uses Luau's pinned internal table operations to insert each key with duplicate detection. It preserves GC roots and barriers. A decoder holds 64 small capacity estimates and at most 128 short field names, each at most 24 bytes. All containers are fresh. [UTF-8 validation](../../../runtime/network/websocket/Protocol.cpp) skips ASCII runs in blocks and checks mixed input scalar by scalar. Byte, node and depth limits and duplicate-key errors remain in force.

[Isolated JSON](measurements/Speed05/FairDecode.csv) uses the median of four process means, in µs per document. The p95 columns describe batches of 256 documents. Each process decodes 64 distinct payloads, warms up on 8,192 documents and measures 32,768. Both sides materialize the whole tree. V8 starts from JS strings. LUI also validates UTF-8 and enforces the reader limits.

| Shape | 0.4.0 | 0.5.0 | V8 | LUI time change | LUI p95 | V8 p95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | 1.395 | 0.996 | 1.120 | -28.6% | 1.184 | 1.188 |
| Embed | 2.393 | 1.720 | 2.280 | -28.1% | 2.123 | 2.477 |
| Guild | 4.677 | 3.178 | 3.639 | -32.0% | 3.817 | 3.821 |
| Rich | 5.314 | 3.614 | 3.962 | -32.0% | 4.369 | 4.175 |
| Mixed | 4.699 | 3.414 | 3.435 | -27.4% | 4.083 | 3.556 |

The median process mean was lower for LUI for all five shapes. Mixed differed by just 0.6% with overlapping ranges. V8 had the lower p95 batch time for Rich and Mixed and a lower p99 for Guild, Rich and Mixed. Isolated decode timing excludes scheduling and I/O.

### Message access

The [public accessors](../../../libraries/Discord/API.md) let a handler read a username and one attachment without building an author, a channel and a list of every attachment. The existing projections remain available. No implicit cache was added.

```luau
Bot.MessageReceived:Connect(function(Message)
    local File = Message:GetAttachment()
    if File then
        print('[Discord:Upload]', Message.AuthorUsername, Message.ChannelId, File.Name, File.Size)
    end
end)
```

A [separate Cache control](measurements/Speed05/FairTune.csv) changes only the indicated handler or channel setting. Channels retained four channels. IdOnly read `ChannelId`. Standard is labeled LUI in the raw files.

| Variant | Events/s | Run range | CPU µs/event | Working MiB | p95 µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| LUI | 47,865 | 47,672–49,280 | 19.55 | 16.3 | 160.3 |
| Channels | 47,729 | 47,431–48,360 | 18.60 | 16.2 | 161.7 |
| IdOnly | 50,501 | 47,844–52,324 | 18.84 | 16.5 | 153.8 |
| Direct | 55,964 | 51,028–57,287 | 17.64 | 16.6 | 136.3 |
| Typed | 52,680 | 51,927–54,118 | 18.60 | 16.4 | 145.1 |

Typed improved the median by 10.1% with about 0.1 MiB more working memory. The four-entry channel cache made little difference. For applications that need full resources, keep the original properties.

Two follow-up prototypes in disposable copies left the API unchanged. Across six rotated TLS rounds, the original attachment list ran at 41,620/s, a one-file shortcut at 41,114/s, and that shortcut plus conditional assignment of optional fields at 41,541/s. We discarded both prototypes.

## TLS follow-up

The closest latency results warranted a larger repeat with **the exact release DLL**. Each configuration ran 12 times in a [balanced four-client rotation](measurements/Speed05/FairRepeat.json). Every client occupied each launch position three times. The peer issued a fresh local CA and server certificate for each process. All 96 trials matched the primary suite's ordered payload bytes, cache checks and rolling checksums. Handshake time is outside the measured window.

Paired columns list **Standard / Typed / JS default / NoMessages**. [Full summary](measurements/Speed05/FairRepeat.csv).

| Profile | Standard /s | Typed /s | JS default /s | NoMessages /s | p95 µs | CPU µs/event | Working MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| TLS | 40,750 | 43,930 | 36,502 | 38,204 | 175.7 / 164.3 / 182.6 / 174.8 | 21.22 / 19.79 / 29.80 / 24.56 | 18.7 / 18.8 / 119.7 / 91.8 |
| GatewayTLS | 42,170 | 45,353 | 38,629 | 40,339 | 178.7 / 166.8 / 185.1 / 179.4 | 21.46 / 19.79 / 29.56 / 23.60 | 18.7 / 18.7 / 120.3 / 91.7 |

Both LUI handlers outpaced both JS clients in all 24 round-by-round comparisons. Against NoMessages, Standard had lower p95 in 4/12 TLS rounds and 6/12 GatewayTLS rounds. Its median was 0.90 µs slower with both sockets encrypted and 0.65 µs faster with just the Gateway encrypted. Treat those p95 differences as a tie. Typed had lower p95 in 11/12 rounds on each transport. Standard had lower p99 in 23/24 comparisons against NoMessages. Typed led on p99 in all 24.

With both sockets encrypted, Typed processed 15.0% more events per second than NoMessages and used 19.4% less CPU time per event. Its 18.75 MiB working set was 79.6% smaller. The public properties are useful when you need complete resources. Prefer the narrow typed reads when a callback only needs a few fields.

## Sustained TLS and memory

The [TLS soak](measurements/Speed05/FairSoak.json) sent **1,048,576 unique rich messages per process** over two TLS sockets with the same 800-record application cache. Four rounds per client produced 16,777,216 deliveries. Every run verified 1,048,572 previous-record hits and 1,047,776 evictions. This test used the release DLL and the same local certificate policy as the follow-up.

The active rate and CPU columns combine the first 1,015,808 messages and the final 32,768, excluding the pause between them. Q1 and Q4 show median working set during the first and last quarters of the long first stream by elapsed time. Tail rate and p95 use the final 32,768 events. Peak is the largest process high-water mark through measurement across all four runs. [All medians including private commit by quarter](measurements/Speed05/FairSoak.csv).

| Client | Active /s | CPU µs/event | Q1 MiB | Q4 MiB | Tail MiB | Peak MiB | Tail /s | Tail p95 µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Standard | 42,581 | 20.422 | 18.68 | 19.02 | 19.13 | 19.32 | 43,575 | 160.05 |
| Default | 40,316 | 24.102 | 159.31 | 160.66 | 160.97 | 163.02 | 40,199 | 163.40 |
| Typed | 45,617 | 18.843 | 18.66 | 18.79 | 19.04 | 19.40 | 45,921 | 154.50 |
| NoMessages | 42,314 | 20.452 | 122.13 | 150.00 | 150.43 | 154.10 | 42,310 | 158.30 |

Standard and NoMessages were close on active rate (+0.6% for LUI), CPU (−0.1%) and tail p95 (+1.75 µs). Typed led NoMessages by 7.8% on active rate and used 7.9% less CPU time per event. Its peak was 87.4% lower. Standard's median working set rose by 0.34 MiB from Q1 to Q4 and Typed's by 0.14 MiB. A finite run cannot establish lifetime memory bounds.

## Earlier workloads

The [primary suite](measurements/Speed05/Windows05.md) repeats five workloads in their previous order. The [varied payload suite](measurements/Speed05/Diverse05.md) changes key order, optional fields, strings and array lengths. The verifier checks the original wire digests, listeners, peer, lockfile and launch order. This comparison runs the actual 0.4.0 archive on its original native host alongside the 0.5.0 release. Both use the same application code.

Values are medians of four runs. Cost columns list **0.5.0 / JS default / NoMessages**. The 0.4.0 column is a fresh control, so it can differ from the [historical run](measurements/Windows04.md).

| Workload | 0.4.0 /s | 0.5.0 /s | JS default /s | NoMessages /s | CPU µs/event | Working MiB | p95 µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | 83,351 | 87,135 | 62,468 | 64,624 | 9.8 / 16.5 / 14.8 | 16.9 / 92.6 / 84.4 | 82 / 110 / 104 |
| Embed | 69,000 | 81,382 | 51,570 | 53,905 | 10.5 / 20.7 / 17.9 | 17.1 / 109.0 / 86.5 | 90 / 137 / 135 |
| Guild | 59,196 | 71,111 | 47,008 | 49,502 | 13.6 / 22.2 / 21.0 | 17.2 / 84.9 / 84.9 | 111 / 157 / 148 |
| Diverse | 49,391 | 61,164 | 40,854 | 41,607 | 15.0 / 26.9 / 23.8 | 17.5 / 86.0 / 86.1 | 141 / 180 / 179 |

At **500 guild events/s**, all clients kept up. LUI 0.5.0's handler p95 was 138 µs, compared with 163 µs in 0.4.0 and 226 / 221 µs for JS. LUI's process CPU counters disagreed about the change from 0.4.0. Time rose from 21.88 to 29.69 µs per event, while cycles fell from 104,802 to 91,636. JS used 73.44 / 67.19 µs and 288,066 / 272,628 cycles per event.

At **20 replies/s**, the p95 from a Gateway ping through the returned HTTP reply was 1.216 ms for LUI, 2.323 ms for default JS and 2.229 ms for NoMessages. LUI 0.4.0 measured 1.165 ms. Its reply cost was also slightly lower at 1.99 million cycles per event versus 2.13 million in 0.5.0. We did not change the REST transport or replace the cooperative REST parser.

The [shard control](measurements/Speed05/Sharding05.md) delivered the same four guilds at a fixed aggregate 500 events/s. LUI's working set rose from 14.58 MiB with one socket to 14.69 MiB with four. Handler p95 rose from 144.5 to 150.5 µs. JS default measured 279.1 and 343.1 µs, and NoMessages measured 275.1 and 336.7 µs. LUI used about 9.8% more cycles per event with four sockets. These are single-process results at a fixed offered load.

### Feedback and sustained guild delivery

The peer can dominate the result. In [48 trials](measurements/Speed05/FeedbackSeries05.md), only the receipt interval changed. The guild bytes were identical. Cost columns list **LUI / JS default / NoMessages**.

| Events per receipt | LUI /s | JS default /s | NoMessages /s | CPU µs/event | Working MiB | p95 µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 14,862 | 13,858 | 14,117 | 59.8 / 58.9 / 59.8 | 16.6 / 100.2 / 85.0 | 48 / 60 / 59 |
| 4 | 44,894 | 34,893 | 36,054 | 18.8 / 28.6 / 25.0 | 16.8 / 98.4 / 84.7 | 78 / 102 / 102 |
| 8 | 72,642 | 46,849 | 49,243 | 13.8 / 23.4 / 19.6 | 17.3 / 97.9 / 85.3 | 108 / 153 / 149 |
| 16 | 102,773 | 59,842 | 65,205 | 9.1 / 20.0 / 14.1 | 17.1 / 100.4 / 85.1 | 169 / 247 / 228 |

LUI led on median throughput and handler p95 at every interval. With a receipt for every event, default JS used slightly less process CPU time (58.89 versus 59.84 µs). Cycle counts were 212,272 for LUI, 227,979 for default JS and 211,221 for NoMessages. The 16-event result is an acknowledgment sensitivity test. The primary comparison always uses groups of eight.

The [uncompressed guild soak](measurements/Speed05/SoakSeries05.md) delivered 1,048,576 messages per process, with three fresh processes per client. Over the last 32,768 messages LUI delivered 71,741/s at 16.88 MiB, default JS delivered 53,172/s at 149.37 MiB, and NoMessages delivered 57,020/s at 95.10 MiB. The largest LUI peak was 17.04 MiB.

### Comparing the libraries on the same host

Each pair below used one host binary for both releases. With the [new native host](measurements/Speed05/Transport05.md), 0.4.0 receives a frame and decodes its text separately and 0.5.0 combines those steps. Both get the updated native JSON implementation. On [Preview 5](measurements/Speed05/Portable05.md), both clients use the portable Luau decoder. Each figure is a four-run throughput median in events/s.

| Shape | Native 0.4.0 | Native 0.5.0 | Change | Portable 0.4.0 | Portable 0.5.0 | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | 87,255 | 85,988 | -1.5% | 36,507 | 34,621 | -5.2% |
| Embed | 68,948 | 80,653 | +17.0% | 26,090 | 25,881 | -0.8% |
| Guild | 66,459 | 72,129 | +8.5% | 19,505 | 19,421 | -0.4% |

The larger native frames gained the most. The native short-message ranges overlap, and 0.5.0's median was slightly lower. On Preview 5 the short-message result was 5.2% below 0.4.0. The new runtime is important for the performance gains. These controls also include the small changes in the message wrapper.

## Verification

* The release host passed WebSocket protocol, WebSocket runtime, HTTP, HTTP policy and owner-wake tests. The separate headless WebSocket suite passed 43 cases. The [native tests](../../network/WebSocket.cpp) include malformed JSON, duplicate keys, binary frames, JSON null and false, asynchronous cancellation, shutdown, injected admission failures, pending-read exclusion and recovery.
* The [decoder suite](../Decoder.luau) compares against the cooperative Luau codec, including malformed input, escapes, field-name collisions, changing table widths, held messages and capacity limits. The full offline client suite passed on the new host, the 0.4.0 host and portable Preview 5. Each passed 7,261 decoder comparisons. The JSON library tests and 18 documented Luau snippets passed.
* Voice qualification used a loopback TLS and UDP peer. It authenticated 29 RTP packets including 19 DAVE frames and 10 silence frames. The client sent no audio when the peer specified protocol zero.
* The [standalone reader stress test](DecoderStress/Check.cpp) built a second copy of the pinned VM with assertions, forced stack relocation and full heap validation enabled. It checked 1,024 documents while retaining the preceding result, 1,024 escaped duplicate-key errors and 128 deeply nested reads. The separate test VM has no effect on the shipped runtime.
* Packaging verified the library file pins, type definitions, runtime and host against the primary benchmark. The extracted host and bot passed the decoder suite and an offline stream of 1,024 messages with no drops. No test launcher, synthetic certificate or compression fixture is in the host ZIP.

## Equivalence and scope

The [original audit](Equivalence.md) and [matched protocol](Fair.md#equivalence-and-limits) apply. The Python peer sends identical ordered JSON. The clients parse every document, construct resources through their libraries, deliver the public events, read the same application fields, maintain the same application history and return a rolling checksum every eight callbacks. The peer verifies every receipt. Throughput includes the feedback round trip. p95 handler time excludes work inside the current handler. The process counters exclude the peer, connection setup, warmup and timing export, except that peak memory includes startup and warmup.

* The primary comparison consists of 160 trials, with four rotating launch orders for each five-client group. Each trial has 4,096 warmup events and 32,768 measured events. The five-client rotation does not cover every position in four runs. The independent TLS follow-up balances all four positions and uses the release runtime. The 40 parser trials, 20 API variants and 24 provider controls stay separate.
* [Verification](FairReport.py) checks ordered payload hashes and expected application outputs against the prior release. The Cache family verified 36,860 hits and 36,064 evictions per client including warmup. Mixed verified 23,036 hits and 22,240 evictions. Each eviction must be a miss afterwards. Rich has no application history. The default JS manager retains 200 additional messages per channel. NoMessages retains zero. LUI's optional caches stay off except in Channels. Member and embed projections differ. LUI reads those fields on the decoded packet and derives the timestamp from the snowflake. The JS listener resolves member roles from guild state.
* A disposable LUI project adds a presence signal for Mixed. JS maintains additional presence state. In the four-run campaign the [fixture host](FairHost.py) trusts the temporary loopback certificate for that process only. TLS uses a fresh certificate with an IP subject alternative name and verification enabled. The 12-run follow-up uses the public `Lui_SetTlsOptions` API from a [loopback-only launcher](TlsHost/Trust.h) and the unchanged release DLL. The follow-up and soak both issue a temporary CA and an IP-bound server certificate for each trial. The CA is passed only to the client process. The distributed host retains its ordinary trust policy. Neither the certificate nor the fixture host ships in the archives.
* Compression here is a **benchmark adapter**. It uses independent level-6 zlib payloads with a 64 KiB bound. The LUI fixture reuses a buffer and the JS hook uses Node's `inflateSync`. This is different from continuous Discord zlib-stream compression. These figures include adapter overhead. No live server, network path, service-side rate limit or voice stream was load tested.
* Machine and source provenance for the primary suite is recorded in [Windows05.json](measurements/Speed05/Windows05.json). Raw matched results are available for [plain](measurements/Speed05/FairPlain.json), [transport](measurements/Speed05/FairWire.json), [Gateway TLS](measurements/Speed05/FairControl.json), [API controls](measurements/Speed05/FairTune.json) and [decoding](measurements/Speed05/FairDecode.json). The [original single-packet microbenchmark](measurements/Speed05/Decode05.jsonl) compares the portable and native paths. The [instrumented profile](measurements/Speed05/Profile05.json) reports receive and decode together because the new call returns an already decoded packet. Its injected clocks exclude it from rankings.

## Reproduction on a separate Windows worker

Use Python 3.12.6, Node 22.17.0, Git for Windows, the [locked JS dependencies](package-lock.json), a Preview 6c checker with this checkout's definitions, MSVC v143 x64 and NASM 2.16.01. Set `$Build` to the production build directory, `$Source` to the matching source tree, `$ProbeBuild` to a separate output directory and `$JsonSource` to the pinned nlohmann/json source. Start in `tests/discord/benchmark` with the dependencies installed as in the [setup](README.md#reproduce-the-040-comparison-on-a-separate-windows-worker). Use absolute paths. `$HostPath` points to the Release headless host from this revision. `$EarlierHost` and `$EarlierZip` refer to 0.4.0. `$StockHost` is the portable Preview 5 host. `$Out` is an empty directory. `$Baseline` is the earlier measurements directory containing `FairPlain.json` and the 0.4.0 suite.

Create the fixture source with `python -B FairHost.py $Source $FixtureSource` in a new directory. Build its headless host with the same flags and set `$Fixture` to that executable. The runs below used the same accelerated static libraries in both hosts. Keep the fixture build isolated from release artifacts. For the provider-only experiment, use the earlier 0.4.0 source, the same fixture patch and two builds differing only in `LUI_OPENSSL_ASM=OFF` versus `ON` with the new CMake option. Run `python -B TlsComparison.py --portable $PortableFixture --accelerated $AcceleratedFixture --checker $CheckerPath --output "$Out/TlsComparison05.json"` on those library sources. To verify the archived control without repeating it, point `--providers` to its saved JSON.

```powershell
$Tools = @('--node', $NodePath, '--checker', $CheckerPath)
$Clients = @('--clients', 'LUI', 'Default', 'Direct', 'NoMessages', 'Typed')
python -B FairDecode.py --host $HostPath --node $NodePath --runs 4 --output "$Out/FairDecode.json"
python -B Fair.py @Tools --host $HostPath --profiles Rich Cache Mixed @Clients --output "$Out/FairPlain.json"
python -B Fair.py @Tools --host $Fixture --profiles TLS Zlib Both MixedBoth @Clients --output "$Out/FairWire.json"
python -B Fair.py @Tools --host $Fixture --profiles GatewayTLS @Clients --output "$Out/FairControl.json"
python -B Fair.py @Tools --host $HostPath --profiles Cache --clients LUI Channels IdOnly Direct Typed --output "$Out/FairTune.json"
cmake -S TlsHost -B $ProbeBuild -G "Visual Studio 17 2022" -A x64 "-DLUI_SOURCE=$Source" "-DLUI_BUILD=$Build" "-DJSON_SOURCE=$JsonSource"
cmake --build $ProbeBuild --config Release --parallel 4
$Probe = "$ProbeBuild/Release/LuiTlsBenchmarkHost.exe"
if ((Get-FileHash "$ProbeBuild/Release/LuiRuntime.dll").Hash -ne (Get-FileHash "$Build/Release/LuiRuntime.dll").Hash) { throw 'DLL mismatch' }
python -B Fair.py @Tools --host $Probe --local-ca --runs 12 --profiles TLS GatewayTLS --clients LUI Default Typed NoMessages --output "$Out/FairRepeat.json"

$Current = @('--host', $HostPath, '--runs', '4', '--idle', '2', '--resume')
$Previous = @('--clients', 'Previous', 'LUI', 'Default', 'NoMessages', '--previous', $EarlierZip, '--previous-host', $EarlierHost)
python -B Compare.py @Tools @Current @Previous --output "$Out/Windows05.json"
python -B FairSoak.py @Tools --host $Probe --reference "$Out/Windows05.json" --output "$Out/FairSoak.json"
python -B FairReport.py $Out --typed --baseline $Baseline --providers "$Out/TlsComparison05.json" --repeat "$Out/FairRepeat.json" --soak "$Out/Windows05.json"
python -B Compare.py @Tools @Current @Previous --profiles Diverse --output "$Out/Diverse05.json"
python -B Compare.py @Tools @Current --profiles OneShard FourShards --clients LUI Default NoMessages --output "$Out/Sharding05.json"
$Control = @('--profiles', 'Small', 'Embed', 'Guild', '--clients', 'Previous', 'LUI', '--previous', $EarlierZip)
python -B Compare.py @Tools @Current @Control --previous-host $HostPath --output "$Out/Transport05.json"
python -B Compare.py @Tools @Control --runs 4 --idle 2 --host $StockHost --previous-host $StockHost --output "$Out/Portable05.json"
python -B Profile.py --host $HostPath --runs 3 --output "$Out/Profile05.json"
python -B Decode.py --host $HostPath --checker $CheckerPath --previous $EarlierZip --previous-host $StockHost --output "$Out/Decode05.jsonl"
python -B Stress.py Feedback @Tools --host $HostPath --reference "$Out/Windows05.json" --output "$Out/FeedbackSeries05.json"
python -B Stress.py Soak @Tools --host $HostPath --reference "$Out/Windows05.json" --output "$Out/SoakSeries05.json"
foreach ($Name in 'Windows','Diverse','Sharding','FeedbackSeries','SoakSeries','Portable','Transport') {
    python -B Report.py "$Out/${Name}05.json" --same-workloads "$Baseline/${Name}04.json" --method ../../Speed05.md
}
```

To repeat the extra decoder check, set `$LuauSource` to the pinned Luau source and `$CheckBuild` to another build directory. Use the same accelerated Windows x64 libraries as above.

```powershell
cmake -S DecoderStress -B $CheckBuild -G "Visual Studio 17 2022" -A x64 "-DLUAU_SOURCE_DIR:PATH=$LuauSource" "-DLUI_SOURCE:PATH=$Source" "-DLUI_BUILD:PATH=$Build"
cmake --build $CheckBuild --config Release --target ReaderChecks --parallel 5
& "$CheckBuild/Release/ReaderChecks.exe"
```

All compilation and measurements ran remotely on the same 24-thread Windows worker. We reused pinned source archives and incremental MSVC build directories with up to six compiler jobs for the main build. The fixture build used up to three concurrent jobs during the initial dependency build. OpenSSL used serial NMake. Client processes ran one at a time without overlapping builds. The worker kept inputs under `Workspaces/LuiDiscord`, production and fixture builds under `Builds/LuiDiscord/Speed` and `Builds/LuiDiscord/Tuned`, results under `Artifacts/LuiDiscord/Speed05` and logs under `Logs/LuiDiscord`, all beneath `C:/Sandbox/Codex`.
