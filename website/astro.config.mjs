import { defineConfig } from 'astro/config';
import Starlight from '@astrojs/starlight';

import { readFileSync as ReadFile } from 'node:fs';
import { copyFile as CopyFile } from 'node:fs/promises';

// Astro emits a directory for collection routes. GitHub Pages requires this filename.
const PagesRecovery = {
  name: 'lui-pages-404',
  hooks: {
    'astro:build:done': async ({ dir: Directory }) => {
      await CopyFile(new URL('404/index.html', Directory), new URL('404.html', Directory));
    },
  },
};

const Catalog = JSON.parse(ReadFile(new URL('./Releases.json', import.meta.url)));
const Version = 'docs/sdk-' + Catalog.Current;
const Page = (Label, Route) => ({ label: Label, link: Version + '/' + Route + '/' });
const Group = (Label, Route) => ({ label: Label, items: [{ autogenerate: { directory: Version + '/' + Route } }], collapsed: true });
const Current = [
  { label: 'Get started', items: [
    Page('What’s new in Preview 6', 'release'),
    Page('Install the SDK', 'guides/install'),
    Page('Your first window', 'learn/first-project'),
    Page('Build a modular app', 'learn/advanced-project'),
    Page('Upgrade a project', 'guides/workflow'),
    Page('Fix diagnostics', 'guides/diagnostics'),
  ] },
  { label: 'Build an app', items: [
    Page('All guides', 'guides'),
    Page('Layout and input', 'guides/layout'),
    Page('Appearance and themes', 'guides/appearance'),
    Page('Files, settings and images', 'guides/files'),
    Page('HTTP and WebSockets', 'guides/networking'),
    Page('Headless tools and workers', 'guides/headless'),
    Page('Capabilities and host access', 'guides/capabilities'),
    Page('Modules and dependencies', 'guides/modules'),
  ] },
  { label: 'Desktop and distribution', items: [
    Page('Choose a host', 'guides/platforms'),
    Page('Direct2D on Windows', 'guides/direct2d'),
    Page('Build a desktop dock', 'desktop'),
    Page('Desktop services', 'desktop/services'),
    Page('Build and sign an app', 'guides/packaging'),
  ] },
  { label: 'Examples and libraries', items: [
    Page('Small working projects', 'guides/recipes'),
    Page('Bundled examples', 'examples'),
    Page('Library catalog', 'libraries'),
    Page('LuiWorkbench', 'libraries/luiworkbench'),
  ] },
  { label: 'API reference', items: [
    Page('API overview', 'api'),
    Page('Read a signature', 'guides/reading-the-api'),
    Group('Classes', 'api/classes'),
    Group('Services', 'api/services'),
    Group('Types and initializers', 'api/types'),
    Group('Globals and constructors', 'api/globals'),
  ] },
];
function Sidebar(Entry) {
  if (Entry.Version === Catalog.Current) return Current;
  if (Entry.Path) return [{ label: Entry.Label, items: [{ autogenerate: { directory: Entry.Path.split('/').slice(0, 2).join('/') } }] }];
  const Root = 'docs/sdk-' + Entry.Version;
  const Categories = [['Learn', 'learn'], ['Guides', 'guides'], ['API', 'api']];
  if (Entry.Version === '0.1.0-preview.2') Categories.push(['Libraries', 'libraries']);
  return Categories.map(([Label, Path]) => ({
    label: Label, items: [{ autogenerate: { directory: Root + '/' + Path } }], collapsed: Label === 'API',
  }));
}
export default defineConfig({
  site: 'https://gmoddev.github.io',
  base: '/LUI',
  trailingSlash: 'always',
  integrations: [Starlight({
    title: 'LUI',
    description: 'Build desktop applications and headless tools in Luau. Guides and API reference for Windows and Linux.',
    social: [{ icon: 'github', label: 'LUI on GitHub', href: 'https://github.com/gmoddev/LUI' }],
    editLink: undefined,
    lastUpdated: false,
    // Our 404 lives in the docs collection alongside the guides.
    disable404Route: true,
    customCss: ['./src/styles/Docs.css'],
    components: {
      Header: './src/components/Header.astro', Footer: './src/components/Footer.astro',
      Hero: './src/components/Hero.astro', PageTitle: './src/components/PageTitle.astro',
      Search: './src/components/Search.astro',
    },
    routeMiddleware: './src/VersionNavigation.ts',
    sidebar: Catalog.Versions.map(Entry => ({ label: Entry.Version, items: Sidebar(Entry) })),
  }), PagesRecovery],
});
