// The service worker's rules (sw.js imports this as served; src/lib/swcache.test.js checks it)
export const cacheName = (build) => `kepyur-${build}`;
export const isOurs = (name) => name.startsWith('kepyur-');
/** Same-origin GETs only: the site's own files. */
export const shouldCache = (req, origin) => req.method === 'GET' && new URL(req.url).origin === origin;
/** Old builds' caches to drop now: none while another window may still run an old build (it loads its fonts and
 *  OSD font lazily, under names only its own cache has); they go at a later activation with one window or none. */
export const cachesToDelete = (keys, current, windows) =>
  windows > 1 ? [] : keys.filter((k) => isOurs(k) && k !== current);
