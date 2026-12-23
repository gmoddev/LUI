// Offline maintainer tool. Read a verified release once, never an in-progress checkout.
import { createHash as CreateHash } from 'node:crypto';
import { readFile as ReadFile, writeFile as WriteFile } from 'node:fs/promises';
import Path from 'node:path';
import { strict as Assert } from 'node:assert';
import { Usage } from './CatalogNotes.mjs';
import { ModuleDeclarations } from './LibraryReference.mjs';

const Sdk = process.argv[2];
if (!Sdk || !Path.isAbsolute(Sdk)) throw new Error('Supply the absolute path to the extracted Windows Portable SDK.');
const Hash = Data => CreateHash('sha256').update(Data).digest('hex');
const Snapshot = new URL('../Released/Preview6c/', import.meta.url);
const Release = JSON.parse(await ReadFile(new URL('Release.json', Snapshot)));
const ManifestBytes = await ReadFile(Path.join(Sdk, 'SdkManifest.json'));
Assert.equal(Hash(ManifestBytes), Release.Assets.Portable.ManifestSha256, 'Unexpected Portable manifest');
const Manifest = JSON.parse(ManifestBytes);
Assert.equal(Manifest.SdkVersion, Release.SdkVersion);
const Paths = Object.keys(Manifest.Files).sort();

async function Read(Name, Preserve = false) {
  Assert.ok(Object.hasOwn(Manifest.Files, Name), 'Unshipped file ' + Name);
  const Bytes = await ReadFile(Path.join(Sdk, Name));
  Assert.equal(Hash(Bytes), Manifest.Files[Name], 'Changed file ' + Name);
  if (Preserve) return Bytes.toString('utf8');
  return Bytes.toString('utf8').replace(/^\uFEFF/, '').replaceAll('\r\n', '\n');
}
Assert.equal(Hash(await Read('Tools/LUI.d.luau')), Release.DefinitionsSha256);
const Inventory = { Version: Manifest.SdkVersion, Libraries: {}, Examples: {}, Desktop: {} };
for (const File of Paths.filter(Name => /^Libraries\/\w+\/Library\.json$/.test(Name))) {
  const Catalog = JSON.parse(await Read(File));
  Assert.equal(Catalog.TargetSdk, Manifest.SdkVersion);
  Assert.equal(Catalog.SchemaVersion, 1);
  Assert.equal(File, 'Libraries/' + Catalog.Name + '/Library.json');
  const { Name, Requires = [], Status, NativeProvider, HostDeclaration } = Catalog;
  const Modules = {};
  for (const Entry of Catalog.Modules) {
    const Source = await Read('Libraries/' + Name + '/' + Entry.Name + '.luau');
    const Types = Object.fromEntries(ModuleDeclarations(Source));
    Assert.deepEqual(Object.keys(Types).sort(), [...Entry.Types].sort(), Name + ' types');
    const Functions = Source.split('\n').filter(Line => Line.startsWith('function ' + Entry.Name + '.'))
      .map(Line => Line.slice(9).replace(/\s+return .+ end$/, '').trimEnd());
    const Names = Functions.map(Line => /^(\w+)\.(\w+)\(.*\)/.exec(Line)?.[2]);
    Assert.ok(Names.length && Names.every(Boolean) && new Set(Names).size === Names.length, Name + ' signatures');
    if (Entry.Functions) Assert.deepEqual(Names.sort(), [...Entry.Functions].sort(), Name + ' functions');
    Assert.ok(!Modules[Entry.Name] && Entry.Summary);
    Modules[Entry.Name] = { Summary: Entry.Summary, Functions, Types };
  }
  Inventory.Libraries[Name] = { Status, Requires, NativeProvider, HostDeclaration, Modules };
}

const Excerpts = new Set(Object.values(Usage).map(([Example]) => Example));
for (const File of Paths.filter(Name => /^Examples\/[\w-]+\/lui\.json$/.test(Name))) {
  const Project = JSON.parse(await Read(File));
  const { Capabilities, Extensions, ExtensionDeclarations, Modules, NetworkPolicy, Storage } = Project;
  const Name = File.split('/')[1];
  const Code = await Read('Examples/' + Name + '/' + Project.Script);
  Inventory.Examples[Name] = {
    Capabilities, Extensions, ExtensionDeclarations, Requires: Modules.Requires, NetworkPolicy, Storage,
    ...(Excerpts.has(Name) && { Code }),
    ...(Name === 'websocket-echo' && { Code, Project }),
  };
}
for (const File of Paths.filter(Name => /^(Libraries\/LuiWorkbench|Examples\/desktop-dock)\/Desktop\w+\.json$/.test(Name))) {
  const Sidecar = JSON.parse(await Read(File));
  Assert.equal(Sidecar.Provider, 'Host');
  Assert.equal(Sidecar.AbiVersion, 1);
  for (const { Name, Methods, Signals } of Sidecar.Services) {
    const Service = Inventory.Desktop[Name] ??= { Declarations: [], Methods, Signals };
    Assert.deepEqual(Service.Methods, Methods);
    Assert.deepEqual(Service.Signals, Signals);
    Service.Declarations.push(File);
  }
}
// WorkerService is installed only when the entry owner requires Workers.
// Keep the exact bytes covered by the SDK's module lock, including line endings.
const Starter = 'Examples/parallel-viewer/';
Inventory.WorkerProject = { Project: JSON.parse(await Read(Starter + 'lui.json')), Files: {} };
for (const File of Paths.filter(Path => Path.startsWith(Starter + 'Vendor/') || Path === Starter + 'Modules.lock.json')) {
  Inventory.WorkerProject.Files[File.slice(Starter.length)] = await Read(File, true);
}
Inventory.WorkerProject.Files['LICENSE.txt'] = await Read('LICENSE.txt');
// The released dock omits its final visibility assignment. Preserve the original
// source here so the tutorial can show exactly how it differs from the SDK.
const Dock = 'Examples/desktop-dock/';
Inventory.DockProject = { Project: JSON.parse(await Read(Dock + 'lui.json')), Sources: {}, Files: {} };
for (const File of Inventory.DockProject.Project.Modules.Files) {
  Inventory.DockProject.Sources[File] = await Read(Dock + 'Src/' + File);
}
for (const File of Paths.filter(Name => Name.startsWith(Dock + 'Vendor/') ||
    Name === Dock + 'Modules.lock.json' || Name === Dock + 'DesktopWindows.json')) {
  Inventory.DockProject.Files[File.slice(Dock.length)] = await Read(File, true);
}
Inventory.DockProject.Files['LICENSE.txt'] = await Read('LICENSE.txt');
const Output = JSON.stringify(Inventory, null, 2) + '\n';
await WriteFile(new URL('Inventory.json', Snapshot), Output);
console.log('[LUI:Docs] InventorySha256', Hash(Output));
