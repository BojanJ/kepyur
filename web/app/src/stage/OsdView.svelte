<script>
  // OsdView.kt: the HDZero flight controller's OSD laid out as the goggles do (hdzero-goggle src/core/osd.c): on a
  // 1280 x 720 screen as tall as the picture and centred on it, 24 x 36 px glyphs of the Betaflight font, the
  // 50 x 18 grid at (20, 40); shrunk as a whole only where the window is narrower than 16:9.
  import fontUrl from '../osd/BTFL_000.bmp';
  let { osd, width, height, pictureHeight } = $props();
  let canvas;
  let font = $state(null);

  // the font once, its grey (0x7F7F7F) made transparent
  if (!globalThis.__kpOsdFont) {
    globalThis.__kpOsdFont = (async () => {
      const bmp = await createImageBitmap(await (await fetch(fontUrl)).blob());
      const c = new OffscreenCanvas(bmp.width, bmp.height);
      const x = c.getContext('2d');
      x.drawImage(bmp, 0, 0);
      const img = x.getImageData(0, 0, bmp.width, bmp.height);
      const d = img.data;
      for (let i = 0; i < d.length; i += 4) if (d[i] === 0x7f && d[i + 1] === 0x7f && d[i + 2] === 0x7f) d[i + 3] = 0;
      x.putImageData(img, 0, 0);
      return c;
    })();
  }
  globalThis.__kpOsdFont.then((f) => (font = f));

  $effect(() => {
    const { cols, rows, cells } = osd;
    const dpr = devicePixelRatio || 1;
    canvas.width = width * dpr; canvas.height = height * dpr;
    const c = canvas.getContext('2d');
    c.setTransform(dpr, 0, 0, dpr, 0, 0);
    c.clearRect(0, 0, width, height);
    if (!font || cols <= 0 || rows <= 0 || pictureHeight <= 0) return;
    const s = Math.min(pictureHeight / 720, width / 1280);
    const cw = 24 * s, ch = 36 * s;
    // 50 x 18 where the goggles put it; anything else (53 x 20) centred
    const x0 = width / 2 + s * (cols === 50 ? 20 - 640 : -cols * 12);
    const y0 = height / 2 + s * (rows === 18 ? 40 - 360 : -rows * 18);
    for (let r = 0; r < rows; r++)
      for (let col = 0; col < cols; col++) {
        const v = cells[r * cols + col] & 0x1ff;
        if (!v) continue;
        c.drawImage(font, (v % 16) * 24, Math.floor(v / 16) * 36, 24, 36, x0 + col * cw, y0 + r * ch, cw, ch);
      }
  });
</script>

<canvas bind:this={canvas} style:width="{width}px" style:height="{height}px"></canvas>

<style>
  canvas { position: absolute; inset: 0; pointer-events: none; }
</style>
