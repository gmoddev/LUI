# Headless service lifecycle and resource budgets

The optional service mode extends the existing headless owner pump and native retirement path. It introduces no presentation dependency, alternate scheduler or application server. [Service](../libraries/Service/README.md) supplies public readiness, stop and stopping notification. [PostgreSQL](../libraries/PostgreSQL/README.md) uses the existing owned-service ABI. Implementation evidence and admissions are recorded separately in [the campaign report](INFRASTRUCTURE-IMPLEMENTATION.md).

## Lifetime and supervision

Existing invocations keep their 30-second default and exit when work ends. Positive uint64 `--timeout-ms` values replace the old one-hour ceiling. Service mode requires the Service host declaration and `HostServices`, stays alive while idle, and defaults to `--timeout-ms 0` (no timer-imposed lifetime). Finite lifetimes saturate safely at the steady clock's representable horizon. Normal finite identifier/address-space limits still exist; no runtime can promise infinite resource identities.

`Service.Ready()` is explicit application readiness. `Service.Stop()`, SIGINT/SIGTERM, or a finite lifetime deadline start drain. Signal handlers only set a flag; owner observation is bounded by `--poll-ms` (default 16, existing maximum 1000). New listener/raw TCP/WebSocket dial admission stops, idle/incomplete HTTP sessions close, and admitted HTTP handlers/responses can finish. Closed retained handles consume lifetime credits without masquerading as active work. Stopping callbacks may issue bounded cleanup operations through existing APIs. They must stop scheduling background work and close long-lived sockets/leases. `task.delay` retains its existing non-cancellable callback contract; a long future timer can keep drain pending until the host deadline. A cancellable timer API remains a follow-up rather than a second scheduler.

`--shutdown-timeout-ms` defaults to 30000 and must be positive. At that deadline the runtime cancels remaining work and begins deterministic teardown, then pumps its existing native retirement window (up to two seconds). Exit is 0 for requested clean stop, 124 for lifetime/drain timeout, 130 for observed interrupt, and 1 for failure/incomplete native cleanup. Native retirement never force-unloads running provider code. Use an OS supervisor with an outer termination deadline and restart policy. Windows TerminateProcess cannot deliver graceful cleanup; use a supervisor capable of supported console control or an application stop request. A Windows SCM dispatcher and systemd notify/watchdog integration have not been implemented.

A deployment can use a reviewed systemd `Type=simple` unit with an absolute ExecStart, an explicit working directory/credential profile, `KillSignal=SIGTERM`, `TimeoutStopSec` longer than the configured drain plus retirement window, and its chosen Restart policy. This document does not install or change a machine-wide unit. An application should report database readiness only after a successful query; creating a logical pool is insufficient.

Service stderr contains JSON lifecycle/advisory records with fixed `System`/`Code` fields and a numerical `ResourceSnapshot` before teardown. Application development prints and the compatibility exit line remain separate. Profile paths, SQL, server messages and credentials do not enter framework error records. Bootstrap/argument failures retain fixed CLI diagnostics. Readiness and capacity are distinct facts.

`--resource-sample-ms 1..60000` optionally emits numeric `ResourceSample` records during service execution. It is off by default and requires service mode. It reads existing network, WebSocket and native-domain ABI counters on the owner thread: retained roots, reservation credits, queued inbound/outbound bytes, pending sends/operations/requests, refusals, handles, sessions and leases. Reservation credits are distinct from actual byte occupancy and OS RSS. Sampling and diagnostic I/O have observer cost; measure them at the selected interval, drain stderr and retain that setting in workload reports. No Luau API or capability is added by this diagnostic option.

## Configurable network budgets

`Lui_ConfigureNetworkResourcesV1` is trusted-owner configuration once before entry/networking/HTTP or WebSocket policy configuration. It grants no capability and does not preallocate the configured capacity. Existing URL/endpoint policies remain conjunctive. HTTP v1 and WebSocket v1 retain their narrowing-only contracts; HTTP v2 explicitly uses the new client resource budgets. The ordinary shared runtime retains its compatibility defaults.

| Budget | Runtime compatibility default | Opt-in service profile |
| --- | ---: | ---: |
| Retained/admitted raw TCP roots | 64 | 256 |
| Hosted HTTP roots, aggregate/per server | 32 / 32 | 256 / 256 |
| Pending network operations | 128 | 2048 |
| TCP queued bytes per root | 256 KiB | 256 KiB |
| WebSocket roots | 8 | 256 |
| WebSocket message/frame bytes | 1 MiB / 1 MiB | 64 KiB / 64 KiB |
| WebSocket queued bytes/messages | 4 MiB / 16 | 256 KiB / 32 |
| WebSocket reservation credits | 128 MiB | 512 MiB |
| Hosted HTTP reservation credits | Original compatibility behavior | 2 GiB |
| HTTP client request roots | 32 (ordinary headless policy narrows to 8) | 128 |
| HTTP client reservation credits | 608 MiB (ordinary headless narrows to 64 MiB) | 1 GiB |

Explicit authored server MaxConnections remains honored. Without that option a resource-configured server inherits its operator per-server budget; compatibility servers retain the 16-root constructor default. High budgets are accepted with advisory warnings. You can raise them; doing so requires measuring occupancy, allocator/OS memory and overload under your actual workload. Accepting a number does not qualify that capacity.

`--network-budgets <path>` accepts a bounded JSON object with `SchemaVersion: 1` and any subset of the fields in `native/abi/LuiNetworkResources.h`. Omitted fields inherit the selected host profile. Unknown/duplicate keys, invalid numeric types, zero budgets and inconsistent totals fail before script entry. When omitted, per-server/frame budgets narrow automatically if their corresponding aggregate/message budget is narrowed.

~~~json
{
  "SchemaVersion": 1,
  "MaxTcpConnections": 1024,
  "MaxHttpConnections": 512,
  "MaxHttpConnectionsPerServer": 256,
  "MaxWebSocketConnections": 512,
  "MaxWebSocketReservedBytes": 1073741824,
  "MaxHttpReservedBytes": 4294967296,
  "MaxHttpClientRequests": 256,
  "MaxHttpClientReservedBytes": 2147483648
}
~~~

These are explicit allocation/admission credits, not an RSS quota. Counts, queue bytes, messages and aggregate credits all apply: raising only a count can still hit its byte budget. Hosted HTTP reserves `2*MaxRequestBytes + 2*MaxResponseBytes + 2 MiB` per retained session, allowing for body/wire copies, headers and dispatch storage. WebSocket credits preserve the legacy formula and add bounded delivery metadata above the legacy 16-message window. Raw dial admission includes pending logical dials; a dial can temporarily own the existing paired address-family socket attempts. Credits follow actual retained storage and asynchronous handler lifetime, including closed handles still retained by the application. TLS, kernel socket buffers, libpq and VM allocator memory have separate limits/behavior.

Raw TCP excess admission fails with the existing fixed network error before starting another logical dial; accepted excess sockets close before publication. Hosted HTTP excess connections are reset before a parser/session is allocated, so no HTTP 503 response is promised for an unadmitted connection. WebSocket credit exhaustion produces its existing fixed resource error or HTTP upgrade rejection. HTTP client admission uses existing fixed errors and counters. No unbounded waiting/allocation is substituted for a limit. PostgreSQL has its own bounded queue, transaction leases and `WouldBlock` behavior.

Remaining bounds are explicit: endpoint/listener/server/route counts, HTTP payload/parser limits and request count per keep-alive connection, owned native session/request/handle/result quotas, VM budgets, and signed network identifiers. They are not all generalized by this milestone. In particular, owned native quotas can limit PostgreSQL concurrency before a larger provider budget is reached. Raise those through a separately reviewed contract if the downstream workload demonstrates a blocker; do not silently remove them.

## Evidence boundaries

The immutable `tests/headless/ServicePreflight.py` remains the transport/scheduler baseline. `ServiceAttribution.py` transparently records the same probe with an explicit poll-interval override, client queue, connection and send-to-body components. The latter still includes network/parsing/owner work; it is not an isolated server or presentation measurement. The existing native HTTP policy benchmark supplies owner-pump/wake observations. Preserve original, failed and corrected measurements with hashes.

Focused conformance now includes resource layout/admission, raw TCP scaling, 100 simultaneous HTTP connections with an excess-connection rejection and admitted-response drain, 100 simultaneous WebSockets with close-handshake drain, lifecycle/cancellation and generated project declarations. Short loopback tests do not qualify authenticated sustained operation, CAD transactions, memory stability, Windows service-manager integration or presentation. PSAP-CAD remains the downstream transactional and sustained-service workload; no alternative domain application is introduced.
