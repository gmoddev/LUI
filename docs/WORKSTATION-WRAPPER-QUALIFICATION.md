# Public Workstation wrapper qualification

The CAD consumed path found `SDK-Workstation-InitializationEffect` in SDK source
`1d2e093`: the public wrapper called `app:GetService("Workstation")` at module
initialization. The existing purity guard correctly refused that import before
Ready, HTTP or CAD operations. The earlier producer fixture used the raw service,
so its native/transport results did not cover this public module import. Those
results and the CAD failures remain retained; this supplement closes that gap.

## Exact correction and package

Source `23975fa16cd0d0ab1d27651403595cfc6cb90025` removes the top-level lookup.
Each existing public function resolves the native service when called, like the
existing supported provider pattern. Public signatures, native ABI/wire protocol,
budgets, authentication and the module-purity rule are unchanged.

[Run 48651932889](https://github.com/gmoddev/LUI/actions/runs/48651932889) passed
Release and ASan/UBSan. The full report/pin hashes are sealed in
[WorkstationWrapper-20261210.json](evidence/WorkstationWrapper-20261210.json).

- Artifact: `VerifiedWorkstation-Release/build/VerifiedWorkstationSdk.tar.gz`.
- Archive: `373122907e53e4b7ca9d1fd431e638ebf30adcafe495c935166753c7c67ddc8a`, 6,061,296 bytes.
- Manifest: `081f2778925f13572062f6875ac765321d5afc7c97281fcc7f64b483aea91520`.
- Public wrapper: `084e049923141a5208f674878f35a1d971a55294726aaec1e72fe1c90607b107`.
- All 74 declared file hashes and the exact 75-file archive closure, including
  path/link safety, were independently verified.

## Actual public consumer coverage

Both profiles pass 12 affected native test processes, 16 public PostgreSQL cases
with strict/generated declarations, and 19 actual host cases using
`require("@Workstation/Workstation")`. The fixtures now vendor/pin Workstation and
Json and invoke public Inspect, Stats, CaptureOutput, BeginAuthorityChange,
CompleteAuthorityChange and ObserveRelease with decoded results. Every actual
host case and public PostgreSQL exit reports zero native resources.

The original wrapper is fetched from exact `1d2e093` for a separate negative
control. Both profiles type-check it, then observe InitializationEffect/exit 1,
zero native resources and no Ready/HTTP. Its wrapper hash is
`4ba053357a489a8a50767a77f79a9e388220562ab3c6e82669c6c9301387c370`.
That expected rejection is not counted as a successful authenticated request.

The isolated Release recipient passes the same 19 cases through its own packaged
public wrapper with producer build/dependency paths moved aside, restricted PATH,
no loader override, matching binary/module hashes and unchanged manifest. No
private CAD wrapper replacement or raw-service bypass was used. This remains
existing-host staging, not a pristine OS or physical workstation journey.

## Native provenance and remaining boundary

Native source inputs are unchanged against `1d2e093`. The workflow rebuilt them;
it did not copy baseline binaries or silently relabel their provenance. Host and
runtime binary hashes match in both Release and Sanitized continuity receipts.
All five native files in the Release SDK match the prior SDK byte for byte.
The earlier PostgreSQL lifetime correction and its concurrency/unknown-outcome
evidence remain intact; no new native behavior or architectural feature was added.

CAD owns independent exact-successor review, explicit profile pin/execution-hold
transition, then actual authenticated read/note and expiry/revocation/release
qualification. This producer result does not automatically change CAD admission
or M-02 Provisional status. V7, prior failures, production identity/provisioning,
stronger assurance, presentation and historical latency findings remain separate.
