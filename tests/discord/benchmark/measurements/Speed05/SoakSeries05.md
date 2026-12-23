# Sustained Discord client memory on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

294,912 measured events across 9 fresh client processes. Each cell is the median of 3 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](SoakSeries05.json) · [Summary CSV](SoakSeries05.csv) · [Method and reproduction](../../Speed05.md)

## Throughput and handler latency

Each process handled 1,048,576 consecutive guild messages. The measured window covers only the last 32,768. Peak working set includes the first 1,015,808 messages. Each listener used the same timing arrays as the primary comparison. Client order rotated across three runs.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Guild | LUI 0.5.0 | 71,741 | 71,678–74,192 | 0.071 | 0.110 | 0.136 |
| Guild | discord.js | 53,172 | 52,328–53,229 | 0.101 | 0.133 | 0.181 |
| Guild | discord.js / no messages cached | 57,020 | 55,141–57,160 | 0.098 | 0.130 | 0.165 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Guild | LUI 0.5.0 | 88.93 | 12.40 | 47,112 | 16.88 | 16.89 | 7.98 |
| Guild | discord.js | 99.80 | 19.07 | 70,982 | 149.37 | 150.02 | 128.66 |
| Guild | discord.js / no messages cached | 84.28 | 14.78 | 56,840 | 95.10 | 97.25 | 74.95 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.5.0 | 147.80 | 0.00 | 14.38 |
| discord.js | 580.00 | 0.00 | 71.15 |
| discord.js / no messages cached | 583.57 | 0.00 | 70.83 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Guild | 32,768 | 1,015,808 | 8 | burst | 1038.00 | `4067411fc179de4ab0387241d7d6a060b7f60f5c021f740da202dc89ce05fc90` |

* Host `776c47598762153cb8a598648045fadd7092b4c50dc34df51796e70c5e3b5bdb`
* Runtime `8760780e3dcf24fd2f540947647f9591a7193622fd9c08d30d710e81e443255b`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
