package com.kepyur.app

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapShader
import android.graphics.Canvas
import android.graphics.Matrix
import android.graphics.Paint
import android.graphics.Shader
import android.view.View
import kotlin.random.Random

/** Analog "no picture": one 240 x 180 grey noise tile, tiled with one of 8 precomputed offsets, 30 times a second. */
class StaticView(ctx: Context) : View(ctx) {
    private val shader: BitmapShader
    private val paint = Paint()
    private val offsets = Array(8) { Matrix() }
    private val rnd = Random(1)
    private var n = 0
    private var looping = false

    var running = false
        set(v) { field = v; visibility = if (v) VISIBLE else GONE; sync() }

    init {
        val px = IntArray(240 * 180) { val g = 20 + rnd.nextInt(180); 0xFF000000.toInt() or (g shl 16) or (g shl 8) or g }
        shader = BitmapShader(Bitmap.createBitmap(px, 240, 180, Bitmap.Config.ARGB_8888), Shader.TileMode.REPEAT, Shader.TileMode.REPEAT)
        paint.shader = shader   // no filtering: the grain stays hard
        visibility = GONE
    }

    override fun onSizeChanged(w: Int, h: Int, ow: Int, oh: Int) {
        val s = (h / 180f).coerceAtLeast(1f)
        for (m in offsets) { m.setScale(s, s); m.postTranslate(rnd.nextInt(240) * s, rnd.nextInt(180) * s) }
    }

    private val tick = object : Runnable {
        override fun run() {
            if (!looping) return
            invalidate()
            postDelayed(this, 33)
        }
    }

    // runs only while asked for and on screen
    private fun sync() {
        val want = running && isShown && windowVisibility == VISIBLE
        if (want == looping) return
        looping = want
        if (want) post(tick) else removeCallbacks(tick)
    }

    override fun onVisibilityChanged(v: View, vis: Int) { super.onVisibilityChanged(v, vis); sync() }
    override fun onWindowVisibilityChanged(vis: Int) { super.onWindowVisibilityChanged(vis); sync() }
    override fun onAttachedToWindow() { super.onAttachedToWindow(); sync() }
    override fun onDetachedFromWindow() { looping = false; removeCallbacks(tick); super.onDetachedFromWindow() }

    override fun onDraw(c: Canvas) {
        n = (n + 1) and 7
        shader.setLocalMatrix(offsets[n])
        c.drawRect(0f, 0f, width.toFloat(), height.toFloat(), paint)
    }
}
