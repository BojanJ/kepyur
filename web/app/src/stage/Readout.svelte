<script>
  // Readout.kt: channel, antenna bars (the Best arrow), FPS, LAT and the HDZero VTX's TEMP drawn on the window:
  // a 128 px stack in a letterbox, or one 20 px line along the top or bottom edge.
  import { Placement } from '../lib/readout.js';
  import { Tone } from '../lib/tone.js';
  let { video: v, placement: p, height = $bindable(0) } = $props();
  let canvas;
  // a canvas draws with what is loaded: wait for Plex Mono, then draw again
  let fontsReady = $state(false);
  document.fonts.load('600 12px "Plex Mono"').then(() => (fontsReady = true));

  const css = (name) => getComputedStyle(document.documentElement).getPropertyValue(name).trim();
  const toneColor = (t) => css(t === Tone.MUTED ? '--text3' : t === Tone.ACCENT ? '--accent' : t === Tone.CAUTION ? '--caution' : t === Tone.CRITICAL ? '--critical' : '--text');
  const stack = $derived(p === Placement.LEFT_STACK || p === Placement.RIGHT_STACK);
  const font = (px, w = 600) => `${w} ${px}px "Plex Mono"`;

  function lineWidth(c, s) {
    c.font = font(13); let w = c.measureText(s.channel).width;
    c.font = font(12);
    for (const a of s.antennas) w += 18 + c.measureText(a.letter).width + 6 + 32 + 6 + c.measureText(a.text).width;
    w += 18 + c.measureText('FPS ' + s.fps).width + 18 + c.measureText('LAT ' + s.lat).width;
    return s.temp != null ? w + 18 + c.measureText('TEMP ' + s.temp).width : w;
  }

  $effect(() => {
    fontsReady;
    const s = v;
    const dpr = devicePixelRatio || 1;
    const c = canvas.getContext('2d');
    const rows = s.antennas.length + (s.temp != null ? 3 : 2);
    const W = stack ? 128 : Math.ceil(lineWidth(c, s)) + 1;
    const H = stack ? 33 + 20 * (rows - 1) + 8 : 20;
    height = H;
    canvas.width = W * dpr; canvas.height = H * dpr;
    canvas.style.width = `${W}px`; canvas.style.height = `${H}px`;
    c.setTransform(dpr, 0, 0, dpr, 0, 0);
    c.shadowColor = css('--void'); c.shadowBlur = 2; c.shadowOffsetY = 1;
    const text = (t, x, y, color, px = 12, align = 'left') => { c.font = font(px); c.fillStyle = color; c.textAlign = align; c.fillText(t, x, y); };
    const bar = (x, cy, w, a) => {
      c.save(); c.shadowColor = 'transparent';
      c.fillStyle = css('--text'); c.globalAlpha = 0.16; c.beginPath(); c.roundRect(x, cy - 2, w, 4, 2); c.fill();
      c.globalAlpha = 1; c.fillStyle = toneColor(a.tone);
      const f = Math.min(Math.max(a.fraction, 0), 1);
      if (f > 0) { c.beginPath(); c.roundRect(x, cy - 2, w * f, 4, 2); c.fill(); }
      c.restore();
    };
    const mark = (x, cy) => { c.fillStyle = css('--accent'); c.beginPath(); c.moveTo(x, cy - 3); c.lineTo(x + 4, cy); c.lineTo(x, cy + 3); c.closePath(); c.fill(); };
    const letterColor = (a) => (a.tone === Tone.TEXT || a.tone === Tone.NONE ? css('--text2') : toneColor(a.tone));
    const kvStack = (k, val, t, y) => { text(k, 0, y, css('--text3')); text(val, 128, y, toneColor(t), 12, 'right'); };
    const kvLine = (k, val, t, x, y) => {
      text(k, x, y, css('--text3')); c.font = font(12); const vx = x + c.measureText(k).width;
      text(val, vx, y, toneColor(t)); c.font = font(12); return vx + c.measureText(val).width;
    };

    if (stack) {
      let y = 13;
      text(s.channel, 0, y, css('--text'), 13);
      y += 20;
      for (const a of s.antennas) {
        text(a.letter, 0, y, letterColor(a));
        c.font = font(12);
        if (a.active) mark(c.measureText(a.letter).width + 1, y - 4.5);
        bar(16, y - 4.5, 128 - 16 - 46, a);
        text(a.text, 128, y, toneColor(a.tone), 12, 'right');
        y += 20;
      }
      y += 4;
      kvStack('FPS', s.fps, s.fpsTone, y); y += 20;
      kvStack('LAT', s.lat, s.latTone, y); y += 20;
      if (s.temp != null) kvStack('TEMP', s.temp, s.tempTone, y);
    } else {
      const y = 14;
      let x = (W - lineWidth(c, s)) / 2;
      text(s.channel, x, y, css('--text'), 13); c.font = font(13); x += c.measureText(s.channel).width;
      for (const a of s.antennas) {
        x += 18;
        text(a.letter, x, y, letterColor(a)); c.font = font(12); x += c.measureText(a.letter).width + 6;
        if (a.active) mark(x - 5, y - 4.5);
        bar(x, y - 4.5, 32, a); x += 38;
        text(a.text, x, y, toneColor(a.tone)); c.font = font(12); x += c.measureText(a.text).width;
      }
      x += 18;
      x = kvLine('FPS ', s.fps, s.fpsTone, x, y) + 18;
      x = kvLine('LAT ', s.lat, s.latTone, x, y) + 18;
      if (s.temp != null) kvLine('TEMP ', s.temp, s.tempTone, x, y);
    }
  });
</script>

<canvas bind:this={canvas} class={p} aria-label="Link status: {v.channel}, FPS {v.fps}, latency {v.lat}"></canvas>

<style>
  canvas { position: absolute; pointer-events: none; }
  .left-stack { left: 14px; top: 14px; }
  .right-stack { right: 14px; top: 14px; }
  .top-line { left: 50%; transform: translateX(-50%); top: 6px; }
  .bottom-line { left: 50%; transform: translateX(-50%); bottom: 6px; }
</style>
