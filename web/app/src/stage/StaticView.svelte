<script>
  // StaticView.kt: analog "no picture": one 240 x 180 grey noise tile, tiled with one of 8 offsets, 30 times a second.
  import { onMount } from 'svelte';
  let { width, height } = $props();
  let canvas;

  onMount(() => {
    let seed = 1; // the same grain every time, as Random(1)
    const rnd = (n) => ((seed = (seed * 1103515245 + 12345) >>> 0) >>> 8) % n;
    const tile = new OffscreenCanvas(240, 180);
    const tc = tile.getContext('2d');
    const img = tc.createImageData(240, 180);
    for (let i = 0; i < 240 * 180; i++) {
      const g = 20 + rnd(180);
      img.data.set([g, g, g, 255], i * 4);
    }
    tc.putImageData(img, 0, 0);
    const offsets = Array.from({ length: 8 }, () => [rnd(240), rnd(180)]);
    const ctx = canvas.getContext('2d');
    const pattern = ctx.createPattern(tile, 'repeat');
    let n = 0;
    const id = setInterval(() => {
      const s = Math.max(canvas.height / 180, 1);
      n = (n + 1) & 7;
      ctx.imageSmoothingEnabled = false; // the grain stays hard
      pattern.setTransform(new DOMMatrix().translate(offsets[n][0] * s, offsets[n][1] * s).scale(s));
      ctx.fillStyle = pattern;
      ctx.fillRect(0, 0, canvas.width, canvas.height);
    }, 33);
    return () => clearInterval(id);
  });
</script>

<canvas bind:this={canvas} width={Math.round(width)} height={Math.round(height)}></canvas>

<style>
  canvas { position: absolute; inset: 0; width: 100%; height: 100%; image-rendering: pixelated; }
</style>
