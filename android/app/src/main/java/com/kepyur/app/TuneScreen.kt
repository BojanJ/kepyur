package com.kepyur.app

import android.content.Context
import android.view.Gravity
import android.view.View
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.TextView
import kotlin.math.abs

/** Full-screen sheet: pick a channel by hand, as the chosen video system. */
class TuneScreen(ctx: Context, private val channels: List<Channel>, private val recent: List<Tuned>,
                 private val current: Tuned?, private val onTune: (Tuned) -> Unit, onBack: () -> Unit) : LinearLayout(ctx) {
    private val grid = LinearLayout(ctx).apply { orientation = VERTICAL }
    private val seg = Segmented(ctx, listOf("Analog", "HDZero"), if (current?.kind == Native.HDZERO) 1 else 0, 42f) { build() }
    private val kind get() = if (seg.selected == 1) Native.HDZERO else Native.ANALOG

    init {
        orientation = VERTICAL
        background = box(K.SURFACE, 0f, ctx)
        isClickable = true   // taps must not reach the video underneath
        val d = { v: Float -> ctx.dpi(v) }
        val bar = LinearLayout(ctx).apply { gravity = Gravity.CENTER_VERTICAL; setPadding(d(8f), 0, d(16f), 0) }
        bar.addView(TextView(ctx).apply {
            text = "Channels"; typeface = Fonts.sans(ctx, 500); textSize = 14f; setTextColor(K.TEXT2)
            gravity = Gravity.CENTER_VERTICAL; isClickable = true; isFocusable = true
            setCompoundDrawablesWithIntrinsicBounds(ctx.getDrawable(R.drawable.ic_back)!!.mutate().apply { setTint(K.TEXT2) }, null, null, null)
            setPadding(d(6f), 0, d(12f), 0)
            setOnClickListener { onBack() }
        }, LayoutParams(-2, d(48f)))
        bar.addView(label(ctx, "Tune manually", 18f, 600, K.TEXT), LayoutParams(-2, -2).apply { marginStart = d(12f) })
        bar.addView(View(ctx), LayoutParams(0, 1, 1f))
        bar.addView(label(ctx, "Video system", 13f, 400, K.TEXT3), LayoutParams(-2, -2).apply { marginEnd = d(12f) })
        bar.addView(seg, LayoutParams(d(236f), -2))
        addView(bar, LayoutParams(-1, d(64f)))

        val body = LinearLayout(ctx).apply { setPadding(d(16f), 0, d(16f), d(16f)) }
        val rec = LinearLayout(ctx).apply { orientation = VERTICAL }
        rec.addView(LinearLayout(ctx).apply {
            gravity = Gravity.CENTER_VERTICAL
            addView(ImageView(ctx).apply { setImageDrawable(ctx.getDrawable(R.drawable.ic_clock)!!.mutate().apply { setTint(K.TEXT3) }) }, LayoutParams(d(15f), d(15f)))
            addView(label(ctx, "Recent", 13f, 500, K.TEXT3), LayoutParams(-2, -2).apply { marginStart = d(6f) })
        }, LayoutParams(-1, d(18f)))
        recent.forEach { rec.addView(recentTile(it), LayoutParams(-1, d(62f)).apply { topMargin = d(8f) }) }
        body.addView(rec, LayoutParams(d(176f), -1))
        body.addView(grid, LayoutParams(0, -1, 1f).apply { marginStart = d(16f) })
        addView(body, LayoutParams(-1, 0, 1f))
        build()
    }

    private fun isCurrent(hz: Double, k: Int) = current != null && current.kind == k && abs(current.hz - hz) <= 1e6

    private fun recentTile(t: Tuned): View {
        val on = isCurrent(t.hz, t.kind)
        val mhz = t.hz / 1e6
        val name = channelLabel(nearestChannel(channels, mhz)?.name ?: "", mhz)
        return LinearLayout(context).apply {
            orientation = VERTICAL; gravity = Gravity.CENTER_VERTICAL
            isClickable = true; isFocusable = true
            background = box(if (on) K.SELECTED else K.RAISED, 10f, context, if (on) K.ACCENT else K.LINE)
            setPadding(context.dpi(12f), 0, context.dpi(12f), 0)
            contentDescription = name + ", " + (if (t.kind == Native.HDZERO) "HDZero" else "Analog") + if (on) ", tuned" else ""
            addView(label(context, name, 14f, 600, if (on) K.ACCENT else K.TEXT, mono = true))
            addView(sourceBadge(context, t.kind, "Analog"), LayoutParams(-2, -2).apply { topMargin = context.dpi(6f) })
            setOnClickListener { onTune(t) }
        }
    }

    // rebuilt on a system change: which cells are dimmed and which is tuned depend on it
    private fun build() {
        val ctx = context
        val d = { v: Float -> ctx.dpi(v) }
        grid.removeAllViews()
        val head = LinearLayout(ctx)
        head.addView(View(ctx), LayoutParams(d(24f), 1))
        for (i in 1..8) head.addView(label(ctx, "$i", 12f, 400, K.TEXT3, mono = true).apply { gravity = Gravity.CENTER },
            LayoutParams(0, -1, 1f).apply { marginStart = d(4f) })
        grid.addView(head, LayoutParams(-1, d(18f)))
        bandGrid(channels).forEach { (band, cs) ->
            val row = LinearLayout(ctx)
            row.addView(label(ctx, "$band", 15f, 600, K.TEXT2, mono = true).apply { gravity = Gravity.CENTER_VERTICAL },
                LayoutParams(d(24f), -1))
            cs.forEach { row.addView(cell(it), LayoutParams(0, -1, 1f).apply { marginStart = d(4f) }) }
            grid.addView(row, LayoutParams(-1, d(50f)).apply { topMargin = d(4f) })
        }
    }

    private fun cell(c: Channel): View {
        val ctx = context
        val on = isCurrent(c.mhz * 1e6, kind)
        val off = kind == Native.HDZERO && !hdzeroUses(c.name)
        val fg = if (on) K.ON_ACCENT else if (off) 0xFF4F5A64.toInt() else K.TEXT
        val sub = if (on) K.ON_ACCENT else if (off) 0xFF3F4952.toInt() else 0xFF9AA6B1.toInt()
        return LinearLayout(ctx).apply {
            orientation = VERTICAL; gravity = Gravity.CENTER
            setPadding(ctx.dpi(12f), 0, ctx.dpi(12f), 0)   // as the recent tiles
            isEnabled = !off; isClickable = true; isFocusable = !off
            background = box(if (on) K.ACCENT else if (off) 0 else K.RAISED, 8f, ctx, if (on) K.ACCENT else if (off) K.ROW_LINE else K.LINE)
            contentDescription = "${c.name} · ${c.mhz} MHz" + (if (on) ", tuned" else "") + (if (off) ", not used by HDZero" else "")
            addView(label(ctx, c.name, 15f, 600, fg, mono = true))
            addView(label(ctx, "${c.mhz} MHz", 11f, 500, sub, mono = true))
            setOnClickListener { onTune(Tuned(c.mhz * 1e6, kind)) }
        }
    }
}
