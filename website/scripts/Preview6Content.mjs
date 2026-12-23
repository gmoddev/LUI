import { Summaries as Earlier, Members as Existing, UsageNotes } from './DocumentationContent.mjs';
import { Examples, Globals, TypeExample } from './DocumentationExamples.mjs';

// Reuse unchanged member descriptions without editing the pinned archives.
export const Summaries = {
  ...Earlier,
  WindowService: 'Lists the windows your application owns. Use the optional DesktopWindows host declaration for other applications.',
  ImageLabel: 'Shows a declared asset, a runtime image or a rectangle from an atlas. Observe LoadState for final decode and presentation.',
  AssetService: 'Check a packaged asset name or create an immutable image resource from encoded bytes or raw pixels.',
  FileService: 'Ask the user for a document or folder and operate on the resulting handles. Most apps should use the Files module in LuiWorkbench.',
  WorkerService: 'Run a captured module in an independent Luau state. Use the Workers library to encode messages, set limits and close actors.',
  WebSocketService: 'Connect a client to a WebSocket endpoint and exchange messages over a persistent connection.',
  HttpCancellationToken: 'Signal cancellation to one or more operations that received this token.',
  ImageResource: 'An immutable, shareable image created by AssetService. Bind it to one or more ImageLabels before closing the handle.',
  WebSocket: 'An open or closing connection. Both the client and an accepted server connection use this interface.',
  WebSocketMessage: 'A complete message returned by ReceiveAsync. Binary data can contain zero bytes.',
  WebSocketOptions: 'Client handshake, timing and flow control options for ConnectAsync.',
  WebSocketServerOptions: 'Handshake policy, timeouts and queue limits for a WebSocket route.',
};
const Timing = {
  CloseTimeoutMs: 'Maximum time to wait for the close handshake in milliseconds.',
  IdleTimeoutMs: 'Limit time without activity. Account for legitimate pauses in your protocol.',
  PingIntervalMs: 'Interval between keepalive pings in milliseconds.',
  PongTimeoutMs: 'Time allowed for a reply to a keepalive ping.',
  MaxMessageBytes: 'Bound the size of one complete message, including any fragments.',
  MaxFrameBytes: 'Bound one frame. A fragmented message can span several frames.',
  MaxQueuedBytes: 'Bound the number of bytes waiting in the queue.',
  MaxQueuedMessages: 'Bound message count as well as total bytes to limit bursts of small messages.',
};
const Added = {
  Window: {
    AppearanceProfile: 'Legacy keeps earlier projects unchanged. Native uses toolkit defaults and Portable uses the LUI palette. Check PlatformService:Supports("AppearanceProfiles") first.',
    ColorMode: 'Follow System or request Light or Dark for this window. System high contrast takes precedence.',
    Density: 'Comfortable or Compact sets theme padding. Explicit sizes and UIPadding stay fixed.',
  },
  GuiObject: {
    FontWeight: 'Use Thin through Black in nine steps. A nil value inherits the weight. Actual faces depend on the platform.',
    Variant: 'TextButton supports Standard, Primary, Secondary, Destructive, Ghost and Outline. Other controls accept Standard.',
    TypographyRole: 'Choose Display, Title, Subtitle, Body, Caption or Code. Explicit font properties win.',
    TextRole: 'Bind the foreground to a semantic color such as TextPrimary. This clears a literal TextColor3.',
    BackgroundRole: 'Bind the fill to a role such as Surface or Accent. Pair the latter with TextOnAccent.',
    BorderRole: 'Use a palette color such as BorderSubtle for the outline. A subsequent literal color replaces the role.',
    ResetStyle: 'Remove an authored override so inheritance and theme values apply again. Resetting a color also clears its role.',
  },
  ThemeService: {
    SetWindowTheme: 'Override individual light or dark palette entries for one window with a Version 1 table. Pass nil to remove the overrides.',
    GetWindowTheme: 'Read an immutable copy of the application overrides. A nil result means no custom palette was set.',
  },
  PlatformService: {
    OperatingSystem: 'Host operating system. Test individual capabilities with Supports before enabling optional behavior.',
    Architecture: 'Architecture reported by the host. Use this in diagnostics when a native dependency fails to load.',
  },
  ImageLabel: {
    ImageResource: 'Bind an existing runtime resource instead of setting Source. Assign nil to detach the runtime image.',
    SourceRectOffset: 'Source pixel coordinates of the top-left corner of the crop.',
    SourceRectSize: 'Source pixel dimensions to draw. A zero vector selects the full image. Set Size separately for layout.',
  },
  AssetService: {
    FromEncoded: 'Copy a PNG or JPEG buffer and check its dimensions. A later decode can still fail. Check LoadState on the label.',
    FromPixels: 'Copy BGRA8Premultiplied pixels. Supply a four-byte aligned stride and exactly stride × height bytes. On failure the second return value is an error code.',
  },
  ImageResource: {
    Width: 'Width of the complete source in pixels, before cropping.',
    Height: 'Height of the complete source in pixels, before cropping.',
    IsClosed: 'True after this handle stops accepting new bindings.',
    Close: 'Release the source lease. Existing labels retain their pixels until detached. Close the handle once you have bound every label.',
  },
  FileService: {
    OpenFile: 'Prompt for an existing document and receive its file handle in the completion callback.',
    SaveFile: 'Ask the user for a destination using the suggested name. Follow with a write through the returned grant.',
    OpenFolder: 'Prompt for a directory grant. Close the handle when the folder is no longer needed.',
    Read: 'Read a bounded file into a buffer. Use range reads for larger inputs.',
    Write: 'Write the supplied bytes through a writable file grant.',
    List: 'Enumerate entries under a selected directory. Check the operation result before using entry data.',
    Open: 'Open a child within an authorized directory and receive a new handle.',
    ReadRange: 'Read part of a file using the encoded offset and byte count. Advance by the actual byte count returned.',
    ByteLength: 'Ask the provider for the length in bytes before selecting a range.',
    BeginWriter: 'Begin a staged write. Keep the writer alive until commit or cancellation.',
    WriteAt: 'Write a block at the encoded byte offset on the staged writer.',
    CommitWriter: 'Finish the staged write. Check the completion result before reporting success.',
    OpenOutput: 'Open an output within a granted folder. Check writability before attempting to save.',
    CreateDirectory: 'Create a directory inside the granted folder.',
    RemoveDirectory: 'Request directory removal within a folder grant. Handle nonempty or inaccessible directory errors.',
    RemoveFile: 'Delete a file within the grant. Confirm the intended entry with the user before submitting this operation.',
    Rename: 'Rename an entry within the folder. Refresh the listing after completion.',
  },
  WorkerService: {
    Start: 'Start a module in a separate state with memory, interrupt and time limits. Completion returns the actor handle.',
    StartTrusted: 'Request an isolated worker-local FFI session. The host must explicitly allow trusted workers and verify the provider.',
    Send: 'Pass an encoded message to the actor and receive its reply asynchronously. Close the actor handle after the last reply.',
  },
  HttpService: { CreateCancellationToken: 'Create a fresh token and pass it in the options before issuing the request. Use a new token for a retry.' },
  HttpCancellationToken: {
    Cancel: 'Request cancellation. Completion can race a late cancellation, so ignore stale results after the view changes.',
    IsCanceled: 'True once cancellation has been requested. This alone does not tell you whether the peer processed the request.',
  },
  HttpRequestOptions: { CancellationToken: 'Pass a token from HttpService to cancel outstanding work when the consumer goes away.' },
  HttpRequest: { Context: 'Optional context supplied by a verified workstation host. Ordinary HTTP handlers can leave this alone.' },
  HttpReplyOptions: { Release: 'Output lease for a verified workstation request. Omit it for an ordinary HTTP server.' },
  HttpServer: {
    RouteAsync: 'Register a callback that can respond after it returns. Call Respond once and check its boolean result. The client may have disconnected.',
    RouteWebSocket: 'Install an upgrade route before starting the server. Enforce allowed origins and authorization before accepting messages.',
  },
  WebSocketService: { ConnectAsync: 'Yield until the connection opens or fails. Use pcall in a scheduled task and handle errors separately from clean closure.' },
  WebSocketOptions: {
    ...Timing,
    ConnectTimeoutMs: 'Time budget for establishing the connection, in milliseconds.',
    Origin: 'Origin sent during the client handshake when required by the server.',
    Protocols: 'Ordered list of application subprotocols to offer. Read Subprotocol after connecting.',
    Headers: 'Additional HTTP headers for the opening handshake. Keep sensitive values out of logs.',
    CancellationToken: 'A token from HttpService for canceling the connection attempt.',
  },
  WebSocketServerOptions: {
    ...Timing,
    Protocols: 'Application subprotocols accepted on this route.',
    Origins: 'Allowed origins for the opening handshake. Authenticate the client separately.',
    Authorize: 'Examine the HTTP request and return a boolean before upgrading the connection.',
  },
  WebSocket: {
    State: 'Current phase, from Connecting to Open, Closing and Closed.',
    Subprotocol: 'Application protocol selected during the opening handshake.',
    CloseCode: 'Close status when available. It may be absent if the transport was interrupted.',
    CloseReason: 'Reason supplied with the close status. Treat peer text as untrusted.',
    SendAsync: 'Yield while sending one message. Specify the binary flag for arbitrary bytes. Handle queue and transport failures.',
    ReceiveAsync: 'Yield for the next complete message. A nil result ends the receive loop. Handle errors with pcall.',
    Close: 'Begin an orderly close with an optional status and reason. Continue receiving to observe the completed handshake.',
    Cancel: 'Abort pending operations when normal close cannot finish, for example during shutdown.',
  },
  WebSocketMessage: {
    Binary: 'True for a binary message. Check before treating Data as text.',
    Data: 'Message bytes in a Luau string. Use buffer.fromstring for binary parsing.',
  },
};
export const Members = { ...Existing };
for (const [Name, Descriptions] of Object.entries(Added)) Members[Name] = { ...Members[Name], ...Descriptions };
export const Notes = {
  ...UsageNotes,
  StorageService: ['Keys stay inside an application scope. Storage is unencrypted. Keep credentials out of it.', 'Use LuiWorkbench.Preferences for a small set of settings.'],
  HttpService: ['Schedule yielding calls with task.spawn or task.defer. Handle transport failure separately from a non-success HTTP status.'],
  FileService: ['These signatures are the binary provider interface. The Files module in LuiWorkbench handles the encoding, cancellation and ownership rules.'],
  WorkerService: ['Ordinary workers cannot manipulate the UI or inherit the parent’s OS access. Batch small messages and apply results on the owner thread.'],
  ImageResource: ['Limit each dimension to 4,096 pixels and the image to 1,048,576 pixels total. Encoded data is capped at 1 MiB. Strided pixel input is capped at 8 MiB.'],
};

const Appearance = {
  Code: `local Window = Instance.new("Window", { Title = "Settings", Size = UDim2.fromOffset(320, 140) })
local Apply = Instance.new("TextButton", {
    Parent = Window, Text = "Apply changes",
    Position = UDim2.fromOffset(20, 20), Size = UDim2.fromOffset(180, 44),
})
if app:GetService("PlatformService"):Supports("AppearanceProfiles") then
    Window.AppearanceProfile = "Portable"
    Window.ColorMode = "System"
    Window.Density = "Compact"
    Apply.Variant = "Primary"
    app:GetService("ThemeService"):SetWindowTheme(Window, {
        Version = 1,
        Light = { Accent = Color3.fromRGB(21, 93, 168) },
        Dark = { Accent = Color3.fromRGB(142, 197, 255) },
    })
end
Window.Visible = true`,
  Outcome: 'The button uses the window’s accent on a host that supports appearance profiles. Other hosts keep the default button.',
};
const Pixels = {
  Code: `local Window = Instance.new("Window", { Title = "Runtime image" })
local Bytes = buffer.create(4)
buffer.writeu8(Bytes, 2, 255) -- Red in BGRA
buffer.writeu8(Bytes, 3, 255) -- Opaque
local Image, Failure = app:GetService("AssetService"):FromPixels(
    Bytes, 1, 1, 4, "BGRA8Premultiplied"
)
if Image then
    Instance.new("ImageLabel", {
        Parent = Window, ImageResource = Image, Size = UDim2.fromOffset(80, 80),
    })
    Image:Close()
else
    print("[LUI:Image]", Failure)
end
Window.Visible = true`,
  Outcome: 'The label retains the red pixel after the handle closes. No asset file is needed. Check LoadState if the host cannot present the image.',
};
const File = {
  Code: `local Window = Instance.new("Window", { Title = "Document" })
local Pick = Instance.new("TextButton", {
    Parent = Window, Text = "Choose a file", Size = UDim2.fromOffset(240, 48),
})
Pick.Activated:Connect(function()
    Pick.Enabled = false
    app:GetService("FileService"):OpenFile(buffer.create(0), nil, function(Name, Handle, Failure)
        if Handle then Handle:Close() end
        Pick.Text = if Name then buffer.tostring(Name) else (Failure or "No selection")
        Pick.Enabled = true
    end)
end)
Window.Visible = true`,
  Capabilities: ['Dialogs'],
  Outcome: 'The button opens a picker, displays the returned name or cancellation result, and immediately releases the grant. No file contents are read.',
};
const Worker = {
  WorkerProject: true,
  Code: `local Workers = require("@Workers/Workers")
Workers.Start("./Compute", {}, function(Actor, Failure)
    if not Actor then error(Failure or "Start failed") end
    Actor:Send(12, function(Result, Why)
        Actor:Close()
        if Why then error(Why) end
        print("[LUI:Worker]", Result)
    end)
end)`,
  Files: { 'Compute.luau': `local Workers = require("@Workers/Workers")
return Workers.Handler(function(Value: number)
    return Value * Value
end)
` },
  Limits: 'Start with the download below. The host installs WorkerService only for an entry module that requires Workers. This project includes Workers, Messages and Json plus the matching module lock from parallel-viewer.',
  Outcome: 'With `--mode headless --diagnostics development` the log shows 144. The worker returns the square of 12 and the caller closes the actor after the reply.',
};
const Token = {
  Code: `local Http = app:GetService("HttpService")
local Token = Http:CreateCancellationToken()
local Options: HttpRequestOptions = {
    Url = "http://127.0.0.1:8080/status", CancellationToken = Token,
}
Token:Cancel()
if not Token.IsCanceled then Http:RequestAsync(Options) end
print(Token.IsCanceled)`,
  Outcome: 'Prints true. This example cancels before dispatch and makes no connection. For an outstanding request, cancel from a separate task or a view’s Destroying handler.',
  Capabilities: ['network.client'], Network: true,
};
const Updated = {
  FileService: File, WorkerService: Worker, ThemeService: Appearance,
  AssetService: Pixels, ImageResource: Pixels, HttpCancellationToken: Token,
  ...Object.fromEntries(['StorageService', 'NativeRequest', 'NativeHandle'].map(Name => [Name, {
    ...Examples[Name], Limits: 'Use a unique ApplicationId for your own app. This example uses an isolated key.',
  }])),
  PlatformService: {
    Code: 'local Host = app:GetService("PlatformService")\nprint(Host.OperatingSystem, Host.Architecture, Host.BackendName)\nprint(Host:Supports("AppearanceProfiles"))',
    Outcome: 'The log shows the host information and whether this host accepts appearance profiles.',
  },
};
export function SampleFor(Name, Inventory) {
  if (Name.startsWith('WebSocket')) {
    const Echo = Inventory.Examples['websocket-echo'];
    return {
      Code: Echo.Code, Capabilities: Echo.Capabilities, NetworkPolicy: Echo.NetworkPolicy,
      Outcome: 'With loopback port 18083 free, the client receives the exact text it sent, closes and prints the echo success message. The local server stops.',
    };
  }
  if (Name.endsWith('Init')) return SampleFor(Name.slice(0, -4), Inventory);
  return Updated[Name] ?? Examples[Name] ?? TypeExample(Name);
}
export function GlobalSample(Name) {
  return Name === 'app' ? Updated.PlatformService : Globals[Name];
}
export const ServiceRequirements = {
  FileService: 'Declare `Dialogs` for the user-facing picker. A provider must be available. Try the `selected-files` example.',
  DialogService: 'Declare `Dialogs` and use a host with a native picker. A returned path alone grants no filesystem access.',
  StorageService: 'Declare `Storage` and set `Storage.ApplicationId` in lui.json to give the project its own scope.',
  WorkerService: 'Use a captured project on a supported desktop or headless host. Include the worker module in `Modules.Files` and Workers in `Modules.Requires`. Ordinary workers require no native extension.',
  HttpService: 'Declare `network.client` and allow the destination in `NetworkPolicy`.',
  WebSocketService: 'Declare `network.client`. A local WebSocket server in the same project also needs `network.server`.',
  HttpServerService: 'Declare `network.server`. Use a loopback binding and allow the chosen port.',
  NetworkService: 'Declare `network.raw` plus `network.client` for outgoing traffic or `network.server` to listen.',
  ClipboardService: 'Declare `Clipboard` and check the host for clipboard support.',
  NotificationService: 'Declare `Notifications`. The Windows shell adapter handles requests. GTK reports unsupported.',
  TrayService: 'Declare `Tray` and use a host with the Windows shell adapter. GTK reports unsupported.',
};
