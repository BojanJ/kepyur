// What the page does at start. The receiver's threads need cross-origin isolation, which GitHub Pages gets only
// through the service worker: on a first visit the page waits for it (sw-register.js reloads once it is set up)
// instead of starting a receiver that cannot run.
export function startupMode({ isolated, serviceWorker, secure, usb }) {
  if (!usb) return 'no-usb';
  if (isolated) return 'run';
  return serviceWorker && secure ? 'prepare' : 'unsupported';
}
