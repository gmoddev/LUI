import { strict as Assert } from 'node:assert';
import Path from 'node:path';
import { ReadText } from './Releases.mjs';
import { SampleFor } from './Preview6Content.mjs';
import { AssetLink, Base, DownloadLinks, Editions, Fence, FilesFor, Inline, Inventory, Json,
  Page, PublishExample, ReleaseLink, Release, Version, Site, SourceLink, Tutorials } from './Current.mjs';

export const Guides = {
  Release: ['release/', 'What shipped in Preview 6, the installer added in 6b and diagnostics in 6c.'],
  First: ['learn/first-project/', 'Create a native Luau window, connect a button and check your first project.'],
  Advanced: ['learn/advanced-project/', 'Build an app with multiple screens and reusable components in six downloadable stages.'],
  Desktop: ['desktop/', 'Group live applications in the supplied dock example and follow the inventory update protocol.'],
  Index: ['guides/', 'Choose a guide for your project, host and distribution.'],
  Install: ['guides/install/', 'Download and verify the Windows installer or the matched Windows and Linux SDK archives.'],
  Workflow: ['guides/workflow/', 'Move a project to another SDK version or edition using the exact toolchain pin.'],
  Diagnostics: ['guides/diagnostics/', 'Troubleshoot type errors, rejected imports, version mismatches and preview diagnostics.'],
  Appearance: ['guides/appearance/', 'Set window themes, follow system colors, choose typography roles and reset style overrides.'],
  Platforms: ['guides/platforms/', 'Compare WinUI, Direct2D, GTK and headless support before choosing a runtime.'],
  Direct2D: ['guides/direct2d/', 'Try the experimental native Windows host, check supported controls and distribute source projects.'],
  Packaging: ['guides/packaging/', 'Compile a Luau project, protect the debug sidecar, verify the signature and ship a standalone app.'],
  Headless: ['guides/headless/', 'Use standard streams, call a worker and understand optional service builds.'],
  Networking: ['guides/networking/', 'Run a local WebSocket echo and understand network policy and cancellation.'],
  Files: ['guides/files/', 'Work with picker grants, app-private preferences and immutable runtime images.'],
  Layout: ['guides/layout/', 'Size controls in logical units, arrange content and add keyboard access.'],
  Modules: ['guides/modules/', 'Declare local files, use SDK aliases and restore locked source packages.'],
  Capabilities: ['guides/capabilities/', 'Connect project requests to platform support and operator grants.'],
  Reading: ['guides/reading-the-api/', 'Turn type declarations into Luau calls and interpret callbacks and return types.'],
  Recipes: ['guides/recipes/', 'Download and run examples for images, a context menu, timing and local HTTP.'],
};

const Labels = {
  Setup: 'Windows installer', Portable: 'Windows Portable', Shared: 'Windows Shared WinUI',
  Direct2D: 'Windows Direct2D', Linux: 'Linux x64', Source: 'Source archive',
};
const Purposes = {
  Setup: 'Choose one of the three Windows x64 editions.',
  Portable: 'Default WinUI, bundled runtimes and a Direct2D host.',
  Shared: 'WinUI and Direct2D on a PC with shared runtimes.',
  Direct2D: 'Lightweight source projects using the native Windows host.',
  Linux: 'GTK desktop applications and headless tools.',
  Source: 'Build the framework from source. No installed CLI.',
};
const Size = Bytes => Bytes < 1048576 ? (Bytes / 1024).toFixed(1) + ' KiB' : (Bytes / 1048576).toFixed(1) + ' MiB';
const Downloads = '| Download | Size | Use it for |\n| --- | --- | --- |\n' +
  Object.entries(Labels).map(([Name, Label]) => '| [' + Label + '](' + AssetLink(Name) + ') | ' +
    Size(Release.Assets[Name].Bytes) + ' | ' + Purposes[Name] + ' |').join('\n');
const Details = (Label, Body) => '<details>\n<summary>' + Label + '</summary>\n\n' + Body + '\n</details>';
const Checksums = Details('SHA-256 for every download', Object.keys(Labels).map(Key => {
  const Asset = Release.Assets[Key];
  return Inline(Asset.File) + '\n' + Fence(Asset.Sha256, 'text');
}).join('\n'));
const Pins = Editions.map(Edition => Details(Labels[Edition] + ' · LuiToolchain.json',
  Fence(FilesFor(Tutorials[0], Edition).get('LuiToolchain.json'), 'json'))).join('\n\n');

export function Expand(Text) {
  const Tokens = {
    Base, Source: SourceLink, Release: ReleaseLink, Version, Pins, Checksums, Downloads,
    EchoManifest: Fence(Json(Inventory.Examples['websocket-echo'].Project), 'json'),
  };
  return Text.replace(/\{\{([\w./:-]+)\}\}/g, (_, Token) => {
    if (Object.hasOwn(Tokens, Token)) return Tokens[Token];
    const [Kind, Name, File = 'Main.luau'] = Token.split(':');
    if (Kind === 'Sample') {
      const Sample = SampleFor(Name, Inventory);
      return Fence(File === 'Main.luau' ? Sample.Code : Sample.Files[File]);
    }
    const Project = Tutorials.find(Item => Item.Name === Name);
    Assert.ok(Project, 'Unknown project ' + Token);
    if (Kind === 'Download') return '**' + Project.Title + '** · ' + DownloadLinks(Name);
    if (Kind === 'Code') return Fence(Project.Files[File]);
    if (Kind === 'Manifest') return Fence(FilesFor(Project, 'Portable').get('lui.json'), 'json');
    throw new Error('[LUI:Docs] Unknown template token ' + Token);
  });
}
export async function GuideData(Key) {
  const [Route, Description] = Guides[Key];
  const Source = await ReadText(Path.join(Site, 'Content/Preview6', Key + '.md.in'));
  const Heading = /^# (.+)\n/.exec(Source);
  Assert.ok(Heading, 'Missing guide title ' + Key);
  return [Route, Heading[1], Description, Expand(Source.slice(Heading[0].length))];
}
export async function GenerateGuides() {
  for (const Key of Object.keys(Guides)) await Page(...await GuideData(Key));
  for (const Project of Tutorials) await PublishExample(Project);
}
