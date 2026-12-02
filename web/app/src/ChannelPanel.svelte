<script>
  // ChannelPanel.kt: the right-docked list of what the scan found; scan progress and Stop while scanning. While
  // nothing is watched it is the start screen: held open (no X), Last used on top, and a "Scan" prompt until the first scan.
  import Icon from './widgets/Icon.svelte';
  import Button from './widgets/Button.svelte';
  import Segmented from './widgets/Segmented.svelte';
  import SignalBars from './widgets/SignalBars.svelte';
  import SourceBadge from './widgets/SourceBadge.svelte';
  import { SCAN_FOR, rowState, panelRows, countText, pilotLabel } from './lib/panel.js';
  import { channelLabel, nearestChannel } from './lib/channels.js';
  import { toneVar } from './lib/tone.js';
  let { app, width, ontune, onsettings } = $props();

  let scanned = $state(false); // a scan has run since the page opened: until then the empty list asks for one
  let segment = $state(app.segment);
  const s = $derived(app.status);
  const scanning = $derived(s?.mode === 'scan');
  $effect(() => { if (scanning) scanned = true; });
  $effect(() => { segment = app.segment; });
  const watching = $derived(app.watched);
  const rows = $derived(s ? panelRows(s.pilots, watching ? s.watch : null) : []);
  const nothing = $derived(!scanning && rows.length === 0);
  const last = $derived(watching == null ? app.last : null);
  const isOn = (p) => watching != null && watching.kind === p.kind && Math.abs(watching.hz - p.mhz * 1e6) < 4e6;
  const label = (hz) => channelLabel(nearestChannel(app.channels, hz / 1e6)?.name ?? '', hz / 1e6);
</script>

<aside class="panel" style:width="{width}px" style:transform={app.panelShown ? 'none' : `translateX(${width}px)`}
  aria-label="Channels" aria-hidden={!app.panelShown} inert={!app.panelShown}>
  <header>
    <h2>Channels</h2>
    <span class="count">{s ? countText(s.mode, s.pilots.length) : ''}</span>
    <button class="icon" aria-label="Settings" onclick={onsettings}><Icon name="gear" size={22} /></button>
    {#if !app.panelHeld}
      <button class="icon" aria-label="Close channel list" onclick={() => (app.panelShown = false)}><Icon name="close" size={22} /></button>
    {/if}
  </header>

  {#if scanning}
    <div class="scanbar">
      <div class="col">
        <div class="line"><span class="title">Scanning · {SCAN_FOR[segment]}</span><span class="step">step {s.scanStep} of {s.scanSteps}</span></div>
        <div class="progress"><div style:width="{s.scanSteps > 0 ? (100 * s.scanStep) / s.scanSteps : 0}%"></div></div>
        <div class="listening">listening on {label(s.freqHz)}</div>
      </div>
      <Button label="Stop" small onclick={() => app.stopScan()} />
    </div>
  {:else}
    <div class="idlebar">
      <div class="grow"><Segmented options={SCAN_FOR} bind:selected={segment} height={40} label="Scan for" /></div>
      <Button label={scanned ? 'Rescan' : 'Scan'} icon="refresh" small onclick={() => app.scanFor(segment)} />
    </div>
  {/if}
  <div class="rule"></div>

  {#if last}
    <button class="last" onclick={() => app.pick(last)}>
      <span class="dim"><Icon name="clock" size={18} /></span>
      <span class="lcol"><span class="small">Last used</span><span class="lname">{label(last.hz)}</span></span>
      <SourceBadge kind={last.kind} std="Analog" />
    </button>
  {/if}

  <div class="list">
    {#if nothing}
      <div class="empty">
        <h3>{scanned ? 'Nothing found' : 'Scan to find your video'}</h3>
        <p>{scanned ? 'Is the drone powered, and its video transmitter on?' : 'Choose what to scan for, then Scan.'}</p>
        <Button label={scanned ? 'Rescan' : 'Scan'} icon="refresh" primary small onclick={() => app.scanFor(segment)} />
      </div>
    {:else}
      {#each rows as p (p.kind + '/' + p.mhz)}
        {@const on = isOn(p)}
        {@const [word, tone] = rowState(p, on)}
        <button class="row" class:on onclick={() => app.pick({ hz: p.mhz * 1e6, kind: p.kind })}>
          <span class="mark"></span>
          <span class="rcol">
            <span class="name">{pilotLabel(p, app.channels)}</span>
            <span class="meta"><SourceBadge kind={p.kind} std={p.std || 'Analog'} /><span class="state" style:color={toneVar(tone)}>{word}</span></span>
          </span>
          <SignalBars level={p.bars} />
        </button>
      {/each}
    {/if}
  </div>

  <div class="rule"></div>
  <div class="foot"><Button label="Tune manually" icon="grid" small onclick={ontune} /></div>
</aside>

<style>
  .panel { position: fixed; top: 0; right: 0; bottom: 0; background: var(--surface); border-left: 1px solid var(--line);
    display: flex; flex-direction: column; z-index: 10; transition: transform 240ms cubic-bezier(0, 0, 0.2, 1); }
  header { display: flex; align-items: center; padding: 6px 6px 4px 16px; }
  h2 { margin: 0; font: 600 18px var(--sans); }
  .count { flex: 1; margin-left: 10px; font: 500 12px var(--mono); color: var(--text3); }
  .icon { width: 48px; height: 48px; display: grid; place-items: center; border: 0; background: none; color: var(--text2); cursor: pointer; border-radius: 10px; }
  .icon:focus-visible { outline: 2px solid var(--accent); }
  .idlebar { display: flex; align-items: center; gap: 8px; padding: 0 12px 10px; }
  .grow { flex: 1; min-width: 0; }
  .scanbar { display: flex; align-items: center; gap: 10px; padding: 0 12px 12px 16px; }
  .col { flex: 1; min-width: 0; }
  .line { display: flex; }
  .title { flex: 1; font: 600 12px var(--mono); }
  .step { font: 500 12px var(--mono); color: var(--text2); }
  .progress { height: 6px; margin-top: 7px; border-radius: 3px; background: #26303a; overflow: hidden; }
  .progress div { height: 100%; background: var(--accent); border-radius: 3px; transition: width 240ms; }
  .listening { margin-top: 7px; font: 400 11px var(--mono); color: var(--text3); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .rule { height: 1px; background: var(--line); flex: none; }
  .last { display: flex; align-items: center; gap: 10px; min-height: 62px; padding: 0 16px; background: var(--selected);
    border: 0; color: var(--text); cursor: pointer; text-align: left; flex: none; }
  .dim { color: var(--text3); display: grid; }
  .lcol { flex: 1; display: flex; flex-direction: column; gap: 4px; }
  .small { font: 500 12px var(--sans); color: var(--text3); }
  .lname { font: 600 14px var(--mono); color: var(--accent); }
  .list { flex: 1; min-height: 0; overflow-y: auto; }
  .empty { height: 100%; display: flex; flex-direction: column; align-items: center; justify-content: center; text-align: center; padding: 12px 20px; }
  .empty h3 { margin: 0; font: 600 18px var(--sans); }
  .empty p { margin: 8px 0 14px; font: 400 13px/1.45 var(--sans); color: var(--text2); }
  .row { width: 100%; display: flex; align-items: center; min-height: 62px; border: 0; border-bottom: 1px solid var(--row-line);
    background: none; color: var(--text); cursor: pointer; padding: 0; text-align: left; }
  .row.on { background: var(--selected); }
  .mark { width: 3px; align-self: stretch; }
  .on .mark { background: var(--accent); }
  .rcol { flex: 1; display: flex; flex-direction: column; gap: 6px; margin-left: 13px; min-width: 0; }
  .name { font: 600 15px var(--mono); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .on .name { color: var(--accent); }
  .meta { display: flex; align-items: center; gap: 8px; }
  .state { font: 500 12px var(--sans); }
  .row :global(.bars) { margin: 0 16px 0 10px; }
  .row:focus-visible, .last:focus-visible { outline: 2px solid var(--accent); outline-offset: -2px; }
  .foot { padding: 10px 12px; display: grid; }
</style>
