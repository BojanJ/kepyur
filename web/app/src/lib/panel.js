// ChannelPanel.kt's rules: what to scan for, each row's state, the rows, the count
import { Tone } from './tone.js';
import { SCAN_ANALOG, SCAN_HDZERO, SCAN_BOTH } from './kinds.js';
import { channelLabel, nearestChannel } from './channels.js';

export const SCAN_FOR = ['All', 'Analog', 'HDZero'];

export const scanSystems = (segment) => (segment === 1 ? SCAN_ANALOG : segment === 2 ? SCAN_HDZERO : SCAN_BOTH);

export const rowState = (p, watching) =>
  watching ? ['Watching', Tone.ACCENT] : p.ageS <= 15 ? ['Live', Tone.MUTED] : [`seen ${p.ageS}s ago`, Tone.CAUTION];

// pilots come only from scans: a channel watched from Last used or by hand gets a row of its own, first
export const panelRows = (pilots, w) =>
  !w || pilots.some((p) => p.kind === w.kind && Math.abs(p.mhz - w.mhz) < 4) ? pilots
    : [{ kind: w.kind, mhz: w.mhz, name: w.name, std: '', bars: w.bars, ageS: 0 }, ...pilots];

export const countText = (mode, n) => (mode === 'scan' ? `${n} found so far` : `${n} found`);

// a pilot's own name, else the channel table's
export const pilotLabel = (p, channels) => channelLabel(p.name.trim() ? p.name : nearestChannel(channels, p.mhz)?.name ?? '', p.mhz);
