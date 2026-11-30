package com.kepyur.app

import android.content.Context

class Prefs(ctx: Context) {
    private val p = ctx.getSharedPreferences("settings", Context.MODE_PRIVATE)

    var comb: Boolean
        get() = p.getBoolean("comb", false)
        set(v) = p.edit().putBoolean("comb", v).apply()
    var antennas2: Boolean
        get() = p.getBoolean("antennas2", true)
        set(v) = p.edit().putBoolean("antennas2", v).apply()
    var readout: Boolean
        get() = p.getBoolean("readout", true)
        set(v) = p.edit().putBoolean("readout", v).apply()
    /** "left" | "right" | "top" | "bottom" */
    var readoutPos: String
        get() = p.getString("readout_pos", "left") ?: "left"
        set(v) = p.edit().putString("readout_pos", v).apply()

    // Quest view (the quest build only)
    var passthrough: Boolean
        get() = p.getBoolean("passthrough", false)
        set(v) = p.edit().putBoolean("passthrough", v).apply()
    /** The picture's width in the view, degrees (sizeAt) */
    var pictureDeg: Int
        get() = p.getInt("picture_deg", 40)
        set(v) = p.edit().putInt("picture_deg", v).apply()
    var distanceCm: Int
        get() = p.getInt("distance_cm", 100)
        set(v) = p.edit().putInt("distance_cm", v).apply()

    val last: Tuned?
        get() = if (p.contains("last_hz")) Tuned(p.getLong("last_hz", 0).toDouble(), p.getInt("last_kind", 0)) else null
    val recent: List<Tuned> get() = decodeRecent(p.getString("recent", "") ?: "")

    fun remember(t: Tuned) {
        p.edit().putString("recent", encodeRecent(pushRecent(recent, t)))
            .putLong("last_hz", t.hz.toLong()).putInt("last_kind", t.kind).apply()
    }
}
