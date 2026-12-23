# Json 0.1.0

An optional pure Luau JSON codec. It registers no service and allocates no native
resources. Vendor `Json.luau`, declare it in `Modules.Dependencies`, pin its bytes
with the existing module lock and import `require("@Json/Json")`. The library is
absent from applications that do not declare it. See the standalone JSON HTTP example.

`Json.Encode(Value, Limits?)` returns UTF-8 JSON. `Json.Decode(Text, Limits?, Checkpoint?)`
returns Luau values. `Json.Null` is the distinct frozen JSON-null sentinel.
`Json.Array(Values?)` and `Json.Object(Values?)` shallow-copy and mark containers,
preserving empty arrays and objects through round trips. Ordinary empty/string-key
tables encode as objects; dense positive integer-key tables encode as arrays.
Mixed, sparse and unsupported keys, nonfinite numbers, foreign metatables, cycles,
invalid UTF-8 and unsupported values are rejected. Object keys sort on encoding.
Numbers use Luau doubles; this is not a lossless arbitrary-precision number codec.

The optional limits table accepts only `MaxBytes`, `MaxDepth` and `MaxNodes`.
Defaults and hard ceilings are 1,048,576 input/output UTF-8 bytes, 64 value levels
(the root is level one) and 100,000 values/object keys. Positive integer overrides
may only narrow them. VM execution/memory quotas also apply. Internal temporary
allocations are governed by the VM quota; these are not process-wide byte caps.

Decode rejects trailing content, duplicate keys (including escaped equivalents),
malformed number syntax, controls in strings, invalid Unicode/surrogates and
nonfinite numeric overflow. Failures use `[LUI:Json] InvalidJson`, `InvalidUtf8`,
`DuplicateKey`, `InvalidValue`, `InvalidOptions`, `Cycle` or `LimitExceeded` without
including input contents. Expected failures can be handled with `pcall`.

An optional checkpoint function is called during UTF-8 validation and parsing at
bounded byte intervals. It can cooperatively yield or throw to cancel decoding.
No partial value is returned. The input is an immutable string and all parser
state belongs to that call, so interleaved decodes do not share mutable state.
Without the callback, Decode remains synchronous and pure. The byte, depth and
node ceilings apply equally in both modes; a checkpoint does not widen VM quotas.

## Optional decoder for WebSocket protocols

Hosts that expose `WebSocketService:GetJsonDecoder` can decode text directly
into Luau tables. Bind the function once for a connection. The binding accepts
three distinct, frozen, empty tables with no metatables. The codec below passes
the same markers used by `Json.Encode`. Each call returns fresh containers.

```luau
--!strict
local Json = require('@Json/Json')
local Sockets = app:GetService('WebSocketService')
local Bind: ((WebSocketService, any, any, any) -> (string) -> any)? = (Sockets :: any).GetJsonDecoder
local function Portable(Text: string): any
    return Json.Decode(Text)
end
local Decode: (string) -> any = if Bind
    then Bind(Sockets, Json.Null, getmetatable(Json.Array()), getmetatable(Json.Object()))
    else Portable
```

This synchronous path applies the default byte, depth and node bounds, checks
UTF-8 and rejects duplicate keys. Use `Json.Decode` directly for custom limits
or a cooperative checkpoint. The optional binding leaves `Json` itself portable.

On hosts with `WebSocket:ReceiveJsonAsync`, pass the decoder returned by
`GetJsonDecoder` to receive a text message and decode it in one asynchronous
operation. The socket consumes one message, returns `nil` on a clean end of
stream and returns the bound null marker for JSON `null`. Test for `nil`
explicitly because `false` is a valid result. Binary messages and arbitrary
decoder functions are rejected. A malformed document fails that read. The
caller can read the next message or close the socket. Only one raw or JSON
read can be pending per socket.

Each decoder retains a fixed array of 64 table size estimates and up to 128
interned field names of at most 24 bytes each. These count against the VM
memory budget. The decoder keeps no message values between calls.

## Version and ownership

`Json.Version` is `"0.1.0"`; `Json.RequiredCapabilities` is a frozen empty list.
These are library-owned documentation/data, not new manifest fields or authority.
The SDK stager uses module-lock provenance `Json-0.1.0-preview.2` and exact source bytes.

No individual-module unload is supported. Exports and decoded values retire with
the application's existing VM generation. Source/documentation license: repository MIT.
