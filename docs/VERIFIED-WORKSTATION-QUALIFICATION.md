# Verified workstation qualification progress

Frozen V7 and the original `32a60c9` access-token component remain independent.
The successor under `identity-sessions` is not admitted for CAD network intake.
This record separates compiler/component evidence, actual host execution, package
evidence and application/operational qualification.

## Retained attempts

The original `b540bd8` host compile failed because the pinned Asio timer API does
not expose the requested error-code overload. Its original compiler diagnostic
is retained in `evidence/VerifiedWorkstation-20261210/BuildFailure.txt`.

Subsequent failed actual-host receipts are retained in the same directory as
`Run<id>.json`. Each binds its exact source and the downloaded original report
digest. They remain failures:

| Run | Source | Finding |
| --- | --- | --- |
| 48535479671 | 54977ce | First callback fixture incorrectly used nonexistent `task.wait`. |
| 48536562173 | e588d44 | Bounded diagnostic successor; no host acceptance. |
| 48541250162 | d7bc50d | Actual control request reached the fixture; its default HTTP/1.0 response was incompatible with the existing HTTP/1.1 parser. |
| 48544303406 | 416ef6e | HTTP 200 and native Submitted/87 bytes; fixture then called nonexistent server `Stop` during shutdown, exiting 1 with zero native resources. |
| 48545242996 | 036489f | Fixed cleanup markers confirm lease/context close and service stop request before the same fixture server-call failure. |
| 48545463210 | bfb87b2 | New pre-execution type check refused the fixture's optional-value/multiple-return usage; no request was executed. |

The fixes use the existing `task.delay`, HTTP/1.1 and `HttpServer:Close` contracts.
Provider callbacks also exposed a real consumed-path limitation: synchronous
`Route` has no deferred responder. `RouteAsync` adds a one-response callback to
the same existing HTTP dispatch/serializer/session machinery. It retains the
native protected-release requirement; it does not add a second listener stack.

## Evidence boundaries

The PostgreSQL-enabled host compiles at `416ef6e`; its nine affected existing
CTest processes pass. Component Release and sanitizer checks also pass there.
These results do not exercise guarded SQL against a database or establish actual
runtime sanitizer ownership.

Local declaration preflight at the `98f76f4` source closure passes both normal
and guarded database fixtures with zero diagnostics. The checker was extracted
from the hash-verified frozen Windows V7 archive into a task-owned directory,
with original files untouched. It runs without compiler installation or visible
UI. This is a prebuilt checker/source compatibility check on an existing
development host; it is not a successor SDK recipient pass.

The preflight also demonstrates why provider selection must capture the typed
native service object once: dynamic `GetService` strings do not satisfy the
literal-name declaration contract. `PostgreSQL.Open` retains the passed provider
for every subsequent pool/transaction operation. Ordinary two-argument Open
remains compatible.

The current cloud workflow runs an exact PostgreSQL image already used by the
foundation profile, bounded to one CPU/512 MiB/128 PIDs, and extracts the existing
hash-pinned private client packages without installation. It attempts actual
TLS/host negatives, confirmed SQL-wait expiry/revocation/cancellation, deferred
COMMIT expiry/Unknown, independent audit-provider availability and the existing
public PostgreSQL conformance suite. Release and ASan/UBSan are separate jobs;
failure in either is retained. No CAD-owned database or physical worker is used.

The generic two-provider fixture does not establish CAD audit-role least
privilege. That requires the application owner's fixed `cad_audit` role,
closed-literal audit transaction path and denied-read/write/role-switch controls.
It also does not establish issuer-to-local-actor linkage or authorization.

## Required next receipts

1. Clean actual host acceptance, including positive response, known revocation,
   unavailable status, expiry, authority invalidation and normal retirement.
2. Guarded database and uncertain-COMMIT results with confirmed wait attribution,
   separate audit-provider completion and zero retained owned resources.
3. Actual runtime ASan/UBSan checks, plus existing public PostgreSQL conformance
   and generated declarations on the exact consumed source closure.
4. A sealed successor SDK and recipient run using its own modules/binaries while
   producer build/private dependency paths are unavailable. Existing host/system
   prerequisites must be explicit; no pristine OS claim is made.
5. Independent API/package admission review before CAD consumes the successor;
   then the bounded CAD read/note, link/policy/audit and expiry/uncertain-outcome
   regressions using the admitted producer.

The single-authoritative-writer and conservative fixed-eligibility deadline
restrictions remain mandatory. Fresh native session checks do not refresh an
already serialized CAD `Context.Now`. Real issuer registration, device/credential
custody, production revocation/time provenance, deployment identity/provisioning,
cross-process writers and operational readiness remain independently open.
Presentation performance and historical headless latency findings remain unchanged.
