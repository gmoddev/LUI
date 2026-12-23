# Discord client measurements on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

1,656,704 measured events across 80 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Windows.json) · [Summary CSV](Windows.csv) · [Method and reproduction](../README.md)

## Throughput and handler latency

Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Small | LUI earlier | 18,440 | 18,053–18,750 | 0.233 | 0.416 | 0.480 |
| Small | LUI 0.3.0 | 36,082 | 34,051–37,530 | 0.120 | 0.204 | 0.245 |
| Small | discord.js | 64,041 | 62,854–65,946 | 0.076 | 0.107 | 0.148 |
| Small | discord.js / no messages cached | 66,462 | 62,895–68,380 | 0.074 | 0.102 | 0.141 |
| Embed | LUI earlier | 8,921 | 8,886–8,986 | 0.497 | 0.879 | 0.990 |
| Embed | LUI 0.3.0 | 26,475 | 25,003–27,322 | 0.161 | 0.291 | 0.345 |
| Embed | discord.js | 51,538 | 50,342–53,140 | 0.097 | 0.137 | 0.273 |
| Embed | discord.js / no messages cached | 53,817 | 53,509–55,551 | 0.097 | 0.133 | 0.198 |
| Guild | LUI earlier | 3,950 | 3,903–3,999 | 1.141 | 2.003 | 2.182 |
| Guild | LUI 0.3.0 | 19,632 | 19,564–19,859 | 0.216 | 0.398 | 0.465 |
| Guild | discord.js | 47,761 | 46,810–48,630 | 0.110 | 0.152 | 0.235 |
| Guild | discord.js / no messages cached | 49,714 | 48,959–50,717 | 0.108 | 0.146 | 0.212 |
| Paced | LUI earlier | 499.98 | 499.98–499.99 | 0.730 | 1.241 | 1.286 |
| Paced | LUI 0.3.0 | 499.98 | 499.97–499.98 | 0.223 | 0.341 | 0.383 |
| Paced | discord.js | 499.98 | 499.96–499.99 | 0.167 | 0.228 | 0.340 |
| Paced | discord.js / no messages cached | 499.99 | 499.97–499.99 | 0.163 | 0.223 | 0.331 |
| Reply | LUI earlier | 20.00 | 20.00–20.00 | 0.141 | 0.174 | 0.199 |
| Reply | LUI 0.3.0 | 20.00 | 20.00–20.00 | 0.108 | 0.152 | 0.174 |
| Reply | discord.js | 20.00 | 20.00–20.00 | 0.158 | 0.302 | 0.365 |
| Reply | discord.js / no messages cached | 20.00 | 20.00–20.00 | 0.154 | 0.295 | 0.374 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | LUI earlier | 97.25 | 52.93 | 197,842 | 14.91 | 14.91 | 6.41 |
| Small | LUI 0.3.0 | 98.50 | 27.42 | 101,149 | 16.23 | 16.57 | 8.02 |
| Small | discord.js | 101.33 | 15.74 | 57,740 | 84.45 | 87.61 | 68.17 |
| Small | discord.js / no messages cached | 107.56 | 16.45 | 54,992 | 84.44 | 87.25 | 68.64 |
| Embed | LUI earlier | 98.42 | 110.39 | 410,880 | 14.71 | 15.02 | 6.25 |
| Embed | LUI 0.3.0 | 96.93 | 37.91 | 139,346 | 16.23 | 16.62 | 7.72 |
| Embed | discord.js | 107.34 | 20.74 | 86,469 | 108.47 | 148.08 | 91.41 |
| Embed | discord.js / no messages cached | 98.44 | 18.36 | 67,876 | 86.22 | 89.00 | 69.91 |
| Guild | LUI earlier | 99.08 | 251.53 | 929,243 | 14.89 | 14.98 | 6.47 |
| Guild | LUI 0.3.0 | 98.42 | 50.31 | 186,544 | 16.41 | 16.52 | 7.88 |
| Guild | discord.js | 121.49 | 25.51 | 83,459 | 91.42 | 109.08 | 74.56 |
| Guild | discord.js / no messages cached | 95.05 | 19.07 | 73,710 | 85.22 | 87.58 | 68.83 |
| Paced | LUI earlier | 14.61 | 292.19 | 1,072,699 | 12.76 | 12.78 | 4.25 |
| Paced | LUI 0.3.0 | 3.52 | 70.31 | 284,448 | 14.26 | 14.40 | 5.65 |
| Paced | discord.js | 4.76 | 95.31 | 283,260 | 72.81 | 86.14 | 60.62 |
| Paced | discord.js / no messages cached | 5.08 | 101.56 | 269,512 | 68.87 | 85.64 | 52.78 |
| Reply | LUI earlier | 1.43 | 716.15 | 2,406,544 | 12.52 | 12.52 | 4.05 |
| Reply | LUI 0.3.0 | 0.78 | 390.62 | 2,034,803 | 13.86 | 13.89 | 5.30 |
| Reply | discord.js | 3.98 | 1985.68 | 6,894,409 | 73.44 | 83.60 | 67.39 |
| Reply | discord.js / no messages cached | 3.78 | 1888.02 | 6,758,328 | 73.25 | 83.79 | 67.39 |

## Ping to Pong

Milliseconds from the synthetic Gateway send to the HTTP peer receiving the request headers and to the client receiving the successful REST result. Both use a real HTTP connection on loopback.

| Client | HTTP p50 | HTTP p95 | HTTP p99 | Result p50 | Result p95 | Result p99 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| LUI earlier | 9.675 | 16.264 | 17.092 | 9.881 | 16.479 | 17.323 |
| LUI 0.3.0 | 0.710 | 0.958 | 1.098 | 0.890 | 1.157 | 1.312 |
| discord.js | 1.213 | 1.729 | 1.928 | 1.618 | 2.304 | 2.683 |
| discord.js / no messages cached | 1.222 | 1.721 | 1.925 | 1.612 | 2.253 | 2.623 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI earlier | 125.50 | 0.00 | 13.04 |
| LUI 0.3.0 | 150.76 | 0.00 | 13.87 |
| discord.js | 576.48 | 0.00 | 70.81 |
| discord.js / no messages cached | 572.89 | 0.00 | 70.81 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Small | 32,768 | 4,096 | 8 | burst | 180.64 | `865dbc38e9ce7e483941aa239089e816082abe62e8f65227e581c35d46fae9d0` |
| Embed | 32,768 | 4,096 | 8 | burst | 2010.64 | `429dd035d357371bcb48b48a00d708fc5cbc0940122d9a88e88b76137847bf90` |
| Guild | 32,768 | 4,096 | 8 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |
| Paced | 5,000 | 1,000 | 4 | 500 | 1032.00 | `6506e89a419006d87ab276fed66d9b2eea75cae2baa95a82eb16b3d880a37213` |
| Reply | 240 | 40 | 1 | 20 | 174.52 | `0e5d832c2585c37937da25f97fb18141db2a08a6f3b2cf106bccb6bd4ab86e6c` |

* Host `375be554f08c30a214b6eadd241044231713d89699ab0bd537ad3d39b0505fb4`
* Runtime `ad0111a56e0071c366e4973f2a1d3558665907805c8acef2f65ed85eeb225d20`
* Previous archive `9a04b4f4029eab6515d9812288ab86bd14f9f5e9bd9512187ecb62b96ab97c43`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
