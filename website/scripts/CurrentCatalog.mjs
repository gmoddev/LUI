import { strict as Assert } from 'node:assert';
import { Page, SourceLink, Inline, Fence, Link, LibraryLink, List, Inventory } from './Current.mjs';
import { Tasks, LibraryNotes, DesktopNotes, Usage, Parameters, Details } from './CatalogNotes.mjs';
import { RunExample, Runs } from './ExampleRuns.mjs';

const { Libraries, Examples, Desktop } = Inventory;
const ExampleLink = Name => Link(Inline(Name), 'examples/#' + Name);
const ProjectSource = Name => SourceLink + 'examples/' + Name + '/Src/Main.luau';
const ModulePath = (Name, Module) => 'libraries/' + Name.toLowerCase() + '/' + Module.toLowerCase() + '/';
const Import = (Name, Module) => Fence('local ' + Module + ' = require("@' + Name + '/' + Module + '")');

export function CheckCatalog() {
  Assert.deepEqual(Object.keys(Runs).sort(), Object.keys(Examples).sort());
  Assert.deepEqual(Object.keys(LibraryNotes).sort(), Object.keys(Libraries).sort());
  Assert.deepEqual(Object.keys(Usage).sort(), Object.keys(Libraries).sort());
  Assert.deepEqual(Object.keys(DesktopNotes).sort(), Object.keys(Desktop).sort());
  Assert.deepEqual(Object.values(Tasks).flatMap(Group => Object.keys(Group)).sort(), Object.keys(Examples).sort());
  for (const [Name, Library] of Object.entries(Libraries)) {
    const [Example, Start, End] = Usage[Name];
    Assert.ok(Examples[Example].Requires.includes(Name), Name + ' sample must declare this library');
    Assert.ok(Start > 0 && End >= Start && Examples[Example].Code?.trimEnd().split('\n').length >= End, Name + ' sample range');
    Assert.ok(Examples[Example].Code.includes('@' + Name + '/'), Name + ' sample import');
    for (const Module of Object.values(Library.Modules)) {
      Assert.ok(Module.Summary && Module.Functions.length);
      for (const Type of Object.values(Module.Types)) Assert.doesNotMatch(Type, /^(?:local |function )/m);
    }
  }
}
function Demonstration(Name) {
  const [Example, Start, End, Explanation] = Usage[Name];
  const Lines = Examples[Example].Code.split('\n').slice(Start - 1, End);
  const Indent = Math.min(...Lines.filter(Line => Line.trim()).map(Line => Line.search(/\S/)));
  const Code = Lines.map(Line => Line.slice(Indent)).join('\n');
  return '\n## In a working project\n\n' + Explanation + '\n\nExcerpt from [' + Example +
    '/Src/Main.luau, lines ' + Start + '–' + End + '](' + ProjectSource(Example) + '#L' + Start + '-L' + End + '). ' +
    'Open the ' + ExampleLink(Example) + ' project for its other imports and setup.\n' + Fence(Code);
}
function ModuleReference(Module) {
  let Body = '\n## Functions\n' + Fence(Module.Functions.join('\n'));
  for (const [Name, Declaration] of Object.entries(Module.Types)) Body += '\n## ' + Name + '\n' + Fence(Declaration);
  return Body;
}
async function LibraryPages() {
  let Index = 'Use these source libraries for common tasks such as JSON, settings and background work. Each ships in `Libraries` and is marked **Development** in its catalog. Keep the declarations and module lock with your project.\n\n' +
    Link('Add a library to a project', 'guides/modules/') + ' · ' + Link('Find a complete example', 'examples/') +
    '\n\n| Library | Choose it for | Native provider |\n| --- | --- | --- |\n';
  for (const [Name, Library] of Object.entries(Libraries)) {
    const Route = 'libraries/' + Name.toLowerCase() + '/';
    const Starts = Object.keys(Examples).filter(Key => Examples[Key].Requires.includes(Name));
    const Single = Object.keys(Library.Modules).length === 1;
    const Summary = Single ? Object.values(Library.Modules)[0].Summary : 'Commands, dock layouts, documents, settings and presentation.';
    Index += '| ' + LibraryLink(Name) + ' | ' + Summary + ' | ' + (Library.NativeProvider || '—') + ' |\n';
    let Body = Summary + '\n\n' + LibraryNotes[Name] + '\n\n## Project setup\n\n';
    Body += 'Start from ' + Starts.map(ExampleLink).join(', ') + '. Copy the complete project including `Vendor` and `Modules.lock.json`. ';
    Body += 'For an existing app, follow ' + Link('the module guide', 'guides/modules/') + '.\n\n';
    Body += '- Direct dependencies — ' + List(Library.Requires, LibraryLink) + '\n';
    if (Library.NativeProvider) Body += '- Native provider — ' + Inline(Library.NativeProvider) + '. Check the sidecar, the manifest and the operator’s native grant in the example.\n';
    if (Library.HostDeclaration) Body += '- Host declaration — ' + Inline(Library.HostDeclaration) + ' in the SDK library folder.\n';
    Body += '- [Implementation and usage notes](' + SourceLink + 'libraries/' + Name + '/README.md) at the release tag\n';
    if (Single) Body += '\n## Import\n' + Import(Name, Object.keys(Library.Modules)[0]);
    Body += Demonstration(Name);
    if (!Single) Body += '\n## Modules\n\n';
    for (const [Module, Info] of Object.entries(Library.Modules)) {
      const Path = ModulePath(Name, Module);
      if (!Single || Module !== Name) {
        const Details = Info.Summary + '\n\n' + LibraryLink(Name) + ' · ' +
          Link('Module setup', 'guides/modules/') + '\n' + Import(Name, Module) + ModuleReference(Info);
        await Page(Path, Module, Info.Summary, Details);
        Body += '\n' + Link(Module, Path) + ' — ' + Info.Summary + '\n';
      }
      if (Single) Body += ModuleReference(Info);
    }
    await Page(Route, Name, Summary, Body);
  }
  await Page('libraries/', 'Library catalog', 'Find a module, its imports, required libraries and the complete example that uses it.', Index);
}

async function ExamplePages() {
  let Body = 'Copy an entire `Examples/<name>` directory outside the SDK. Keep `Src`, `lui.json`, any vendor folders, locks and declarations together. ' +
    'These are the prepared Preview 6c projects. Skip older staging steps in the example READMEs. Use the files from your target platform for native providers and FFI assets.\n\n' +
    '## Run an example\n\n' +
    'From the SDK folder set `$Lui = (Resolve-Path .\\lui.cmd).Path` in PowerShell or `Lui="$PWD/lui"` on Linux. Change to your **copied project folder**. ' +
    'Run `& $Lui check ./lui.json` or `"$Lui" check ./lui.json`. Open **Run** under an example for the launch command. ' +
    'Set any additional path variables before running. Use test files, inspect native projects before granting access and close standard input when a stream is complete.\n\n' +
    Link('Set up the CLI', 'guides/install/') + ' · ' + Link('Understand grants', 'guides/capabilities/') +
    ' · ' + Link('Run a headless tool', 'guides/headless/') + '\n\n';
  for (const [Title, Entries] of Object.entries(Tasks)) {
    Body += '- [' + Title + '](#' + Title.toLowerCase().replaceAll(',', '').replaceAll(' ', '-') + ') · ' +
      Object.keys(Entries).map(ExampleLink).join(', ') + '\n';
  }
  for (const [Title, Entries] of Object.entries(Tasks)) {
    Body += '\n## ' + Title + '\n';
    for (const [Name, Description] of Object.entries(Entries)) {
      const Example = Examples[Name];
      Body += '\n### ' + Name + '\n\n' + Description + '\n\n' +
        '- [Read the entry file](' + ProjectSource(Name) + ') · ' + Inline('Examples/' + Name + '/lui.json') + '\n' +
        '- Manifest capabilities — ' + List(Example.Capabilities) + '\n';
      if (Example.Requires.length) Body += '- Libraries — ' + List(Example.Requires, LibraryLink) + '\n';
      if (Example.ExtensionDeclarations.length) Body += '- Declarations — ' + List(Example.ExtensionDeclarations) + '\n';
      if (Example.Extensions.length) Body += '- Native providers — ' + List(Example.Extensions) + '\n';
      if (Example.Storage) Body += '- Storage scope — ' + Inline(Example.Storage.ApplicationId) + '\n';
      Body += RunExample(Name);
      if (Example.NetworkPolicy) Body += '\n<details>\n<summary>Network policy</summary>\n' + Fence(JSON.stringify(Example.NetworkPolicy, null, 2), 'json') + '\n</details>\n';
    }
  }
  await Page('examples/', 'Bundled examples', 'Browse every project shipped in Examples by task, required libraries and manifest grants.', Body);
}

export function DesktopReference() {
  let Body = 'The tables below describe each optional host declaration included in the SDK. A declaration tells LUI how to call a provider. It cannot install a provider or grant access. ' +
    'Use ' + Link('the desktop dock walkthrough', 'desktop/') + ' to see the full permission and event flow.\n\n' +
    '| Service | Use it to |\n| --- | --- |\n';
  for (const [Name, [Title]] of Object.entries(DesktopNotes)) Body += '| [' + Name + '](#' + Name.toLowerCase() + ') | ' + Title + ' |\n';
  for (const [Name, [, Notes]] of Object.entries(DesktopNotes)) {
    const Service = Desktop[Name];
    const Files = Service.Declarations.map(File => '[' + Inline(File) + '](' + SourceLink + File.replace(/^[A-Z]/, Initial => Initial.toLowerCase()) + ')');
    Body += '\n## ' + Name + '\n\n' + Notes + '\n\n' + Files.join(' or ') + '\n';
    if (Details[Name]) Body += '\n' + Details[Name] + '\n';
    const Methods = Service.Methods.map(Method => {
      const Names = Parameters[Name][Method.Name]?.split(' ') ?? [];
      Assert.equal(Names.length, Method.Arguments.length, Name + '.' + Method.Name + ' parameter names');
      const Arguments = Method.Arguments.map((Type, Index) => Names[Index] + ': ' + Type);
      return Name + ':' + Method.Name + '(' + Arguments.join(', ') + ') -> ' + Method.Returns;
    });
    const Signals = Service.Signals.map(Signal => Name + '.' + Signal.Name + ' (' + Signal.Arguments.join(', ') + ')');
    Body += Fence(Methods.join('\n'), 'text');
    if (Signals.length) Body += '\n**Events**\n' + Fence(Signals.join('\n'), 'text');
  }
  return Body + '\n[Window geometry, result codes and provider constraints](' + SourceLink + 'docs/WORKBENCH-PRESENTATION.md)\n';
}
export async function GenerateCatalog() {
  CheckCatalog();
  await LibraryPages();
  await ExamplePages();
  await Page('desktop/services/', 'Desktop service reference', 'Which native desktop declarations to include, what they return and how to handle unavailable features.', DesktopReference());
}
