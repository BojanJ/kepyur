<script>
  // One of the Android app's icons, in the current text colour
  import { ICONS } from '../lib/icons.js';
  let { name, size = 20 } = $props();
  const icon = $derived(ICONS[name]);
</script>

<svg width={size} height={size} viewBox={icon.vb} aria-hidden="true" fill="none" stroke-linecap="round" stroke-linejoin="round">
  {#each icon.paths as p}
    <path d={p.d} fill={p.fill ? 'currentColor' : 'none'} stroke={p.stroke ? 'currentColor' : 'none'} stroke-width={p.sw ?? 0} />
  {/each}
</svg>
