# Discord voice chime

An authorized operator can use `/chime` in a configured guild to play a quiet, 400 ms tone in one voice channel. The bot disconnects after playback or a 20-second timeout. Use a development channel with a consenting listener. This example sends audio. It does not record anyone.

## Prepare on a separate worker

Use Python 3.12, the Windows x64 LUI headless host, and Node 22.12 or later. If you extracted `DiscordVoice-0.5.0.zip`, run these commands from its `DiscordVoice` directory.

```powershell
npm ci --prefix Adapter --ignore-scripts --no-fund --no-audit
python -B Adapter/Launch.py --host $HostPath --node $NodePath --project lui.json
```

Use the following commands from a source checkout.

```powershell
python -B scripts/Stage-LibraryExample.py --example discord-voice --output build/VoiceProject
npm ci --prefix tools/discord-voice --ignore-scripts --no-fund --no-audit
python -B tools/discord-voice/Launch.py --host $HostPath --node $NodePath --project build/VoiceProject/lui.json
```

Set `$HostPath` and `$NodePath` to the absolute executable locations. Leave optional packages enabled so npm can select the DAVE binary for the worker. The launcher uses private pipes and reserves stdin and stdout. Default timeout is one hour on the stock host. `--timeout-ms` can shorten the session.

## Configure before launching

Provide these values to the launcher through the process environment. Keep the bot token out of source, terminal history and logs. The OAuth client secret is unnecessary.

| Variable | Meaning |
| --- | --- |
| `DISCORD_BOT_TOKEN` | Raw bot token, only passed to the LUI process |
| `DISCORD_VOICE_GUILD` | Server ID as a decimal string |
| `DISCORD_VOICE_CHANNEL` | Target voice channel in that server |
| `DISCORD_VOICE_OPERATOR` | User ID allowed to invoke the command |
| `DISCORD_SETUP_GUILD` | Optional. Set equal to the guild ID once to register or update `/chime`. Omit for ordinary runs. |

Install the bot with application commands, View Channel, Connect and Speak permissions. Allow outbound HTTPS, secure WebSockets and voice UDP. Join the configured channel on a DAVE-capable client, then run `/chime` as the configured operator. The bot waits for encrypted session readiness. If no eligible peer joins, the deadline closes the connection.

See the [playback API](../../libraries/DiscordVoice/README.md) and [client guide](../../libraries/Discord/README.md).
