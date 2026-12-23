# Automatic sharding on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

120,000 measured events across 24 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Sharding.json) · [Summary CSV](Sharding.csv) · [Method and reproduction](../README.md)

## Throughput and handler latency

The Gateway recommends one or four shards for the same four guilds. The peer sends one event per guild every 8 ms. The aggregate target is 500/s. Only the Gateway sequence numbers differ. The listener checks guild ownership and per-guild order. The runner checks monotonic times per shard.

Message body SHA-256 across configurations `f8b46f83235c697cb88e7773c3d169fdf230851acab01842b0077a2a4c49bf83`.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| OneShard | LUI 0.3.0 | 499.98 | 499.97–499.98 | 0.219 | 0.334 | 0.373 |
| OneShard | discord.js | 499.96 | 499.95–499.98 | 0.187 | 0.280 | 0.371 |
| OneShard | discord.js / no messages cached | 499.96 | 499.96–499.98 | 0.182 | 0.273 | 0.348 |
| FourShards | LUI 0.3.0 | 499.97 | 499.96–499.97 | 0.284 | 0.333 | 0.371 |
| FourShards | discord.js | 499.96 | 499.95–499.97 | 0.172 | 0.344 | 0.417 |
| FourShards | discord.js / no messages cached | 499.96 | 499.96–499.97 | 0.171 | 0.331 | 0.400 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| OneShard | LUI 0.3.0 | 3.12 | 62.50 | 287,936 | 14.04 | 14.06 | 5.41 |
| OneShard | discord.js | 4.76 | 95.31 | 352,373 | 79.50 | 90.49 | 69.08 |
| OneShard | discord.js / no messages cached | 4.38 | 87.50 | 304,696 | 58.05 | 84.14 | 35.45 |
| FourShards | LUI 0.3.0 | 3.59 | 71.88 | 274,179 | 14.21 | 14.36 | 5.62 |
| FourShards | discord.js | 4.61 | 92.19 | 375,395 | 72.30 | 86.61 | 56.24 |
| FourShards | discord.js / no messages cached | 4.76 | 95.31 | 337,121 | 78.42 | 87.06 | 67.20 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.3.0 | 149.00 | 0.00 | 12.98 |
| discord.js | 576.67 | 0.00 | 70.47 |
| discord.js / no messages cached | 576.37 | 0.00 | 70.60 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| OneShard | 5,000 | 1,000 | 4 | 500 | 1064.00 | `13a67b48c55913912482869151469ac26ee031f1a22c1c511dbae7856ca75a86` |
| FourShards | 5,000 | 1,000 | 4 | 500 | 1063.40 | `a0a97106f184122d09baf4a9a44344344d7f833b9f5eac44dc3031364f127760` |

* Host `375be554f08c30a214b6eadd241044231713d89699ab0bd537ad3d39b0505fb4`
* Runtime `ad0111a56e0071c366e4973f2a1d3558665907805c8acef2f65ed85eeb225d20`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. These fixed-rate runs measure the cost of spreading four guilds across sockets in a single process. They cannot establish saturation throughput or cross-machine scaling.
