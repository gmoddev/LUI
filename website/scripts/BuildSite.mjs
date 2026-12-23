// Generate archived routes and downloads with their own frozen inputs first.
import './Build.mjs';
import { readFile as ReadFile, readdir as ReadDirectory, rm as Remove } from 'node:fs/promises';
import { strict as Assert } from 'node:assert';
import Path from 'node:path';
import { TagSearchPages } from './Documentation.mjs';
import { ReadText } from './Releases.mjs';
import { Site, Version, Output, Projects, Downloads, Json, Write, CheckCoverage, Schema, Release } from './Current.mjs';
import { GenerateReference } from './CurrentReference.mjs';
import { GenerateCatalog } from './CurrentCatalog.mjs';
import { Expand, GenerateGuides } from './CurrentGuides.mjs';

const ReportPath = Path.join(Site, 'BuildReport.json');
const Report = JSON.parse(await ReadFile(ReportPath));
const Coverage = CheckCoverage();
Assert.ok(!Report.Releases.some(Entry => Entry.SdkVersion === Version));
const Docs = Path.join(Site, 'src/content/docs');
for (const [Directory, Expected] of [
  [Output, Path.resolve(Docs, 'docs/sdk-' + Version)],
  [Downloads, Path.resolve(Site, 'public/downloads', Version)],
  [Projects, Path.resolve(Site, '../build/DocsReference', Version)],
]) {
  Assert.equal(Path.resolve(Directory), Expected);
  await Remove(Directory, { recursive: true, force: true });
}
await GenerateReference();
await GenerateCatalog();
await GenerateGuides();
await TagSearchPages(Output, Version);
const Home = Expand(await ReadText(Path.join(Site, 'Content/Preview6/Home.mdx.in')));
await Write(Path.join(Docs, 'index.mdx'), Home);
await Write(Path.join(Docs, '404.md'), Expand(await ReadText(Path.join(Site, 'Content/Preview6/NotFound.md.in'))));
const CountPages = async Root => (await ReadDirectory(Root, { recursive: true })).filter(Name => /\.mdx?$/.test(Name)).length;
const Current = {
  SdkVersion: Version, PublicCommit: Release.PublicCommit,
  SchemaSha256: Release.SchemaSha256, DefinitionsSha256: Release.DefinitionsSha256,
  Classes: Schema.classes.length, Services: Schema.services.length, Objects: Schema.objects.length,
  PublicTypes: Coverage.Types, Globals: Coverage.Globals, Pages: await CountPages(Output),
  Libraries: Coverage.Libraries, Examples: Coverage.Examples, DesktopServices: Coverage.DesktopServices,
};
const ProjectCount = (await ReadDirectory(Projects)).length;
Report.Releases.push(Current);
Report.Documentation.push({ Version, ...Coverage, ReferenceExamples: ProjectCount });
await Write(ReportPath, Json({
  ...Current, Pages: await CountPages(Docs), Releases: Report.Releases, Development: Report.Development,
  DocumentationRevision: '2026-12-23', Documentation: Report.Documentation,
}));
console.log('[LUI:Docs] ' + Version + ' · ' + Current.Pages + ' pages, ' + Coverage.Members +
  ' documented members and ' + ProjectCount + ' example projects with edition-specific SDK pins.');
