package com.kepyur.app

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.os.SystemClock
import android.view.View
import android.widget.FrameLayout

/**
 * The Quest's menu: a 2D window Horizon shows over the running scene and works with its own pointer
 * (ray and pinch, scrolling, moving, resizing). It holds the phone's own panels, one page at a time, made
 * by the running QuestActivity and swapped into its `panel` / `tune` / `settings`, so MainActivity's logic
 * renders into them. From kestrel-quest's SettingsActivity: it is opened and closed by QuestActivity, and
 * finishes itself when it is not wanted (closed while starting, or brought back by Horizon without the scene).
 * Everything static here is touched on the main thread only.
 */
class QuestMenuActivity : Activity() {
    enum class Page { CHANNELS, TUNE, SETTINGS, CARD }

    companion object {
        private var wanted: Page? = null
        private var startingUntil = 0L   // uptime ms: a start is on its way (Horizon takes ~250 ms)
        private var shown: QuestMenuActivity? = null
        private val live get() = shown?.takeUnless { it.isFinishing }

        val shownPage: Page? get() = live?.page

        /** Shows [p], starting the window if it is not up. Never closes it. */
        fun open(from: QuestActivity, p: Page) {
            wanted = p
            live?.let { it.show(p); return }
            if (SystemClock.uptimeMillis() < startingUntil) return
            startingUntil = SystemClock.uptimeMillis() + 2000
            from.startActivity(Intent(from, QuestMenuActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        }

        /** Also while it is still starting: it finishes itself when it arrives. */
        fun close() {
            wanted = null
            shown?.finish()
        }

        /** Switches page if the window is up. */
        fun page(p: Page) { live?.let { wanted = p; it.show(p) } }
    }

    private lateinit var frame: FrameLayout
    private var page: Page? = null
    private var view: View? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        startingUntil = 0
        val p = wanted
        if (p == null || QuestActivity.live == null) {
            Native.log("quest: menu not wanted")
            finish()
            return
        }
        shown = this
        frame = FrameLayout(this).apply { setBackgroundColor(K.SURFACE) }
        setContentView(frame)
        show(p)
    }

    override fun onDestroy() {
        if (shown === this) {
            shown = null
            wanted = null
            QuestActivity.live?.let { leave(it); it.menuClosed() }
        }
        super.onDestroy()
    }

    private fun show(p: Page) {
        val q = QuestActivity.live ?: return finish()
        leave(q)
        page = p
        val v: View = when (p) {
            Page.CHANNELS -> q.newPanel(this).also { q.panel = it }
            Page.TUNE -> q.newTune(this).also { q.tune = it }
            Page.SETTINGS -> q.newSettings(this, QuestOptions(QuestXr.passthroughAvailable(), q.statsOn) { q.statsOn = it })
                .also { q.settings = it; it.refresh(q.state == AppState.RUNNING, null) }
            Page.CARD -> StatusCard(this).also { c ->
                // and Settings, which the Quest needs with no radio (the view's distance and size)
                val settings = secondaryButton(this, "Settings", R.drawable.ic_gear) { wanted = Page.SETTINGS; show(Page.SETTINGS) }
                q.lastCard?.let { c.show(it.icon, it.tone, it.ring, it.title, it.body, it.detail, it.buttons.map { b -> b(this) } + settings) }
            }
        }
        frame.removeAllViews()
        frame.addView(v, FrameLayout.LayoutParams(-1, -1))
        view = v
    }

    // What this window lent the scene goes back.
    private fun leave(q: QuestActivity) {
        val v = view ?: return
        if (q.panel === v) q.panel = q.basePanel
        if (q.tune === v) q.tune = null
        if (q.settings === v) q.settings = null
        view = null
    }
}
