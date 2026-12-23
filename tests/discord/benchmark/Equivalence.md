# What the Discord comparison measures

The [follow-up experiments](Fair.md) run the richer workloads proposed below. This audit describes the original lightweight baseline.

The results answer a practical question. How fast can each client deliver this message stream to a bot that reads IDs, the bot flag and content? They cannot establish equal internal work, equal resource coverage, or a production throughput ratio. This is a source audit of the measured harness and the installed dependencies. No new performance measurements were made.

## Trace from frame to callback

| Stage | LUI 0.4.0 on the updated host | discord.js 14.28.1 |
| --- | --- | --- |
| Input | [The peer](Peer.py) sends prebuilt uncompressed text frames over loopback. | Same framed application payloads, IDs, ordering, group sizes, intents and warmup. The [workloads](Workloads.py) use a single repeated author. |
| JSON | [Gateway](../../../libraries/Discord/Gateway.luau#L152) decodes the entire frame. The [native reader](../../../runtime/network/websocket/Json.cpp) materializes nested Luau tables, validates UTF-8, rejects duplicate keys and enforces limits. | The text branch of `@discordjs/ws` calls `JSON.parse` on the complete input. The valid fixtures avoid differences in duplicate-key handling, numeric edge cases and limits. [Decoder tests](../Decoder.luau) compare LUI with Luau, not V8. |
| Message | [Resources](../../../libraries/Discord/Resources.luau#L175) freezes a shallow message wrapper with scalar fields and the complete decoded `Raw` object. Author, channel, attachment and sticker wrappers are created on access. | The message action resolves a channel, checks for an existing message, creates a Message and updates the last message ID. The constructor derives a timestamp, resolves a user, builds collections, mentions and flags, wraps embeds and attachments when present, and patches or inserts guild members when supplied. |
| Retention | Optional [guild and member](../../../libraries/Discord/Guilds.luau#L80) and [channel](../../../libraries/Discord/Resources.luau#L98) cache capacities default to zero. No per-channel message history is retained by this client. | The default run checks up to 200 messages in the finishing channel. `NoMessages` sets only `MessageManager` to zero. Construction, manager calls, user, guild, member and channel state remain. The finish check does not count other caches. |
| Dispatch | [Dispatch](../../../libraries/Discord/Discord.luau#L290) checks subscriptions and bot filtering. [Signals](../../../libraries/Discord/Signals.luau#L41) snapshot listeners, defer delivery, count backlog and protect calls with `pcall`. | The WebSocket manager emits raw and dispatch events, routes the packet to the message action, then calls `client.emit` for the public event. The listener runs through a different scheduling path. |
| Application | [Luau listener](Client.luau) reads direct message fields, including `AuthorId` and `AuthorIsBot`. | [JS listener](Client.cjs) reads the equivalent values through `message.author`. Both validate ID order, author, bot flag and content. Neither walks embeds, roles or attachments. |

## Timing and interpretation

* [Handler p95](Compare.py#L47) starts immediately before the peer sends a group and stops at callback entry. It includes waiting behind earlier events. It excludes the current callback's subsequent work. Burst throughput includes validation and a receipt from the last handler in each group of eight. [Varying the receipt interval](measurements/FeedbackSeries04.md) changes the measured lead substantially.
* The reply case verifies the same reply text, reference and suppressed mentions. LUI returns decoded REST data, while discord.js resolves a Message. JS records completion just before its content assertion and LUI just after. This is a small timing asymmetry. Neither measurement isolates REST transport.
* [Sharded Luau](Partitions.luau) and [sharded JS](Partitions.cjs) verify guild assignment and per-guild order. The 500/s aggregate is fixed. These cases measure handling overhead at that rate.
* Resident memory is for the complete client process, including runtime, caches and timestamp arrays. It excludes the sender. The [long run](measurements/SoakSeries04.md) keeps those arrays fixed and times the last 32,768 events. LUI retained an 11.4% throughput lead over default JS there, with slightly higher handler p95 (0.135 vs 0.133 ms). Four short repetitions and three long ones are descriptive.
* The peer uses plain HTTP and WebSockets. It excludes TLS, Gateway compression, Internet delay, real event mixes, many distinct users, and live rate-limit behavior. Separate TLS correctness tests do not quantify those costs.

## What would establish stronger equivalence

Keep these results as a lightweight baseline. For a richer comparison, make both handlers read the same author, channel, member, role, timestamp, embed and attachment fields, and verify a deterministic output per group. Run identical bounded retention and lookup traces with observed cache sizes, hits, misses and evictions. Report unavoidable internal cache differences. Measure decode-only work on identical valid bytes separately from public event delivery. Then repeat over local TLS and a mutually supported compression mode using a sanitized representative event mix. Label unsupported modes explicitly.

## Inspected dependency sources

Paths are relative to `node_modules` installed from the [lockfile](package-lock.json). The installed versions were discord.js 14.28.1 and @discordjs/ws 1.2.3. The original benchmark recorded the lockfile hash. The following source locations were inspected afterward.

* `@discordjs/ws/dist/index.js` lines 916–964, unpacking and JSON parsing.
* `discord.js/src/client/websocket/WebSocketManager.js` lines 233–236 and 336 onward, event routing.
* `discord.js/src/client/actions/MessageCreate.js` lines 6–35, channel lookup, message insertion and emission.
* `discord.js/src/managers/CachedManager.js` lines 46–61, construction before cache insertion.
* `discord.js/src/structures/Message.js` lines 67–190 and 273–352, timestamp, author, collections, mentions, member and flags.
