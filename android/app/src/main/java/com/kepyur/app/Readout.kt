package com.kepyur.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.view.View

enum class Placement { LEFT_STACK, RIGHT_STACK, TOP_LINE, BOTTOM_LINE }
enum class Side { LEFT, RIGHT }

const val STACK_MIN_DP = 150f      // the 128 dp stack plus its margin
const val CONTROLS_MIN_DP = 158f

fun placeReadout(pos: String, letterboxDp: Float): Placement = when {
    pos == "top" -> Placement.TOP_LINE
    pos == "bottom" -> Placement.BOTTOM_LINE
    letterboxDp < STACK_MIN_DP -> if (pos == "right") Placement.BOTTOM_LINE else Placement.TOP_LINE
    pos == "right" -> Placement.RIGHT_STACK
    else -> Placement.LEFT_STACK
}

fun controlsSide(p: Placement): Side = if (p == Placement.RIGHT_STACK) Side.LEFT else Side.RIGHT
fun controlsOverPicture(letterboxDp: Float): Boolean = letterboxDp < CONTROLS_MIN_DP

fun statsLines(s: RadioStatus): List<String> =
    listOf("CPU ${Math.round(s.dspLoad * 100)} %", "DROP ${s.dropped} / ${s.decodeDropped}") +
        s.latency.map { "${it.key} ${Math.round(it.value)} ms" } + "GAIN ${Math.round(s.gainDb)} dB"

/** Channel, antenna bars, FPS and LAT drawn straight on the picture (KTelemetry canvas); [stats] adds detail lines (Stats button). */
class Readout(ctx: Context) : View(ctx) {
    var stats: List<String> = emptyList()
        set(v) { if (v != field) { field = v; requestLayout(); invalidate() } }
    private var v: VideoState? = null
    private var p = Placement.LEFT_STACK
    private val d = ctx.dp(1f)
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        typeface = Fonts.mono(ctx, 600); textSize = 12 * d; setShadowLayer(2 * d, 0f, d, K.VOID)
    }
    private val head = Paint(text).apply { textSize = 13 * d; letterSpacing = -0.02f }
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val r = RectF()

    fun show(v: VideoState, p: Placement) {
        if (v == this.v && p == this.p) return
        this.v = v; this.p = p
        requestLayout(); invalidate()
    }

    private val stack get() = p == Placement.LEFT_STACK || p == Placement.RIGHT_STACK
    private fun lineWidth(s: VideoState): Float {
        var w = head.measureText(s.channel)
        for (a in s.antennas) w += 18 * d + text.measureText(a.letter) + 6 * d + 32 * d + 6 * d + text.measureText(a.text)
        return w + 18 * d + text.measureText("FPS " + s.fps) + 18 * d + text.measureText("LAT " + s.lat)
    }

    override fun onMeasure(wSpec: Int, hSpec: Int) {
        val s = v
        if (s == null) { setMeasuredDimension(0, 0); return }
        if (stack) {
            // heading, then one 20 dp row per antenna, FPS, LAT and stat line, with a 4 dp gap before FPS
            val rows = s.antennas.size + 2 + stats.size
            setMeasuredDimension((128 * d).toInt(), ((33 + 20 * (rows - 1) + 4 + 4) * d).toInt())
        } else {
            // stat lines centred under the top line, over the bottom one
            val w = maxOf(lineWidth(s), stats.maxOfOrNull { text.measureText(it) } ?: 0f)
            setMeasuredDimension(w.toInt() + 1, (20 * d * (1 + stats.size)).toInt())
        }
    }

    private fun bar(canvas: Canvas, x: Float, cy: Float, w: Float, a: AntennaRow) {
        fill.color = K.TEXT; fill.alpha = 41   // 16 % of Text
        r.set(x, cy - 2 * d, x + w, cy + 2 * d); canvas.drawRoundRect(r, 2 * d, 2 * d, fill)
        fill.color = toneColor(a.tone)
        r.set(x, cy - 2 * d, x + w * a.fraction.coerceIn(0f, 1f), cy + 2 * d); canvas.drawRoundRect(r, 2 * d, 2 * d, fill)
    }

    override fun onDraw(c: Canvas) {
        val s = v ?: return
        if (stack) {
            var y = 13 * d
            head.color = K.TEXT; c.drawText(s.channel, 0f, y, head)
            y += 9 * d + 11 * d
            for (a in s.antennas) {
                text.color = if (a.tone == Tone.TEXT || a.tone == Tone.NONE) K.TEXT2 else toneColor(a.tone)
                c.drawText(a.letter, 0f, y, text)
                bar(c, 16 * d, y - 4.5f * d, 128 * d - 16 * d - 46 * d, a)
                text.color = toneColor(a.tone); text.textAlign = Paint.Align.RIGHT
                c.drawText(a.text, 128 * d, y, text); text.textAlign = Paint.Align.LEFT
                y += 20 * d
            }
            y += 4 * d
            kv(c, "FPS", s.fps, s.fpsTone, 0f, y, 128 * d, true); y += 20 * d
            kv(c, "LAT", s.lat, s.latTone, 0f, y, 128 * d, true)
            text.color = K.TEXT2
            for (t in stats) { y += 20 * d; c.drawText(t, 0f, y, text) }
        } else {
            val top = p == Placement.TOP_LINE
            text.color = K.TEXT2; text.textAlign = Paint.Align.CENTER
            stats.forEachIndexed { i, t -> c.drawText(t, width / 2f, (14 + 20 * (if (top) i + 1 else i)) * d, text) }
            text.textAlign = Paint.Align.LEFT
            val y = (14 + if (top) 0 else 20 * stats.size) * d
            var x = (width - lineWidth(s)) / 2f
            head.color = K.TEXT; c.drawText(s.channel, x, y, head); x += head.measureText(s.channel)
            for (a in s.antennas) {
                x += 18 * d
                text.color = if (a.tone == Tone.TEXT || a.tone == Tone.NONE) K.TEXT2 else toneColor(a.tone)
                c.drawText(a.letter, x, y, text); x += text.measureText(a.letter) + 6 * d
                bar(c, x, y - 4.5f * d, 32 * d, a); x += 38 * d
                text.color = toneColor(a.tone); c.drawText(a.text, x, y, text); x += text.measureText(a.text)
            }
            x += 18 * d
            x = kv(c, "FPS ", s.fps, s.fpsTone, x, y, 0f, false) + 18 * d
            kv(c, "LAT ", s.lat, s.latTone, x, y, 0f, false)
        }
    }

    /** Label in Text 3, value in its tone: spread over [w] in the stack, run on in the line. Returns the end x. */
    private fun kv(c: Canvas, k: String, value: String, t: Tone, x: Float, y: Float, w: Float, spread: Boolean): Float {
        text.color = K.TEXT3; c.drawText(k, x, y, text)
        text.color = toneColor(t)
        if (spread) { text.textAlign = Paint.Align.RIGHT; c.drawText(value, x + w, y, text); text.textAlign = Paint.Align.LEFT; return x + w }
        val vx = x + text.measureText(k); c.drawText(value, vx, y, text); return vx + text.measureText(value)
    }
}
