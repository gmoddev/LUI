import { defineCollection } from 'astro:content';
import { docsLoader, i18nLoader } from '@astrojs/starlight/loaders';
import { docsSchema, i18nSchema } from '@astrojs/starlight/schema';

export const collections = {
  i18n: defineCollection({ loader: i18nLoader(), schema: i18nSchema() }),
  docs: defineCollection({
    loader: docsLoader({ generateId: ({ entry: Entry }) => Entry.replaceAll('\\', '/').replace(/\.mdx?$/, '').replace(/\/index$/, '') }),
    schema: docsSchema(),
  }),
};
