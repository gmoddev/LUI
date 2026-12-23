# Listener acknowledgment interval on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

1,572,864 measured events across 48 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](FeedbackSeries04.json) · [Summary CSV](FeedbackSeries04.csv) · [Method and reproduction](../README.md)

## Throughput and handler latency

Every row uses the primary guild frame stream. Only the number of messages per listener acknowledgment changes. The primary comparison uses eight. More messages per group can raise both throughput and the time spent waiting behind earlier messages.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Group1 | LUI 0.4.0 | 14,381 | 13,996–15,192 | 0.039 | 0.053 | 0.067 |
| Group1 | discord.js | 13,755 | 13,552–13,990 | 0.042 | 0.060 | 0.078 |
| Group1 | discord.js / no messages cached | 13,808 | 13,164–14,276 | 0.043 | 0.062 | 0.078 |
| Group4 | LUI 0.4.0 | 39,459 | 38,831–40,250 | 0.063 | 0.096 | 0.125 |
| Group4 | discord.js | 34,646 | 33,983–35,906 | 0.071 | 0.103 | 0.149 |
| Group4 | discord.js / no messages cached | 35,884 | 34,846–36,303 | 0.071 | 0.099 | 0.135 |
| Group8 | LUI 0.4.0 | 60,421 | 58,749–62,284 | 0.090 | 0.140 | 0.178 |
| Group8 | discord.js | 47,719 | 46,317–48,622 | 0.110 | 0.153 | 0.245 |
| Group8 | discord.js / no messages cached | 49,579 | 48,797–50,100 | 0.109 | 0.148 | 0.211 |
| Group16 | LUI 0.4.0 | 85,117 | 82,191–85,940 | 0.138 | 0.222 | 0.274 |
| Group16 | discord.js | 61,529 | 60,163–62,785 | 0.180 | 0.240 | 0.887 |
| Group16 | discord.js / no messages cached | 65,165 | 63,953–65,288 | 0.175 | 0.227 | 0.538 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Group1 | LUI 0.4.0 | 87.48 | 60.08 | 219,776 | 16.61 | 17.04 | 7.93 |
| Group1 | discord.js | 86.29 | 62.70 | 230,214 | 100.06 | 132.78 | 84.11 |
| Group1 | discord.js / no messages cached | 79.58 | 59.13 | 214,251 | 84.76 | 88.62 | 68.36 |
| Group4 | LUI 0.4.0 | 91.20 | 22.89 | 84,362 | 16.55 | 17.07 | 7.71 |
| Group4 | discord.js | 108.62 | 30.76 | 108,772 | 97.61 | 130.44 | 81.25 |
| Group4 | discord.js / no messages cached | 89.83 | 25.27 | 92,916 | 84.61 | 87.17 | 68.36 |
| Group8 | LUI 0.4.0 | 99.23 | 15.97 | 56,515 | 16.68 | 17.05 | 7.86 |
| Group8 | discord.js | 105.09 | 21.93 | 90,057 | 98.37 | 132.25 | 81.06 |
| Group8 | discord.js / no messages cached | 98.31 | 19.79 | 74,425 | 85.11 | 87.60 | 68.44 |
| Group16 | LUI 0.4.0 | 95.38 | 11.21 | 41,560 | 17.07 | 17.36 | 8.27 |
| Group16 | discord.js | 102.67 | 16.69 | 66,056 | 92.03 | 109.45 | 74.66 |
| Group16 | discord.js / no messages cached | 97.95 | 15.02 | 55,764 | 85.15 | 87.69 | 68.98 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.4.0 | 149.20 | 0.00 | 14.39 |
| discord.js | 578.54 | 0.00 | 70.88 |
| discord.js / no messages cached | 572.89 | 0.00 | 70.89 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Group1 | 32,768 | 4,096 | 1 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |
| Group4 | 32,768 | 4,096 | 4 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |
| Group8 | 32,768 | 4,096 | 8 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |
| Group16 | 32,768 | 4,096 | 16 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |

* Host `63f144ebb824190687d4e201b96a27c0b9e82dc395dd55b5b1bfbf8232177c3d`
* Runtime `97e28affbe4b048f98797038ec615ed294ecfad6be0e03cc2c7e3f589d494979`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
