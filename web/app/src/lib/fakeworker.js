// A stand-in for public/worker.js and navigator.usb: the tests script it, and ?fake replays a scan and a watch so
// the UI can be looked at without an adapter.
const CHANNELS = JSON.stringify(
  Object.entries({ A: [5865, 5845, 5825, 5805, 5785, 5765, 5745, 5725], B: [5733, 5752, 5771, 5790, 5809, 5828, 5847, 5866],
    E: [5705, 5685, 5665, 5645, 5885, 5905, 5925, 5945], F: [5740, 5760, 5780, 5800, 5820, 5840, 5860, 5880],
    R: [5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917], L: [5362, 5399, 5436, 5473, 5510, 5547, 5584, 5621] })
    .flatMap(([b, fs]) => fs.map((mhz, i) => ({ name: `${b}${i + 1}`, mhz }))));

/** replies: op -> text | {ok, text} | (line) => {ok, text} | an array of those, used in turn. silent: ops never answered. */
export function fakeWorker({ replies = {}, silent = [] } = {}) {
  const defaults = { usb3: 'NotNeeded', open: 'USB 3', channels: CHANNELS };
  const used = {};
  const w = {
    sent: [],
    onmessage: null,
    emit(ev) {
      w.onmessage?.({ data: { t: 'ev', json: ev } });
    },
    postMessage(m) {
      if (m.t !== 'cmd') return;
      w.sent.push(m.text);
      const op = m.text.split(' ')[0];
      w.onCmd?.(m.text);
      if (silent.includes(op)) return;
      let r = replies[op] ?? defaults[op] ?? op;
      if (Array.isArray(r)) r = r[Math.min((used[op] = (used[op] ?? -1) + 1), r.length - 1)];
      if (typeof r === 'function') r = r(m.text);
      if (typeof r === 'string') r = { ok: true, text: r };
      queueMicrotask(() => w.emit({ ev: 'reply', cmd: op, ...r }));
    },
  };
  queueMicrotask(() => w.onmessage?.({ data: { t: 'ready' } }));
  return w;
}

const T4U = { vendorId: 0x2357, productId: 0x0115 };

/** navigator.usb with `n` paired adapters; replug() / unplug() fire its events. */
export function fakeUsb(n = 1) {
  const listeners = { connect: [], disconnect: [] };
  let devices = Array.from({ length: n }, () => ({ ...T4U }));
  return {
    async getDevices() { return devices; },
    async requestDevice() { if (!devices.length) throw Object.assign(new Error('none'), { name: 'NotFoundError' }); return devices[0]; },
    addEventListener(t, fn) { listeners[t].push(fn); },
    removeEventListener(t, fn) { listeners[t] = listeners[t].filter((f) => f !== fn); },
    replug(listed = true) {
      devices = listed ? [{ ...T4U }] : [];
      listeners.connect.forEach((f) => f({ device: { ...T4U } }));
    },
    unplug() {
      const d = devices[0] ?? { ...T4U };
      devices = [];
      listeners.disconnect.forEach((f) => f({ device: d }));
    },
  };
}

/** ?fake: a scan finds R1 analog and F4 HDZero, then a locked analog watch on R1 with two antennas. */
export function fakeScenario(w) {
  let mode = 'idle', step = 0, watch = null, t0 = 0;
  const pilots = [];
  w.onCmd = (line) => {
    const [op, a, b] = line.split(' ');
    if (op === 'scan') { mode = 'scan'; step = 0; }
    if (op === 'stop' && mode === 'scan') mode = pilots.length ? 'watch' : 'idle';
    if (op === 'watch') { mode = 'watch'; watch = { mhz: Number(a) / 1e6, kind: b === '1' ? 'hdzero' : 'analog' }; t0 = Date.now(); }
    if (op === 'idle') mode = 'idle';
  };
  setInterval(() => {
    if (mode === 'scan') {
      step++;
      if (step === 8) pilots.push({ kind: 'hdzero', mhz: 5800, name: 'F4', std: '', bars: 4, age_s: 0 });
      if (step === 20) pilots.push({ kind: 'analog', mhz: 5658, name: 'R1', std: 'NTSC', bars: 3, age_s: 0 });
      if (step >= 28) { mode = 'watch'; watch = { mhz: 5658, kind: 'analog' }; t0 = Date.now(); }
    }
    const locked = mode === 'watch' && Date.now() - t0 > 1200;
    const name = watch ? (pilots.find((p) => Math.abs(p.mhz - watch.mhz) < 4)?.name ?? '') : '';
    const jitter = Math.sin(Date.now() / 900) * 3;
    w.emit({ ev: 'status', st: {
      mode, freq_hz: 5658e6, scan_step: step, scan_steps: 28, open: true, usb3: true, chip: '8812BU',
      watch_hz: watch ? watch.mhz * 1e6 : 0, watch_kind: watch?.kind,
      watch: mode === 'watch' ? { kind: watch.kind, mhz: watch.mhz, name, locked, fps: locked ? 59.94 : 0, bars: 4, antennas: 2,
        latency_ms: 38 + jitter, dropped: 0, usb: 'ok' } : undefined,
      ant_snr_db: mode === 'watch' ? [27 + jitter, 19 - jitter] : [], pilots, dsp_load: 0.42, dropped: 0, decode_dropped: 0, gain_db: 30,
      latency: { usb_q: 1.2, demod: 6.1, decode_q: 0.4, decode: 9.8, field: 7.9, display: 4.1 },
      link: watch?.kind === 'hdzero' ? { vtx_temp: 0x84 } : undefined,
    } });
  }, 250);
}
