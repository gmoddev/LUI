# Discord for LUI 0.5.0

Experimental, unsigned release candidate for Windows x64. The version identifies the Discord library. It does not change the LUI SDK version.

## Choose your download

| Archive | Contents |
| --- | --- |
| DiscordLibrary-0.5.0.zip | A minimal project with Discord and Json under `Libraries`, module pins and a token-free load check |
| DiscordBot-0.5.0.zip | A runnable ping bot with command and button handlers, environment access and network policy |
| DiscordVoice-0.5.0.zip | Optional playback example with a separate Node adapter and dependency lock |
| DiscordHost-Windows-x64-0.5.0.zip | Matching headless runtime, type definitions and notices |

Compare the downloads with `SHA256SUMS`. On your Windows worker, extract DiscordLibrary and DiscordHost side by side. Run this from their parent folder.

```powershell
.\DiscordHost\LuiHeadlessHost.exe --project .\DiscordLibrary\lui.json --timeout-ms 5000 --diagnostics development
```

Look for `[Discord:Library] Loaded 0.5.0`. To integrate the client, follow DiscordLibrary/README.md and use `local Discord = require('@Discord/Discord')`. The load check has no network grants. For a connected bot, follow DiscordBot/README.md and supply `DISCORD_BOT_TOKEN` through the environment. Keep secrets out of source and archives.

## Changes from 0.4.0

The Windows host enables accelerated OpenSSL and combines WebSocket receipt and JSON decoding. The client selects these paths automatically. Existing handlers remain compatible. Use `Message.AuthorUsername`, `Message.ChannelId` and `Message:GetAttachment()` to read individual fields without constructing all related objects.

Earlier hosts retain their existing decoder paths. The optimized host is required for the full speedup. Performance measurements use synthetic loopback traffic. The experimental compression fixture is excluded. Voice requires separate adapter setup and dependencies.
