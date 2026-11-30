package com.kepyur.app

import android.animation.ValueAnimator
import android.content.Context
import android.graphics.Typeface
import android.util.TypedValue

object K {
    const val VOID = 0xFF000000.toInt()
    const val SURFACE = 0xFF0F1316.toInt()
    const val RAISED = 0xFF171D22.toInt()
    const val LINE = 0xFF2C3742.toInt()
    const val BUTTON_LINE = 0xFF3A4652.toInt()
    const val ROW_LINE = 0xFF1E262D.toInt()
    const val TEXT = 0xFFEEF3F6.toInt()
    const val TEXT2 = 0xFFB3BEC8.toInt()
    const val TEXT3 = 0xFF8794A0.toInt()
    const val ACCENT = 0xFF5CC8FF.toInt()
    const val CAUTION = 0xFFFFB547.toInt()
    const val CRITICAL = 0xFFFF6B57.toInt()
    const val HDZERO = 0xFFB9A6FF.toInt()
    const val SELECTED = 0xFF132430.toInt()
    const val ON_LIGHT = 0xFF0B0F12.toInt()
    const val CARD_GROUND = 0xFF0B0E10.toInt()
    const val BAR_OFF = 0xFF33404B.toInt()
    const val BADGE_LINE = 0xFF8C9AA6.toInt()
    const val ON_HDZERO = 0xFF140F24.toInt()
    const val ON_ACCENT = 0xFF04131C.toInt()   // toggle knob
}

fun Context.dp(v: Float): Float = TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, resources.displayMetrics)
fun Context.dpi(v: Float): Int = dp(v).toInt()

// "Remove animations" in Android settings makes every fade instant.
fun dur(ms: Long): Long = if (ValueAnimator.areAnimatorsEnabled()) ms else 0L

object Fonts {
    private val cache = HashMap<String, Typeface>()
    private fun get(ctx: Context, key: String, res: Int) = cache.getOrPut(key) { ctx.resources.getFont(res) }
    fun sans(ctx: Context, weight: Int): Typeface = when {
        weight >= 600 -> get(ctx, "s6", R.font.ibm_plex_sans_semibold)
        weight >= 500 -> get(ctx, "s5", R.font.ibm_plex_sans_medium)
        else -> get(ctx, "s4", R.font.ibm_plex_sans_regular)
    }
    fun mono(ctx: Context, weight: Int): Typeface = when {
        weight >= 600 -> get(ctx, "m6", R.font.ibm_plex_mono_semibold)
        weight >= 500 -> get(ctx, "m5", R.font.ibm_plex_mono_medium)
        else -> get(ctx, "m4", R.font.ibm_plex_mono_regular)
    }
}

fun toneColor(t: Tone): Int = when (t) {
    Tone.NONE, Tone.TEXT -> K.TEXT
    Tone.MUTED -> K.TEXT3
    Tone.ACCENT -> K.ACCENT
    Tone.CAUTION -> K.CAUTION
    Tone.CRITICAL -> K.CRITICAL
}
