# Discord for LUI · 0.5.0

A typed Luau client for Discord API v10. Use one bot object for commands, messages, REST and Gateway events. LUI handles HTTP, WebSockets and TLS. The [voice adapter](../DiscordVoice/README.md) is optional.

## Gateway performance

For the accelerated path on Windows x64, extract `DiscordHost-Windows-x64-0.5.0.zip` alongside `DiscordBot-0.5.0.zip`. Keep the host executable and its DLLs together. From the bot directory, use `..\DiscordHost\LuiHeadlessHost.exe` in the [example command](../../examples/discord-bot/README.md). The version in the archive name refers to the Discord library.

Each shard selects the decoder once. After `Ready`, `Bot:GetStats().GatewayDecoder` reports `"Native"` on an accelerated host or `"Luau"` on an older host. The field is absent before shard creation. There is no bot setting to enable it. Both paths deliver a complete mutable `Message.Raw` with the same null, array and object markers. Neither retains a parsed copy between messages. The native decoder applies the default JSON limits of 1 MiB, 64 levels and 100,000 nodes including keys. REST and cooperative JSON operations continue to use the Luau library.

On the 0.5.0 host, the Gateway reads a text frame and decodes it in one asynchronous operation. This avoids copying the complete packet into a second Luau string. The decoder keeps bounded field names and size estimates per shard. It never reuses your message tables. Earlier native hosts still decode a separate frame, and portable hosts use the same Luau fallback as before.

For handlers that need a few fields, use `Message.AuthorUsername`, `Message.ChannelId` and `Message:GetAttachment()`. The last expression returns the first attachment or `nil`. Pass a one-based index to select another. These reads let you avoid creating an author, a channel and a full array of attachments. `Message.Author`, `Message.Channel` and `Message.Attachments` remain available.

## First bot

Stage the [ping example](../../examples/discord-bot/README.md) on a separate build machine. It includes pinned copies of `Discord`, `Json` and `Context`. For your own application grant `network.client`, load a raw bot token from the environment and connect handlers before `Start`.

```luau
--!strict
local Discord = require('@Discord/Discord')
local Context = require('@Context/Context')
local Token = assert(Context.Get('DISCORD_BOT_TOKEN'))
local Bot = Discord.CreateBot(Token)

Bot.Ready:Connect(function(Info)
    print(string.format('[Discord:Bot] %s ready on %d shards', Info.Username, Info.ShardCount))
end)

Bot:Command({Name = 'ping', Description = 'Check availability'}, function(Command)
    Command:Reply('Pong!', true)
end)

Bot.Error:Connect(function(Code)
    print('[Discord:Bot] ' .. Code)
end)

Bot:Start()
```

Register the command once with `Bot:PublishGuildCommands(GuildId)` from a `Ready:Once` handler during setup. The example supports this through `DISCORD_SETUP_GUILD`. Routine startup leaves registered commands alone. Keep bot tokens and webhook tokens out of source, command lines and logs. The OAuth client secret is unnecessary.

The default intent is `Guilds`. Add `GuildMessages` for guild messages and `DirectMessages` for DMs. Reading arbitrary text such as `!ping` generally also requires the privileged `MessageContent` intent in code and in the Developer Portal. The example uses a mention. Bot messages are filtered unless `IncludeBots = true`. Guard against reply loops when enabling it. Keep snowflakes as decimal strings throughout.

## Sharding

`Discord.CreateBot(Token)` uses automatic sharding. The following alternatives select different deployments of the same application.

```luau
local Auto = Discord.CreateBot(Token, {Sharding = 'Auto'})
local Four = Discord.CreateBot(Token, {Sharding = 4})
local Subset = Discord.CreateBot(Token, {
    Sharding = {Count = 8, IDs = {0, 1, 2, 3}},
})
```

Run **one** of these configurations. `Start` retrieves the Gateway URL, recommended count, remaining session starts, reset time and identify concurrency. The manager orders initial starts within each modulo bucket and spaces IDENTIFY packets by at least 5.1 seconds in each bucket. An empty budget delays startup until discovery can refresh it. RESUME keeps its own sequence and consumes no new session start. Transient discovery failures get two retries. Invalid origins and malformed budgets fail closed. Legacy `ShardId` and `ShardCount` map to a single owned ID.

Every owned shard feeds the same handlers, caches and REST scheduler. `SetPresence` fans out. Voice operations go to the guild's owning shard. `Bot.Ready` fires after all owned shards are ready on initial startup or after a fresh identify. A successful resume emits `ShardResumed` and `Resumed`. A fresh session can miss events while offline. Ready does not imply every guild's member list has arrived.

```luau
Bot.ShardDisconnected:Connect(function(Info)
    print(string.format('[Discord:Gateway] Shard %d, resume %s', Info.Id, tostring(Info.WillResume)))
end)

Bot.Ready:Connect(function()
    local Count = Bot:GetShardCount()
    local Owner = Bot:GetShardForGuild('9223372036854775807')
    for _, Shard in Bot:GetShardStatistics() do
        if Shard.Id == Owner then
            print('[Discord:Gateway] Guild is on local shard ' .. tostring(Owner) .. ' of ' .. tostring(Count))
        end
    end
end)
```

* `GetShardCount()` returns the **total** shard count. It is nil before automatic discovery. `GetShardForGuild` needs a known count. `Discord.ShardForGuild(GuildId, Count)` can run offline and preserves all 64 snowflake bits.
* IDs start at zero. `GetShardStatistics()` returns a sorted list of **owned** shards. Each snapshot includes state, guild count, heartbeat latency, events, identifies, reconnects, resumes and the last close code when available. Use `ShardReady`, `ShardDisconnected` and `ShardResumed` for lifecycle notifications.
* The tested host retains up to eight WebSocket handles across the entire runtime. Closed handles can take time to retire. The manager waits and warns on a temporary shortage. Automatic discovery above eight reports `DistributedShardsRequired`. An explicit count above eight requires a subset with at most eight local IDs. Leave space for any other WebSockets in that host.
* For a distributed deployment give each process the same total, distinct IDs and a share of the REST budget. Include shard zero for events such as DMs. Coordinate IDENTIFY slots, daily starts and rate limits externally across processes. Each bot owns its own scheduler and caches. Changing the total requires a coordinated restart. Live resharding and persisted sessions are outside this release.

## Warnings and backpressure

Ordinary queue thresholds warn by default. A burst can exceed both the pending-job and queued-body thresholds. The warning fires on each crossing and rearms when usage returns to or below the threshold. The transport still queues work behind Discord's rate limits and the host's concurrency limits.

```luau
local Bot = Discord.CreateBot(Token, {
    Rest = {MaxPending = 256, MaxQueuedBytes = 16 * 1024 * 1024},
})
Bot.Warning:Connect(function(Notice)
    print(string.format('[Discord:Limits] %s %s (%d / %d)',
        Notice.Code, Notice.Action, Notice.Value, Notice.Limit))
end)
```

`Notice.Action` can be `Accepted`, `Queued`, `Clamped`, `Retrying`, `Rejected` or `Dropped`. The notice can include `RetryAfter` in seconds and a zero-based `ShardId`. With no listener, the client prints a short diagnostic when host diagnostics allow it. `Bot:GetStats()` always includes `Warnings` and the latest `LastWarning` if one occurred. Use `StrictLimits = true` in the bot options to reject work at configured queue thresholds and reject out-of-range settings during creation.

| Resource | Default behavior | Enforced bound |
| --- | --- | --- |
| `Rest.MaxConcurrent` | 8 total HTTP slots | Tested headless host has 8 |
| `Rest.InteractionReserve` | 1 slot reserved for interaction routes | 0 through concurrency minus 1 |
| `Rest.MaxPending` | Warn above 256 jobs | 4,096 jobs including active requests |
| `Rest.MaxQueuedBytes` | Warn above 16 MiB of encoded request bodies | 32 MiB including in-flight bodies |
| `Rest.RequestsPerSecond` | Queue at 50 starts per rolling second | At most 50 for the authenticated pool and 50 for the separate anonymous webhook pool |
| Listener and route registrations | Warn above 32 per signal or 512 routes | 1,024 per signal and 4,096 routes |
| Deferred event delivery | Warn above 64 pending dispatches | 256 pending, then counted drops |
| Presence changes | Warn above 5 calls in 20 seconds, keeping the newest value | At least 4.1 seconds between updates per shard |
| Voice connections | Warn above 8 guilds | 32 in the optional adapter |
| Voice state changes | Warn above 32 queued per shard | 128 queued, 96 sent per minute per shard |
| One HTTP request body | Includes multipart boundaries, metadata and files | 1 MiB on the tested host |
| WebSocket receive | Per connection | 1 MiB per message and 16 queued messages on the tested host |

`Bot:GetRestLimits()` returns the effective thresholds and safety bounds. A positive setting above a supported ceiling is clamped with a warning in normal mode. Invalid IDs, invalid payloads, negative capacities and impossible shard assignments remain errors. The byte counter covers encoded requests. Other Lua allocations still consume the application's memory budget.

The scheduler preserves FIFO per major resource and rotates independent resources. It respects remaining/reset-after headers and global or local HTTP 429s, with at most two retries per 429 sequence. It waits on a host refusal known to occur before dispatch. A timeout or lost response after a write can have an unknown outcome, so the client does not automatically replay it. The reserved slot improves initial interaction responsiveness, but cannot guarantee a deadline when the host is saturated or the application blocks its owner thread.

## Application lifecycle

* Imports and `CreateBot` perform no network I/O. REST methods such as `GetMe` can run without `Start`. Start the Gateway once. `Stop` is idempotent, cancels outstanding work and closes the client. Create a new client to restart.
* `Signal:Connect` and `Signal:Once` return an idempotent `Disconnect` handle. A routed interaction handler runs before the generic `InteractionCreated` listeners. Listeners run in subscription order in a deferred task per event. A yielding handler can delay later listeners for that event.
* REST callbacks take `(Result, Failure)`. An empty successful response has two nil values. Handle failures by checking `Failure`. Without a callback, asynchronous failures reach `Bot.Error` as stable codes. Invalid input, a closed client and exhausted safety bounds raise synchronously. Cancellation cannot undo an accepted write.
* `GetStats()` reports state, owned and ready shards, remaining starts, average Gateway ping, requests, in-flight and pending counts, encoded bytes, peaks, rate limits, warnings, listener errors and drops. A heartbeat ping measures the Gateway connection. It does not include a REST request.

See the [API guide](API.md), [voice example](../../examples/discord-voice/README.md), [test report](../../tests/discord/README.md) and [paired benchmark](../../tests/discord/benchmark/README.md). Discord's [Gateway](https://docs.discord.com/developers/events/gateway) and [Rate Limits](https://docs.discord.com/developers/topics/rate-limits) describe the upstream constraints.
