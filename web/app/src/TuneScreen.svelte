<script>
  // TuneScreen.kt: pick a channel by hand, as the chosen video system. Recent on the left, the band grid on the
  // right; with HDZero chosen, the channels it does not use are dimmed.
  import Sheet from './widgets/Sheet.svelte';
  import Segmented from './widgets/Segmented.svelte';
  import SourceBadge from './widgets/SourceBadge.svelte';
  import Icon from './widgets/Icon.svelte';
  import { bandGrid, hdzeroUses, channelLabel, nearestChannel } from './lib/channels.js';
  import { ANALOG, HDZERO } from './lib/kinds.js';
  let { channels, recent, current, ontune, onback } = $props();

  let seg = $state(current?.kind === HDZERO ? 1 : 0);
  const kind = $derived(seg === 1 ? HDZERO : ANALOG);
  const grid = $derived(bandGrid(channels));
  const isCurrent = (hz, k) => current != null && current.kind === k && Math.abs(current.hz - hz) <= 1e6;
</script>

<Sheet back="Channels" title="Tune manually" {onback}>
  {#snippet bar()}
    <span class="sys">Video system</span>
    <div class="seg"><Segmented options={['Analog', 'HDZero']} bind:selected={seg} height={42} label="Video system" /></div>
  {/snippet}
  <div class="body">
    <div class="recent">
      <div class="rhead"><Icon name="clock" size={15} /><span>Recent</span></div>
      {#each recent as t}
        {@const on = isCurrent(t.hz, t.kind)}
        {@const name = channelLabel(nearestChannel(channels, t.hz / 1e6)?.name ?? '', t.hz / 1e6)}
        <button class="tile" class:on onclick={() => ontune(t)}
          aria-label="{name}, {t.kind === HDZERO ? 'HDZero' : 'Analog'}{on ? ', tuned' : ''}">
          <span class="tname">{name}</span><SourceBadge kind={t.kind} std="Analog" />
        </button>
      {/each}
    </div>
    <div class="grid" role="grid" aria-label="Channels">
      <div class="grow head"><span></span>{#each [1, 2, 3, 4, 5, 6, 7, 8] as i}<span>{i}</span>{/each}</div>
      {#each grid as [band, cs]}
        <div class="grow" role="row">
          <span class="band">{band}</span>
          {#each cs as c}
            {@const on = isCurrent(c.mhz * 1e6, kind)}
            {@const off = kind === HDZERO && !hdzeroUses(c.name)}
            <button class="cell" class:on class:off disabled={off} role="gridcell"
              aria-label="{c.name} · {c.mhz} MHz{on ? ', tuned' : ''}{off ? ', not used by HDZero' : ''}"
              onclick={() => ontune({ hz: c.mhz * 1e6, kind })}>
              <span class="cn">{c.name}</span><span class="cm">{c.mhz} MHz</span>
            </button>
          {/each}
        </div>
      {/each}
    </div>
  </div>
</Sheet>

<style>
  .sys { font: 400 13px var(--sans); color: var(--text3); margin-right: 12px; }
  .seg { width: 236px; }
  .body { flex: 1; display: flex; gap: 16px; padding: 0 16px 16px; overflow: auto; }
  .recent { width: 176px; flex: none; display: flex; flex-direction: column; gap: 8px; padding-top: 8px; }
  .rhead { display: flex; align-items: center; gap: 6px; height: 18px; color: var(--text3); font: 500 13px var(--sans); }
  .tile { min-height: 62px; display: flex; flex-direction: column; align-items: flex-start; justify-content: center; gap: 6px;
    padding: 0 12px; border-radius: 10px; background: var(--raised); border: 1px solid var(--line); color: var(--text); cursor: pointer; }
  .tile.on { background: var(--selected); border-color: var(--accent); }
  .tname { font: 600 14px var(--mono); }
  .on .tname { color: var(--accent); }
  .grid { flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 4px; padding-top: 8px; }
  .grow { display: grid; grid-template-columns: 24px repeat(8, 1fr); gap: 4px; min-height: 50px; }
  .grow.head { min-height: 18px; font: 400 12px var(--mono); color: var(--text3); text-align: center; }
  .band { display: grid; align-items: center; font: 600 15px var(--mono); color: var(--text2); }
  .cell { display: flex; flex-direction: column; align-items: center; justify-content: center; border-radius: 8px;
    background: var(--raised); border: 1px solid var(--line); color: var(--text); cursor: pointer; padding: 0 4px; min-width: 0; }
  .cn { font: 600 15px var(--mono); }
  .cm { font: 500 11px var(--mono); color: #9aa6b1; white-space: nowrap; }
  .cell.on { background: var(--accent); border-color: var(--accent); color: var(--on-accent); }
  .cell.on .cm { color: var(--on-accent); }
  .cell.off { background: none; border-color: var(--row-line); color: #4f5a64; cursor: default; }
  .cell.off .cm { color: #3f4952; }
  .cell:focus-visible, .tile:focus-visible { outline: 2px solid var(--accent); outline-offset: 1px; }
</style>
