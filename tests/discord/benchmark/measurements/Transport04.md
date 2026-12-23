# Discord client measurements on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

786,432 measured events across 24 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Transport04.json) · [Summary CSV](Transport04.csv) · [Method and reproduction](../README.md)

## Throughput and handler latency

Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.3.0 | 43,937 | 42,947–46,467 | 0.137 | 0.182 | 0.211 |
| Small | LUI 0.4.0 | 80,849 | 78,186–82,292 | 0.060 | 0.089 | 0.112 |
| Embed | LUI 0.3.0 | 31,798 | 30,682–32,885 | 0.203 | 0.280 | 0.323 |
| Embed | LUI 0.4.0 | 67,452 | 65,967–71,546 | 0.075 | 0.120 | 0.187 |
| Guild | LUI 0.3.0 | 23,184 | 22,941–23,312 | 0.294 | 0.389 | 0.438 |
| Guild | LUI 0.4.0 | 59,649 | 57,535–64,688 | 0.091 | 0.138 | 0.179 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.3.0 | 97.05 | 21.46 | 78,701 | 16.92 | 17.23 | 8.21 |
| Small | LUI 0.4.0 | 96.37 | 11.92 | 41,228 | 16.84 | 16.89 | 8.02 |
| Embed | LUI 0.3.0 | 94.84 | 29.80 | 110,554 | 16.80 | 17.11 | 7.95 |
| Embed | LUI 0.4.0 | 84.17 | 12.40 | 50,200 | 16.81 | 17.52 | 8.07 |
| Guild | LUI 0.3.0 | 96.17 | 41.48 | 152,746 | 17.00 | 17.19 | 8.09 |
| Guild | LUI 0.4.0 | 95.39 | 16.21 | 57,589 | 16.68 | 17.02 | 7.90 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.3.0 | 147.73 | 0.00 | 14.39 |
| LUI 0.4.0 | 147.61 | 0.00 | 14.36 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Small | 32,768 | 4,096 | 8 | burst | 180.64 | `865dbc38e9ce7e483941aa239089e816082abe62e8f65227e581c35d46fae9d0` |
| Embed | 32,768 | 4,096 | 8 | burst | 2010.64 | `429dd035d357371bcb48b48a00d708fc5cbc0940122d9a88e88b76137847bf90` |
| Guild | 32,768 | 4,096 | 8 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |

* Host `63f144ebb824190687d4e201b96a27c0b9e82dc395dd55b5b1bfbf8232177c3d`
* Runtime `97e28affbe4b048f98797038ec615ed294ecfad6be0e03cc2c7e3f589d494979`
* Previous archive `f3930bb30afd3a8bdf6142c73f554cdb518cbc6ae9c8b7de7c594c5985315d2a`
* Previous host `63f144ebb824190687d4e201b96a27c0b9e82dc395dd55b5b1bfbf8232177c3d`
* Previous runtime `97e28affbe4b048f98797038ec615ed294ecfad6be0e03cc2c7e3f589d494979`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
