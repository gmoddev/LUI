# Discord client measurements on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

524,288 measured events across 16 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Diverse04.json) · [Summary CSV](Diverse04.csv) · [Method and reproduction](../README.md)

## Throughput and handler latency

Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Diverse | LUI 0.3.0 | 11,834 | 11,689–11,929 | 0.378 | 0.717 | 0.837 |
| Diverse | LUI 0.4.0 | 49,658 | 49,447–51,373 | 0.114 | 0.173 | 0.249 |
| Diverse | discord.js | 40,728 | 39,721–41,703 | 0.134 | 0.182 | 0.259 |
| Diverse | discord.js / no messages cached | 42,358 | 40,557–43,091 | 0.132 | 0.175 | 0.245 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Diverse | LUI 0.3.0 | 98.94 | 83.45 | 310,934 | 17.00 | 17.53 | 8.61 |
| Diverse | LUI 0.4.0 | 92.67 | 18.36 | 71,416 | 17.34 | 17.80 | 8.52 |
| Diverse | discord.js | 109.23 | 26.94 | 98,300 | 92.02 | 111.67 | 75.76 |
| Diverse | discord.js / no messages cached | 93.88 | 21.93 | 87,298 | 85.94 | 88.77 | 69.92 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.3.0 | 148.84 | 0.00 | 13.89 |
| LUI 0.4.0 | 148.90 | 0.00 | 14.38 |
| discord.js | 572.79 | 0.00 | 70.91 |
| discord.js / no messages cached | 574.61 | 0.00 | 70.97 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Diverse | 32,768 | 4,096 | 8 | burst | 1338.05 | `57199de5eaee64ce6e069999602c4596c3abb643ec32f6b82dc05e79478c30ea` |

* Host `63f144ebb824190687d4e201b96a27c0b9e82dc395dd55b5b1bfbf8232177c3d`
* Runtime `97e28affbe4b048f98797038ec615ed294ecfad6be0e03cc2c7e3f589d494979`
* Previous archive `f3930bb30afd3a8bdf6142c73f554cdb518cbc6ae9c8b7de7c594c5985315d2a`
* Previous host `375be554f08c30a214b6eadd241044231713d89699ab0bd537ad3d39b0505fb4`
* Previous runtime `ad0111a56e0071c366e4973f2a1d3558665907805c8acef2f65ed85eeb225d20`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
