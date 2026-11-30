package com.kepyur.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.InsetDrawable
import android.text.TextUtils
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import kotlin.math.abs

val SCAN_FOR = listOf("All", "Analog", "HDZero")

fun scanSystems(segment: Int): Int = when (segment) {
    1 -> Native.SCAN_ANALOG
    2 -> Native.SCAN_HDZERO
    else -> Native.SCAN_BOTH
}

fun rowState(p: Pilot, watching: Boolean): Pair<String, Tone> = when {
    watching -> "Watching" to Tone.ACCENT
    p.ageS <= 15 -> "Live" to Tone.MUTED
    else -> "seen ${p.ageS}s ago" to Tone.CAUTION
}

// pilots come only from scans: a channel watched from Last used or by hand gets a row of its own, first
fun panelRows(pilots: List<Pilot>, w: Watch?): List<Pilot> =
    if (w == null || pilots.any { it.kind == w.kind && abs(it.mhz - w.mhz) < 4 }) pilots
    else listOf(Pilot(w.kind, w.mhz, w.name, "", w.bars, 0)) + pilots

fun countText(mode: String, n: Int): String = if (mode == "scan") "$n found so far" else "$n found"

fun label(ctx: Context, text: String, sp: Float, weight: Int, color: Int, mono: Boolean = false) = TextView(ctx).apply {
    this.text = text
    typeface = if (mono) Fonts.mono(ctx, weight) else Fonts.sans(ctx, weight)
    setTextSize(TypedValue.COMPLEX_UNIT_SP, sp); setTextColor(color); maxLines = 1
}

// setText re-lays the view out even for the same words; status comes 4 times a second
private fun TextView.put(t: String) { if (!TextUtils.equals(text, t)) text = t }

// a pilot's own name, else the channel table's
fun pilotLabel(p: Pilot, channels: List<Channel>) =
    channelLabel(p.name.ifBlank { nearestChannel(channels, p.mhz)?.name ?: "" }, p.mhz)

/** Right-docked list of what the scan found; scan progress and Stop while scanning. While nothing is watched it is the
 *  start screen: held open, Last used on top, and a "Scan" prompt until the first scan. */
class ChannelPanel(ctx: Context, private val onPick: (Pilot) -> Unit, onRescan: (Int) -> Unit, onStop: () -> Unit,
                   private val onTuneManually: () -> Unit, onClose: () -> Unit, private val onLast: (Tuned) -> Unit,
                   onSettings: () -> Unit) : LinearLayout(ctx) {
    private class Progress(ctx: Context) : View(ctx) {
        var f = 0f
            set(v) { if (field != v) { field = v; invalidate() } }
        private val p = Paint(Paint.ANTI_ALIAS_FLAG)
        private val r = RectF()
        override fun onDraw(c: Canvas) {
            val rad = height / 2f
            r.set(0f, 0f, width.toFloat(), height.toFloat()); p.color = 0xFF26303A.toInt(); c.drawRoundRect(r, rad, rad, p)
            r.right = width * f; p.color = K.ACCENT; c.drawRoundRect(r, rad, rad, p)
        }
    }

    private class Row(val p: Pilot, val view: LinearLayout, val bar: View, val name: TextView, val state: TextView,
                      val bars: SignalBars) { var tone: Tone? = null }

    private val count = label(ctx, "", 12f, 500, K.TEXT3, mono = true)
    private val seg = Segmented(ctx, SCAN_FOR, 0, 40f) {}
    var segment: Int
        get() = seg.selected
        set(v) { seg.selected = v }
    private val idleBar = LinearLayout(ctx)
    private val scanBar = LinearLayout(ctx)
    private val scanTitle = label(ctx, "", 12f, 600, K.TEXT, mono = true)
    private val step = label(ctx, "", 12f, 500, K.TEXT2, mono = true)
    private val progress = Progress(ctx)
    private val listening = label(ctx, "", 11f, 400, K.TEXT3, mono = true)
    private val rows = LinearLayout(ctx)
    private val list = ScrollView(ctx)
    private val empty = LinearLayout(ctx)
    private val items = ArrayList<Row>()
    private val close = ImageView(ctx)
    private val lastRow = LinearLayout(ctx)
    private val lastName = label(ctx, "", 14f, 600, K.ACCENT, mono = true)
    private val lastBadge = FrameLayout(ctx)
    private var last: Tuned? = null
    private var scanned = false   // a scan has run since the app started: until then the empty list asks for one
    private val rescan = small(secondaryButton(ctx, "Scan", R.drawable.ic_refresh) { onRescan(seg.selected) })
    private val emptyTitle = label(ctx, "Scan to find your video", 18f, 600, K.TEXT)
    private val emptyBody = label(ctx, "Choose what to scan for, then Scan.", 13f, 400, K.TEXT2)
    private val emptyScan = small(primaryButton(ctx, "Scan", R.drawable.ic_refresh) { onRescan(seg.selected) })

    /** False while the panel is the start screen: no X, nothing behind it to go back to. */
    var closable = true
        set(v) { if (field != v) { field = v; close.visibility = if (v) VISIBLE else GONE } }

    private fun dp(v: Float) = context.dpi(v)
    private fun line() = View(context).apply { setBackgroundColor(K.LINE) }
    private fun small(b: Button) = b.apply { setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f); setPadding(dp(12f), 0, dp(12f), 0) }

    init {
        orientation = VERTICAL
        isClickable = true   // taps on the panel must not reach the picture (a tap there closes the panel)
        // only the left edge shows a line: the others sit just outside the view
        background = InsetDrawable(box(K.SURFACE, 0f, ctx, K.LINE), 0, -dp(1f), -dp(1f), -dp(1f))
        setPadding(0, 0, 0, 0)   // the inset would otherwise become negative padding

        val header = LinearLayout(ctx).apply { gravity = Gravity.CENTER_VERTICAL; setPadding(dp(16f), dp(6f), dp(6f), dp(4f)) }
        header.addView(label(ctx, "Channels", 18f, 600, K.TEXT))
        header.addView(count, LayoutParams(0, -2, 1f).apply { marginStart = dp(10f) })
        header.addView(ImageView(ctx).apply {
            setImageDrawable(ctx.getDrawable(R.drawable.ic_gear)!!.mutate().apply { setTint(K.TEXT2) })
            setPadding(dp(13f), dp(13f), dp(13f), dp(13f))
            contentDescription = "Settings"
            setOnClickListener { onSettings() }
        }, LayoutParams(dp(48f), dp(48f)))
        header.addView(close.apply {
            setImageDrawable(ctx.getDrawable(R.drawable.ic_close)!!.mutate().apply { setTint(K.TEXT2) })
            setPadding(dp(13f), dp(13f), dp(13f), dp(13f))
            contentDescription = "Close channel list"
            setOnClickListener { onClose() }
        }, LayoutParams(dp(48f), dp(48f)))
        addView(header)

        idleBar.apply { gravity = Gravity.CENTER_VERTICAL; setPadding(dp(12f), 0, dp(12f), dp(10f)) }
        idleBar.addView(seg, LayoutParams(0, -2, 1f))
        idleBar.addView(rescan, LayoutParams(-2, dp(48f)).apply { marginStart = dp(8f) })
        addView(idleBar)

        scanBar.apply { gravity = Gravity.CENTER_VERTICAL; setPadding(dp(16f), 0, dp(12f), dp(12f)) }
        val col = LinearLayout(ctx).apply { orientation = VERTICAL }
        col.addView(LinearLayout(ctx).apply {
            addView(scanTitle, LayoutParams(0, -2, 1f))
            addView(step)
        })
        col.addView(progress, LayoutParams(-1, dp(6f)).apply { topMargin = dp(7f) })
        col.addView(listening, LayoutParams(-1, -2).apply { topMargin = dp(7f) })
        scanBar.addView(col, LayoutParams(0, -2, 1f))
        scanBar.addView(small(secondaryButton(ctx, "Stop") { onStop() }), LayoutParams(-2, dp(48f)).apply { marginStart = dp(10f) })
        addView(scanBar)

        addView(line(), LayoutParams(-1, dp(1f)))
        lastRow.apply {
            gravity = Gravity.CENTER_VERTICAL; setPadding(dp(16f), 0, dp(16f), 0)
            setBackgroundColor(K.SELECTED); visibility = GONE
            setOnClickListener { last?.let(onLast) }
            addView(ImageView(ctx).apply { setImageDrawable(ctx.getDrawable(R.drawable.ic_clock)!!.mutate().apply { setTint(K.TEXT3) }) },
                LayoutParams(dp(18f), dp(18f)))
            addView(LinearLayout(ctx).apply {
                orientation = VERTICAL
                addView(label(ctx, "Last used", 12f, 500, K.TEXT3))
                addView(lastName, LayoutParams(-2, -2).apply { topMargin = dp(4f) })
            }, LayoutParams(0, -2, 1f).apply { marginStart = dp(10f) })
            addView(lastBadge)
        }
        addView(lastRow, LayoutParams(-1, dp(62f)))
        rows.orientation = VERTICAL
        rows.dividerDrawable = GradientDrawable().apply { setColor(K.ROW_LINE); setSize(0, dp(1f)) }
        rows.showDividers = SHOW_DIVIDER_MIDDLE or SHOW_DIVIDER_END
        list.addView(rows)
        empty.apply { orientation = VERTICAL; gravity = Gravity.CENTER; setPadding(dp(20f), dp(12f), dp(20f), dp(12f)) }
        empty.addView(emptyTitle)
        empty.addView(emptyBody.apply {
            maxLines = 3; gravity = Gravity.CENTER; setLineSpacing(0f, 1.45f)
        }, LayoutParams(-2, -2).apply { topMargin = dp(8f) })
        empty.addView(LinearLayout(ctx).apply {
            addView(emptyScan, LayoutParams(-2, dp(48f)))
            addView(small(secondaryButton(ctx, "Tune manually") { onTuneManually() }),
                LayoutParams(-2, dp(48f)).apply { marginStart = dp(8f) })
        }, LayoutParams(-2, -2).apply { topMargin = dp(14f) })
        addView(FrameLayout(ctx).apply {
            addView(list, FrameLayout.LayoutParams(-1, -1))
            addView(empty, FrameLayout.LayoutParams(-1, -1))
        }, LayoutParams(-1, 0, 1f))

        addView(line(), LayoutParams(-1, dp(1f)))
        addView(FrameLayout(ctx).apply {
            setPadding(dp(12f), dp(10f), dp(12f), dp(10f))
            addView(small(secondaryButton(ctx, "Tune manually", R.drawable.ic_grid) { onTuneManually() }), FrameLayout.LayoutParams(-1, dp(48f)))
        })
    }

    fun render(s: RadioStatus, watching: Tuned?, channels: List<Channel>, last: Tuned?) {
        val scanning = s.mode == "scan"
        if (scanning && !scanned) {
            scanned = true
            rescan.text = "Rescan"; emptyScan.text = "Rescan"
            emptyTitle.put("Nothing found"); emptyBody.put("Is the drone powered, and its video transmitter on?")
        }
        // Last used: one tap back to it while nothing is watched
        val showLast = watching == null && last != null
        lastRow.visibility = if (showLast) VISIBLE else GONE
        if (showLast && last != this.last) {
            this.last = last
            lastName.put(channelLabel(nearestChannel(channels, last!!.hz / 1e6)?.name ?: "", last.hz / 1e6))
            lastBadge.removeAllViews(); lastBadge.addView(sourceBadge(context, last.kind, "Analog"))
        }
        count.put(countText(s.mode, s.pilots.size))
        idleBar.visibility = if (scanning) GONE else VISIBLE
        scanBar.visibility = if (scanning) VISIBLE else GONE
        if (scanning) {
            scanTitle.put("Scanning · " + SCAN_FOR[seg.selected])
            step.put("step ${s.scanStep} of ${s.scanSteps}")
            progress.f = if (s.scanSteps > 0) s.scanStep.toFloat() / s.scanSteps else 0f
            val mhz = s.freqHz / 1e6
            listening.put("listening on " + channelLabel(nearestChannel(channels, mhz)?.name ?: "", mhz))
        }
        val ps = panelRows(s.pilots, if (watching != null) s.watch else null)
        val nothing = !scanning && ps.isEmpty()
        empty.visibility = if (nothing) VISIBLE else GONE
        list.visibility = if (nothing) GONE else VISIBLE

        // ages and bars tick every status; the rows themselves only change when the list does
        if (!sameRows(ps)) {
            rows.removeAllViews(); items.clear()
            for (p in ps) items.add(row(p, channels).also { rows.addView(it.view, LayoutParams(-1, dp(62f))) })
        }
        for ((i, r) in items.withIndex()) {
            val p = ps[i]
            val on = watching != null && watching.kind == p.kind && abs(watching.hz - p.mhz * 1e6) < 4e6
            val (word, tone) = rowState(p, on)
            r.state.put(word)
            if (r.tone != tone) {   // restyle only on a change: setTextColor and setBackgroundColor allocate
                r.tone = tone
                r.state.setTextColor(toneColor(tone))
                r.name.setTextColor(if (on) K.ACCENT else K.TEXT)
                r.bar.setBackgroundColor(if (on) K.ACCENT else 0)
                r.view.setBackgroundColor(if (on) K.SELECTED else 0)
            }
            if (r.bars.level != p.bars) r.bars.level = p.bars
        }
    }

    private fun sameRows(ps: List<Pilot>) = ps.size == items.size && items.indices.all {
        val a = items[it].p; val b = ps[it]
        a.kind == b.kind && a.mhz == b.mhz && a.name == b.name && a.std == b.std
    }

    private fun row(p: Pilot, channels: List<Channel>): Row {
        val v = LinearLayout(context).apply {
            gravity = Gravity.CENTER_VERTICAL
            setOnClickListener { onPick(p) }   // whole row is the target
        }
        val bar = View(context)
        v.addView(bar, LayoutParams(dp(3f), -1))
        val name = label(context, pilotLabel(p, channels), 15f, 600, K.TEXT, mono = true)
        val state = label(context, "", 12f, 500, K.TEXT3)
        val col = LinearLayout(context).apply { orientation = VERTICAL }
        col.addView(name)
        col.addView(LinearLayout(context).apply {
            gravity = Gravity.CENTER_VERTICAL
            addView(sourceBadge(context, p.kind, p.std.ifEmpty { "Analog" }))
            addView(state, LayoutParams(-2, -2).apply { marginStart = dp(8f) })
        }, LayoutParams(-2, -2).apply { topMargin = dp(6f) })
        v.addView(col, LayoutParams(0, -2, 1f).apply { marginStart = dp(13f) })
        val bars = SignalBars(context)
        v.addView(bars, LayoutParams(-2, -2).apply { marginStart = dp(10f); marginEnd = dp(16f) })
        return Row(p, v, bar, name, state, bars)
    }
}
