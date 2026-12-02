<script>
  // The shell, bottom to top: the video stage, the channel panel, the sheets (tune, settings), the status card, the guide.
  import Stage from './stage/Stage.svelte';
  import StatusCard from './StatusCard.svelte';
  import DriverGuide from './DriverGuide.svelte';
  import ChannelPanel from './ChannelPanel.svelte';
  import TuneScreen from './TuneScreen.svelte';
  import Controls from './Controls.svelte';
  import SettingsScreen from './SettingsScreen.svelte';
  import Debug from './Debug.svelte';
  import { keyAction } from './lib/keys.js';
  import { createRadio } from './lib/radio.js';
  import { createApp, ours } from './lib/app.svelte.js';
  import { makePrefs, browserStorage } from './lib/prefs.js';
  import { AppState } from './lib/signal.js';
  import { fakeWorker, fakeUsb, fakeScenario } from './lib/fakeworker.js';
  import { startupMode } from './lib/startup.js';

  const q = new URLSearchParams(location.search);
  const FAKE = q.has('fake');
  const DEBUG = q.has('debug');
  let worker, usb;
  if (FAKE) {
    worker = fakeWorker();
    fakeScenario(worker);
    usb = fakeUsb(1);
    globalThis.__usb = usb; // ?fake: unplug() / replug() from the console
  }
  const mode = FAKE ? 'run' : startupMode({ isolated: globalThis.crossOriginIsolated === true, serviceWorker: 'serviceWorker' in navigator,
    secure: globalThis.isSecureContext === true, usb: !!navigator.usb });
  if (!FAKE) {
    usb = mode === 'run' ? navigator.usb : null;
    // the radio, a path per build; not started while it could not run (no isolation yet): a worker that waits
    worker = mode === 'run' ? new Worker(`./r/${__BUILD__}/worker.js`, { type: 'module' }) : { postMessage() {}, onmessage: null };
  }
  const radio = createRadio(worker);
  const app = createApp({ radio, usb, prefs: makePrefs(browserStorage()) });
  globalThis.kpApp = app; // the console and the headless checks

  let guide = $state(false);
  let tune = $state(false);
  let settings = $state(false);
  let winW = $state(1280);
  const panelWidth = $derived(Math.max(260, (winW * 340) / 880));
  const running = $derived(app.state === AppState.RUNNING);
  $effect(() => { if (!running) { tune = false; settings = false; } });
  $effect(() => { if (app.panelShown) controls?.hide(); });
  const showCard = $derived(!usb || (app.state !== AppState.RUNNING && !app.unplugged));

  if (usb) usb.getDevices().then((ds) => ds.filter(ours).length === 1 && app.connect(false)); // one paired adapter: no click

  let controls;
  let fs = $state(false);
  let idle = $state(false);
  let idleTimer = 0;
  const dialogOpen = $derived(guide || tune || settings);

  const toggleFullscreen = () => (document.fullscreenElement ? document.exitFullscreen() : document.documentElement.requestFullscreen());

  function closeTop() {
    if (guide) guide = false;
    else if (settings) settings = false;
    else if (tune) { tune = false; app.panelShown = true; }
    else if (app.panelShown && !app.panelHeld) app.panelShown = false;
  }

  function keydown(e) {
    if (e.target.closest?.('input, textarea')) return;
    const a = keyAction(e, { dialogOpen, running });
    if (a === 'close') closeTop();
    else if (a === 'fullscreen') toggleFullscreen();
    else if (a === 'panel') { controls?.hide(); app.panelShown = true; }
    else if (a === 'stats') app.statsOn = !app.statsOn;
  }

  // a click on the picture: controls up or away; with the panel open (and not held), the panel away
  function pictureDown(e) {
    if (!running || e.button !== 0) return;
    if (!app.panelShown) controls?.toggle();
    else if (!app.panelHeld) app.panelShown = false;
  }
  // a mouse move shows the controls (and the corner buttons) for a while
  function wake(e) {
    idle = false;
    clearTimeout(idleTimer);
    idleTimer = setTimeout(() => (idle = true), 2500);
    if (e?.type === 'pointermove' && running && !app.panelShown && !dialogOpen && e.target.closest?.('.stage')) controls?.reveal();
  }
</script>

<svelte:window onkeydown={keydown} onpointermove={wake} bind:innerWidth={winW} />
<svelte:document onfullscreenchange={() => (fs = !!document.fullscreenElement)} />

<Stage {app} onpointer={pictureDown} />
{#if running && !app.panelShown}
  <Controls bind:this={controls} {app} ontune={() => { controls?.hide(); app.panelShown = true; }} onsettings={() => (settings = true)} />
{/if}
<button class="fs" class:idle title={fs ? 'Exit full screen (F)' : 'Full screen (F)'} aria-label="Full screen" onclick={toggleFullscreen}>
  <svg width="16" height="16" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.6">
    <path d={fs ? 'M5.5 1.5v4h-4M14.5 5.5h-4v-4M10.5 14.5v-4h4M1.5 10.5h4v4' : 'M1.5 5.5v-4h4M10.5 1.5h4v4M14.5 10.5v4h-4M5.5 14.5h-4v-4'} />
  </svg>
</button>
{#if running}
  <ChannelPanel {app} width={panelWidth} ontune={() => (tune = true)} onsettings={() => (settings = true)} />
{/if}
{#if tune && running}
  <TuneScreen channels={app.channels} recent={app.recent} current={app.watched}
    ontune={(t) => { tune = false; app.pick(t); }} onback={() => { tune = false; app.panelShown = true; }} />
{/if}
{#if settings && running}<SettingsScreen {app} debug={DEBUG} onback={() => (settings = false)} />{/if}
{#if showCard}<StatusCard {app} {mode} onguide={() => (guide = true)} />{/if}
{#if guide}<DriverGuide onback={() => (guide = false)} />{/if}
{#if DEBUG}<Debug {app} />{/if}

<style>
  .fs { position: fixed; right: 12px; bottom: 12px; z-index: 6; width: 40px; height: 40px; display: grid; place-items: center;
    border-radius: 10px; border: 1px solid var(--line); background: rgb(4 6 8 / 70%); color: var(--text2); cursor: pointer; transition: opacity 300ms; }
  .fs.idle { opacity: 0; }
  .fs:focus-visible { outline: 2px solid var(--accent); opacity: 1; }
</style>
