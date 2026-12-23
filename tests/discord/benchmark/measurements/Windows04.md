# Discord client measurements on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

1,656,704 measured events across 80 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Windows04.json) · [Summary CSV](Windows04.csv) · [Method and reproduction](../README.md)

## Throughput and handler latency

Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.3.0 | 34,740 | 34,230–38,117 | 0.122 | 0.214 | 0.257 |
| Small | LUI 0.4.0 | 92,858 | 74,952–93,528 | 0.050 | 0.080 | 0.099 |
| Small | discord.js | 61,798 | 60,901–62,497 | 0.076 | 0.109 | 0.176 |
| Small | discord.js / no messages cached | 65,021 | 63,555–65,426 | 0.075 | 0.104 | 0.145 |
| Embed | LUI 0.3.0 | 25,123 | 24,878–25,365 | 0.173 | 0.307 | 0.362 |
| Embed | LUI 0.4.0 | 66,877 | 65,917–68,603 | 0.076 | 0.121 | 0.189 |
| Embed | discord.js | 51,122 | 50,407–53,944 | 0.098 | 0.142 | 0.236 |
| Embed | discord.js / no messages cached | 53,925 | 51,118–54,899 | 0.097 | 0.134 | 0.198 |
| Guild | LUI 0.3.0 | 18,950 | 18,373–19,470 | 0.222 | 0.421 | 0.484 |
| Guild | LUI 0.4.0 | 59,941 | 59,589–63,491 | 0.090 | 0.138 | 0.179 |
| Guild | discord.js | 46,926 | 46,543–49,307 | 0.110 | 0.152 | 0.247 |
| Guild | discord.js / no messages cached | 49,809 | 49,257–50,792 | 0.108 | 0.144 | 0.210 |
| Paced | LUI 0.3.0 | 499.97 | 499.97–499.98 | 0.221 | 0.337 | 0.380 |
| Paced | LUI 0.4.0 | 499.98 | 499.97–499.98 | 0.118 | 0.160 | 0.200 |
| Paced | discord.js | 499.97 | 499.96–499.98 | 0.165 | 0.225 | 0.330 |
| Paced | discord.js / no messages cached | 499.97 | 499.96–499.97 | 0.163 | 0.223 | 0.346 |
| Reply | LUI 0.3.0 | 20.00 | 20.00–20.00 | 0.106 | 0.149 | 0.172 |
| Reply | LUI 0.4.0 | 20.00 | 20.00–20.00 | 0.085 | 0.121 | 0.140 |
| Reply | discord.js | 20.00 | 20.00–20.00 | 0.155 | 0.296 | 0.333 |
| Reply | discord.js / no messages cached | 20.00 | 20.00–20.00 | 0.151 | 0.272 | 0.361 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.3.0 | 94.14 | 26.70 | 105,027 | 16.16 | 16.54 | 7.96 |
| Small | LUI 0.4.0 | 102.33 | 11.21 | 36,968 | 16.85 | 16.87 | 8.00 |
| Small | discord.js | 104.25 | 16.93 | 69,936 | 92.31 | 104.37 | 76.27 |
| Small | discord.js / no messages cached | 101.31 | 15.50 | 56,846 | 84.70 | 87.44 | 68.35 |
| Embed | LUI 0.3.0 | 99.41 | 39.58 | 147,572 | 16.26 | 16.59 | 7.72 |
| Embed | LUI 0.4.0 | 94.14 | 14.07 | 50,678 | 16.81 | 17.38 | 8.06 |
| Embed | discord.js | 116.50 | 22.41 | 79,102 | 96.32 | 117.72 | 79.56 |
| Embed | discord.js / no messages cached | 95.34 | 18.12 | 68,362 | 86.94 | 89.46 | 70.30 |
| Guild | LUI 0.3.0 | 99.33 | 51.74 | 194,674 | 16.27 | 16.38 | 7.76 |
| Guild | LUI 0.4.0 | 96.69 | 16.21 | 57,394 | 16.73 | 17.07 | 7.88 |
| Guild | discord.js | 120.56 | 25.75 | 92,016 | 98.35 | 132.45 | 80.39 |
| Guild | discord.js / no messages cached | 101.62 | 20.50 | 73,808 | 85.18 | 87.72 | 68.75 |
| Paced | LUI 0.3.0 | 3.75 | 75.00 | 281,716 | 14.13 | 14.37 | 5.50 |
| Paced | LUI 0.4.0 | 1.79 | 35.94 | 105,436 | 14.68 | 14.74 | 5.74 |
| Paced | discord.js | 3.20 | 64.06 | 279,564 | 72.47 | 86.00 | 60.58 |
| Paced | discord.js / no messages cached | 3.28 | 65.62 | 277,016 | 77.86 | 86.02 | 67.17 |
| Reply | LUI 0.3.0 | 0.91 | 455.73 | 2,005,959 | 13.85 | 13.89 | 5.28 |
| Reply | LUI 0.4.0 | 1.24 | 618.49 | 1,989,766 | 14.29 | 14.34 | 5.37 |
| Reply | discord.js | 3.78 | 1888.02 | 6,836,448 | 73.66 | 83.87 | 67.33 |
| Reply | discord.js / no messages cached | 3.71 | 1855.47 | 6,412,078 | 60.13 | 83.47 | 38.15 |

## Ping to Pong

Milliseconds from the synthetic Gateway send to the HTTP peer receiving the request headers and to the client receiving the successful REST result. Both use a real HTTP connection on loopback.

| Client | HTTP p50 | HTTP p95 | HTTP p99 | Result p50 | Result p95 | Result p99 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| LUI 0.3.0 | 0.697 | 0.978 | 1.054 | 0.878 | 1.178 | 1.263 |
| LUI 0.4.0 | 0.697 | 0.967 | 1.072 | 0.870 | 1.152 | 1.289 |
| discord.js | 1.227 | 1.736 | 1.945 | 1.626 | 2.261 | 2.691 |
| discord.js / no messages cached | 1.211 | 1.654 | 1.867 | 1.596 | 2.173 | 2.550 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.3.0 | 149.43 | 0.00 | 13.84 |
| LUI 0.4.0 | 150.01 | 0.00 | 14.32 |
| discord.js | 573.74 | 0.00 | 70.83 |
| discord.js / no messages cached | 576.36 | 0.00 | 70.74 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Small | 32,768 | 4,096 | 8 | burst | 180.64 | `865dbc38e9ce7e483941aa239089e816082abe62e8f65227e581c35d46fae9d0` |
| Embed | 32,768 | 4,096 | 8 | burst | 2010.64 | `429dd035d357371bcb48b48a00d708fc5cbc0940122d9a88e88b76137847bf90` |
| Guild | 32,768 | 4,096 | 8 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |
| Paced | 5,000 | 1,000 | 4 | 500 | 1032.00 | `6506e89a419006d87ab276fed66d9b2eea75cae2baa95a82eb16b3d880a37213` |
| Reply | 240 | 40 | 1 | 20 | 174.52 | `0e5d832c2585c37937da25f97fb18141db2a08a6f3b2cf106bccb6bd4ab86e6c` |

* Host `63f144ebb824190687d4e201b96a27c0b9e82dc395dd55b5b1bfbf8232177c3d`
* Runtime `97e28affbe4b048f98797038ec615ed294ecfad6be0e03cc2c7e3f589d494979`
* Previous archive `f3930bb30afd3a8bdf6142c73f554cdb518cbc6ae9c8b7de7c594c5985315d2a`
* Previous host `375be554f08c30a214b6eadd241044231713d89699ab0bd537ad3d39b0505fb4`
* Previous runtime `ad0111a56e0071c366e4973f2a1d3558665907805c8acef2f65ed85eeb225d20`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
