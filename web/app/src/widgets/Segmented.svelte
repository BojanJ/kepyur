<script>
  // Widgets.kt Segmented: a radio group of equal segments, the selected one light
  let { options, selected = $bindable(0), height = 42, label = '', onselect = () => {} } = $props();
</script>

<div class="seg" role="radiogroup" aria-label={label} style:--h="{Math.max(height, 40)}px">
  {#each options as o, i}
    <button role="radio" aria-checked={i === selected} class:on={i === selected} onclick={() => { selected = i; onselect(i); }}>{o}</button>
  {/each}
</div>

<style>
  .seg { display: flex; gap: 3px; padding: 3px; border-radius: 10px; background: var(--raised); border: 1px solid var(--line); }
  button { flex: 1; min-height: var(--h); border: 0; border-radius: 7px; background: transparent; color: var(--text2);
    font: 600 13px var(--sans); cursor: pointer; padding: 0 8px; white-space: nowrap; }
  button.on { background: var(--text); color: var(--on-light); }
  button:focus-visible { outline: 2px solid var(--accent); outline-offset: 1px; }
</style>
