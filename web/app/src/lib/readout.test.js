// ported from android/app/src/test/java/com/kepyur/app/ReadoutTest.kt, case for case (dp as CSS px)
import { test, expect } from 'vitest';
import { Placement, Side, placeReadout, controlsSide, controlsOverPicture, statsLines } from './readout.js';
import { parseStatus } from './status.js';

test('wide_left_stacks', () => expect(placeReadout('left', 170)).toBe(Placement.LEFT_STACK));
test('wide_right_stacks', () => expect(placeReadout('right', 150)).toBe(Placement.RIGHT_STACK));
test('narrow_left_falls_back_to_top', () => expect(placeReadout('left', 120)).toBe(Placement.TOP_LINE));
test('narrow_right_falls_back_to_bottom', () => expect(placeReadout('right', 120)).toBe(Placement.BOTTOM_LINE));
test('top_is_line', () => expect(placeReadout('top', 300)).toBe(Placement.TOP_LINE));
test('bottom_is_line', () => expect(placeReadout('bottom', 300)).toBe(Placement.BOTTOM_LINE));

test('controls_opposite_readout', () => {
  expect(controlsSide(Placement.RIGHT_STACK)).toBe(Side.LEFT);
  expect(controlsSide(Placement.LEFT_STACK)).toBe(Side.RIGHT);
  expect(controlsSide(Placement.TOP_LINE)).toBe(Side.RIGHT);
});

test('controls_overlap_when_narrow', () => {
  expect(controlsOverPicture(157)).toBe(true);
  expect(controlsOverPicture(158)).toBe(false);
});

test('stats_lines_from_status', () => {
  const s = parseStatus({ mode: 'watch', dsp_load: 0.42, dropped: 3, decode_dropped: 1, gain_db: 20, latency: { usb_q: 2.1, demod: 4.0 }, usb3: true });
  const l = statsLines(s);
  for (const x of ['CPU 42 %', 'DROP 3 / 1', 'usb_q 2 ms', 'demod 4 ms', 'GAIN 20 dB']) expect(l).toContain(x);
});
