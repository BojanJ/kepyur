<script>
  // VideoChrome.kt: the status pill (top centre of the picture) and the stutter border with its tab.
  import { toneVar } from '../lib/tone.js';
  let { pill, stutterMs, lineAbove = false } = $props();
  const gap = $derived(lineAbove ? 28 : 0); // the readout's top line sits over the picture's top edge
</script>

{#if stutterMs > 0}
  <div class="border"></div>
  <div class="tab" style:top="{gap}px">STUTTER · frame held {stutterMs} ms</div>
{/if}
{#if pill}
  <div class="pill" style:top="{8 + gap}px" style:--c={toneVar(pill.tone)} role="status">
    <span class="dot"></span><span class="title">{pill.title}</span>
    {#if pill.detail}<span class="detail">{pill.detail}</span>{/if}
  </div>
{/if}

<style>
  .border { position: absolute; inset: 0; background: rgb(0 0 0 / 18%); border: 3px solid var(--caution); }
  .tab { position: absolute; left: 50%; transform: translateX(-50%); padding: 3px 10px 4px; background: var(--caution);
    color: #1a1204; font: 600 12px var(--mono); border-radius: 0 0 6px 6px; white-space: nowrap; }
  .pill { position: absolute; left: 50%; transform: translateX(-50%); display: flex; align-items: center; max-width: 70%;
    padding: 4px 11px 5px; background: rgb(4 6 8 / 84%); border: 1px solid var(--line); border-radius: 999px; white-space: nowrap; }
  .dot { width: 7px; height: 7px; border-radius: 50%; background: var(--c); margin-right: 7px; flex: none; }
  .title { font: 600 12px var(--sans); color: var(--c); }
  .detail { font: 500 11px var(--mono); color: var(--text2); margin-left: 7px; overflow: hidden; text-overflow: ellipsis; }
</style>
