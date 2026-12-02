<script>
  // EdgeStripes.kt: 7 px bars on the window's left and right edges with a 28 px glow. A tone fades in over 150 ms;
  // when it clears it holds 2 s (the "back" accent none) and fades out over 600 ms. Only a critical edge pulses.
  import { Tone, toneVar } from '../lib/tone.js';
  let { left, right, pulse } = $props();

  function edge() {
    let s = $state({ tone: Tone.NONE, on: false, ms: 150 });
    let timer = 0;
    return {
      get s() { return s; },
      set(t) {
        if (t !== Tone.NONE) {
          clearTimeout(timer); timer = 0;
          s.tone = t; s.ms = 150; s.on = true;
        } else if (s.on && !timer) {
          const out = () => { s.ms = 600; s.on = false; timer = 0; };
          if (s.tone === Tone.ACCENT) out(); else timer = setTimeout(out, 2000);
        }
      },
    };
  }
  const L = edge(), R = edge();
  $effect(() => L.set(left));
  $effect(() => R.set(right));
</script>

{#each [[L, 'l'], [R, 'r']] as [e, side]}
  {#if e.s.tone !== Tone.NONE}
    <div class="edge {side}" class:pulse={pulse && e.s.tone === Tone.CRITICAL}
      style:--c={toneVar(e.s.tone)} style:opacity={e.s.on ? 1 : 0} style:transition-duration="{e.s.ms}ms">
      <div class="bar"></div><div class="glow"></div>
    </div>
  {/if}
{/each}

<style>
  .edge { position: absolute; top: 0; bottom: 0; width: 35px; display: flex; pointer-events: none; transition-property: opacity; }
  .edge.l { left: 0; }
  .edge.r { right: 0; flex-direction: row-reverse; }
  .bar { width: 7px; background: var(--c); }
  .glow { width: 28px; background: linear-gradient(to right, color-mix(in srgb, var(--c) 55%, transparent), transparent); }
  .r .glow { background: linear-gradient(to left, color-mix(in srgb, var(--c) 55%, transparent), transparent); }
  .pulse > * { animation: pulse 1s linear infinite; }
  @keyframes pulse { 0%, 100% { opacity: 0.8; } 25% { opacity: 1; } 75% { opacity: 0.6; } }
</style>
