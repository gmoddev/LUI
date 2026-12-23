import Test from 'node:test';
import Assert from 'node:assert/strict';
import { readFile as ReadFile } from 'node:fs/promises';
import Path from 'node:path';
import { Catalog, CheckCoverage, Editions, FilesFor, Inventory, Parsed, Paths, Release,
  SampleProject, Site, Tutorials, Version } from '../scripts/Current.mjs';
import { Runs, RunExample } from '../scripts/ExampleRuns.mjs';
import { CheckCatalog, DesktopReference } from '../scripts/CurrentCatalog.mjs';
import { GlobalSample, SampleFor } from '../scripts/Preview6Content.mjs';
import { Expand, GuideData, Guides } from '../scripts/CurrentGuides.mjs';
import { Hash, MakeZip } from '../scripts/Reference.mjs';

Test('the active SDK is distinct from the archived generator and matches the six release assets', () => {
  Assert.equal(Version, '0.1.0-preview.6c');
  Assert.equal(Catalog.Versions[0].Version, Version);
  Assert.equal(new Set(Catalog.Versions.map(Entry => Entry.Version)).size, Catalog.Versions.length);
  Assert.deepEqual(Object.keys(Release.Assets).sort(), [...Editions, 'Source', 'Setup'].sort());
  for (const Asset of Object.values(Release.Assets)) {
    Assert.match(Asset.Sha256, /^[a-f0-9]{64}$/);
    Assert.ok(Asset.Bytes > 0 && Asset.File.includes('6c'));
  }
  Assert.equal(new Set(Editions.map(Key => Release.Assets[Key].ManifestSha256)).size, Editions.length);
});
Test('all exported types, services, classes, members, globals and inventory entries have content', () => {
  Assert.deepEqual(CheckCoverage(), {
    Symbols: 61, Members: 322, Types: 90, Globals: 8, Libraries: 25, Examples: 40, DesktopServices: 17,
  });
  CheckCatalog();
  for (const Name of Parsed.Exports.keys()) {
    const Example = SampleFor(Name, Inventory);
    Assert.doesNotMatch(Example.Limits || '', /preview\.[12]\b/i, Name + ' setup is out of date');
  }
  Assert.equal(new Set(Paths.values()).size, Parsed.Exports.size);
  const Desktop = DesktopReference();
  for (const [Name, Service] of Object.entries(Inventory.Desktop)) {
    Assert.ok(Desktop.includes('## ' + Name + '\n'));
    for (const Method of Service.Methods) Assert.ok(Desktop.includes(Name + ':' + Method.Name + '('));
    for (const Signal of Service.Signals) Assert.ok(Desktop.includes(Name + '.' + Signal.Name + ' ('));
    for (const File of Service.Declarations) Assert.ok(Desktop.includes(File));
  }
});
Test('every project has one entry file, declared sources, reproducible ZIPs and the matching edition pin', () => {
  const Projects = [...Tutorials];
  for (const Name of Parsed.Exports.keys()) Projects.push(SampleProject('Type-' + Name, SampleFor(Name, Inventory), Paths.get(Name)));
  for (const Name of Parsed.Globals.keys()) Projects.push(SampleProject('Global-' + Name, GlobalSample(Name), 'api/globals/'));
  Assert.equal(Projects.length, 112);
  for (const Project of Projects) for (const Edition of Editions) {
    const Files = FilesFor(Project, Edition);
    const Pin = JSON.parse(Files.get('LuiToolchain.json'));
    Assert.equal(Pin.SdkVersion, Version);
    Assert.match(Pin.SdkManifestSha256, /^[a-f0-9]{64}$/);
    Assert.equal(Pin.SdkManifestSha256, Release.Assets[Edition].ManifestSha256);
    const Manifest = JSON.parse(Files.get('lui.json'));
    Assert.equal(Manifest.SchemaVersion, 2);
    Assert.equal(Files.get(Manifest.Script), Project.Files['Main.luau']);
    Assert.deepEqual([...Manifest.Modules.Files].sort(), Object.keys(Project.Files).sort());
    for (const Asset of Manifest.Assets) Assert.ok(Files.has(Asset));
    Assert.equal(Hash(MakeZip(Files)), Hash(MakeZip(FilesFor(Project, Edition))));
  }
});
Test('every launch command matches the host and declared services of the packaged example', () => {
  for (const [Name, Example] of Object.entries(Inventory.Examples)) {
    const [Mode] = Runs[Name];
    const Text = RunExample(Name);
    Assert.match(Mode, /^(?:project|headless)\b/, Name);
    if (Name === 'ffi-workbench') {
      Assert.ok(Example.Extensions.includes('Ffi'));
      Assert.ok(Text.includes('build ./lui.json --mode project --output ../WorkbenchDemo'));
      for (const Host of ['Lui.WinUI.exe', 'bin/lui-gtk']) Assert.ok(Text.includes(Host + ' --project ../WorkbenchDemo/Application/lui.json --allow-native'));
      continue;
    }
    if (Name === 'ffi-callback') {
      Assert.ok(Example.Requires.includes('Stdio') && Example.Extensions.includes('Ffi'));
      Assert.ok(Text.includes('build ./lui.json --mode headless --output ../CallbackDemo'));
      for (const Launcher of ['Start-LUI.exe', 'Start-LUI.sh']) Assert.ok(Text.includes(Launcher + ' --stdio --trusted-ffi'));
      continue;
    }
    Assert.ok(Text.includes('& $Lui run ./lui.json --mode ' + Mode), Name);
    Assert.ok(Text.includes('"$Lui" run ./lui.json --mode ' + Mode), Name);
    Assert.equal(Mode.includes('--stdio true'), Example.Requires.includes('Stdio'), Name);
    Assert.equal(Mode.includes('--tool '), Example.Requires.includes('Process'), Name);
    Assert.equal(Mode.includes('--trusted-ffi true'), Example.Extensions.includes('Ffi') && Mode.startsWith('headless'), Name);
    Assert.equal(Mode.includes('--allow-native true'), Mode.startsWith('project') &&
      (Example.Extensions.length > 0 || Example.Capabilities.includes('HostServices')), Name);
    const Providers = Example.Extensions.filter(Extension => Extension !== 'Ffi');
    Assert.deepEqual(Mode.match(/--providers (\w+)/)?.[1].split(',') ?? [], Providers, Name);
    if (Example.NetworkPolicy) {
      Assert.ok(Mode.includes('http://127.0.0.1:' + Example.NetworkPolicy.ClientPortMin), Name);
    }
  }
});
Test('the desktop demo opens its window and includes the complete declaration and vendor graph', () => {
  const Project = Tutorials.find(Item => Item.Name === 'Desktop-Dock');
  const Files = FilesFor(Project, 'Linux');
  Assert.ok(Files.get('Src/Main.luau').endsWith('Sync()\nDock.Visible = true\n'));
  Assert.deepEqual(JSON.parse(Files.get('lui.json')), Inventory.DockProject.Project);
  Assert.ok(Files.has('LICENSE.txt') && Files.has('DesktopWindows.json'));
  const Lock = JSON.parse(Files.get('Modules.lock.json'));
  for (const Package of Lock.Packages) for (const File of Package.Files) {
    Assert.equal(Hash(Buffer.from(Files.get('Vendor/' + Package.Alias + '/' + File.Path))), File.Sha256);
  }
});

Test('the worker download has a locked provider graph and the network demo uses only loopback', () => {
  const Files = FilesFor(SampleProject('Worker', SampleFor('WorkerService', Inventory)), 'Portable');
  const Manifest = JSON.parse(Files.get('lui.json'));
  Assert.ok(Manifest.Modules.Requires.includes('Workers'));
  const Lock = JSON.parse(Files.get(Manifest.Modules.Lock));
  for (const Dependency of Manifest.Modules.Dependencies) {
    const Package = Lock.Packages.find(Item => Item.Alias === Dependency.Alias);
    for (const File of Package.Files) {
      const Source = Files.get(Dependency.Root + '/' + File.Path);
      Assert.equal(Hash(Buffer.from(Source)), File.Sha256);
    }
  }
  Assert.ok(Files.has('LICENSE.txt'));
  const Echo = SampleFor('WebSocket', Inventory);
  Assert.deepEqual(Echo.Capabilities, ['network.client', 'network.server']);
  Assert.ok(Echo.NetworkPolicy.ClientLoopbackOnly && Echo.NetworkPolicy.ServerLoopbackOnly);
  Assert.equal(Echo.NetworkPolicy.ClientPortMin, 18083);
  Assert.equal(Echo.NetworkPolicy.ServerPortMax, 18083);
  Assert.match(Echo.Code, /127\.0\.0\.1:18083/);
});
Test('guide links and code come from the current project catalog', async () => {
  const Texts = [];
  for (const Key of Object.keys(Guides)) {
    const [, Title, Description, Text] = await GuideData(Key);
    Assert.ok(Title && Description && Text);
    Assert.doesNotMatch(Text, /\{\{(?:Code|Sample|Download|Manifest|Source|Base|Release|Version)\b/);
    Texts.push(Text);
  }
  const Body = Texts.join('\n');
  for (const Project of Tutorials) Assert.ok(Body.includes('/Portable/' + Project.Name + '.zip'), Project.Name);
  Assert.ok(Body.includes(Tutorials.find(Item => Item.Name === 'First-03-Event').Files['Main.luau'].trimEnd()));
  for (const Asset of Object.values(Release.Assets)) {
    Assert.ok(Body.includes(Asset.File));
    Assert.ok(Body.includes(Asset.Sha256));
  }
  Assert.throws(() => Expand('{{Code:Missing}}'));
  const Home = Expand(await ReadFile(Path.join(Site, 'Content/Preview6/Home.mdx.in'), 'utf8'));
  Assert.ok(Home.includes('SDK:' + Version));
  Assert.doesNotMatch(Home, /\{\{|sdk-0\.1\.0-preview\.[12]\//);
});
