# Load Discord for LUI

Open the extracted `DiscordLibrary` directory. From a source checkout, stage it first on your build worker with `python -B scripts/Stage-LibraryExample.py --example discord-library --output build/DiscordLibrary`.

With the headless host on PATH, run this from the directory containing `lui.json`.

```powershell
LuiHeadlessHost --project lui.json --timeout-ms 5000 --diagnostics development
```

The example imports `local Discord = require('@Discord/Discord')`, checks two shard assignments and prints the loaded version. It needs no credentials, network access, Node or native provider.

For an existing project, copy `Libraries/Discord` and `Libraries/Json` together. Merge their two `Modules.Dependencies` records from `lui.json`, add `Discord` to your application's `Modules.Requires` and merge the corresponding `Packages` records into your module lock. Preserve the existing application root and lock path. If you already use Json, reconcile its version and pins before replacing any files. Keep the dependency from Discord to Json.

For a connected bot, use the DiscordBot example with its explicit network policy, host grants and environment token. Voice is an optional separate package.
