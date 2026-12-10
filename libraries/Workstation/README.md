# Workstation

Development-only consumer of the optional native verified Linux workstation host.
This is a successor candidate, separate from frozen V7 and the earlier access-token
component. No downstream admission or operational identity claim follows from
building this library. See [the profile contract](../../docs/VERIFIED-WORKSTATION.md).

Declare the exact `Host.json`, vendor this module and Json with immutable module
pins, and configure the trusted host before application startup. Requests entering
an allowed native HTTPS route receive an opaque `Request.Context`. `Inspect`
returns the host-validated identity and current security time; it does not return
an application actor, authorization grant, token or private key.

`BeginAuthorityChange`, `CaptureOutput`, `CompleteAuthorityChange`, `ObserveRelease`
and `Stats` use the existing owned asynchronous native request contract. Keep each
returned `NativeRequest` for cancellation and close owned `NativeHandle` values.
Every operation accepts an empty native packet, never caller identity/device/time
or epoch flags. Only `Inspect`/`CaptureOutput`/`ObserveRelease` take the request's
context; completion takes the native change handle.

For the guarded database profile, begin one authority change, capture provisional
output for that same change **before** policy/projection, run the foreground and
mandatory audit phases, wait for native database quiescence, then complete that
same change. `WouldBlock` is not completion. Unknown COMMIT stays blocked pending
the application's original-identity receipt reconciliation and current authority
resolution. Rollback never revives older output. A captured lease cannot be reused.

Use `HttpServer:RouteAsync` for provider callbacks. Its `Respond` function admits
one reply for that live request; late or duplicate calls return false. Protected
reply data requires `Release = Lease`. Native final admission checks current
session, source freshness, time, authority and database quiescence at the actual
bounded TLS write. `Submitted` means local transport admission, not recipient
delivery. `Unknown` must not be retried as if nothing was sent.

The application still owns approved issuer/subject/client linkage, persisted
policy, eligibility, disclosure, durable audit and uncertain-outcome reconciliation.
No client payload may choose a database service/profile or supply a trusted actor.
