# Native resource-server access-token component

Development component on `identity-sessions`, following the owner's selection of
the native `LuiHeadlessHost` service owner as the intended resource-server consumer.
This is a separate signed JWT access-token profile, not the desktop login's
ID-token exchange or a protocol for forwarding desktop verification results.
It changes neither frozen V7 nor CAD admission. No listener or headless-host
integration is installed by this component.

Actual results and pinned Development artifacts:
[component qualification](ACCESS-TOKENS-QUALIFICATION.md).

## Implemented native boundary

`native/security/AccessTokens.h` exposes trusted C++ host APIs only:

- `AccessTokenOwner(TimeSource, AccessTokenProfile, Limits)` captures one immutable
  trust revision and owns the existing `SessionStore` privately.
- `Open(AccessToken, HostBinding, LifetimeMs, Output)` verifies the signed token and
  creates a private session record within the same owner. Only successful native
  verification can construct an `AccessSession`; there is no principal/evidence
  constructor, `Verified` argument, token-export method or serialized reference.
- `AccessSession.Validate(ExpectedBinding, Snapshot)` checks fresh time and the
  current local session. A snapshot contains the minimal issuer/subject/provider,
  effective expiry, recipient binding and signed client ID. It is an observation,
  never a send permit, active-human assertion or CAD authorization decision.
- `Revoke`, reference destruction and owner `Close` retire local records. Close is
  terminal, including references that outlive the owner. Concurrent operations are
  serialized; validation that wins before local revocation can succeed. Later
  validation denies. Destruction must not race calls on the object being destroyed.

The owner requires the existing `TimeSource` interface. It has no healthy-clock
default. False/unavailable time faults admission, clears records and remains
terminal. Fresh checks run before verification, after signature validation through
the library clock, at session creation and on subsequent validation. Effective
expiry is bounded by token expiry, captured trust expiry, maximum token age and
the requested session lifetime. Existing dual UTC/suspend-inclusive deadlines and
bounded allocation are reused. The time source must outlive owner and references;
shared cross-owner access must be serialized by that source.

The access token is used transiently for verification and is not stored in the
session/reference. Session bearers remain private; the existing store keeps their
digests. Immutable input strings and parser/library temporaries have ordinary
lifetimes, so complete memory erasure is not claimed. Diagnostics expose only
fixed statuses. No raw token/provider error is logged by this component.

## Declared token profile

The profile follows the signed access-token validation requirements in
[RFC 9068 sections 2 and 4](https://www.rfc-editor.org/rfc/rfc9068.html#section-4)
and the token-kind separation guidance in
[RFC 8725 section 3.12](https://www.rfc-editor.org/rfc/rfc8725.html#section-3.12).
It requires `iss`, `aud`, `sub`, `exp`, `iat`, `jti` and `client_id`; mandatory
access-token media typing distinguishes it from ID tokens. Issuer and resource
audience must match the captured configuration. RS256 is the sole enabled
algorithm; unsigned and symmetric tokens refuse. Optional `nbf` is enforced.

This bounded implementation profile additionally requires:

- Host-pinned HTTPS issuer, resource audience and revision with finite trust
  expiry; one through eight unique approved RSA public keys, 2048–8192 bits.
  No token-selected URL, embedded key, discovery, live issuer or key fetch.
- Only `alg`, `kid` and `typ` headers. The media type accepts `at+jwt` and
  `application/at+jwt`, with ASCII media-type case normalization. Unknown types,
  ID-token typing, unknown key IDs, critical headers and alternate algorithms deny.
- A string audience or an array of one through eight distinct bounded strings
  containing this resource. Subject is at most 255 bytes; client ID and JWT ID
  at most 512 bytes, with no empty/NUL-containing values. Numeric dates must be
  positive integer seconds before 2100; fractional dates and conversion overflow
  refuse. No expiry leeway is supplied.
- Positive token age/lifetime budgets up to 3600 seconds (default 300). Expiration
  must follow issuance, issuance cannot be in the future, and signed lifetime
  cannot exceed the captured maximum. Session budgets remain those of the existing
  store; callers must select an appropriate shorter lifetime.
- Compact token at most 32 KiB, encoded header at most 2 KiB and JSON depth at most
  eight. Duplicate keys, invalid UTF-8, malformed compact encoding and unsigned
  tokens refuse through the shared bounded parser and maintained jwt-cpp/OpenSSL.
- A `cnf` claim refuses: proof-of-possession validation is absent and must not be
  silently downgraded to bearer acceptance. No scopes/roles/groups/assurance claims
  become application grants. `sub` may identify a client rather than a human.

`jti` is required syntax, not a one-use guarantee. A still-valid bearer may create
another bounded local session after one reference is revoked. Local revoke/Close
does not implement issuer revocation, account disablement or global replay
prevention. Issuer-subject mapping, client eligibility and application permissions
remain subsequent explicit consumer decisions. Not every provider's JWT conforms
to this profile; Microsoft/Google or other provider compatibility is not inferred.

## Qualification and exact remaining host dependencies

Enable `LUI_BUILD_ACCESS_TOKENS` in the existing focused native security build.
It reuses the pinned jwt-cpp/OpenSSL/JSON closure; no dependency version, runtime
or cryptographic implementation is added. Private JWT shape/key/time helpers are
shared with OIDC without sharing token-kind policy. The existing session, OIDC,
crypto-refusal and managed-flow regressions must accompany this change.

The new cases use disposable in-memory RSA keys, a synthetic `.invalid` issuer,
injected clocks and explicitly synthetic bindings. Passing them establishes the
component boundary only. Results and actual tested pins will be sealed separately;
this design document does not declare a qualification result.

**The actual headless service path remains unavailable.** Nothing links this
component into `LuiHeadlessHost`, exposes a Luau service, accepts caller-authored
device/channel strings, or installs a fallback producer. The trusted C++ binding
parameter is a host precondition, not a device-evidence implementation. An actual
runtime bridge must first consume host-owned device/channel evidence, trusted
fresh time-health and authoritative revocation/freshness delivery. Those producers
are absent here and cannot be replaced by flags, browser results or client JSON.
The bridge also needs existing native resource ownership/cancellation/retirement
integration and a reviewed immutable successor SDK/platform packet. Frozen V7
must not be privately augmented with this static library.

Transport-bound byte-release invalidation after waits remains IS-05, independently
of this token component. CAD still owns eligibility, agency/purpose policy,
durable access auditing and recipient-specific disclosure. Actual issuer/client
registration, trusted roots, TLS, service identity, provider rotation/outage,
protected credential consumers and deployment approval require their own evidence.
No operational authentication, Windows qualification, CAD milestone promotion,
compliance or production readiness follows from synthetic component tests.
