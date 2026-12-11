# Verified workstation scoped qualification

Latest bounded producer: [closing responses and published profile](PUBLISHED-WORKSTATION-QUALIFICATION.md),
source `08db766`. The following earlier receipts remain historical scoped evidence.

Frozen V7 and the original `32a60c9` access-token component remain independent.
The corrected public-wrapper SDK at `23975fa16cd0d0ab1d27651403595cfc6cb90025`
passes its declared synthetic profile; its exact package and public consumed-path
evidence are [sealed separately](WORKSTATION-WRAPPER-QUALIFICATION.md).
CAD intake admission remains a separate review and application qualification.
The earlier `1d2e093` native/provider results below remain retained, but its public
wrapper import was blocked by the correctly enforced module-purity rule. The
original fixture used the raw service and missed that import; the new fixture
requires the public wrapper for all producer and recipient cases.
The first packaged candidate `cb4b554`
remains rejected after full runtime ASan found `PG-QUEUE-DEADLINE-LIFETIME-01`.
This record separates compiler/component evidence, actual host execution, package
evidence and application/operational qualification.

## PostgreSQL lifetime successor and historical SDK

[Run 48552132123](https://github.com/gmoddev/LUI/actions/runs/48552132123)
completed successfully for both Release and ASan/UBSan. The exact receipt and
raw-report hashes are [VerifiedWorkstation-20261210.json](evidence/VerifiedWorkstation-20261210.json).

| Check | Release | ASan/UBSan |
| --- | --- | --- |
| Affected existing native CTest processes | 12 passed; 0 failed/skipped | 12 passed; 0 failed/skipped |
| Public PostgreSQL cases and strict/generated declarations | 16 passed | 16 passed |
| Actual synthetic host/guarded database cases | 19 passed | 19 passed |
| Owned native resources at exit | 0 in every host case and public cohort | 0 in every host case and public cohort |
| Isolated packaged recipient | 19 passed | Release artifact only |

That earlier artifact is `VerifiedWorkstation-Release/build/VerifiedWorkstationSdk.tar.gz`:

- Source: `1d2e0939d6868c94a4fb0d0dbe83c845452a6a28`.
- Archive: `624643f03f66f378993959bea58a9df9dd2f25eb6a8b410483f45dbd10f2cf0c`, 6,060,920 bytes.
- Manifest: `44dbdecf1c7cd90efd8d18ecbe646764386d9c8c89c70a8516e305cf12520c12`.
- All 74 declared file hashes and the exact 75-file archive closure including its
  manifest were independently verified, including path/link safety.
- Headless host: `68fa9b8b0c6ff6cfa72ebaa4e7b5316347083861203bb7113f0a75579fcc37d6`.
- Runtime: `97b965f6803abe674d7d531958f5201b51fcd9fb7f01aa231ddf2cb9ffc4e732`.

The recipient uses the exact packaged binaries/modules with producer build and
private dependency paths moved aside, restricted PATH and no loader override.
The producer/recipient binary hashes match and the manifest remains unchanged.
Runtime prerequisites are the captured Ubuntu 24.04/glibc/libstdc++ and system
OpenSSL 3, Kerberos/LDAP/SASL dependency closure in the retained `ldd` inventory;
libpq 18.7 and LUI binaries are private package files. Source-build compilers,
CMake and .NET are not prebuilt execution requirements. Python/OpenSSL CLI are
external synthetic fixture provisioning tools, not additional runtime services.
This is isolated SDK staging on an existing runner, not a pristine OS claim.

The correction is the value copy in `32fea68`; no ABI, queue/connection budget,
timeout, transaction or uncertain-outcome semantics were changed. The added
`leased-executor-and-queued-work-lifetimes` case holds one normal transaction
while the other executor drains 32 bounded queries, then rolls back. This is
concurrent ownership coverage, not a deterministic old-interleaving reproduction.
The actual earlier full-runtime sanitizer red is retained. No production sleeps,
test hooks, sanitizer suppression or timeout waiver were introduced.

Adjacent review checked queue selection and predicates under the provider mutex,
local shared ownership before pop, protected cancel/close maps/flags, stable
transaction worker allocations and worker joins before queued work is released
outside the mutex. No second borrowed queue-field pattern was identified within
that scope. This is not TSan, exhaustive race analysis or platform/security
certification. The CAD review independently confirmed the original stack,
correction, adjacent ownership and exact successor package; application admission
does not follow automatically from that producer review.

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

The `cb4b5544c32283ae1cf45ee2dbaebc366fd4241f` Release job in run 48549086541
passes 12 affected CTest processes, 19 actual transport/guarded-DB cases, the
15-case public PostgreSQL cohort, staging and the same 19 packaged recipient
cases. Its 74-file/6,060,539-byte archive is
`42d69ea8d85a3328121c2df94dbfd2f79f21fc0d0557cfd3b9876318f5432b8d`;
manifest `6e131ad1b3e445825a2fa2562ffe9b4bdb6b68f5530e8b69bfdd311b4ad6f965`.
Every archive member was independently rehashed. The recipient ran with producer
build/private-dependency paths moved away, restricted PATH, no loader override,
matching producer/recipient binary hashes and unchanged manifest. This is an
existing Ubuntu runner, not a pristine OS.

Those passes remain historical scoped evidence. They do not override the later
completed full runtime sanitizer finding in run 48547988856 at `f40cf5e`:
`Worker::Run` borrows a queued Work's deadline by reference across the timed
condition-variable wait's mutex unlock; another executor can retire that Work.
The original ASan report digest and relevant frames are retained in
`evidence/VerifiedWorkstation-20261210/PostgreSQLLifetimeFinding.json`.
`32fea68` copies the deadline under the mutex before waiting. The corrected
successor's native, public/guarded database, sanitizer and recipient results are
sealed above; the original failed result and rejected archive remain unchanged.

Frozen V7 source contains the same queue-wait pattern. Its bytes and original
results are unchanged; no native reproduction against V7 was performed. This is
a newly identified shared PostgreSQL provider dependency, so prior passes cannot
support new provider admission for those affected bytes. It does not attribute a
presentation or historical latency finding to this defect.

The sanitizer expiry case separately showed that its one-second token could
expire during checker/host startup. Minting after Ready, followed by successful
native Inspect/Capture before delayed release, fixes that fixture sequencing.
Expired initial intake still fails and cannot count as an after-wait expiry pass.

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

## Remaining consumer and deployment gates

CAD must review its prerequisites and explicitly admit the narrow synthetic
profile, then qualify actual authenticated read/note, approved local links,
least-privilege audit roles, policy/eligibility, mandatory audit, expiry/revocation
and byte-release behavior through this exact SDK. The producer exports no
amr/acr, password ceremony, MFA or phishing-resistant assurance. Certificate
possession and token acceptance cannot supply stronger application assurance.
No CAD milestone, listener or operational deployment is admitted by this receipt.

The single-authoritative-writer and conservative fixed-eligibility deadline
restrictions remain mandatory. Fresh native session checks do not refresh an
already serialized CAD `Context.Now`. Real issuer registration, device/credential
custody, production revocation/time provenance, deployment identity/provisioning,
cross-process writers and operational readiness remain independently open.
Presentation performance and historical headless latency findings remain unchanged.
