# Discord client measurements on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

1,656,704 measured events across 80 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Windows05.json) · [Summary CSV](Windows05.csv) · [Method and reproduction](../../Speed05.md)

## Throughput and handler latency

Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.4.0 | 83,351 | 81,205–90,649 | 0.059 | 0.086 | 0.107 |
| Small | LUI 0.5.0 | 87,135 | 86,029–89,897 | 0.054 | 0.082 | 0.099 |
| Small | discord.js | 62,468 | 60,629–63,772 | 0.076 | 0.110 | 0.171 |
| Small | discord.js / no messages cached | 64,624 | 62,636–67,164 | 0.075 | 0.104 | 0.150 |
| Embed | LUI 0.4.0 | 69,000 | 67,269–74,861 | 0.074 | 0.117 | 0.176 |
| Embed | LUI 0.5.0 | 81,382 | 79,584–82,387 | 0.061 | 0.090 | 0.106 |
| Embed | discord.js | 51,570 | 49,927–53,494 | 0.096 | 0.137 | 0.266 |
| Embed | discord.js / no messages cached | 53,905 | 51,083–54,578 | 0.097 | 0.135 | 0.196 |
| Guild | LUI 0.4.0 | 59,196 | 56,819–61,498 | 0.092 | 0.143 | 0.186 |
| Guild | LUI 0.5.0 | 71,111 | 68,742–78,259 | 0.071 | 0.111 | 0.138 |
| Guild | discord.js | 47,008 | 45,100–49,450 | 0.112 | 0.157 | 0.221 |
| Guild | discord.js / no messages cached | 49,502 | 48,811–50,581 | 0.108 | 0.148 | 0.206 |
| Paced | LUI 0.4.0 | 499.97 | 499.97–499.99 | 0.117 | 0.163 | 0.206 |
| Paced | LUI 0.5.0 | 499.98 | 499.96–499.99 | 0.105 | 0.138 | 0.181 |
| Paced | discord.js | 499.98 | 499.98–499.98 | 0.165 | 0.226 | 0.335 |
| Paced | discord.js / no messages cached | 499.97 | 499.97–499.99 | 0.163 | 0.221 | 0.331 |
| Reply | LUI 0.4.0 | 20.00 | 20.00–20.00 | 0.085 | 0.129 | 0.151 |
| Reply | LUI 0.5.0 | 20.00 | 20.00–20.00 | 0.089 | 0.134 | 0.161 |
| Reply | discord.js | 20.00 | 20.00–20.00 | 0.155 | 0.302 | 0.345 |
| Reply | discord.js / no messages cached | 20.00 | 20.00–20.00 | 0.151 | 0.282 | 0.348 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.4.0 | 85.39 | 10.25 | 40,327 | 16.87 | 16.87 | 7.99 |
| Small | LUI 0.5.0 | 85.01 | 9.78 | 38,478 | 16.88 | 16.90 | 8.07 |
| Small | discord.js | 103.72 | 16.45 | 69,077 | 92.56 | 104.72 | 76.91 |
| Small | discord.js / no messages cached | 94.33 | 14.78 | 56,956 | 84.44 | 87.35 | 68.31 |
| Embed | LUI 0.4.0 | 92.91 | 13.35 | 49,248 | 16.70 | 17.43 | 7.93 |
| Embed | LUI 0.5.0 | 85.36 | 10.49 | 41,338 | 17.14 | 17.16 | 8.29 |
| Embed | discord.js | 107.03 | 20.74 | 85,925 | 109.00 | 148.03 | 91.79 |
| Embed | discord.js / no messages cached | 94.44 | 17.88 | 68,078 | 86.48 | 89.12 | 70.42 |
| Guild | LUI 0.4.0 | 88.86 | 15.26 | 57,960 | 16.62 | 17.04 | 7.79 |
| Guild | LUI 0.5.0 | 96.64 | 13.59 | 47,526 | 17.23 | 17.32 | 8.39 |
| Guild | discord.js | 104.87 | 22.17 | 79,460 | 84.94 | 87.28 | 68.45 |
| Guild | discord.js / no messages cached | 103.85 | 20.98 | 74,422 | 84.92 | 87.41 | 68.56 |
| Paced | LUI 0.4.0 | 1.09 | 21.88 | 104,802 | 14.64 | 14.70 | 5.71 |
| Paced | LUI 0.5.0 | 1.49 | 29.69 | 91,636 | 14.63 | 14.63 | 5.68 |
| Paced | discord.js | 3.67 | 73.44 | 288,066 | 72.56 | 85.77 | 60.48 |
| Paced | discord.js / no messages cached | 3.36 | 67.19 | 272,628 | 77.95 | 85.82 | 66.90 |
| Reply | LUI 0.4.0 | 1.17 | 585.94 | 1,989,000 | 14.35 | 14.37 | 5.39 |
| Reply | LUI 0.5.0 | 1.24 | 618.49 | 2,126,502 | 14.31 | 14.37 | 5.41 |
| Reply | discord.js | 3.84 | 1920.57 | 6,619,288 | 64.55 | 83.72 | 38.74 |
| Reply | discord.js / no messages cached | 3.25 | 1627.60 | 6,579,387 | 66.92 | 84.07 | 53.26 |

## Ping to Pong

Milliseconds from the synthetic Gateway send to the HTTP peer receiving the request headers and to the client receiving the successful REST result. Both use a real HTTP connection on loopback.

| Client | HTTP p50 | HTTP p95 | HTTP p99 | Result p50 | Result p95 | Result p99 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| LUI 0.4.0 | 0.699 | 0.976 | 1.113 | 0.875 | 1.165 | 1.334 |
| LUI 0.5.0 | 0.731 | 1.016 | 1.129 | 0.912 | 1.216 | 1.337 |
| discord.js | 1.196 | 1.764 | 1.901 | 1.619 | 2.323 | 2.555 |
| discord.js / no messages cached | 1.217 | 1.708 | 1.914 | 1.614 | 2.229 | 2.618 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.4.0 | 150.16 | 0.00 | 14.32 |
| LUI 0.5.0 | 148.06 | 0.00 | 14.34 |
| discord.js | 576.51 | 0.00 | 70.84 |
| discord.js / no messages cached | 574.87 | 0.00 | 70.81 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Small | 32,768 | 4,096 | 8 | burst | 180.64 | `865dbc38e9ce7e483941aa239089e816082abe62e8f65227e581c35d46fae9d0` |
| Embed | 32,768 | 4,096 | 8 | burst | 2010.64 | `429dd035d357371bcb48b48a00d708fc5cbc0940122d9a88e88b76137847bf90` |
| Guild | 32,768 | 4,096 | 8 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |
| Paced | 5,000 | 1,000 | 4 | 500 | 1032.00 | `6506e89a419006d87ab276fed66d9b2eea75cae2baa95a82eb16b3d880a37213` |
| Reply | 240 | 40 | 1 | 20 | 174.52 | `0e5d832c2585c37937da25f97fb18141db2a08a6f3b2cf106bccb6bd4ab86e6c` |

* Host `776c47598762153cb8a598648045fadd7092b4c50dc34df51796e70c5e3b5bdb`
* Runtime `8760780e3dcf24fd2f540947647f9591a7193622fd9c08d30d710e81e443255b`
* Previous archive `c4689cb77a93afa688e76c84bbaffa10529e687d046cfc7f512713b1fc6abaaf`
* Previous host `63f144ebb824190687d4e201b96a27c0b9e82dc395dd55b5b1bfbf8232177c3d`
* Previous runtime `97e28affbe4b048f98797038ec615ed294ecfad6be0e03cc2c7e3f589d494979`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
