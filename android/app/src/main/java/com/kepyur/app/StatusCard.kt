package com.kepyur.app

import android.animation.ObjectAnimator
import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.animation.LinearInterpolator
import android.widget.Button
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.TextView

/** The start-up message: a 64 dp disc (outline, or a spinning arc for "working"), title, words, detail, buttons. */
class StatusCard(ctx: Context) : FrameLayout(ctx) {
    // draws a tone-coloured outline, or a track plus a 100 degree arc that turns
    private class Disc(ctx: Context) : View(ctx) {
        var color = K.TEXT
        var ring = false
        private val p = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
        private var spin: ObjectAnimator? = null

        fun update() {
            spin?.cancel(); rotation = 0f; spin = null
            if (ring) {
                val ms = dur(1200)
                if (ms > 0 && isAttachedToWindow) spin = ObjectAnimator.ofFloat(this, ROTATION, 0f, 360f).apply {
                    duration = ms; repeatCount = ObjectAnimator.INFINITE; interpolator = LinearInterpolator(); start()
                }
            }
            invalidate()
        }
        override fun onAttachedToWindow() { super.onAttachedToWindow(); update() }
        override fun onDetachedFromWindow() { spin?.cancel(); super.onDetachedFromWindow() }

        override fun onDraw(c: Canvas) {
            val s = width / 64f
            if (ring) {
                val r = RectF(4 * s, 4 * s, 60 * s, 60 * s)
                p.strokeWidth = 4 * s; p.strokeCap = Paint.Cap.ROUND
                p.color = K.LINE; c.drawOval(r, p)
                p.color = color; c.drawArc(r, -90f, 100f, false, p)
            } else {
                p.strokeWidth = context.dp(1.5f); p.color = color; p.strokeCap = Paint.Cap.BUTT
                val h = p.strokeWidth / 2
                c.drawOval(RectF(h, h, width - h, height - h), p)
            }
        }
    }

    private val disc = Disc(ctx)
    private val glyph = ImageView(ctx)
    private val title = TextView(ctx)
    private val body = TextView(ctx)
    private val detail = TextView(ctx)
    private val row = LinearLayout(ctx)

    init {
        setBackgroundColor(K.CARD_GROUND)
        isClickable = true   // eats touches so the video underneath is not poked
        addView(TextView(ctx).apply {
            text = "Kepyur"; typeface = Fonts.sans(ctx, 600); setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            setTextColor(K.TEXT3); letterSpacing = 0.02f
        }, LayoutParams(-2, -2, Gravity.TOP or Gravity.START).apply { leftMargin = ctx.dpi(20f); topMargin = ctx.dpi(16f) })

        val col = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER_HORIZONTAL }
        val icon = FrameLayout(ctx).apply {
            addView(disc, LayoutParams(-1, -1))
            addView(glyph, LayoutParams(ctx.dpi(28f), ctx.dpi(28f), Gravity.CENTER))
            importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_NO
        }
        col.addView(icon, LinearLayout.LayoutParams(ctx.dpi(64f), ctx.dpi(64f)))
        title.apply { typeface = Fonts.sans(ctx, 600); setTextSize(TypedValue.COMPLEX_UNIT_SP, 22f); setTextColor(K.TEXT); gravity = Gravity.CENTER }
        col.addView(title, LinearLayout.LayoutParams(-1, -2).apply { topMargin = ctx.dpi(16f) })
        body.apply {
            typeface = Fonts.sans(ctx, 400); setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f); setTextColor(K.TEXT2)
            gravity = Gravity.CENTER; setLineSpacing(0f, 1.2f)
        }
        col.addView(body, LinearLayout.LayoutParams(-1, -2).apply { topMargin = ctx.dpi(12f) })
        detail.apply {
            typeface = Fonts.mono(ctx, 400); setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f); setTextColor(K.TEXT3)
            gravity = Gravity.CENTER; setTextIsSelectable(false)
        }
        col.addView(detail, LinearLayout.LayoutParams(-1, -2).apply { topMargin = ctx.dpi(12f) })
        row.orientation = LinearLayout.HORIZONTAL
        col.addView(row, LinearLayout.LayoutParams(-2, -2).apply { topMargin = ctx.dpi(20f) })
        addView(col, LayoutParams(ctx.dpi(540f), -2, Gravity.CENTER))
    }

    // A GONE view stays attached, so stop the spinner by hand or it ticks through the whole flight.
    fun hide() { disc.ring = false; disc.update(); visibility = GONE }

    fun show(icon: Int, tone: Tone, ring: Boolean, title: String, body: String, detail: String?, buttons: List<Button>) {
        val c = toneColor(tone)
        disc.color = c; disc.ring = ring; disc.update()
        glyph.setImageResource(icon); glyph.setColorFilter(c)
        this.title.text = title
        this.body.text = body
        this.detail.text = detail ?: ""
        this.detail.visibility = if (detail.isNullOrEmpty()) GONE else VISIBLE
        row.removeAllViews()
        buttons.forEachIndexed { i, b ->
            row.addView(b, LinearLayout.LayoutParams(-2, context.dpi(52f)).apply { if (i > 0) leftMargin = context.dpi(10f) })
        }
        row.visibility = if (buttons.isEmpty()) GONE else VISIBLE
    }
}
