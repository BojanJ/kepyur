<script>
  // Widgets.kt Toggle: a 60 x 48 target around a 52 x 30 track, announced as a switch
  let { checked = $bindable(false), label, disabled = false, onchange = () => {} } = $props();
</script>

<button role="switch" aria-checked={checked} aria-label={label} {disabled} class:on={checked}
  onclick={() => { checked = !checked; onchange(checked); }}><span class="knob"></span></button>

<style>
  button { width: 60px; height: 48px; border: 0; background: none; padding: 0; position: relative; cursor: pointer; flex: none; }
  button::before { content: ''; position: absolute; left: 4px; top: 9px; width: 52px; height: 30px; border-radius: 15px;
    background: var(--raised); box-shadow: inset 0 0 0 1px var(--button-line); }
  .on::before { background: var(--accent); box-shadow: none; }
  .knob { position: absolute; top: 12px; left: 7px; width: 24px; height: 24px; border-radius: 50%; background: var(--text3); transition: left 120ms; }
  .on .knob { left: 29px; background: var(--on-accent); }
  button:disabled { opacity: 0.5; cursor: default; }
  button:focus-visible { outline: 2px solid var(--accent); border-radius: 18px; }
</style>
