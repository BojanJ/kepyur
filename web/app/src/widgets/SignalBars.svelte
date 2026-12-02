<script>
  // Widgets.kt SignalBars: four bars, 8 to 20 px; 3+ text, 2 caution, else critical
  let { level } = $props();
  const words = ['No signal', 'Weak signal', 'Fair signal', 'Good signal', 'Strong signal'];
  const l = $derived(Math.min(Math.max(level, 0), 4));
  const on = $derived(l >= 3 ? 'var(--text)' : l === 2 ? 'var(--caution)' : 'var(--critical)');
</script>

<span class="bars" role="img" aria-label="{words[l]}, {l} of 4 bars">
  {#each [8, 12, 16, 20] as hgt, i}<span style:height="{hgt}px" style:background={i < l ? on : 'var(--bar-off)'}></span>{/each}
</span>

<style>
  .bars { display: inline-flex; align-items: flex-end; gap: 3px; height: 20px; flex: none; }
  .bars span { width: 5px; border-radius: 1.5px; }
</style>
