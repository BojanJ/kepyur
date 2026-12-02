<script>
  // The full-window sheet of SettingsScreen.kt / TuneScreen.kt: a 60 px bar (Back, title, then anything), a line, the body
  import Icon from './Icon.svelte';
  let { back = 'Back', title, onback, bar, children } = $props();
</script>

<div class="sheet" role="dialog" aria-modal="true" aria-label={title}>
  <div class="bar">
    <button class="back" onclick={onback}><Icon name="back" size={24} /><span>{back}</span></button>
    <h1>{title}</h1>
    <span class="grow"></span>
    {@render bar?.()}
  </div>
  <div class="body">{@render children()}</div>
</div>

<style>
  .sheet { position: fixed; inset: 0; background: var(--surface); display: flex; flex-direction: column; z-index: 20; }
  .bar { display: flex; align-items: center; min-height: 60px; padding: 0 16px 0 8px; border-bottom: 1px solid var(--line); flex: none; }
  .back { display: inline-flex; align-items: center; height: 48px; padding: 0 12px 0 6px; border: 0; background: none;
    color: var(--text2); font: 500 14px var(--sans); cursor: pointer; }
  .back:focus-visible { outline: 2px solid var(--accent); border-radius: 8px; }
  h1 { margin: 0 0 0 12px; font: 600 18px var(--sans); color: var(--text); }
  .grow { flex: 1; }
  .body { flex: 1; min-height: 0; display: flex; }
</style>
