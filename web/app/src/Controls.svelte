<script>
  // Controls.kt: Tune / Stats / Settings over the video, shown by a click or a mouse move on the picture: fade in,
  // stay 4 s (restarted by each reveal), fade out; a second click hides them at once. Opposite the readout.
  import Icon from './widgets/Icon.svelte';
  import { controlsSide, controlsOverPicture, Side } from './lib/readout.js';
  let { app, ontune, onsettings } = $props();
  let up = $state(false);
  let timer = 0;

  export function reveal() {
    clearTimeout(timer);
    up = true;
    timer = setTimeout(() => (up = false), 4000);
  }
  export function toggle() {
    if (up) hide(); else reveal();
  }
  export function hide() {
    clearTimeout(timer);
    up = false;
  }
  const act = (fn) => () => { reveal(); fn(); };

  const side = $derived(controlsSide(app.placement));
  const margin = $derived(controlsOverPicture(app.letterbox) ? 8 : Math.max((app.letterbox - 150) / 2, 4));
  const channel = $derived((app.video?.channel ?? '').split(' ·')[0]);
</script>

<div class="controls" class:up style:left={side === Side.LEFT ? `${margin}px` : null} style:right={side === Side.RIGHT ? `${margin}px` : null}
  inert={!up} aria-hidden={!up}>
  <button class="item tall" aria-label="Tune" onclick={act(ontune)}>
    <Icon name="grid" size={20} /><span class="col"><span class="small">Tune</span><span class="ch">{channel}</span></span>
  </button>
  <button class="item" aria-label="Stats, {app.statsOn ? 'on' : 'off'}" onclick={act(() => (app.statsOn = !app.statsOn))}>
    <Icon name={app.statsOn ? 'eye' : 'eye_off'} size={20} /><span class="word">Stats</span>
  </button>
  <button class="item" aria-label="Settings" onclick={act(onsettings)}>
    <Icon name="gear" size={20} /><span class="word">Settings</span>
  </button>
</div>

<style>
  .controls { position: fixed; top: 50%; transform: translateY(-50%); display: flex; flex-direction: column; gap: 8px; z-index: 5;
    opacity: 0; transition: opacity 300ms; pointer-events: none; }
  .controls.up { opacity: 1; transition-duration: 150ms; pointer-events: auto; }
  .item { width: 150px; height: 52px; display: flex; align-items: center; gap: 8px; padding: 0 12px; border-radius: 12px;
    background: var(--raised); border: 1px solid var(--button-line); color: var(--text); cursor: pointer; text-align: left; }
  .item.tall { height: 60px; }
  .item:focus-visible { outline: 2px solid var(--accent); }
  .col { display: flex; flex-direction: column; min-width: 0; }
  .small { font: 500 12px var(--sans); color: var(--text3); }
  .ch { font: 600 12px var(--mono); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .word { font: 600 15px var(--sans); }
</style>
