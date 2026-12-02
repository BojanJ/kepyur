<script>
  // Widgets.kt primaryButton / secondaryButton: 52 px, 12 px corners, Plex Sans 600 15, an optional 18 px icon
  import Icon from './Icon.svelte';
  let { label, icon = null, primary = false, small = false, disabled = false, onclick } = $props();
</script>

<button class:primary class:small {disabled} {onclick}>
  {#if icon}<Icon name={icon} size={18} />{/if}<span>{label}</span>
</button>

<style>
  button { display: inline-flex; align-items: center; justify-content: center; gap: 8px; min-height: 52px; padding: 0 20px;
    border-radius: 12px; border: 1px solid var(--button-line); background: var(--raised); color: var(--text);
    font: 600 15px var(--sans); cursor: pointer; white-space: nowrap; }
  .primary { background: var(--text); border-color: var(--text); color: var(--on-light); }
  .small { min-height: 48px; padding: 0 12px; font-size: 14px; }
  button:disabled { opacity: 0.5; cursor: default; }
  button:focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; }
  button:not(:disabled):hover { filter: brightness(1.12); }
</style>
