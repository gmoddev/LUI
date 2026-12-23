# Discord ping bot

This Luau example responds to a bot mention followed by ` ping`. It also handles a `/ping` command and a Refresh button. It uses automatic sharding and the built-in HTTP and WebSocket services. Only the separate voice example uses Node.

## Run on the worker

Use an isolated development guild. Give the bot View Channel, Send Messages and Read Message History. Install it with application commands if using `/ping`. Use the token from a secure process environment. No OAuth client secret is needed.

If you extracted the ZIP, open the `DiscordBot` directory. To stage from source on a separate worker, use a new destination.

```powershell
python -B scripts/Stage-LibraryExample.py --example discord-bot --output build/DiscordBot
Set-Location build/DiscordBot
```

With the LUI headless host on PATH and `DISCORD_BOT_TOKEN` already set on the worker, run the following. For the accelerated Windows x64 build, extract the matching host ZIP beside the bot and use `..\DiscordHost\LuiHeadlessHost.exe` in place of `LuiHeadlessHost`. Keep the EXE and DLLs in the same directory.

```powershell
LuiHeadlessHost --project lui.json --context --env-key DISCORD_BOT_TOKEN --grant network.client --http-origin https://discord.com --http-origin https://gateway.discord.gg --poll-ms 1 --timeout-ms 600000 --diagnostics development
```

The ready log shows `Decoder=Native` on the accelerated host or `Decoder=Luau` on an older host. Use a real mention such as `@MyBot ping`. The sample excludes bot authors. It needs no privileged Message Content intent. The timeout ends the development session after ten minutes.

## Optional command setup

To upsert `/ping` in a single development guild, provide its decimal ID as `DISCORD_SETUP_GUILD` and add `--env-key DISCORD_SETUP_GUILD` to the command for one run. This can update a same-name chat command in that guild. Omit the key for normal operation. Keep the token out of shell history, code and logs. Only run trusted Luau in a project that can read it.

See the [client guide](../../libraries/Discord/README.md) and [API guide](../../libraries/Discord/API.md).
