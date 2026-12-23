// Launch arguments for the copies in the SDK. The repository examples may need staging.
import { Fence, Link } from './Current.mjs';

const Window = 'project';
const NativeWindow = 'project --allow-native true';
const Headless = 'headless --diagnostics development';
const Stream = 'headless --stdio true';
const Trusted = Stream + ' --trusted-ffi true';
const Tool = Stream + ' --tool "$Checker" --tool-cwd "$Scratch"';
const Git = Stream + ' --tool "$Git" --tool-cwd "$Repository"';
const Native = 'Read the declarations and native bindings before granting access. Use the example from your own platform.';
const Scratch = 'Set `$Scratch` to the absolute path of a new, empty working directory.';
const Checker = 'Set `$Checker` to the absolute path of `Tools/LuiTypeCheck.exe` on Windows or `Tools/LuiTypeCheck` on Linux. ' + Scratch;
const Repository = 'Set `$Git` to the absolute path of a trusted Git executable and `$Repository` to a local repository you control.';
const Binary = 'Use a shell that preserves binary streams. Redirect standard input from a small test file and standard output to a new file.';

export const Runs = {
  'numeric-input': [Window],
  commands: [Window],
  'command-shortcuts': [Window, 'With focus in the editor, press Ctrl+S. The status reports a byte count. No file is written.'],
  workbench: [Window],
  'dock-editor': [Window],
  'dock-workspace': [Window],
  'desktop-dock': [NativeWindow, 'In the SDK copy, add `Dock.Visible = true` after the final `Sync()` in `Src/Main.luau`. Use WinUI or an X11 session with a compatible window manager. For a corrected download, see the ' + Link('window access walkthrough', 'desktop/') + ' before granting access.'],
  'message-viewer': [Window],
  'timestamp-viewer': [Window],
  'parallel-viewer': [Window],
  'selected-files': [Window],
  'file-inspector': [Window],
  'file-summary': [Stream + ' --read-file "$InputFile"', 'Set `$InputFile` to the absolute path of a test document. The app gets a read-only grant.'],
  'atomic-copy': [Stream + ' --write-file "$Destination"', 'Set `$Destination` to a new test file path. Redirect a small input file to standard input with a shell that preserves bytes. A successful write replaces the destination.'],
  'folder-copy': [Stream + ' --write-directory "$Scratch" -- input.bin output.bin', Scratch + ' Place a small `input.bin` in it. The app writes `output.bin` in the same directory.'],
  records: [Stream + ' --providers SQLite --grant Storage -- list', 'To create a note, replace `list` with `add "first note"`. Reuse the same project directory and run one writer at a time.'],
  'live-records': [Stream + ' --providers SQLite --database-root "$Database" -- list', 'Set `$Database` to a dedicated private directory (mode 0700 on Linux). Replace `list` with `add "first record"` for a first write.'],
  'json-client': [Window, 'The window should show **Local JSON status: Ready** after its local request completes.'],
  'headless-websocket': ['headless --grant network.client --http-origin http://127.0.0.1:18081 --diagnostics development', 'In a second terminal in this project, run the included `python Fixture.py` with Python 3. Stop it with Ctrl+C after the client finishes. A replacement server must return `{"Protocol":"lui.echo.v1"}` at `/config` and echo WebSocket text at `/echo` with that protocol. For a self-contained test use ' + Link('websocket-echo', 'guides/networking/') + '.'],
  'websocket-echo': ['headless --grant network.client,network.server --http-origin http://127.0.0.1:18083 --diagnostics development', 'Leave port 18083 free. Both ends of the connection run inside this example.'],
  'json-lines': [Stream, 'Pipe one UTF-8 JSON value per line to standard input, then close the input stream.'],
  'pipe-copy': [Stream, Binary],
  'toml-config': [Stream + ' --providers Toml', 'Pipe a TOML document to standard input. Try `Name = "Ada"` and `Copies = 2` on separate lines.'],
  'asset-report': [Headless, 'Edit the supplied asset records in `Src/Inputs.luau` and compare the JSON reports.'],
  digest: [Stream + ' --providers Crypto', 'Redirect up to 65,536 input bytes from a test file. The output is a hexadecimal SHA-256 digest.'],
  codec: [Stream + ' --providers Compression -- encode gzip', Binary + ' To reverse it, use `decode gzip`. Both input and output must fit in 1 MiB.'],
  'regex-filter': [Stream + ' --providers Regex -- "WARN|ERROR"', 'Pipe UTF-8 lines into the process. Only lines matching the supplied pattern are returned.'],
  'app-tests': [Headless],
  'spec-cli': [Stream + ' -- --list', 'Try `-- --filter seeded --repeat 5` in place of `-- --list`.'],
  'parallel-data': [Stream, 'The two workers return a combined checksum of `445312041`.'],
  'context-report': [Stream + ' --context true', 'No environment keys are needed to print the platform.'],
  'source-inspect': [Tool, Checker + ' Pipe up to 4,096 bytes of Luau source into the process.'],
  'tool-check': [Stream + ' --tool "$Checker" --tool-cwd "$PWD" -- "$Definitions" --project "$PWD/lui.json" --diagnostics development', 'Use the SDK’s absolute paths for `$Checker` (`Tools/LuiTypeCheck.exe` on Windows or `Tools/LuiTypeCheck` on Linux) and `$Definitions` (`Tools/LUI.d.luau`). Run this from the example folder. Expect a JSON report with an empty diagnostics array.'],
  'tool-pipeline': [Git, Repository],
  'tool-session': [Git, Repository + ' Supply a revision such as `HEAD` on an input line. End standard input to close the process.'],
  'ffi-platform': [Trusted, Native],
  'ffi-callback': ['headless --output ../CallbackDemo', Native + ' Build a standalone copy first. Choose a fresh output folder. The launcher should report `notifications=3 sum=42 handler-errors=1 live=0`.'],
  'ffi-sqlite': [Trusted, Native],
  'ffi-workbench': ['project --output ../WorkbenchDemo', Native + ' Build to a fresh folder so the app can find its packaged native library. The second command launches that copy.'],
  'ffi-isolated': [Stream + ' --tool "$Broker" --tool-cwd "$Scratch"', Scratch + ' Set `$Broker` to the absolute path of `Tools/LuiFfiBroker.exe` on Windows or `Tools/LuiFfiBroker` on Linux. Expect `isolated=42`.'],
};

export function RunExample(Name) {
  const [Mode, Instructions] = Runs[Name];
  const Callback = Name === 'ffi-callback';
  const Workbench = Name === 'ffi-workbench';
  const Standalone = Callback || Workbench;
  const Command = (Standalone ? ' build' : ' run') + ' ./lui.json --mode ' + Mode;
  const Windows = '& $Lui' + Command + (Callback ? '\n& ../CallbackDemo/Start-LUI.exe --stdio --trusted-ffi' : '') +
    (Workbench ? '\n& ../WorkbenchDemo/Lui.WinUI.exe --project ../WorkbenchDemo/Application/lui.json --allow-native' : '');
  const Linux = '"$Lui"' + Command + (Callback ? '\n../CallbackDemo/Start-LUI.sh --stdio --trusted-ffi' : '') +
    (Workbench ? '\n../WorkbenchDemo/bin/lui-gtk --project ../WorkbenchDemo/Application/lui.json --allow-native' : '');
  const Host = Mode.startsWith('headless') ? 'command line' : 'desktop';
  return '\n<details>\n<summary>Run ' + Name + ' · ' + Host + '</summary>\n\n' +
    (Instructions ? Instructions + '\n\n' : '') +
    '**PowerShell**\n' + Fence(Windows, 'powershell') +
    '\n**Linux**\n' + Fence(Linux, 'bash') + '\n</details>\n';
}
