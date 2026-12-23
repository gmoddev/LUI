# Sustained Discord client memory on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

294,912 measured events across 9 fresh client processes. Each cell is the median of 3 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](SoakSeries04.json) · [Summary CSV](SoakSeries04.csv) · [Method and reproduction](../README.md)

## Throughput and handler latency

Each process handled 1,048,576 consecutive guild messages. The measured window covers only the last 32,768. Peak working set includes the first 1,015,808 messages. Each listener used the same timing arrays as the primary comparison. Client order rotated across three runs.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Guild | LUI 0.4.0 | 59,831 | 59,472–60,265 | 0.090 | 0.135 | 0.172 |
| Guild | discord.js | 53,698 | 52,599–55,407 | 0.099 | 0.133 | 0.185 |
| Guild | discord.js / no messages cached | 55,036 | 54,003–55,403 | 0.100 | 0.134 | 0.173 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Guild | LUI 0.4.0 | 87.90 | 14.78 | 57,359 | 16.94 | 17.21 | 8.26 |
| Guild | discord.js | 104.97 | 19.55 | 69,712 | 148.79 | 149.47 | 128.20 |
| Guild | discord.js / no messages cached | 84.53 | 15.26 | 59,741 | 95.36 | 96.54 | 75.09 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.4.0 | 149.50 | 0.00 | 14.33 |
| discord.js | 582.36 | 0.00 | 70.77 |
| discord.js / no messages cached | 580.80 | 0.00 | 70.83 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Guild | 32,768 | 1,015,808 | 8 | burst | 1038.00 | `4067411fc179de4ab0387241d7d6a060b7f60f5c021f740da202dc89ce05fc90` |

* Host `63f144ebb824190687d4e201b96a27c0b9e82dc395dd55b5b1bfbf8232177c3d`
* Runtime `97e28affbe4b048f98797038ec615ed294ecfad6be0e03cc2c7e3f589d494979`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
