package com.kepyur.app

import android.content.Context
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.TextView

/** Tune / Stats / Settings, shown by a tap on the picture: fade in, stay 4 s (restarted by reveal), fade out. */
class Controls(ctx: Context, private val onTune: () -> Unit, private val onStats: () -> Unit,
               private val onSettings: () -> Unit) : LinearLayout(ctx) {
    private val channel = TextView(ctx).apply {
        typeface = Fonts.mono(ctx, 600); setTextSize(TypedValue.COMPLEX_UNIT_DIP, 12f); setTextColor(K.TEXT); maxLines = 1
    }
    private val away = Runnable { animate().alpha(0f).setDuration(dur(300)).withEndAction { visibility = GONE }.start() }

    private fun item(icon: Int, heightDp: Float, desc: String, click: () -> Unit, label: () -> View) = LinearLayout(context).apply {
        gravity = Gravity.CENTER_VERTICAL
        background = box(K.RAISED, 12f, context, K.BUTTON_LINE)
        setPadding(context.dpi(12f), 0, context.dpi(12f), 0)
        contentDescription = desc
        isClickable = true
        setOnClickListener { reveal(); click() }
        addView(ImageView(context).apply { setImageDrawable(context.getDrawable(icon)!!.mutate().apply { setTint(K.TEXT) }) },
            LayoutParams(context.dpi(20f), context.dpi(20f)).apply { marginEnd = context.dpi(8f) })
        addView(label())
    }.also { addView(it, LayoutParams(context.dpi(150f), context.dpi(heightDp)).apply { if (childCount > 0) topMargin = context.dpi(8f) }) }

    private fun word(t: String) = TextView(context).apply {
        text = t; typeface = Fonts.sans(context, 600); setTextSize(TypedValue.COMPLEX_UNIT_DIP, 15f); setTextColor(K.TEXT)
    }

    init {
        orientation = VERTICAL
        visibility = GONE; alpha = 0f
        item(R.drawable.ic_grid, 60f, "Tune", onTune) {
            LinearLayout(context).apply {
                orientation = VERTICAL
                addView(TextView(context).apply {
                    text = "Tune"; typeface = Fonts.sans(context, 500); setTextSize(TypedValue.COMPLEX_UNIT_DIP, 12f); setTextColor(K.TEXT3)
                })
                addView(channel)
            }
        }
        item(R.drawable.ic_eye, 52f, "Stats", onStats) { word("Stats") }
        item(R.drawable.ic_gear, 52f, "Settings", onSettings) { word("Settings") }
    }

    fun setChannel(name: String) { if (channel.text != name) channel.text = name }

    fun reveal() {
        removeCallbacks(away)
        animate().cancel()
        if (visibility != VISIBLE) { alpha = 0f; visibility = VISIBLE }
        animate().alpha(1f).setDuration(dur(150)).start()
        postDelayed(away, 4000)
    }

    /** Gone at once (the channel panel is opening). */
    fun hide() { removeCallbacks(away); animate().cancel(); alpha = 0f; visibility = GONE }
}
