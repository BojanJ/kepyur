// kepyur's service worker (a module worker, registered by sw-register.js).
// 1. Cross-origin isolation: GitHub Pages cannot send COOP/COEP, which the WebAssembly threads need, so every
//    response gets them here (after coi-serviceworker, MIT, Guido Zuidhof: coi-serviceworker.LICENSE).
// 2. Offline: install caches the whole site (precache.json, written by scripts/build-web.sh) under a cache named
//    by the build; the site's files are served from it first. A new deploy installs beside the old one and takes
//    over on a later load (sw-register.js); old caches go once no other window may still run an old build.
import { cacheName, shouldCache, cachesToDelete } from './swcache.js';

// scripts/build-web.sh writes the build's commit here: the cache's name, known offline, and a new sw.js per deploy
const BUILD = '__KEPYUR_BUILD__';
const CACHE = cacheName(BUILD);

self.addEventListener('install', (event) => {
  event.waitUntil((async () => {
    const { files } = await (await fetch('precache.json', { cache: 'no-store' })).json();
    const cache = await caches.open(CACHE);
    await cache.addAll(files.map((f) => new Request(f, { cache: 'reload' })));
    if (!self.registration.active) await self.skipWaiting(); // the first install controls the page at once
  })());
});

self.addEventListener('activate', (event) => {
  event.waitUntil((async () => {
    await self.clients.claim();
    const windows = (await self.clients.matchAll({ type: 'window' })).length;
    for (const k of cachesToDelete(await caches.keys(), CACHE, windows)) await caches.delete(k);
  })());
});

self.addEventListener('message', (e) => {
  if (e.data === 'skipWaiting') self.skipWaiting();
});

function isolated(response) {
  if (response.status === 0) return response; // opaque: cannot be rewritten
  const h = new Headers(response.headers);
  h.set('Cross-Origin-Embedder-Policy', 'require-corp');
  h.set('Cross-Origin-Resource-Policy', 'cross-origin');
  h.set('Cross-Origin-Opener-Policy', 'same-origin');
  return new Response(response.body, { status: response.status, statusText: response.statusText, headers: h });
}

self.addEventListener('fetch', (event) => {
  const r = event.request;
  if (r.cache === 'only-if-cached' && r.mode !== 'same-origin') return;
  event.respondWith((async () => {
    if (shouldCache(r, self.location.origin)) {
      const cache = await caches.open(CACHE);
      // this build's copy, else an older build's (a window still running it, now under this worker)
      const hit = (await cache.match(r, { ignoreSearch: r.mode === 'navigate' })) ?? (await caches.match(r));
      if (hit) return isolated(hit);
      const res = await fetch(r);
      if (res.ok) cache.put(r, res.clone()); // anything the precache missed, for next time offline
      return isolated(res);
    }
    return isolated(await fetch(r));
  })());
});
