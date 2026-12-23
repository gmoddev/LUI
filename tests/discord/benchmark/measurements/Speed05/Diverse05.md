# Discord client measurements on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

524,288 measured events across 16 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Diverse05.json) · [Summary CSV](Diverse05.csv) · [Method and reproduction](../../Speed05.md)

## Throughput and handler latency

Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Diverse | LUI 0.4.0 | 49,391 | 47,832–49,719 | 0.115 | 0.175 | 0.258 |
| Diverse | LUI 0.5.0 | 61,164 | 60,184–61,316 | 0.088 | 0.141 | 0.182 |
| Diverse | discord.js | 40,854 | 39,960–41,855 | 0.135 | 0.180 | 0.260 |
| Diverse | discord.js / no messages cached | 41,607 | 41,036–43,186 | 0.134 | 0.179 | 0.247 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Diverse | LUI 0.4.0 | 98.23 | 19.79 | 72,205 | 17.23 | 17.71 | 8.44 |
| Diverse | LUI 0.5.0 | 91.17 | 15.02 | 57,394 | 17.45 | 17.77 | 8.64 |
| Diverse | discord.js | 110.31 | 26.94 | 91,785 | 85.95 | 88.92 | 69.62 |
| Diverse | discord.js / no messages cached | 100.44 | 23.84 | 88,118 | 86.06 | 88.99 | 70.16 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.4.0 | 149.89 | 0.00 | 14.34 |
| LUI 0.5.0 | 148.46 | 0.00 | 14.39 |
| discord.js | 577.45 | 0.00 | 70.91 |
| discord.js / no messages cached | 575.81 | 0.00 | 70.86 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Diverse | 32,768 | 4,096 | 8 | burst | 1338.05 | `57199de5eaee64ce6e069999602c4596c3abb643ec32f6b82dc05e79478c30ea` |

* Host `776c47598762153cb8a598648045fadd7092b4c50dc34df51796e70c5e3b5bdb`
* Runtime `8760780e3dcf24fd2f540947647f9591a7193622fd9c08d30d710e81e443255b`
* Previous archive `c4689cb77a93afa688e76c84bbaffa10529e687d046cfc7f512713b1fc6abaaf`
* Previous host `63f144ebb824190687d4e201b96a27c0b9e82dc395dd55b5b1bfbf8232177c3d`
* Previous runtime `97e28affbe4b048f98797038ec615ed294ecfad6be0e03cc2c7e3f589d494979`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
