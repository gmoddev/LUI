import { defineRouteMiddleware } from '@astrojs/starlight/route-data';
import { ActiveVersion } from './Versions';

export const onRequest = defineRouteMiddleware(({ locals, url }) => {
  const Route = locals.starlightRoute;
  const Version = ActiveVersion(url.pathname);
  const Group = Route.sidebar.find(Item => Item.label === Version);
  if (Group?.type === 'group') Route.sidebar = Group.entries;
  for (const Key of ['prev', 'next'] as const) {
    const Target = Route.pagination[Key];
    if (Target && ActiveVersion(Target.href) !== Version) Route.pagination[Key] = undefined;
  }
});
