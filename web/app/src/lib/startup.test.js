// What the page does at start: run the receiver, wait for the service worker's first set-up, or say it can't
import { test, expect } from 'vitest';
import { startupMode } from './startup.js';

test('isolated_runs', () => expect(startupMode({ isolated: true, serviceWorker: true, secure: true, usb: true })).toBe('run'));
test('first_visit_waits_for_the_service_worker', () =>
  expect(startupMode({ isolated: false, serviceWorker: true, secure: true, usb: true })).toBe('prepare'));
test('no_isolation_possible_is_unsupported', () => {
  expect(startupMode({ isolated: false, serviceWorker: false, secure: true, usb: true })).toBe('unsupported');
  expect(startupMode({ isolated: false, serviceWorker: true, secure: false, usb: true })).toBe('unsupported');
});
test('no_webusb_is_unsupported_even_isolated', () => expect(startupMode({ isolated: true, serviceWorker: true, secure: true, usb: false })).toBe('no-usb'));
