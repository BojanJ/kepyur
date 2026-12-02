<script>
  // Widgets.kt sourceBadge: "HDZero" filled violet, or the analog standard outlined
  import { HDZERO } from '../lib/kinds.js';
  let { kind, std } = $props();
  const hdz = $derived(kind === HDZERO);
</script>

<span class="badge" class:hdz>{hdz ? 'HDZero' : std}</span>

<style>
  .badge { display: inline-flex; align-items: center; min-height: 19px; padding: 0 5px; border-radius: 5px;
    border: 1.5px solid var(--badge-line); font: 600 11px var(--mono); letter-spacing: 0.02em; color: var(--text); }
  .hdz { background: var(--hdzero); border-color: var(--hdzero); color: var(--on-hdzero); }
</style>
