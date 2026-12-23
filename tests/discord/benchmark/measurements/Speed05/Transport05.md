# Discord client measurements on Windows x64

2026-12-23 UTC · AMD Ryzen 9 5900X 12-Core Processor · Windows-11-10.0.26200-SP0 · Node v22.17.0 · discord.js 14.28.1 · Python 3.12.6

786,432 measured events across 24 fresh client processes. Each cell is the median of 4 runs per client and workload. For percentiles, the median is taken across the run-level percentiles. All clients had to deliver every event in order within each shard.

[Raw trials and hashes](Transport05.json) · [Summary CSV](Transport05.csv) · [Method and reproduction](../../Speed05.md)

## Throughput and handler latency

Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.

Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.

| Workload | Client | Events/s | Run range | p50 | p95 | p99 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.4.0 | 87,255 | 83,309–90,115 | 0.056 | 0.085 | 0.104 |
| Small | LUI 0.5.0 | 85,988 | 79,875–87,020 | 0.055 | 0.083 | 0.102 |
| Embed | LUI 0.4.0 | 68,948 | 66,367–71,667 | 0.073 | 0.122 | 0.182 |
| Embed | LUI 0.5.0 | 80,653 | 79,096–84,076 | 0.062 | 0.090 | 0.107 |
| Guild | LUI 0.4.0 | 66,459 | 66,220–66,705 | 0.079 | 0.128 | 0.165 |
| Guild | LUI 0.5.0 | 72,129 | 70,910–73,451 | 0.071 | 0.110 | 0.137 |

## Client CPU and memory

CPU is a percentage of one logical processor summed across client threads. The process CPU counter advances in coarse increments on this machine. Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. Peak is the process high-water mark through the end of the measured stream, including startup.

| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Small | LUI 0.4.0 | 85.97 | 9.78 | 38,350 | 16.86 | 16.86 | 8.03 |
| Small | LUI 0.5.0 | 82.22 | 9.78 | 38,854 | 16.90 | 16.90 | 8.03 |
| Embed | LUI 0.4.0 | 96.70 | 13.83 | 48,716 | 16.77 | 17.47 | 8.06 |
| Embed | LUI 0.5.0 | 83.72 | 10.49 | 41,392 | 17.25 | 17.25 | 8.38 |
| Guild | LUI 0.4.0 | 91.74 | 13.83 | 51,343 | 16.68 | 17.04 | 7.89 |
| Guild | LUI 0.5.0 | 95.10 | 13.11 | 46,865 | 17.12 | 17.22 | 8.32 |

## Idle interval and startup

Each process idled for 2 seconds after a Gateway probe. Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. A zero CPU sample can reflect counter resolution.

| Client | Launch to idle ms | Idle CPU % | Idle working MiB |
| --- | ---: | ---: | ---: |
| LUI 0.4.0 | 147.02 | 0.00 | 14.40 |
| LUI 0.5.0 | 147.13 | 0.00 | 14.41 |

## Inputs

The wire hash covers uncompressed, framed messages in order, including warmup. The mean frame size covers measured messages. Each client received the same bytes per workload.

| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Small | 32,768 | 4,096 | 8 | burst | 180.64 | `865dbc38e9ce7e483941aa239089e816082abe62e8f65227e581c35d46fae9d0` |
| Embed | 32,768 | 4,096 | 8 | burst | 2010.64 | `429dd035d357371bcb48b48a00d708fc5cbc0940122d9a88e88b76137847bf90` |
| Guild | 32,768 | 4,096 | 8 | burst | 1033.64 | `c4e748ee2c3c5ae86029ef095122419bc645f9769338491c439387c25077bcc7` |

* Host `776c47598762153cb8a598648045fadd7092b4c50dc34df51796e70c5e3b5bdb`
* Runtime `8760780e3dcf24fd2f540947647f9591a7193622fd9c08d30d710e81e443255b`
* Previous archive `c4689cb77a93afa688e76c84bbaffa10529e687d046cfc7f512713b1fc6abaaf`
* Previous host `776c47598762153cb8a598648045fadd7092b4c50dc34df51796e70c5e3b5bdb`
* Previous runtime `8760780e3dcf24fd2f540947647f9591a7193622fd9c08d30d710e81e443255b`

This measures one client process at a time with an uncompressed loopback Gateway. It excludes Internet delay, TLS, audio and the sender’s CPU time. The single-guild burst rate includes waiting for the peer. Neither the burst rate nor the paced result predicts a live REST send rate.
