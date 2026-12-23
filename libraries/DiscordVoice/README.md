# DiscordVoice · 0.5.0

Add encrypted playback to the [Discord client](../Discord/README.md) when the application needs audio. The bot, commands, shards and REST calls stay in Luau. An optional Node process handles Opus, the voice WebSocket, UDP and DAVE through [@discordjs/voice](https://discord.js.org/docs/packages/voice/0.19.2). Bots without playback use the regular headless host alone.

## Play a clip

Follow the [chime example](../../examples/discord-voice/README.md) for the launcher and channel permissions. Create one adapter per bot. Connect or publish commands as usual. The library adds the `GuildVoiceStates` intent when you provide an adapter.

```luau
--!strict
local Discord = require('@Discord/Discord')
local DiscordVoice = require('@DiscordVoice/DiscordVoice')
local Context = require('@Context/Context')

local Bot = Discord.CreateBot(assert(Context.Get('DISCORD_BOT_TOKEN')), {
    Voice = DiscordVoice.Open(),
})

local function PlayClip(GuildId: string, ChannelId: string, Clip: buffer)
    local Connection = Bot:JoinVoice(GuildId, ChannelId)
    Connection:Play(Clip, function(Result, Failure)
        if Result then
            -- Result.Frames, Result.DurationMs and Result.Underruns are available.
            Connection:Disconnect()
        elseif Failure ~= 'Replaced' and Failure ~= 'Stopped' then
            Connection:Disconnect()
        end
    end)
end
```

Call `PlayClip` from an authorized command after the guild's shard is ready. The [runnable example](../../examples/discord-voice/Src/Main.luau) demonstrates a timeout, ephemeral replies, warning handling and a generated 400 ms tone. A real application should check the caller, guild and target channel before joining.

## Join a member’s current channel

`DiscordVoice.JoinMember(Bot, GuildId, UserId, Done)` uses [Get User Voice State](https://docs.discord.com/developers/resources/voice#get-user-voice-state) on demand. This works without a member cache or a privileged member intent. The bot needs Connect permission. Use it when the application has authorized that member to choose the channel.

```luau
local DiscordVoice = require('@DiscordVoice/DiscordVoice')

local function PlayForMember(Client: Discord.Client, Server: string, User: string, File: buffer)
    local Track = DiscordVoice.Wav(File)
    DiscordVoice.JoinMember(Client, Server, User, function(Connection, Failure)
        if not Connection or Failure then return end
        Connection:Play(Track)
    end)
end
```

The callback receives a connection while it is still joining. You can queue playback immediately. The lookup is a snapshot. A member can move after Discord returns their channel. A disconnected member can yield `MemberNotConnected` or an HTTP failure. An existing connection in another channel returns `AlreadyInGuild` and stays put. Calling `Play` on a reused connection replaces its current track. Call `LeaveVoice` when finished.

## Audio inputs

| Input to `Connection:Play` | Meaning |
| --- | --- |
| `buffer` or binary `string` | Raw interleaved stereo PCM, 48 kHz signed 16-bit little-endian. Byte count is a nonzero multiple of four. The last partial frame is padded with silence. |
| `DiscordVoice.Wav(FileBuffer)` | RIFF/WAVE with one 48 kHz 16-bit integer PCM track, mono or stereo. Duplicates mono samples to both channels and skips padded metadata chunks. |
| `{Format = 'PCM', Read = NextFrame}` | One 20 ms frame of 3,840 bytes per call, 960 samples per channel. |
| `{Format = 'Opus', Read = NextPacket}` | One pre-encoded Opus packet of 20 ms per call, 1–1,275 bytes. Duration is checked from the TOC. The application supplies valid packets. |

A reader returns one string or buffer, or `nil` at end of stream. Keep the reader fast. The adapter requests up to 12 frames of lookahead and paces transmission at 20 ms. Large inputs can be streamed without loading the entire track. A supplied buffer is read progressively, so keep its contents stable through completion. Use `Connection:Play(DiscordVoice.Wav(FileBuffer))` for compatible WAV bytes. Create a new reader to replay a clip. Decode other formats or resample upstream. The player does not parse URLs, MP3, Ogg or WebM files.

```luau
local function StreamOpus(Connection: Discord.VoiceConnection, Packets: {string})
    local Index = 0
    Connection:Play({
        Format = 'Opus',
        Read = function(): string?
            Index += 1
            return Packets[Index]
        end,
    })
end
```

## Lifecycle

* `Bot:JoinVoice(GuildId, ChannelId)` returns a connection immediately and routes the request through the owning shard. Repeating the same join returns that connection. Leave before changing channels. A guild can have one connection. An unowned or unavailable shard, an invalid ID or a missing adapter raises synchronously.
* `Bot:GetVoiceConnection(GuildId)` returns the active connection or nil. `Bot:LeaveVoice(GuildId)` and `Connection:Disconnect()` are idempotent. `Bot.VoiceStateChanged` carries guild, user, channel and mute/deaf information. To observe state without a playback adapter, explicitly subscribe to `Discord.Intents.GuildVoiceStates`.
* `Connection:GetState()` returns `Connecting`, `WaitingForPeers`, `Ready` or `Closed`. `Ready` fires after the adapter has group keys. A call to `Play` can precede readiness. The adapter waits for encryption. A channel with no other eligible participant may stay in `WaitingForPeers`. Set an application timeout. A voice transport that fails to connect within 20 seconds reports `VoiceTimeout`.
* `Pause()`, `Resume()` and `Stop()` control the current track. Starting another track replaces the previous one. The optional callback runs once with either a result or a reason such as `Stopped`, `Replaced`, `InvalidAudio`, `Disconnected` or `VoiceTransportFailed`. A successful result counts original audio frames and their duration. It excludes underrun and trailing silence. Transmission cannot confirm that somebody heard the audio.
* Subscribe to `Connection.Error`, `Connection.Disconnected`, `Bot.Error` and `Bot.Warning`. The client warns above eight concurrent guilds by default. The adapter supports up to 32 active sessions as a safety limit. Performance at that scale has not been qualified. Finish and disconnect when done. `Bot:Stop()` retires the adapter.

## Deployment boundaries

The launcher uses anonymous pipes. Reserve stdin and stdout for the adapter. Write diagnostics on stderr through `@Stdio`, serializing concurrent writes. Only the Luau host receives the bot token. The adapter receives ephemeral voice-session credentials and raw audio, so run it as trusted software. It has its own network access outside LUI's HTTP origin policy. It accepts Discord voice endpoints and refuses protocol zero.

Use the committed lockfile with Node 22.12 or newer on a platform supported by the DAVE package. Keep optional platform packages installed. This version checks the pinned voice library’s internal DAVE readiness before sending. Requalify the [voice tests](../../tests/discord/README.md) before upgrading dependencies. [Discord Voice](https://docs.discord.com/developers/topics/voice-connections) describes the handshake and encryption requirements.

This implementation is self-deafened and playback-only. There is no receiving, recording, mixing, video, stage moderation or built-in transcoder. The automated tests use two loopback Gateway shards, TLS, real UDP, an Opus encoder and a local DAVE session. They do not establish live interoperability with every Discord region or audibility on a remote client.
