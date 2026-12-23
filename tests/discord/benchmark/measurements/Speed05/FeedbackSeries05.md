# Listener acknowledgment interval on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

1,572,864 measured events across 48 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](FeedbackSeries05.json) · [Summary CSV](FeedbackSeries05.csv) · [Method and reproduction](../../Speed05.md)

## Throughput and handler latency

Every row uses the primary guild frame stream. Only the number of messages per listener acknowledgment changes. The primary comparison uses eight. More messages per group can raise both throughput and the time spent waiting behind earlier messages.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Group1 | LUI 0.5.0 | 14,862 | 14,686–15,803 | 0.036 | 0.048 | 0.060 |
| Group1 | discord.js | 13,858 | 13,519–14,061 | 0.042 | 0.060 | 0.077 |
| Group1 | discord.js / no messages cached | 14,117 | 13,882–14,144 | 0.042 | 0.059 | 0.071 |
| Group4 | LUI 0.5.0 | 44,894 | 40,941–46,083 | 0.052 | 0.078 | 0.094 |
| Group4 | discord.js | 34,893 | 33,510–35,294 | 0.071 | 0.102 | 0.144 |
| Group4 | discord.js / no messages cached | 36,054 | 35,358–36,675 | 0.070 | 0.102 | 0.135 |
| Group8 | LUI 0.5.0 | 72,642 | 72,343–76,735 | 0.070 | 0.108 | 0.133 |
| Group8 | discord.js | 46,849 | 46,172–49,047 | 0.110 | 0.153 | 0.236 |
| Group8 | discord.js / no messages cached | 49,243 | 48,280–49,729 | 0.109 | 0.149 | 0.220 |
| Group16 | LUI 0.5.0 | 102,773 | 97,561–103,743 | 0.106 | 0.169 | 0.209 |
| Group16 | discord.js | 59,842 | 57,551–61,521 | 0.180 | 0.247 | 1.141 |
| Group16 | discord.js / no messages cached | 65,205 | 63,909–66,028 | 0.174 | 0.228 | 0.550 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Group1 | LUI 0.5.0 | 88.45 | 59.84 | 212,272 | 16.57 | 16.95 | 7.71 |
| Group1 | discord.js | 80.94 | 58.89 | 227,978 | 100.17 | 132.41 | 84.14 |
| Group1 | discord.js / no messages cached | 84.58 | 59.84 | 211,220 | 84.95 | 87.96 | 68.69 |
| Group4 | LUI 0.5.0 | 85.73 | 18.84 | 72,530 | 16.82 | 16.98 | 8.09 |
| Group4 | discord.js | 98.38 | 28.61 | 108,378 | 98.42 | 130.57 | 81.33 |
| Group4 | discord.js / no messages cached | 91.62 | 25.03 | 93,864 | 84.72 | 88.10 | 68.31 |
| Group8 | LUI 0.5.0 | 100.34 | 13.83 | 46,605 | 17.25 | 17.32 | 8.45 |
| Group8 | discord.js | 109.11 | 23.36 | 92,183 | 97.88 | 132.42 | 80.61 |
| Group8 | discord.js / no messages cached | 97.06 | 19.55 | 74,597 | 85.29 | 87.22 | 68.88 |
| Group16 | LUI 0.5.0 | 91.32 | 9.06 | 34,573 | 17.07 | 17.18 | 8.19 |
| Group16 | discord.js | 119.13 | 20.03 | 75,148 | 100.44 | 131.84 | 82.75 |
| Group16 | discord.js / no messages cached | 91.38 | 14.07 | 57,190 | 85.12 | 88.03 | 68.80 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.5.0 | 148.27 | 0.00 | 14.39 |
| discord.js | 576.55 | 0.00 | 70.92 |
| discord.js / no messages cached | 574.93 | 0.00 | 70.94 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Group1 | 32,768 | 4,096 | 1 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |
| Group4 | 32,768 | 4,096 | 4 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |
| Group8 | 32,768 | 4,096 | 8 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |
| Group16 | 32,768 | 4,096 | 16 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |

* Host `776c47598762153cb8a598648045fadd7092b4c50dc34df51796e70c5e3b5bdb`
* Runtime `8760780e3dcf24fd2f540947647f9591a7193622fd9c08d30d710e81e443255b`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
