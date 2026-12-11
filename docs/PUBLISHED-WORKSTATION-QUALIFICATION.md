# Closing responses and published workstation profile

The corrected producer is source `08db766f9cc68afdb2a807bcd23c0763df92e2ea`,
with native implementation fixed at `1ed84b1` and subsequent fixture-only
corrections. [Run 48709620309](https://github.com/gmoddev/LUI/actions/runs/48709620309)
passes Release and ASan/UBSan. Raw report hashes, cases and exact package pins are
sealed in [PublishedWorkstation-20261210.json](evidence/PublishedWorkstation-20261210.json).
This is producer qualification; the physical fiber/CAD consumer still requires
its independent exact-package review and normal worker admission.

## Narrow implementation

`FeedHosted` previously incremented Requests inside a short-circuit close
expression. A valid first Connection: close left both Requests and ResponseSerial
at zero, so the async responder refused the first response as a duplicate. The
accepted request count now increments before evaluating the close conditions.
Duplicate and late responders remain refused; the 100-request limit is unchanged.
Generic native HTTP tests exercise first-close async reply, duplicate/late refusal
and 100 async replies on a persistent connection. Protected and recipient cases
also exercise initial closing responses, including duplicate-close refusal.

`SyntheticPublishedSingleWriterLinuxV1` is separate from the retained loopback
default. Its exact contract is [VERIFIED-WORKSTATION.md](VERIFIED-WORKSTATION.md):
explicit IPv4 0.0.0.0, one captured nonzero network-policy port, four exact routes,
one TLS connection, 64 KiB bodies, VM at most 64 MiB/100 million interrupts,
future global validity at most 24 seconds, existing 30-second session maximum
and 100-ms issuer freshness. One trusted owner leaf-DER SHA-256 thumbprint narrows
the existing verified mTLS/certificate-bound-token/exporter peer evidence.
The actual namespace socket address is never asserted to be the original fiber IP.

Control and both PostgreSQL provider endpoints remain numeric loopback in the
server namespace. The optional trusted address check is applied before provider
registration; it changes no SQL, native ABI/wire protocol, audit role ownership
or ordinary provider behavior. No new verifier, IdP, relay, security/coordination
layer, quota increase, delay or application workaround was introduced.

## Actual qualification

| Check | Release | ASan/UBSan |
| --- | --- | --- |
| Affected existing native CTest processes | 12 passed, 0 failed/skipped | 12 passed, 0 failed/skipped |
| Public PostgreSQL and strict/generated declarations | 16 passed | 16 passed |
| Legacy public loopback host cases | 21 passed | 21 passed |
| Published actual non-loopback namespace cases | 33 passed | 33 passed |
| Isolated packaged recipient | 21 legacy + 33 published passed | Release artifact only |

All emitted native resource counters are zero. Seven deliberately invalid
pre-entry configurations per published cohort emit no resource counter; the
receipt explicitly records null, no Ready/HTTP and exit 1. It does not invent
zero. Sanitizer errors cannot satisfy an expected startup rejection.

The published cases include real connections through a non-loopback interface,
four route registrations/positive operations, protected close headers, duplicate
refusal, mTLS/issuer/audience/signature/peer-pin denial, revocation/unavailable
status/expiry, authority/queue/cancellation/unknown COMMIT controls and rejection
of relaxed port policy, excessive validity, extra routes, wrong bind/VM bounds,
non-loopback control/foreground/audit endpoints and the legacy non-loopback policy.
The recipient runs its exact package with producer build/private dependency paths
moved away, restricted PATH and no loader override, with an unchanged manifest.
This is an existing Ubuntu runner and namespace socket, not pristine OS or physical
Docker Desktop/NAT/firewall evidence.

## Immutable SDK and retained failures

- Source: `08db766f9cc68afdb2a807bcd23c0763df92e2ea`.
- Artifact: `VerifiedWorkstation-Release/build/VerifiedWorkstationSdk.tar.gz`.
- Archive SHA-256: `83bad22a46d115d2e5409fb254ec6a130eacd1c8546ce9afb1ce698ae37ac158`, 6,067,959 bytes.
- Manifest SHA-256: `9a516d5a3fdf6d400b92de673ad9f6eb4d8f7d1c609d28e7f170c047e9bdb731`.
- All 74 declared hashes and exact 75-file archive closure including manifest
  were independently verified, including path/link safety.
- Host SHA-256: `80346e5700004e118c9825e3582815f2e6187f5341a68793fa2ba8a44807a4d7`.
- Runtime SHA-256: `b799d6fb317440637705682fc4263ca7392cca2cb2beea2da6fcecd975fb340f`.

The original CAD close-header/profile failures and all producer failed attempts
remain retained. Run 48707083062 reached 24 published cases in both profiles then
failed an obsolete fixture counter expectation. Run 48707886318's Release generic
overload fixture received its expected RST during connect/send, outside its old
catch. Run 48708779029's Release pre-Ready Modules LoadFailed is retained and
unattributed. The fixture subsequently selected the same wildcard bind surface
and added fixed bind-failure markers; no native cause or fix is attributed to that
historical failure. These attempts remain failures, not rewritten passes.

V7 and `23975fa` SDKs/evidence remain unchanged. M-02 remains Provisional. The
next step belongs to CAD: independent exact-source/package/profile review, then
normal admission for the bounded 10.253.3.1 to HOSTPC10.253.3.2:52483 journey in its
existing pinned Ubuntu/Docker layout with exact publish/firewall and synthetic
credential cleanup. No physical worker was acquired by this producer campaign.
No Windows native server/UI, MFA/hardware attestation, operational identity/time
provenance, production deployment or unrelated performance/presentation promotion
follows from these results.
