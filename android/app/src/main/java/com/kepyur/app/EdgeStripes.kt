package com.kepyur.app

import android.animation.ValueAnimator
import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.drawable.GradientDrawable
import android.os.SystemClock
import android.view.View
import kotlin.math.PI
import kotlin.math.sin

/** 7 dp bars on the screen's left and right edges with a gradient glow (A07-Warnings). Only a Critical edge pulses. */
class EdgeStripes(ctx: Context) : View(ctx) {
    private val d = ctx.dp(1f)
    private val bar = Paint()

    private inner class Edge(orientation: GradientDrawable.Orientation, val right: Boolean) {
        var tone = Tone.NONE          // what is drawn; stays through the 2 s hold and the fade
        var alpha = 0f
        var clearing = false
        var target = 0f
        var colour = 0
        val glow = GradientDrawable().apply { this.orientation = orientation }
        var anim: ValueAnimator? = null
        val hold = Runnable { fadeTo(0f, 600) }

        fun fadeTo(to: Float, ms: Long) {
            anim?.cancel(); target = to
            val from = alpha
            anim = ValueAnimator.ofFloat(from, to).apply {
                duration = dur(ms)
                addUpdateListener { alpha = it.animatedValue as Float; if (alpha == 0f && target == 0f) { tone = Tone.NONE; clearing = false }; invalidate() }
                start()
            }
        }
        fun set(t: Tone) {
            if (t != Tone.NONE) {
                removeCallbacks(hold); clearing = false
                if (t != tone) { tone = t; recolour() }
                if (target != 1f) fadeTo(1f, 150)
            } else if (tone != Tone.NONE && !clearing) {
                clearing = true
                if (tone == Tone.ACCENT) hold.run() else postDelayed(hold, 2000)   // "picture back" is 1.5 s already
            }
        }
        fun recolour() {
            val c = toneColor(tone)
            if (c == colour) return
            colour = c
            glow.colors = intArrayOf((c and 0xFFFFFF) or (140 shl 24), c and 0xFFFFFF)   // 55 % to clear
        }
    }

    private val left = Edge(GradientDrawable.Orientation.LEFT_RIGHT, false)
    private val rightEdge = Edge(GradientDrawable.Orientation.RIGHT_LEFT, true)
    private val edges = arrayOf(left, rightEdge)   // not per frame
    private var pulse = false

    fun show(left: Tone, right: Tone, pulse: Boolean) {
        this.pulse = pulse
        this.left.set(left); rightEdge.set(right)
        invalidate()
    }

    override fun onDetachedFromWindow() {
        for (e in edges) { e.anim?.cancel(); removeCallbacks(e.hold) }
        super.onDetachedFromWindow()
    }

    override fun onDraw(c: Canvas) {
        // 60-100 % at 1 Hz; no pulse when the user turned animations off
        val m = if (dur(1) > 0) 0.8f + 0.2f * sin((SystemClock.uptimeMillis() % 1000) / 1000f * 2 * PI.toFloat()) else 1f
        var again = false
        for (e in edges) {
            if (e.tone == Tone.NONE) continue
            val pulsing = pulse && e.tone == Tone.CRITICAL
            val a = e.alpha * if (pulsing) m else 1f
            if (pulsing) again = true
            val x = if (e.right) width - 7 * d else 0f
            bar.color = toneColor(e.tone); bar.alpha = (255 * a).toInt()
            c.drawRect(x, 0f, x + 7 * d, height.toFloat(), bar)
            val gx = if (e.right) (width - 35 * d).toInt() else (7 * d).toInt()
            e.glow.setBounds(gx, 0, gx + (28 * d).toInt(), height)
            e.glow.alpha = (255 * a).toInt()
            e.glow.draw(c)
        }
        if (again) postInvalidateDelayed(40)   // ~25 fps: a 1 Hz pulse needs no more, and it is a full-screen redraw
    }
}
