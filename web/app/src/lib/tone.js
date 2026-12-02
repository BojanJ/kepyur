// Signal.kt's Tone, ordered: worst wins by Math.max (edges)
export const Tone = { NONE: 0, TEXT: 1, MUTED: 2, ACCENT: 3, CAUTION: 4, CRITICAL: 5 };

// Theme.kt toneColor, as the CSS token
export const toneVar = (t) =>
  t === Tone.MUTED ? 'var(--text3)' : t === Tone.ACCENT ? 'var(--accent)' : t === Tone.CAUTION ? 'var(--caution)'
    : t === Tone.CRITICAL ? 'var(--critical)' : 'var(--text)';
