package com.kepyur.app

import android.content.Context
import android.view.Gravity
import android.view.View
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout

/** Running with nothing watched or scanned: pick what to scan for, tune by hand, or go back to the last channel. */
class FindVideoSheet(ctx: Context, onScan: (Int) -> Unit, onTuneManually: () -> Unit, private val onLast: (Tuned) -> Unit) :
    FrameLayout(ctx) {
    private val seg = Segmented(ctx, SCAN_FOR, 0, 44f) {}
    private val lastRow = LinearLayout(ctx)
    private val lastName = label(ctx, "", 14f, 600, K.ACCENT, mono = true)
    private var last: Tuned? = null

    init {
        visibility = GONE   // only the card takes taps: around it they reach the picture and reveal the controls
        val d = { v: Float -> ctx.dpi(v) }
        val card = LinearLayout(ctx).apply {
            orientation = LinearLayout.VERTICAL
            isClickable = true
            background = box(K.SURFACE, 18f, ctx, K.LINE)
            setPadding(d(22f), d(22f), d(22f), d(22f))
        }
        card.addView(label(ctx, "Find your video", 20f, 600, K.TEXT))
        card.addView(label(ctx, "Scan for", 13f, 400, K.TEXT3), lp(-1, -2, d(14f)))
        card.addView(seg, lp(-1, -2, d(8f)))
        card.addView(LinearLayout(ctx).apply {
            addView(primaryButton(ctx, "Scan 5.8 GHz", R.drawable.ic_refresh) { onScan(seg.selected) },
                LinearLayout.LayoutParams(0, d(52f), 1f))
            addView(secondaryButton(ctx, "Tune manually", R.drawable.ic_grid) { onTuneManually() },
                LinearLayout.LayoutParams(-2, d(52f)).apply { marginStart = d(10f) })
        }, lp(-1, -2, d(14f)))
        lastRow.apply {
            gravity = Gravity.CENTER_VERTICAL
            background = box(K.SELECTED, 12f, ctx, K.LINE)
            setPadding(d(14f), 0, d(14f), 0)
            setOnClickListener { last?.let(onLast) }
            addView(ImageView(ctx).apply { setImageDrawable(ctx.getDrawable(R.drawable.ic_clock)!!.mutate().apply { setTint(K.TEXT3) }) },
                LinearLayout.LayoutParams(d(18f), d(18f)))
            addView(label(ctx, "Last used", 13f, 400, K.TEXT3), LinearLayout.LayoutParams(-2, -2).apply { marginStart = d(10f) })
            addView(lastName, LinearLayout.LayoutParams(0, -2, 1f).apply { marginStart = d(10f) })
            addView(View(ctx))   // badge slot, replaced in show()
        }
        card.addView(lastRow, lp(-1, d(52f), d(14f)))
        addView(card, LayoutParams(d(452f), -2, Gravity.CENTER))
    }

    private fun lp(w: Int, h: Int, top: Int) = LinearLayout.LayoutParams(w, h).apply { topMargin = top }

    fun show(last: Tuned?, channels: List<Channel>) {
        this.last = last
        lastRow.visibility = if (last == null) GONE else VISIBLE
        if (last != null) {
            val mhz = last.hz / 1e6
            lastName.text = channelLabel(nearestChannel(channels, mhz)?.name ?: "", mhz)
            lastRow.removeViewAt(lastRow.childCount - 1)
            lastRow.addView(sourceBadge(context, last.kind, "Analog"))   // analog's NTSC/PAL is not saved
        }
        visibility = VISIBLE
    }
}
