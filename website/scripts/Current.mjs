import { strict as Assert } from 'node:assert';
import { readFile as ReadFile, writeFile as WriteFile, mkdir as MakeDirectory } from 'node:fs/promises';
import { fileURLToPath as ToPath } from 'node:url';
import Path from 'node:path';
import { ReadText } from './Releases.mjs';
import { Hash, Validate, MakeZip } from './Reference.mjs';
import { Summaries, Members, SampleFor, GlobalSample } from './Preview6Content.mjs';
import { Recipes } from './Recipes.mjs';
import { Checkpoints, ProjectFiles } from './Tutorials.mjs';

export const Site = ToPath(new URL('../', import.meta.url));
export const Catalog = JSON.parse(await ReadFile(Path.join(Site, 'Releases.json')));
export const Version = Catalog.Current;
export const Base = '/LUI/docs/sdk-' + Version;
export const Versions = Catalog.Versions;
export const Editions = ['Portable', 'Shared', 'Direct2D', 'Linux'];
export const Output = Path.join(Site, 'src/content/docs/docs/sdk-' + Version);
export const Downloads = Path.join(Site, 'public/downloads', Version);
export const Projects = Path.resolve(Site, '../build/DocsReference', Version);
const Current = Versions.find(Entry => Entry.Version === Version);
Assert.match(Version, /^\d+\.\d+\.\d+-preview\.\d+[a-z]?$/);
Assert.match(Current.Root, /^Released\/[A-Za-z0-9]+$/);
const Read = Name => ReadText(Path.join(Site, Current.Root, Name));
export const Release = JSON.parse(await Read('Release.json'));
export const ReleaseLink = 'https://github.com/gmoddev/LUI/releases/tag/' + Release.Tag;
export const AssetLink = Name => 'https://github.com/gmoddev/LUI/releases/download/' + Release.Tag + '/' + Release.Assets[Name].File;
export const SourceLink = 'https://github.com/gmoddev/LUI/blob/' + Release.Tag + '/';
export const Inline = Value => '`' + String(Value).replaceAll('|', '\\|') + '`';
export const Fence = (Source, Language = 'luau') => '\n```' + Language + '\n' + Source.trimEnd() + '\n```\n';
export const Json = Value => JSON.stringify(Value, null, 2) + '\n';
export const Link = (Text, Relative) => '[' + Text + '](' + Base + '/' + Relative + ')';
export const LibraryLink = Name => Link(Name, 'libraries/' + Name.toLowerCase() + '/');
export const List = (Names, Format = Inline) => Names.length ? Names.map(Format).join(', ') : 'None';

const Definitions = await Read('LUI.d.luau');
const SchemaText = await Read('schema.json');
const Snapshot = await Read('Inventory.json');
Assert.equal(Release.SdkVersion, Version);
Assert.equal(Release.Tag, 'sdk-v' + Version);
Assert.equal(Hash(SchemaText), Release.SchemaSha256, 'Snapshot schema changed');
Assert.equal(Hash(Snapshot), Release.InventorySha256, 'Snapshot inventory changed');
export const Inventory = JSON.parse(Snapshot);
Assert.equal(Inventory.Version, Version);
export const Schema = JSON.parse(SchemaText);
export const Parsed = Validate(Schema, Definitions, Release, Summaries);
export const Symbols = [...Schema.classes, ...Schema.services, ...Schema.objects];
export const Fields = Item => [...Item.properties, ...Item.methods, ...Item.signals];
export const Paths = new Map();
for (const [Group, Directory] of [['classes', 'classes'], ['services', 'services'], ['objects', 'types']]) {
  for (const Item of Schema[Group]) Paths.set(Item.name, 'api/' + Directory + '/' + Item.name.toLowerCase() + '/');
}
for (const Name of Parsed.Exports.keys()) if (!Paths.has(Name)) Paths.set(Name, 'api/types/' + Name.toLowerCase() + '/');
export function Ref(Name) {
  Assert.ok(Paths.has(Name), 'No API route for ' + Name);
  return Link(Name, Paths.get(Name));
}

export function CheckCoverage() {
  Assert.deepEqual(Object.keys(Members).sort(), Symbols.map(Item => Item.name).sort());
  for (const Item of Symbols) {
    const Entries = Members[Item.name];
    Assert.deepEqual(Object.keys(Entries).sort(), Fields(Item).map(Field => Field.name).sort(), Item.name);
    Assert.ok(Object.values(Entries).every(Text => typeof Text === 'string' && Text.trim()), Item.name);
  }
  for (const Name of Parsed.Exports.keys()) {
    const Example = SampleFor(Name, Inventory);
    Assert.ok(Example?.Code && Example.Outcome, 'Missing example for ' + Name);
  }
  for (const Name of Parsed.Globals.keys()) Assert.ok(GlobalSample(Name)?.Code, 'Missing global ' + Name);
  for (const Item of [...Object.values(Inventory.Examples), ...Object.values(Inventory.Libraries)]) {
    for (const Name of Item.Requires) Assert.ok(Inventory.Libraries[Name], 'Missing library ' + Name);
  }
  return {
    Symbols: Symbols.length, Members: Symbols.reduce((Count, Item) => Count + Fields(Item).length, 0),
    Types: Parsed.Exports.size, Globals: Parsed.Globals.size, Libraries: Object.keys(Inventory.Libraries).length,
    Examples: Object.keys(Inventory.Examples).length, DesktopServices: Object.keys(Inventory.Desktop).length,
  };
}

export async function Write(File, Data) {
  await MakeDirectory(Path.dirname(File), { recursive: true });
  await WriteFile(File, Data);
}
export async function Page(Route, Title, Description, Body) {
  Assert.match(Route, /^[a-z0-9/-]+\/$/);
  Assert.ok(Title && Description && Body && !/\{\{[A-Za-z][\w:.\/-]*\}\}/.test(Body.replace(/```[\s\S]*?```/g, '')), 'Unexpanded page ' + Route);
  const Header = '---\ntitle: ' + JSON.stringify(Title) + '\ndescription: ' + JSON.stringify(Description) + '\n---\n';
  const File = /^api\/[a-z]+\/[a-z0-9-]+\/$/.test(Route) ? Route.slice(0, -1) + '.md' : Route + 'index.md';
  await Write(Path.join(Output, File), Header + '\n' + Body.trim() + '\n');
}

function DockTutorial() {
  const Files = { ...Inventory.DockProject.Sources };
  const Main = Files['Main.luau'].trimEnd();
  Assert.ok(Main.endsWith('\nSync()') && !Main.includes('Dock.Visible'));
  Assert.ok(Main.includes('UDim2.fromOffset(760, 560)'));
  Files['Main.luau'] = Main.replace('UDim2.fromOffset(760, 560)', 'UDim2.fromOffset(960, 560)') + '\nDock.Visible = true\n';
  return { Name: 'Desktop-Dock', Title: 'Desktop dock with startup fix', Route: 'desktop/', DockProject: true, Files };
}

export const Tutorials = [...Checkpoints(), ...Recipes(), DockTutorial()];
export function FilesFor(Project, Edition) {
  Assert.ok(Editions.includes(Edition));
  const Files = ProjectFiles(Project, { SdkVersion: Version, SdkManifestSha256: Release.Assets[Edition].ManifestSha256 });
  const Manifest = JSON.parse(Files.get('lui.json'));
  if (Project.DockProject) {
    const Starter = Inventory.DockProject;
    Assert.deepEqual([...Starter.Project.Modules.Files].sort(), Manifest.Modules.Files);
    Object.assign(Manifest, Starter.Project);
    for (const [File, Source] of Object.entries(Starter.Files)) Files.set(File, Source);
  }
  if (Project.WorkerProject) {
    const Starter = Inventory.WorkerProject;
    Assert.deepEqual([...Starter.Project.Modules.Files].sort(), Manifest.Modules.Files);
    Object.assign(Manifest, { Sandbox: Starter.Project.Sandbox, Modules: Starter.Project.Modules });
    for (const [File, Source] of Object.entries(Starter.Files)) Files.set(File, Source);
  }
  if (Project.NetworkPolicy) Manifest.NetworkPolicy = Project.NetworkPolicy;
  else if (Project.Network || Project.Name === 'Recipe-Http') Manifest.NetworkPolicy = {
    ClientLoopbackOnly: true, ServerLoopbackOnly: true,
    ClientPortMin: 0, ClientPortMax: 0, ServerPortMin: 0, ServerPortMax: 0,
  };
  if (Project.Storage) Manifest.Storage = { ApplicationId: 'com.example.docs' };
  Files.set('lui.json', Json(Manifest));
  const Location = Project.Route || (Project.Name.startsWith('Recipe-') ? 'guides/recipes/'
    : Project.Name.startsWith('First-') ? 'learn/first-project/' : 'learn/advanced-project/');
  Files.set('README.md', '# ' + Project.Title + '\n\nLUI ' + Version + ' · ' + Edition + '\n\n' +
    'Extract the whole project. Check lui.json and open this folder with the matching SDK. ' +
    'The pin selects an SDK build. Feature support depends on the host.\n\n' +
    (Project.DockProject ? 'This copy adds Dock.Visible = true after Sync() and widens the initial window. It stores group preferences. Review DesktopWindows.json and the Luau before granting access to other windows. See the guide for launch instructions.\n\n' : '') +
    'https://gmoddev.github.io' + Base + '/' + Location + '\n');
  return Files;
}

export function SampleProject(Name, Sample, Route) {
  const Project = {
    Name, Route, WorkerProject: Sample.WorkerProject, Title: Name.replaceAll('-', ' '), Files: { 'Main.luau': Sample.Code, ...Sample.Files },
    Capabilities: Sample.Capabilities, NetworkPolicy: Sample.NetworkPolicy, Network: Sample.Network, Storage: Sample.Storage,
  };
  if (Sample.Assets) {
    const Images = Tutorials.find(Item => Item.Name === 'Recipe-Images').Assets;
    Project.Assets = Object.fromEntries(Sample.Assets.map(Key => {
      Assert.ok(Images[Key], 'Missing tutorial asset ' + Key);
      return [Key, Images[Key]];
    }));
  }
  return Project;
}
export function DownloadLinks(ProjectName) {
  return Editions.map(Edition => '[' + Edition + '](/LUI/downloads/' + Version + '/' + Edition + '/' + ProjectName + '.zip)').join(' · ');
}
export async function PublishExample(Project) {
  Assert.match(Project.Name, /^[A-Za-z0-9-]+$/);
  for (const Edition of Editions) {
    const Files = FilesFor(Project, Edition);
    await Write(Path.join(Downloads, Edition, Project.Name + '.zip'), MakeZip(Files));
    if (Edition === 'Portable') {
      for (const [File, Data] of Files) await Write(Path.join(Projects, Project.Name, File), Data);
    }
  }
}
