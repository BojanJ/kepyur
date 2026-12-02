// Readout.kt's placement rules and the stats lines (Android dp as CSS px)
export const Placement = { LEFT_STACK: 'left-stack', RIGHT_STACK: 'right-stack', TOP_LINE: 'top-line', BOTTOM_LINE: 'bottom-line' };
export const Side = { LEFT: 'left', RIGHT: 'right' };

export const STACK_MIN = 150; // the 128 px stack plus its margin
export const CONTROLS_MIN = 158;

export function placeReadout(pos, letterbox) {
  if (pos === 'top') return Placement.TOP_LINE;
  if (pos === 'bottom') return Placement.BOTTOM_LINE;
  if (letterbox < STACK_MIN) return pos === 'right' ? Placement.BOTTOM_LINE : Placement.TOP_LINE;
  return pos === 'right' ? Placement.RIGHT_STACK : Placement.LEFT_STACK;
}

export const controlsSide = (p) => (p === Placement.RIGHT_STACK ? Side.LEFT : Side.RIGHT);
export const controlsOverPicture = (letterbox) => letterbox < CONTROLS_MIN;

export const statsLines = (s) => [
  `CPU ${Math.round(s.dspLoad * 100)} %`, `DROP ${s.dropped} / ${s.decodeDropped}`,
  ...Object.entries(s.latency).map(([k, v]) => `${k} ${Math.round(v)} ms`), `GAIN ${Math.round(s.gainDb)} dB`,
];
