# LUI documentation website

The public site uses Astro, Starlight and Pagefind under `/LUI/`. The [Documentation workflow](../.github/workflows/docs-pages.yml) runs the tests and checks every built page before deploying main to GitHub Pages. Pull requests build without deploying.

## Build and verify

Use the Node version in [the version file](../.node-version). From the website folder on the build worker, run

```text
npm ci --ignore-scripts --no-audit --no-fund
npm test
npm run build
npm run preview
```

Use the production preview for search testing. Open `/LUI/`, search for `WebSocketService`, then switch to Preview 2. Check a narrow viewport, keyboard navigation and both color schemes. The build checks local links, fragments, version options, archive notices, filters and project ZIPs. Generated pages, dependencies, search data and builds stay out of Git.

## Edit the current release

- [Releases.json](Releases.json) selects the public version and archived routes. [BuildSite.mjs](scripts/BuildSite.mjs) runs the archive and current generators in sequence.
- [Content/Preview6](Content/Preview6/) contains the guides. [CurrentGuides.mjs](scripts/CurrentGuides.mjs) maps each guide to its URL. Template tokens insert the same code, manifest and SDK pin that the user downloads.
- [Preview6Content.mjs](scripts/Preview6Content.mjs) supplies API additions. [CurrentReference.mjs](scripts/CurrentReference.mjs) joins them with the pinned schema and declarations. [CatalogNotes.mjs](scripts/CatalogNotes.mjs) explains each example, library and desktop service. Update these entries when a public surface changes.
- [Released/Preview6c](Released/Preview6c/) holds the SDK input snapshot. [Release.json](Released/Preview6c/Release.json) records the source commit, release assets and per-edition manifest hashes. The type file comes from the released SDK. The matching schema comes from the release source. [Current.mjs](scripts/Current.mjs) checks hashes, coverage and references.

To reproduce the catalog, verify the Portable archive against the tagged release, extract it and run the following with the absolute path to the folder containing SdkManifest.json.

```text
node scripts/CaptureSdk.mjs <absolute-extracted-Portable-SDK-directory>
```

The capture validates the pinned manifest and checks each input before extracting module signatures, type declarations, example requirements and desktop sidecars. It preserves the vendor bytes, locks and license for the Workers and desktop dock tutorials. The dock source stays unchanged in the snapshot. The tutorial copy adds the missing visibility assignment and enough width for GTK action labels. Compare the printed SHA-256 and the Git diff with the reviewed snapshot. The normal build neither needs an SDK installation nor consults the network for this information.

## Qualify the examples

The current generator writes the Portable projects to `../build/DocsReference/0.1.0-preview.6c/`. ZIPs under `public/downloads/0.1.0-preview.6c/<Edition>/` contain an individual pin for Portable, Shared, Direct2D or Linux. Extract each ZIP separately and run the matching SDK's `lui check lui.json` before publication. Run representative examples on a suitable host. A passing type check alone gives no assurance about window-manager or display behavior.

## Preserve old links

[ArchivedReleases.json](ArchivedReleases.json) freezes the Preview 1 and 2 generator, original source inputs and tutorial hashes. Its internal Current field identifies the last archived release. Do not update it to change public navigation. [Released/Candidate/Sources.json](Released/Candidate/Sources.json) records the commit and file hashes for the historical Preview 3 and FFI candidate pages. Their source is separate from the current libraries. The legacy `/next/` URLs still show their original Preview 2 content.

For a new release, keep the prior inputs, routes, project pins and download bytes available. Record new artifacts under a new snapshot directory and add a new generation pass before changing the default. Never point an old SDK path at a different contract.

Suggestions and bug reports are welcome. See [the contribution guide](../CONTRIBUTING.md).
