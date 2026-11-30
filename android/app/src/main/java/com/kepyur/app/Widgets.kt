package com.kepyur.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.drawable.GradientDrawable
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.accessibility.AccessibilityEvent
import android.view.accessibility.AccessibilityNodeInfo
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

fun box(color: Int, radius: Float, ctx: Context, line: Int = 0, lineDp: Float = 1f) = GradientDrawable().apply {
    setColor(color); cornerRadius = ctx.dp(radius)
    if (line != 0) setStroke(ctx.dp(lineDp).toInt().coerceAtLeast(1), line)
}

private fun button(ctx: Context, text: String, icon: Int?, fill: Int, fg: Int, line: Int, onClick: () -> Unit) =
    Button(ctx).apply {
        this.text = text
        isAllCaps = false
        stateListAnimator = null
        typeface = Fonts.sans(ctx, 600)
        setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f)
        setTextColor(fg)
        background = box(fill, 12f, ctx, line)
        minHeight = ctx.dpi(52f); minimumHeight = ctx.dpi(52f); minWidth = 0; minimumWidth = 0
        setPadding(ctx.dpi(20f), 0, ctx.dpi(20f), 0)
        if (icon != null) {
            val d = ctx.getDrawable(icon)!!.mutate().apply { setTint(fg); setBounds(0, 0, ctx.dpi(18f), ctx.dpi(18f)) }
            setCompoundDrawables(d, null, null, null)
            compoundDrawablePadding = ctx.dpi(8f)
        }
        setOnClickListener { onClick() }
    }

fun primaryButton(ctx: Context, text: String, icon: Int? = null, onClick: () -> Unit): Button =
    button(ctx, text, icon, K.TEXT, K.ON_LIGHT, K.TEXT, onClick)

fun secondaryButton(ctx: Context, text: String, icon: Int? = null, onClick: () -> Unit): Button =
    button(ctx, text, icon, K.RAISED, K.TEXT, K.BUTTON_LINE, onClick)

/** Radio-group semantics: the group says so, each segment is a radio button that is checked or not. */
class Segmented(ctx: Context, options: List<String>, selected: Int, private val height: Float,
                private val onSelect: (Int) -> Unit) : LinearLayout(ctx) {
    private val segs = ArrayList<TextView>()
    var selected = selected
        set(v) { field = v; paint() }

    init {
        orientation = HORIZONTAL
        background = box(K.RAISED, 10f, ctx, K.LINE)
        val pad = ctx.dpi(3f)
        setPadding(pad, pad, pad, pad)
        options.forEachIndexed { i, o ->
            val t = object : TextView(ctx) {
                override fun onInitializeAccessibilityNodeInfo(info: AccessibilityNodeInfo) {
                    super.onInitializeAccessibilityNodeInfo(info)
                    info.className = "android.widget.RadioButton"
                    info.isCheckable = true; info.isChecked = i == this@Segmented.selected
                }
            }.apply {
                text = o; gravity = Gravity.CENTER
                typeface = Fonts.sans(ctx, 600)
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
                isClickable = true; isFocusable = true
                setOnClickListener { this@Segmented.selected = i; onSelect(i) }
            }
            segs.add(t)
            addView(t, LayoutParams(0, ctx.dpi(height.coerceAtLeast(48f)), 1f).apply { if (i > 0) leftMargin = pad })
        }
        paint()
    }

    override fun getAccessibilityClassName(): CharSequence = "android.widget.RadioGroup"

    private fun paint() {
        segs.forEachIndexed { i, t ->
            val on = i == selected
            t.background = box(if (on) K.TEXT else 0, 7f, context)
            t.setTextColor(if (on) K.ON_LIGHT else K.TEXT2)
            t.sendAccessibilityEvent(AccessibilityEvent.TYPE_VIEW_SELECTED)
        }
    }
}

/** 60x48 target around a 52x30 track, announced as a switch. */
class Toggle(ctx: Context, private val label: String, private val onChange: (Boolean) -> Unit) : View(ctx) {
    var checked = false
        set(v) { field = v; invalidate() }
    private val p = Paint(Paint.ANTI_ALIAS_FLAG)

    init {
        isClickable = true; isFocusable = true
        contentDescription = label
        setOnClickListener { checked = !checked; onChange(checked) }
    }

    override fun onMeasure(w: Int, h: Int) = setMeasuredDimension(context.dpi(60f), context.dpi(48f))

    override fun onDraw(c: Canvas) {
        val tw = context.dp(52f); val th = context.dp(30f)
        val l = (width - tw) / 2; val t = (height - th) / 2
        val r = RectF(l, t, l + tw, t + th)
        p.style = Paint.Style.FILL; p.color = if (checked) K.ACCENT else K.RAISED
        c.drawRoundRect(r, th / 2, th / 2, p)
        if (!checked) {
            p.style = Paint.Style.STROKE; p.strokeWidth = context.dp(1f); p.color = K.BUTTON_LINE
            r.inset(p.strokeWidth / 2, p.strokeWidth / 2)
            c.drawRoundRect(r, th / 2, th / 2, p)
        }
        val kr = context.dp(12f); val pad = context.dp(3f)
        p.style = Paint.Style.FILL; p.color = if (checked) K.ON_ACCENT else K.TEXT3
        c.drawCircle(if (checked) l + tw - pad - kr else l + pad + kr, height / 2f, kr, p)
    }

    override fun getAccessibilityClassName(): CharSequence = "android.widget.Switch"

    override fun onInitializeAccessibilityNodeInfo(info: AccessibilityNodeInfo) {
        super.onInitializeAccessibilityNodeInfo(info)
        info.isCheckable = true; info.isChecked = checked
    }
}

class SignalBars(ctx: Context) : View(ctx) {
    var level = 0
        set(v) { field = v.coerceIn(0, 4); contentDescription = words[field] + ", $field of 4 bars"; invalidate() }
    private val p = Paint(Paint.ANTI_ALIAS_FLAG)
    private val hs = floatArrayOf(8f, 12f, 16f, 20f)
    private val words = listOf("No signal", "Weak signal", "Fair signal", "Good signal", "Strong signal")

    init { importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_YES; contentDescription = words[0] + ", 0 of 4 bars" }

    override fun onMeasure(w: Int, h: Int) = setMeasuredDimension(context.dpi(5f * 4 + 3f * 3), context.dpi(20f))

    override fun onDraw(c: Canvas) {
        val on = if (level >= 3) K.TEXT else if (level == 2) K.CAUTION else K.CRITICAL
        for (i in 0..3) {
            p.color = if (i < level) on else K.BAR_OFF
            val l = context.dp(i * 8f)
            c.drawRoundRect(l, height - context.dp(hs[i]), l + context.dp(5f), height.toFloat(), context.dp(1.5f), context.dp(1.5f), p)
        }
    }
}

/** kind: Native.ANALOG or Native.HDZERO; std: "NTSC" / "PAL" for analog. */
fun sourceBadge(ctx: Context, kind: Int, std: String): TextView = TextView(ctx).apply {
    val hdz = kind == Native.HDZERO
    text = if (hdz) "HDZero" else std
    typeface = Fonts.mono(ctx, 600)
    setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
    letterSpacing = 0.02f
    gravity = Gravity.CENTER
    setTextColor(if (hdz) K.ON_HDZERO else K.TEXT)
    setPadding(ctx.dpi(5f), 0, ctx.dpi(5f), 0)
    minHeight = ctx.dpi(19f); minimumHeight = ctx.dpi(19f)
    background = box(if (hdz) K.HDZERO else 0, 5f, ctx, if (hdz) K.HDZERO else K.BADGE_LINE, 1.5f)
}
