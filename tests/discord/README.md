# Discord client qualification · 0.5.0

[Client guide](../../libraries/Discord/README.md) · [Voice example](../../examples/discord-voice/README.md) · [Paired benchmark](benchmark/README.md) · [Protocol references](References.md)

All builds, installations, project checks and test executions belong on a separate worker. The commands below use Windows x64 with Python 3.12. Set `$HostPath`, `$CheckerPath`, `$RuntimePath` and, for voice, `$NodePath` and `$OpenSslPath` to the corresponding executable or DLL paths. The headless host and runtime must match.

## Offline client suite

```powershell
python -B tests/discord/Run.py $HostPath --checker $CheckerPath --decoder Native
python -B tests/discord/Run.py $StockHostPath --decoder Portable
python -B tests/libraries/Run.py --runtime $RuntimePath --checker $CheckerPath --suite Json
python -B tests/discord/Docs.py --checker $CheckerPath
```

The core suite uses the standard library only. It removes live bot configuration from the host environment, substitutes loopback endpoints in a disposable project, regenerates file pins and restricts network access to the peer’s port. It checks actual HTTP and Gateway traffic through the stock scheduler, rejects test credentials in output and requires `NativeResources=0` at exit. The docs runner type-checks each Luau snippet without executing it.

| Area | What the peer or client verifies |
| --- | --- |
| Decoder | Compare the selected Gateway decoder with cooperative Luau decoding. Check null identity, empty tables, duplicate keys, surrogate pairs, invalid UTF-8, number conversion, changing string alignment, fresh nested values and byte, depth and node bounds. Rotate field names while retaining earlier objects and check collisions across table widths. |
| Api, Management, Channels | Command types, routes and getters, interaction lifecycles, guild resources, exact permission bits, channel and member caches, late REST responses, thread synchronization and eviction |
| Rich, Events | Components V2, polls, token-safe webhooks, scheduled events, subscriber signals, audit entries, sticker uploads and mutations |
| Warnings | Two bursts cross the same configured queue thresholds. All ten jobs arrive. Listener and route warnings, clamped settings, counters and immutable notices are checked. |
| Backlog | Two event bursts verify rearming, delivery order, once-only handlers and counted drops above 256 pending events (64 in strict mode). |
| Ceilings | A one-start-per-second window blocks the network. Admit 4,096 independent jobs or 34 distinct 980,000-byte uploads, observe both soft and hard warnings and cancel every accepted job. Only the warmup requests may leave. |
| Pressure, Scale | Eight occupied host slots, an ambiguous write that must not replay, a 257-job burst with 41 FIFO lanes, six upload snapshots, a reserved interaction slot, proactive reset and five 429 responses. The peer validates 260 authenticated attempts plus the interaction. |
| Discovery | Bad origins, malformed budgets, an oversized recommendation, HTTP 401, recovery from 503, eight simultaneous sockets and a second client assigned IDs 8 and 31 of a 32-shard deployment |
| Shards | Three automatic shards with two identify buckets, exhausted budget and rediscovery, coalesced presence, shared caches, exact guild routing and one independent resume with no extra identify |
| Recovery | One of two shards loses its session. The other keeps delivering messages. A fresh identify clears stale entries from only the restarted shard. |
| Limits, Offline | Strict queue rejection, cancellation, missing heartbeat ACK, invalid session, resume, fatal close, filtering, listener failures, a global 429 and two ordered 1,024-message streams |

The [0.5.0 report](benchmark/Speed05.md) covers the TLS, parser, caching and handler comparisons. The [primary suite](benchmark/measurements/Speed05/Windows05.md) measures four client configurations under the same workloads. [Sharding measurements](benchmark/measurements/Speed05/Sharding05.md) compare one and four sockets at a constant total rate. The smaller per-suite stream timings use heartbeat feedback and serve only as regression checks. Both 0.5.0 and 0.4.0 use their matching Windows x64 Release hosts. The raw benchmark includes exact host, runtime, checker and source hashes.

## Optional voice qualification

```powershell
npm ci --prefix tools/discord-voice --ignore-scripts --no-fund --no-audit
python -B tests/discord/voice/Run.py --host $HostPath --checker $CheckerPath --node $NodePath --openssl $OpenSslPath
```

Use Node 22.12 or later and the pinned dependencies including the platform-specific DAVE binary. The runner creates a short-lived loopback certificate trusted only in the child, a TLS voice peer and UDP endpoint. It uses anonymous pipes to drive the real playback adapter, with a disposable endpoint allowlist. The bot token stays out of the Node process.

Two synthetic Gateway shards route a voice join and leave to the owning shard. The suite checks member lookups, permissions, a conflicting session, mono and stereo WAV input, padded metadata, malformed headers, production endpoint validation and invalid pipe traffic. The positive case sends 16 PCM frames from a WAV buffer and three pre-encoded Opus packets, plus two tails of five silence packets. The peer checks speaking transitions, sequence numbers, 960-sample timestamp increments, transport authentication, DAVE markers, pacing, pause/resume, replacement, cancellation and invalid input. The negative case must send no audio under protocol zero. These checks do not measure live Discord voice latency or human audibility.

## Package

```powershell
python -B tests/discord/Package.py --output build/DiscordPackages --checker $CheckerPath
```

This builds three source ZIPs. DiscordLibrary loads Discord and Json from `Libraries` without credentials or capabilities. DiscordBot and DiscordVoice include runnable projects with pinned sources under `Vendor`. The voice ZIP also contains the launcher and locked npm manifests. The runner extracts and type-checks each project, verifies pins against source, checks documentation links and requires an exact file inventory.

To package the accelerated Windows x64 headless host separately, pass its CMake build directory and the x64 CRT directory matching `cmake/WindowsCppRuntime.json`. The optional benchmark argument checks the executable, runtime, definitions and every measured library file against that run. The script extracts the new host and the trusted bot ZIP from the previous step and runs the decoder and a loopback message stream.

```powershell
python -B tests/discord/PackageHost.py --build $BuildPath --crt $CrtPath --output build/DiscordPackages --benchmark $ResultsPath --release
```

The `--release` option runs the extracted library without network grants, checks all four archives and stages the [release notes](Release-0.5.0.md) and `SHA256SUMS` in the output directory. It does not publish anything.

## Optional live exercise

Live mode requires a bot token in the host environment or on a trusted pipe
with `--stdin-token`. Use `--bot-id` to pin the identity. Keep credentials out
of the command line. The first command below is read-only. Adding `--channel`
posts a test message and a reply, checks both Gateway events and the REST reply
reference, then deletes both messages. Use only a dedicated test channel.
Cleanup after an interrupted process or an unknown write outcome cannot be guaranteed.

```powershell
python -B tests/discord/Run.py LuiHeadlessHost.exe --live --bot-id $BotId
python -B tests/discord/Run.py LuiHeadlessHost.exe --live --bot-id $BotId --channel $TestChannelId
```

## Historical Discord check · 2026-12-22

The earlier project used one authorized bot in one dev guild. The bot sent and received its own messages
with IncludeBots enabled. No second identity, human interaction or command
registration was exercised on Discord. No OAuth client secret was used.

| Measurement | Write-enabled run | Final read-only check |
| --- | ---: | ---: |
| GetMe | 305.55 ms | 405.27 ms |
| Ready from start, including GetMe | 2,047.83 ms | 1,385.67 ms |
| Heartbeat ACK | 100.71 ms | 86.70 ms |
| Send to receipt of both REST result and Gateway event | 649.09 ms | — |
| Reply to receipt of both REST result and Gateway event | 489.30 ms | — |

The write-enabled run preceded the JSON optimization and extended interaction
API. That version was then exercised read-only and through the offline
suite. Two deletions succeeded. A separate channel read confirmed zero messages.
These few samples include Internet and Discord processing latency.

The historical measurements predate 0.3.0, automatic sharding and encrypted playback. The current qualification uses simulated peers. No load test targets Discord itself.
