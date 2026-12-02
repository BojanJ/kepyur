<script>
  // MainActivity's stats: radio and decoder figures in the top-left corner (under a left readout)
  import { statsLines } from '../lib/readout.js';
  let { status, top } = $props();
</script>

<pre class="stats" style:top="{top}px">{statsLines(status).join('\n')}</pre>

<style>
  .stats { position: absolute; left: 14px; margin: 0; font: 600 12px/20px var(--mono); color: var(--text2);
    text-shadow: 0 1px 2px var(--void); pointer-events: none; }
</style>
