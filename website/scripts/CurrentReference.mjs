import { Base, Page, Parsed, Paths, Schema, Symbols, Fields, Ref, Link, Inline, Fence, Inventory,
  SampleProject, PublishExample, DownloadLinks } from './Current.mjs';
import { Summaries, Members, Notes, ServiceRequirements, SampleFor, GlobalSample } from './Preview6Content.mjs';
import { GlobalSummaries } from './Editorial.mjs';

function Related(Name) {
  if (/^WebSocket|^Http|^Network|^Udp|^Tcp/.test(Name)) return Link('Networking and cancellation', 'guides/networking/');
  if (/^Image|^Asset|^File|^Dialog|^Storage|^Native/.test(Name)) return Link('Files, storage and images', 'guides/files/');
  if (/^Gui|^Window$|^Theme|^Text|^Color/.test(Name)) return Link('Appearance and color modes', 'guides/appearance/');
  if (/Worker|^task/.test(Name)) return Link('Workers and headless tools', 'guides/headless/');
  if (/^WindowService|PlatformService|TrayService/.test(Name)) return Link('Desktop integration', 'desktop/');
  if (/^UI|^Frame|^Scrolling|^UDim/.test(Name)) return Link('Layout and input', 'guides/layout/');
  return Link('Read an API signature', 'guides/reading-the-api/');
}
function Declaration(Code) {
  return '\n<details>\n<summary>Full SDK declaration</summary>\n' + Fence(Code) + '\n</details>\n';
}

function MembersFor(Item) {
  let Body = '';
  const Type = Parsed.Exports.get(Item.name);
  for (const [Kind, Title] of [['properties','Properties'], ['methods','Methods'], ['signals','Signals']]) {
    if (!Item[Kind].length) continue;
    Body += '\n## ' + Title + '\n';
    for (const Field of Item[Kind]) {
      Body += '\n### ' + Field.name + '\n\n' + Members[Item.name][Field.name] + '\n';
      if (Kind === 'methods') {
        Body += Fence(Field.name + Field.type.replace(/^\(Self: \w+(?:, )?/, '('));
      } else {
        const ReadOnly = Field.readOnly ?? new RegExp('\\bread\\s+' + Field.name + '\\s*:').test(Type);
        Body += '\n' + Inline(Field.type);
        if (Kind === 'signals') Body += ' · Connect with ' + Inline(':Connect(function(...) ... end)');
        else {
          if (ReadOnly) Body += ' · Read only';
          if (Field.default !== undefined) Body += ' · Default ' + Inline(Field.default === '' ? '""' : Field.default);
        }
        Body += '\n';
      }
      const Types = new Set((Field.type.match(/\b[A-Z]\w*/g) ?? []).filter(Name => Name !== Item.name && Paths.has(Name)));
      if (Types.size) Body += '\nSee ' + [...Types].map(Ref).join(' · ') + '\n';
    }
  }
  let Parent = Item.base;
  if (Parent) Body += '\n## Inherited members\n';
  while (Parent) {
    const Ancestor = Schema.classes.find(Entry => Entry.name === Parent);
    const Links = Fields(Ancestor).map(Field => Link(Field.name, Paths.get(Parent) + '#' + Field.name.toLowerCase()));
    if (Links.length) Body += '\n### From ' + Parent + '\n\n' + Links.join(' · ') + '\n';
    Parent = Ancestor.base;
  }
  return Body;
}
function Intro(Item) {
  const Name = Item.name;
  let Body = Summaries[Name] + '\n\n';
  if (Schema.classes.includes(Item)) {
    Body += Item.creatable ? 'Create with ' + Inline('Instance.new("' + Name + '", {...})') + '. ' : 'Shared base class. ';
    if (Item.base) Body += 'Inherits from ' + Ref(Item.base) + '. ';
    if (Item.creatable) {
      if (Name === 'Window') Body += 'Leave Parent unset for a top-level window.';
      else Body += Item.parentRule === 'visual' ? 'Attach it to the visual object it constrains.' : 'Use a Window, Frame or ScrollingFrame as Parent.';
      if (Item.acceptsChildren) Body += ' It can contain child content.';
    }
  } else if (Schema.services.includes(Item)) {
    Body += 'Get it with ' + Inline('app:GetService("' + Name + '")') + '. ' +
      (ServiceRequirements[Name] || 'No extra manifest token is needed for lookup. Check feature support on the selected host.');
  }
  return Body + '\n\n' + Related(Name) + '\n';
}

async function ShowSample(Key, Route, Example) {
  const Project = SampleProject(Key, Example, Route);
  await PublishExample(Project);
  let Body = '\n## Example\n\n';
  if (Example.Limits) Body += Example.Limits + '\n\n';
  if (Example.Capabilities?.length) {
    Body += 'Add ' + Example.Capabilities.map(Inline).join(', ') + ' to `Capabilities` in `lui.json`. ';
    if (Example.Storage) Body += 'Set `Storage.ApplicationId` to `com.example.docs` for this sample. ';
    if (Example.NetworkPolicy || Example.Network) Body += 'The download includes a loopback-only network policy. ';
    Body += Link('Project permissions', 'guides/capabilities/') + '\n\n';
  }
  if (Example.Assets) Body += 'Keep ' + Example.Assets.map(Inline).join(', ') + ' in the project and list it in `Assets`. The ZIP includes this file.\n\n';
  Body += '`Src/Main.luau`\n' + Fence(Example.Code);
  for (const [File, Code] of Object.entries(Example.Files ?? {})) {
    Body += '\nAdd ' + Inline(File) + ' to `Modules.Files` and save it as ' + Inline('Src/' + File) + '.\n' + Fence(Code);
  }
  Body += '\n' + Example.Outcome + '\n\n';
  if (Example.Recipe) Body += Link('Related complete recipes', 'guides/recipes/') + '\n\n';
  Body += '**Download this project** · ' + DownloadLinks(Key) +
    '\n\nChoose the pin for your ' + Link('SDK edition', 'guides/install/') + '. ' +
    Link('Host support', 'guides/platforms/') + ' varies, especially on Direct2D.\n';
  return Body;
}

function AboutType(Name) {
  if (Name.endsWith('Init')) return 'Initializer fields for ' + Name.slice(0, -4) + '. Supply this table as the second argument to Instance.new.';
  return ({
    App: 'The global app object provides access to services installed by the host.',
    Connection: 'Keep the result of Connect so you can disconnect a listener when its owner goes away.',
    Signal: 'Connect a callback to an event. Store the returned connection if you need to disconnect it.',
    InputSignal: 'A signal which passes an InputEvent to each callback.',
    InputEvent: 'The event payload passed to an input callback. Check its input type before reading device-specific data.',
    KeyboardInput: 'Key information supplied by the input system.',
    PointerInput: 'Coordinates and button information supplied by a pointer event.',
    KeyboardShortcut: 'The shortcut data supplied by a window shortcut event.',
    ShortcutSignal: 'A window shortcut event. Its scope is the application window.',
    ThemeSignal: 'Observe a host theme change and update content that depends on it.',
  })[Name] ?? GlobalSummaries[Name];
}
export async function GenerateReference() {
  const Guides = [
    ['Open a window', 'Window', 'TextButton'], ['Read input', 'TextBox', 'CheckBox', 'Slider'],
    ['Lay out a view', 'UIListLayout', 'UIGridLayout', 'ScrollingFrame'],
    ['Adapt colors and images', 'ThemeService', 'ImageLabel', 'AssetService'],
    ['Read a document or save settings', 'FileService', 'StorageService'],
    ['Run background work', 'WorkerService', 'NativeRequest'],
    ['Connect or listen', 'HttpService', 'WebSocketService', 'HttpServerService'],
    ['Inspect the host', 'PlatformService', 'PerformanceService'],
  ];
  let Index = 'Each entry includes setup, a complete project and the shipped Luau declaration. ' +
    Link('Learn to read a signature', 'guides/reading-the-api/') + '.\n\n' +
    '| Task | Start with |\n| --- | --- |\n' + Guides.map(([Task, ...Names]) => '| ' + Task + ' | ' + Names.map(Ref).join(' · ') + ' |').join('\n') +
    '\n\nFor external windows see ' + Link('desktop host services', 'desktop/') + '. For optional imports see ' + Link('libraries', 'libraries/') + '.\n';
  for (const [Group, Title] of [['classes','Classes'], ['services','Services'], ['objects','Records and resources']]) {
    Index += '\n## ' + Title + '\n\n';
    for (const Item of Schema[Group]) {
      const Name = Item.name;
      const Route = Paths.get(Name);
      Index += '- ' + Ref(Name) + ' — ' + Summaries[Name] + '\n';
      let Body = Intro(Item) + await ShowSample('API-' + Name, Route, SampleFor(Name, Inventory));
      if (Notes[Name]?.length) Body += '\n## Behavior and limits\n\n' + Notes[Name].map(Text => '- ' + Text).join('\n') + '\n';
      await Page(Route, Name, Summaries[Name], Body + MembersFor(Item) + Declaration(Parsed.Exports.get(Name)));
    }
  }
  const Reflected = new Set(Symbols.map(Item => Item.name));
  Index += '\n## Initializers and callback types\n\n';
  for (const [Name, Type] of Parsed.Exports) if (!Reflected.has(Name)) {
    const Route = Paths.get(Name);
    const Description = AboutType(Name);
    Index += Ref(Name) + ' · ';
    const Owner = Name.endsWith('Init') ? '\n\nSee ' + Ref(Name.slice(0, -4)) + ' for each field.' : '';
    await Page(Route, Name, Description, Description + Owner + '\n' + Fence(Type) +
      await ShowSample('Type-' + Name, Route, SampleFor(Name, Inventory)));
  }
  Index = Index.slice(0, -3) + '\n\n## Globals and constructors\n\n';
  for (const [Name, Type] of Parsed.Globals) {
    const Route = 'api/globals/' + Name.toLowerCase() + '/';
    const Description = GlobalSummaries[Name];
    Index += '- ' + Link(Name, Route) + ' — ' + Description + '\n';
    const CrossLink = Paths.has(Name) ? '\n\nSee also the ' + Ref(Name) + ' type.' : '';
    await Page(Route, Name + ' (global)', Description, Description + CrossLink + '\n' + Fence(Type) +
      await ShowSample('Global-' + Name, Route, GlobalSample(Name)));
  }
  await Page('api/', 'API reference', 'Find classes, services, resources, callback types and global constructors in the SDK.', Index);
}
