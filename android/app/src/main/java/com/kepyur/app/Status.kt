package com.kepyur.app

import org.json.JSONObject
import kotlin.math.min

data class Pilot(val kind: Int, val mhz: Double, val name: String, val std: String, val bars: Int, val ageS: Long)
data class Watch(val kind: Int, val mhz: Double, val name: String, val locked: Boolean, val fps: Double, val bars: Int,
                 val antennas: Int, val latencyMs: Double, val dropped: Long, val usb: String)
data class RadioStatus(val mode: String, val freqHz: Double, val scanStep: Int, val scanSteps: Int, val watch: Watch?,
                       val antSnrDb: List<Double>, val snrDb: Double?, val frameAgeMs: Long?, val pilots: List<Pilot>,
                       val dspLoad: Double, val dropped: Long, val decodeDropped: Long, val gainDb: Double,
                       val latency: Map<String, Double>, val chip: String, val usb3: Boolean,
                       val vtxTemp: Int? = null, val vtxHot: Boolean = false,  // HDZero VTX: level 0..8, heat protect on
                       val antActive: Int? = null)  // Diversity "Best": the antenna receiving now (0 = A); null otherwise

private fun kindOf(s: String) = if (s == "hdzero") Native.HDZERO else Native.ANALOG

fun parseStatus(json: String): RadioStatus {
    val o = JSONObject(json)
    val w = o.optJSONObject("watch")?.let {
        Watch(kindOf(it.optString("kind")), it.optDouble("mhz", 0.0), it.optString("name"), it.optBoolean("locked"),
              it.optDouble("fps", 0.0), it.optInt("bars"), it.optInt("antennas", 1), it.optDouble("latency_ms", 0.0),
              it.optLong("dropped"), it.optString("usb", "ok"))
    }
    val ant = o.optJSONArray("ant_snr_db")?.let { a -> List(a.length()) { a.optDouble(it) } } ?: emptyList()
    val lat = o.optJSONObject("latency")?.let { l -> l.keys().asSequence().associateWith { l.optDouble(it) } } ?: emptyMap()
    val pilots = o.optJSONArray("pilots")?.let { a ->
        List(a.length()) {
            val p = a.getJSONObject(it)
            Pilot(kindOf(p.optString("kind")), p.optDouble("mhz", 0.0), p.optString("name"), p.optString("std"),
                  p.optInt("bars"), p.optLong("age_s"))
        }
    } ?: emptyList()
    // the status packet's byte: bit 7 = the VTX has a sensor, bit 6 = heat protect, bits 3..0 = level 0..8 (hdzero-vtx)
    val t = o.optJSONObject("link")?.optInt("vtx_temp") ?: 0
    val age = o.optJSONObject("video")?.optLong("frame_age_ms", -1)?.takeIf { it >= 0 }  // -1: no frame yet
    return RadioStatus(o.optString("mode", "idle"), o.optDouble("freq_hz", 0.0), o.optInt("scan_step"), o.optInt("scan_steps"),
        w, ant, if (o.has("snr_db")) o.optDouble("snr_db") else null, age, pilots, o.optDouble("dsp_load", 0.0),
        o.optLong("dropped"), o.optLong("decode_dropped"), o.optDouble("gain_db", 0.0), lat, o.optString("chip"),
        o.optBoolean("usb3"), if (t and 0x80 != 0) min(t and 0xF, 8) else null, t and 0xC0 == 0xC0,
        if (o.has("ant_active")) o.optInt("ant_active") else null)
}
