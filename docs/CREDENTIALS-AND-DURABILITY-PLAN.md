# Protected credentials and durable persistence: bounded investigation

December 8, 2026, America/New_York. This is an implementation and qualification plan, not a newly implemented storage or secret API. Preserve ADR 0097, existing native ownership, captured capabilities and downstream admission. The current PostgreSQL password-file profile is a development input, not protected unattended credential storage.

## Existing authority and gaps

| Existing facility | Reuse | Boundary still requiring qualification |
| --- | --- | --- |
| App-scoped StorageService and StorageFiles | Validated names, rooted handles, reparse/link checks, bounded files, atomic replacement | Linux writes flush the temporary file, rename and fsync the directory; Windows flushes the temporary file and uses write-through replacement. These are per-file operations, not multi-record transactions, encryption or host-loss proof. |
| SQLite snapshot/live providers | Existing parameterized operations, exact int64, request cancellation, ownership and exclusive rooted VFS | Snapshot persistence is an application-coordinated copy. Live mode uses DELETE rollback journal, synchronous FULL, an OS lock and the existing 128 MiB profile. Its interruption tests do not prove arbitrary hardware power-loss behavior. |
| Crypto provider | Random bytes, SHA/HMAC/HKDF and authenticated AES-GCM | Primitives do not supply protected key custody, a password KDF, service provisioning, authorization or validated-module compliance. Luau strings have ordinary GC lifetimes. |
| Owned native ABI 2 | Host-approved contexts, opaque handles, bounded buffers, cancellation, retirement | Keep secret resolution in an optional native adapter. Do not add another scheduler or dynamic arbitrary provider loader. |
| PostgreSQL | Central transaction/receipt/audit/outbox authority; configured TLS endpoint | The host currently captures one bounded password-file value. Rotation, protected resolution, identity provisioning and an unattended host profile remain open. No mutation retry is permitted after an uncertain outcome. |

Credential protection, encryption at rest, transaction durability and application authorization are four separate contracts. A protected database password does not authorize a CAD actor; ciphertext does not make a journal transaction atomic; fsync does not create replication or leadership fencing.

## Smallest reusable credential boundary

Start with **host-approved credential references consumed natively by an existing provider**. The application selects an admitted profile ID; the host maps that profile to a configured resolver, identity scope and bounded secret. PostgreSQL receives the secret inside its native context. Ordinary reads do not return it to Luau, environment variables, process arguments or diagnostics. Do not ship a general vault CRUD API until a concrete consumer requires it.

Use the current owned-service/profile configuration path. First prototype a host-internal resolver interface with explicit success, unavailable, locked/interaction-required, denied, malformed and canceled outcomes. These are proposed implementation statuses, not reserved public API names. All paths forbid UI. Resolve on a bounded worker, limit sizes/concurrency and lifetime, zero owned buffers on retirement, and identify copies that libpq/OS libraries retain. Do not claim complete secret erasure or protection against a privileged host/process reader.

| Host profile | Candidate maintained mechanism | Admission requirements |
| --- | --- | --- |
| Windows interactive identity | User-scoped DPAPI; Credential Manager only where its logon-session semantics fit | Test actual profile availability, scope, restart, wrong identity, corruption and ACLs. Always forbid prompts. Do not select machine scope as an authorization shortcut. |
| Windows noninteractive service identity | DPAPI under the actual service identity/profile, or an explicitly provisioned protected service credential source | Test that exact account/logon/profile after boot and logout. An interactive user's credential store is not evidence for a service account. Do not change accounts, profiles or machine policy as part of the prototype. |
| Linux interactive identity | Secret Service via an available session bus and unlocked collection | Locked/no-bus environments return interaction-required/unavailable. Never unlock by prompting or start a desktop/keyring daemon implicitly. |
| Linux unattended service | Supervisor-supplied credential file; systemd LoadCredentialEncrypted where its installed version and identity/storage policy support it | Resolve only the host-approved credential directory/ID. Test boot, service isolation, unavailable TPM/host key, rotation and restart. A desktop session keyring is not a default server dependency. |

DPAPI's user scope depends on logon credentials; machine scope permits decryption by other users on that computer who can obtain the blob. `CRYPTPROTECT_UI_FORBIDDEN` makes a prompt-requiring operation fail instead of opening UI. These properties require correct storage ACLs and identity selection. [Microsoft DPAPI contract](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata), [unprotect contract](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptunprotectdata).

Secret Service is associated with a user's login session and may require collection unlocking. Its transport session is bound to the client's D-Bus connection. It cannot be assumed available unattended. [Secret Service specification](https://specifications.freedesktop.org/secret-service/latest/description.html), [session semantics](https://specifications.freedesktop.org/secret-service/latest/sessions.html).

systemd can decrypt/authenticate an encrypted credential and deliver plaintext to the configured service credential directory. Encryption can bind to a host secret, TPM2 or both; availability depends on the installed version and hardware policy. This plan does not install units or provision host keys. [systemd.exec credentials](https://www.freedesktop.org/software/systemd/man/latest/systemd.exec.html), [systemd-creds](https://www.freedesktop.org/software/systemd/man/latest/systemd-creds.html).

## Rotation and lifecycle experiment

Provision synthetic values externally. Resolve generation A once, establish a pool and execute a query. Install generation B atomically in the credential source, explicitly close/drain A and create a new admitted provider/pool generation using B. Verify A is retired, new dials use B, old work finishes or reports cancellation/unknown outcome, and neither generation leaks through output. Missing/locked B fails closed. Do not silently reconnect a transaction or retry a mutation during rotation. A source reload mechanism requires its own small contract review before implementation; polling is unnecessary.

## Durable persistence sequence

1. Inventory existing Storage and SQLite interruption tests and actual VFS sync/lock semantics against the downstream emergency-recording/journal requirements. Retain current profiles and baselines. Measure any missing size, concurrency or latency requirement before changing them.
2. Use the existing live SQLite transactional boundary for the first local synthetic persistence experiment. Store application request identities and receipt/outbox relationships in the owning application's schema; LUI supplies reusable storage primitives. Do not introduce a second generic database or custom append-log protocol.
3. Exercise process kill at write, journal sync, database sync and acknowledgement boundaries; reopen and integrity-check; test disk full, access loss, concurrent ownership and corrupted/truncated input. Preserve the distinction between no acknowledgement and no commit. Compare exact accepted receipts/state after recovery.
4. Qualify authenticated envelope storage separately with synthetic keys: tamper, wrong key/AAD, nonce/key lifetime, rotation and recovery. The wrapped-key/credential scope is independent from transaction durability.
5. Host loss/power interruption requires an isolated authorized machine/storage experiment. Shared-worker process termination cannot substitute. Replication, authority succession and fencing remain the established downstream continuity work; no new consensus or storage architecture is introduced here.

SQLite's atomic-commit guarantees depend on filesystem/device behavior and honest synchronization. The current VFS settings must be evaluated against those assumptions, rather than inferred from an API name. [SQLite atomic commit](https://www.sqlite.org/atomiccommit.html), [corruption and synchronization assumptions](https://www.sqlite.org/howtocorrupt.html).

## Concrete next implementation admission

Deliver an optional native credential resolver prototype for **one Windows user identity and one existing Linux supervisor profile**, with no-prompt failure paths and a synthetic PostgreSQL consumer. Before committing public declarations, review the demonstrated consumer contract and qualification evidence. Then admit additional service identities independently. Record source/artifact/dependency pins, OS/service identity, credential backend/version, permissions, resource bounds, restart/rotation behavior and remaining hardware/operations gates. No machine-wide configuration or real credential provisioning is authorized by this plan.
