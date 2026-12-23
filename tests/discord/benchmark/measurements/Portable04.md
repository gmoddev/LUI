# Discord client measurements on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

786,432 measured events across 24 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Portable04.json) · [Summary CSV](Portable04.csv) · [Method and reproduction](../README.md)

## Throughput and handler latency

Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.3.0 | 35,953 | 35,101–36,086 | 0.116 | 0.208 | 0.253 |
| Small | LUI 0.4.0 | 34,844 | 34,150–35,578 | 0.120 | 0.219 | 0.268 |
| Embed | LUI 0.3.0 | 25,557 | 25,334–26,091 | 0.167 | 0.303 | 0.357 |
| Embed | LUI 0.4.0 | 25,800 | 25,036–26,141 | 0.164 | 0.300 | 0.353 |
| Guild | LUI 0.3.0 | 19,100 | 18,563–19,480 | 0.222 | 0.413 | 0.484 |
| Guild | LUI 0.4.0 | 19,320 | 19,243–19,493 | 0.218 | 0.409 | 0.475 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.3.0 | 95.15 | 26.46 | 101,168 | 16.35 | 16.59 | 7.99 |
| Small | LUI 0.4.0 | 100.61 | 28.37 | 104,536 | 16.34 | 16.57 | 8.00 |
| Embed | LUI 0.3.0 | 101.33 | 39.82 | 145,042 | 16.29 | 16.58 | 7.78 |
| Embed | LUI 0.4.0 | 99.38 | 38.62 | 143,497 | 16.27 | 16.58 | 7.72 |
| Guild | LUI 0.3.0 | 101.64 | 52.45 | 192,350 | 16.27 | 16.42 | 7.71 |
| Guild | LUI 0.4.0 | 99.28 | 51.26 | 190,124 | 16.53 | 16.67 | 8.05 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.3.0 | 147.54 | 0.00 | 13.89 |
| LUI 0.4.0 | 147.91 | 0.00 | 13.88 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Small | 32,768 | 4,096 | 8 | burst | 180.64 | `865dbc38e9ce7e483941aa239089e816082abe62e8f65227e581c35d46fae9d0` |
| Embed | 32,768 | 4,096 | 8 | burst | 2010.64 | `429dd035d357371bcb48b48a00d708fc5cbc0940122d9a88e88b76137847bf90` |
| Guild | 32,768 | 4,096 | 8 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |

* Host `375be554f08c30a214b6eadd241044231713d89699ab0bd537ad3d39b0505fb4`
* Runtime `ad0111a56e0071c366e4973f2a1d3558665907805c8acef2f65ed85eeb225d20`
* Previous archive `f3930bb30afd3a8bdf6142c73f554cdb518cbc6ae9c8b7de7c594c5985315d2a`
* Previous host `375be554f08c30a214b6eadd241044231713d89699ab0bd537ad3d39b0505fb4`
* Previous runtime `ad0111a56e0071c366e4973f2a1d3558665907805c8acef2f65ed85eeb225d20`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
