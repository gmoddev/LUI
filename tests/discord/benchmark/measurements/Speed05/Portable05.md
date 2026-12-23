# Discord client measurements on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

786,432 measured events across 24 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Portable05.json) · [Summary CSV](Portable05.csv) · [Method and reproduction](../../Speed05.md)

## Throughput and handler latency

Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.4.0 | 36,507 | 36,015–37,162 | 0.115 | 0.202 | 0.246 |
| Small | LUI 0.5.0 | 34,621 | 33,335–35,562 | 0.122 | 0.214 | 0.257 |
| Embed | LUI 0.4.0 | 26,090 | 25,294–26,326 | 0.161 | 0.297 | 0.356 |
| Embed | LUI 0.5.0 | 25,881 | 21,760–27,921 | 0.167 | 0.297 | 0.350 |
| Guild | LUI 0.4.0 | 19,505 | 18,155–20,183 | 0.216 | 0.403 | 0.476 |
| Guild | LUI 0.5.0 | 19,421 | 19,157–20,006 | 0.217 | 0.406 | 0.473 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.4.0 | 97.46 | 26.70 | 100,416 | 16.14 | 16.58 | 8.02 |
| Small | LUI 0.5.0 | 94.97 | 27.66 | 105,524 | 16.35 | 16.60 | 8.04 |
| Embed | LUI 0.4.0 | 97.81 | 37.91 | 142,523 | 16.27 | 16.58 | 7.71 |
| Embed | LUI 0.5.0 | 101.28 | 38.15 | 143,210 | 16.22 | 16.60 | 7.74 |
| Guild | LUI 0.4.0 | 98.98 | 51.02 | 188,703 | 16.44 | 16.57 | 7.88 |
| Guild | LUI 0.5.0 | 101.60 | 51.98 | 189,443 | 16.50 | 16.66 | 8.06 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.4.0 | 147.76 | 0.00 | 13.89 |
| LUI 0.5.0 | 148.31 | 0.00 | 13.88 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Small | 32,768 | 4,096 | 8 | burst | 180.64 | `865dbc38e9ce7e483941aa239089e816082abe62e8f65227e581c35d46fae9d0` |
| Embed | 32,768 | 4,096 | 8 | burst | 2010.64 | `429dd035d357371bcb48b48a00d708fc5cbc0940122d9a88e88b76137847bf90` |
| Guild | 32,768 | 4,096 | 8 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |

* Host `375be554f08c30a214b6eadd241044231713d89699ab0bd537ad3d39b0505fb4`
* Runtime `ad0111a56e0071c366e4973f2a1d3558665907805c8acef2f65ed85eeb225d20`
* Previous archive `c4689cb77a93afa688e76c84bbaffa10529e687d046cfc7f512713b1fc6abaaf`
* Previous host `375be554f08c30a214b6eadd241044231713d89699ab0bd537ad3d39b0505fb4`
* Previous runtime `ad0111a56e0071c366e4973f2a1d3558665907805c8acef2f65ed85eeb225d20`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
