package com.kepyur.app

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.RectF
import android.view.View

/** HDZero: the flight controller's OSD over the video (from kepyur-hd), laid out as the goggles do (hdzero-goggle src/core/osd.c): on a
 *  1280 x 720 screen as tall as the picture and centred on it, 24 x 36 px glyphs of their Betaflight font, the
 *  50 x 18 grid at (20, 40). That screen is 16:9, so the grid overhangs a 4:3 picture on both sides; it is shrunk
 *  as a whole only where the window is narrower than 16:9. */
class OsdView(ctx: Context, private val picture: View) : View(ctx) {
    private val font: Bitmap = ctx.assets.open("osd/BTFL_000.bmp").use { BitmapFactory.decodeStream(it) }.let { b ->
        val px = IntArray(b.width * b.height)
        b.getPixels(px, 0, b.width, 0, 0, b.width, b.height)
        for (i in px.indices) if (px[i] and 0xFFFFFF == 0x7F7F7F) px[i] = 0  // the font's transparent grey
        Bitmap.createBitmap(px, b.width, b.height, Bitmap.Config.ARGB_8888)
    }
    private val buf = ShortArray(2 + 53 * 20)
    private var gen = -2
    private val src = Rect()
    private val dst = RectF()
    private val paint = Paint(Paint.FILTER_BITMAP_FLAG)

    fun poll() {
        val g = Native.osd(buf)
        if (g != gen) { gen = g; invalidate() }
    }

    override fun onDraw(c: Canvas) {
        val cols = buf[0].toInt()
        val rows = buf[1].toInt()
        if (gen < 0 || cols <= 0 || rows <= 0 || picture.height == 0) return
        val s = minOf(picture.height / 720f, width / 1280f)
        val cw = 24 * s
        val ch = 36 * s
        // 50 x 18 where the goggles put it; anything else (53 x 20) centred
        val x0 = width / 2f + s * (if (cols == 50) 20 - 640 else -cols * 12)
        val y0 = height / 2f + s * (if (rows == 18) 40 - 360 else -rows * 18)
        for (r in 0 until rows) for (col in 0 until cols) {
            val v = buf[2 + r * cols + col].toInt() and 0x1FF
            if (v == 0) continue
            src.set(v % 16 * 24, v / 16 * 36, v % 16 * 24 + 24, v / 16 * 36 + 36)
            dst.set(x0 + col * cw, y0 + r * ch, x0 + (col + 1) * cw, y0 + (r + 1) * ch)
            c.drawBitmap(font, src, dst, paint)
        }
    }
}
