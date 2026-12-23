import Catalog from '../Releases.json';

export const Current = Catalog.Current;
export const Versions = Catalog.Versions;
export function ActiveVersion(Path: string) {
  if (Path.includes('/next/')) return '0.1.0-preview.2';
  if (Path.includes('/candidate/ffi/')) return 'experimental FFI';
  if (Path.includes('/candidate/preview.3/')) return 'preview.3 candidate';
  return Path.match(/\/docs\/sdk-([^/]+)\//)?.[1] || Current;
}
export function ReleaseRoot(Version: string) {
  const Entry = Versions.find(Item => Item.Version === Version);
  return '/LUI/docs/sdk-' + (Entry && !Entry.Path ? Version : Current);
}
