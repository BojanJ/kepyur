// Registers sw.js (cross-origin isolation + offline). Loaded first, as a plain script. Reloads only when it has
// to, and never mid-flight: once if the page is not cross-origin isolated yet (the first visit), and once at
// start-up when a new deploy is waiting (it takes over, then the page loads from it).
(() => {
  const sw = navigator.serviceWorker;
  if (!sw || !window.isSecureContext) return;
  let reloading = false;
  let starting = true; // the first seconds: nothing is flying yet
  setTimeout(() => (starting = false), 3000);
  const reload = () => { if (!reloading) { reloading = true; location.reload(); } };
  sw.addEventListener('controllerchange', () => { if (!window.crossOriginIsolated || starting) reload(); });
  sw.register('sw.js', { type: 'module' }).then((reg) => {
    if (reg.waiting && starting) reg.waiting.postMessage('skipWaiting');
    if (reg.active && !sw.controller && !window.crossOriginIsolated) reload();
  }, (e) => console.error('service worker:', e));
})();
