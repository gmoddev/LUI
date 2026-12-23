# Automatic sharding on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

120,000 measured events across 24 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Sharding05.json) · [Summary CSV](Sharding05.csv) · [Method and reproduction](../../Speed05.md)

## Throughput and handler latency

The Gateway recommends one or four shards for the same four guilds. The peer sends one event per guild every 8 ms. The aggregate target is 500/s. Only the Gateway sequence numbers differ. The listener checks guild ownership and per-guild order. The runner checks monotonic times per shard.

Message body SHA-256 across configurations `f8b46f83235c697cb88e7773c3d169fdf230851acab01842b0077a2a4c49bf83`.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| OneShard | LUI 0.5.0 | 499.98 | 499.97–499.99 | 0.106 | 0.144 | 0.178 |
| OneShard | discord.js | 499.96 | 499.95–499.97 | 0.189 | 0.279 | 0.362 |
| OneShard | discord.js / no messages cached | 499.97 | 499.97–499.98 | 0.186 | 0.275 | 0.361 |
| FourShards | LUI 0.5.0 | 499.98 | 499.96–499.98 | 0.114 | 0.150 | 0.182 |
| FourShards | discord.js | 499.96 | 499.96–499.97 | 0.176 | 0.343 | 0.419 |
| FourShards | discord.js / no messages cached | 499.97 | 499.95–499.98 | 0.168 | 0.337 | 0.402 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| OneShard | LUI 0.5.0 | 1.79 | 35.94 | 104,964 | 14.58 | 14.59 | 5.68 |
| OneShard | discord.js | 4.53 | 90.62 | 348,240 | 79.36 | 90.69 | 68.69 |
| OneShard | discord.js / no messages cached | 3.75 | 75.00 | 330,983 | 78.20 | 87.17 | 67.38 |
| FourShards | LUI 0.5.0 | 1.64 | 32.81 | 115,270 | 14.69 | 14.70 | 5.76 |
| FourShards | discord.js | 6.09 | 121.88 | 374,856 | 80.10 | 90.84 | 68.69 |
| FourShards | discord.js / no messages cached | 4.84 | 96.88 | 332,210 | 58.30 | 84.97 | 35.58 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.5.0 | 148.94 | 0.00 | 13.52 |
| discord.js | 575.95 | 0.00 | 70.56 |
| discord.js / no messages cached | 574.64 | 0.00 | 70.65 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| OneShard | 5,000 | 1,000 | 4 | 500 | 1064.00 | `13a67b48c55913912482869151469ac26ee031f1a22c1c511dbae7856ca75a86` |
| FourShards | 5,000 | 1,000 | 4 | 500 | 1063.40 | `a0a97106f184122d09baf4a9a44344344d7f833b9f5eac44dc3031364f127760` |

* Host `776c47598762153cb8a598648045fadd7092b4c50dc34df51796e70c5e3b5bdb`
* Runtime `8760780e3dcf24fd2f540947647f9591a7193622fd9c08d30d710e81e443255b`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. These fixed-rate runs measure the cost of spreading four guilds across sockets in a single process. They cannot establish saturation throughput or cross-machine scaling.
