// ported from android/app/src/test/java/com/kepyur/app/PanelTest.kt, case for case
import { test, expect } from 'vitest';
import { scanSystems, rowState, panelRows, countText, SCAN_FOR } from './panel.js';
import { diversityFrom } from './prefs.js';
import { Tone } from './tone.js';
import { ANALOG, HDZERO, SCAN_ANALOG, SCAN_HDZERO, SCAN_BOTH } from './kinds.js';

test('diversity_first_read', () => {
  expect(diversityFrom(null, null)).toBe('combine');
  expect(diversityFrom(null, true)).toBe('combine');
  expect(diversityFrom(null, false)).toBe('best');
  expect(diversityFrom('best', true)).toBe('best');
  expect(diversityFrom('combine', false)).toBe('combine');
  expect(diversityFrom('sideways', false)).toBe('combine'); // unknown: the default
});

test('scan_systems_map', () => {
  expect(SCAN_FOR).toEqual(['All', 'Analog', 'HDZero']);
  expect(scanSystems(0)).toBe(SCAN_BOTH);
  expect(scanSystems(1)).toBe(SCAN_ANALOG);
  expect(scanSystems(2)).toBe(SCAN_HDZERO);
});

const p = (age) => ({ kind: ANALOG, mhz: 5695.0, name: 'R2', std: 'NTSC', bars: 3, ageS: age });

test('row_state_watching_live_stale', () => {
  expect(rowState(p(3), false)).toEqual(['Live', Tone.MUTED]);
  expect(rowState(p(15), false)).toEqual(['Live', Tone.MUTED]);
  expect(rowState(p(30), false)).toEqual(['seen 30s ago', Tone.CAUTION]);
  expect(rowState(p(30), true)).toEqual(['Watching', Tone.ACCENT]);
});

const w = (mhz, kind = ANALOG) =>
  ({ kind, mhz, name: 'R4', locked: true, fps: 60, bars: 3, antennas: 1, latencyMs: 20, dropped: 0, usb: 'ok' });

test('panel_rows_watched_not_listed', () => {
  const rows = panelRows([], w(5769.0, HDZERO));
  expect(rows.length).toBe(1);
  expect(rows[0]).toEqual({ kind: HDZERO, mhz: 5769.0, name: 'R4', std: '', bars: 3, ageS: 0 });
});

test('panel_rows_watched_listed_no_duplicate', () => {
  const ps = [p(3), { kind: ANALOG, mhz: 5769.0, name: 'R4', std: 'PAL', bars: 2, ageS: 1 }];
  expect(panelRows(ps, w(5770.0))).toBe(ps);
  // same MHz, other system: a different row
  expect(panelRows(ps, w(5769.0, HDZERO)).length).toBe(3);
});

test('panel_rows_nothing', () => {
  expect(panelRows([], null)).toEqual([]);
  expect(panelRows([p(3)], null)).toEqual([p(3)]);
});

test('count_text', () => {
  expect(countText('scan', 3)).toBe('3 found so far');
  expect(countText('watch', 5)).toBe('5 found');
  expect(countText('idle', 0)).toBe('0 found');
});
