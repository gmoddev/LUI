# PostgreSQL

Cancellation settles the public request promptly while the provider retires its physical connection. Pool `Pending` and provider `Completed` counters describe that native work, so they can briefly lag a canceled public callback. Observe bounded quiescence before asserting resource recovery; a canceled callback alone does not prove rollback or completed cleanup. A fresh query must use a safely reset or new connection.

Development package for the optional trusted PostgreSQL headless host. Enable `LUI_POSTGRESQL=ON`, declare `HostServices`, include this package's `Host.json` in `ExtensionDeclarations`, vendor PostgreSQL and Json with exact module pins, and select `--postgresql-profile <file>`. The ordinary runtime and host have no libpq dependency. The host sidecar uses existing schema 3 / owned ABI 2; project checking and reflection consume that declaration. No dynamic provider loader or new native ABI is introduced.

`Open(ProfileId, Complete, CapturedProvider?)` returns a logical pool handle for one operator-selected profile. The default service is `PostgreSQL`. Trusted application composition may pass a separately installed provider obtained with the literal `app:GetService("PostgreSQLAudit")`; the pool and every transaction retain that instance. Declare its exact owned service sidecar and keep provider/profile selection outside workstation JSON. This selects an existing provider instance, not a per-query authorization or audit bypass. A separate audit login must have independently qualified least privilege. Connections are lazy. Opening does not prove database readiness: perform an application health query before marking Service ready. One pool generation is active per configured provider instance/host. Close cancels its work, retires physical connections/executors, and invalidates leases. Opening again may return `WouldBlock` until the previous generation has drained.

~~~luau
local PostgreSQL = require("@PostgreSQL/PostgreSQL")
PostgreSQL.Open("Primary", function(Pool, Failure)
    assert(Pool, Failure)
    Pool:Query("SELECT $1::int8, NULL::text", {{Value="9223372036854775807", Oid=20}}, function(Result, Error)
        assert(not Error and Result.Ok)
        assert(Result.Rows[1][1] == "9223372036854775807")
        assert(Result.Rows[1][2] == PostgreSQL.Null)
        Pool:Close()
    end)
end)
~~~

`Pool:Query(Sql, Parameters, Complete)` sends one extended-protocol statement. Each parameter is `{Value: string, Oid: number}` or `PostgreSQL.Null`. Oid zero asks PostgreSQL to infer the type. Parameter values are text, with no NUL; use PostgreSQL's hexadecimal bytea text format for binary bytes. Results contain positional `Columns` (`Name`, `Oid`, `Format="Text"`) and positional `Rows`. Every non-NULL field remains a string, including int8, numeric, timestamp and bytea. This preserves exact values and duplicate column names. It does not silently convert SQL integers to Luau doubles.

`Pool:Begin({Isolation="ReadCommitted"|"RepeatableRead"|"Serializable", ReadOnly=boolean}?, Complete)` returns `(Transaction?, Result?, Failure?)`. The transaction exclusively leases one physical connection. `Transaction:Query` permits one outstanding operation; concurrent use fails `WouldBlock`. `Commit` and `Rollback` invalidate the wrapper before submitting the terminal attempt. A failed commit of an already aborted transaction reports `Outcome="RolledBack"`, not a successful commit. `Close` invalidates the handle and schedules connection retirement; it is not a database rollback acknowledgement. SQL transaction control inside ordinary Query is unsupported: an unexpected transaction state retires the connection and invalidates its transaction handle. Arbitrary SQL is trusted application code, not a database sandbox.

All async calls return `NativeRequest`; `:Cancel()` uses existing settlement semantics. Transport/native failures use existing fixed `Failure` strings. SQL/provider envelopes use `Ok`, `Code`, `SqlState`, and `Outcome`. SQLSTATE is exposed; server diagnostic text, SQL, credentials and parameter values are not returned as errors. `KnownFailure` denotes a received SQL error. A lost connection, result limit or native cancellation/deadline can leave a mutation's outcome unknown. Successful cancellation delivery does not prove rollback; never automatically retry a mutation or a commit after uncertain completion. `Committed` requires a received COMMIT result. Session state is reset with `DISCARD ALL` before pool reuse; connection failures retire it. Temporary tables, prepared statements and session SET values do not survive pool queries.

When a Commit completion has a native/transport `Failure`, the public wrapper also supplies `{Ok=false, Code=Failure, Outcome="Unknown", SqlState=""}`. Both values may therefore be present. This preserves the fixed failure channel while making commit uncertainty explicit, including canceled/deadline/delivery races. The wrapper cannot infer that a native failure occurred before transmission, so it remains conservative. Treat this as an uncertain terminal attempt and use the owning application's established receipt/reconciliation contract; no retry occurs inside the provider or wrapper.

`Pool:GetStats(Complete)` reports executor/physical connection counts, leases, pending/peak pending and provider admission/outcome counters. Counters exclude requests rejected before this provider by owned ABI quotas. Use server diagnostics and client failure counts together. Column count (128), parameter count (64), SQL bytes (65536), owned packet/result reservation (1 MiB) and existing native domain quotas remain explicit initial protocol bounds. `MaxRows`, `MaxResultBytes`, queue and connection budgets can narrow their respective limits. libpq may allocate a single large server field before the result check: these budgets do not constitute a hard process RSS bound.

An operator profile is a bounded JSON object:

~~~json
{
  "Id": "Primary", "Address": "127.0.0.1", "Host": "db.example.test", "Port": 5432,
  "Database": "cad", "User": "cad_service", "PasswordFile": "/run/credentials/cad-db-password",
  "RootCertificate": "/etc/cad/database-ca.pem", "MaxConnections": 8, "MaxPending": 16,
  "TimeoutMs": 30000, "IdleTransactionTimeoutMs": 300000, "MaxRows": 1024, "MaxResultBytes": 1048576
}
~~~

Address is numeric, avoiding owner-thread DNS; Host supplies the TLS identity. The normal policy is verify-full with an explicit absolute CA path. Client certificates and GSS encryption are disabled in this initial password profile. Ambient `PG*` configuration is refused rather than inheriting a service file, password file or endpoint from the environment. PasswordFile is absolute, read once (up to 4096 bytes), and used exactly without trimming. Restrict its OS access. This explicitly selected development input remains compatible. Never put the password file in application modules or SDK artifacts. `AllowInsecureLoopback=true` permits plaintext only for 127.0.0.1 or ::1 and is intended for disposable qualification.

Instead of PasswordFile, a trusted host profile may select exactly one native credential reference:

~~~json
{"Credential":{"Kind":"WindowsDpapi","Path":"C:\\ServiceCredentials\\PostgreSQL.dpapi"}}
~~~

~~~json
{"Credential":{"Kind":"Supervisor","Id":"postgresql-password"}}
~~~

These examples show the credential field only; all endpoint, TLS and budget fields still apply. WindowsDpapi reads a bounded local regular file (at most 64 KiB) and calls DPAPI with UI forbidden. Provision the blob with **user scope under the actual intended identity**, restrict its ACL and test that identity's unattended profile. The consumer cannot infer whether a producer selected machine scope. Supervisor reads only the approved ID from the supervisor's CREDENTIALS_DIRECTORY; the environment contains a directory path, never the secret value. IDs are 1..64 ASCII letters, digits, underscore or hyphen. Missing context, unsupported mechanisms, malformed input and decryption failure fail closed with fixed diagnostics; there is no fallback to PasswordFile or ambient credentials. Protected references reject a final symlink/reparse file. A trusted supervisor owns the parent directory and provisioning policy.

Resolution happens once before provider admission. Plaintext is at most 4096 bytes, nonempty, NUL-free and used exactly. Native owned buffers are erased on failure/retirement and cannot be copied through the resolver. OS/libpq/allocator copies have separate lifetimes; this is not a complete erasure or privileged-reader protection claim. No secret-returning Luau API or new ABI/declaration is added. Atomic source replacement affects a **new host/provider generation**: drain/stop the old host and explicitly start the next one. Do not poll for changes or retry mutations after an uncertain outcome. Current-identity, real-supervisor delivery, encrypted-at-rest provisioning, alternate service identities and boot/logout behavior require their own qualification evidence.

MaxConnections defaults to 4 and MaxPending to 32; higher positive values are accepted with advisory diagnostics. Existing owned quotas can reject work before those configured budgets are reached (currently 32 requests and 16 MiB per session, 128 requests and 64 MiB per domain). A 1 MiB result reservation lowers effective concurrent admission further. Increasing a provider budget does not bypass these quotas. TimeoutMs is a total queue/operation deadline (1..300000 ms); each worker uses nonblocking libpq polling. IdleTransactionTimeoutMs is separate (default 300000, up to PostgreSQL's signed 32-bit milliseconds); zero disables that server timeout with a warning. You can disable it, but an abandoned lease can then occupy a connection indefinitely until closed or supervised shutdown. Shutdown cancels admitted work, joins stopped executors through native retirement and releases owned buffers/handles; it never force-unloads executing provider code.

See [implementation evidence and remaining gates](../../docs/INFRASTRUCTURE-IMPLEMENTATION.md). TLS faults, lost-commit outcomes, server restart, sustained growth and the PSAP-CAD workload have separate qualification gates. The synthetic SQL tests do not qualify them.

Result admission counts the actual UTF-8 JSON escaping of field/name strings before copying them, with a conservative envelope allowance and a final serialized-packet check. Ordinary ASCII is not charged at six times its size. Control characters can still expand to six encoded bytes and are charged accordingly. MaxResultBytes and the 1 MiB native packet contract remain unchanged. This bounds admitted/returned data; libpq may already have buffered an individual server field before the provider checks it, so it is not a bound on all client-library or OS allocations.

Native admission and Luau decoding have separate budgets. The 256 KiB ASCII conformance case uses an explicit 16 MiB / 10-million-interrupt project profile for the existing pure Luau JSON decoder; smaller interrupt profiles fail that case. A provider's result allowance does not implicitly raise a project budget. This headless test profile is not an interactive responsiveness recommendation.
