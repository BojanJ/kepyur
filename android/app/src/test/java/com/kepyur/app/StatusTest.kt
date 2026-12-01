package com.kepyur.app

import org.junit.Assert.*
import org.junit.Test

class StatusTest {
    @Test fun parse_watching_analog_two_antennas() {
        val s = parseStatus("""{"mode":"watch","freq_hz":5695000000,"antennas":2,"dsp_load":0.4,"gain_db":30,"chip":"x","usb3":true,
          "watch":{"kind":"analog","mhz":5695,"name":"R2","locked":true,"fps":59.9,"bars":4,"antennas":2,"latency_ms":38,"dropped":0,"usb":"ok"},
          "ant_snr_db":[24,18],"snr_db":21,"latency":{"usb_q":1.5,"total":38},
          "pilots":[{"kind":"analog","mhz":5658,"name":"R1","std":"PAL","bars":3,"snr":12,"age_s":2}]}""")
        val w = s.watch!!
        assertEquals(Native.ANALOG, w.kind); assertEquals(5695.0, w.mhz, 0.0); assertEquals("R2", w.name)
        assertTrue(w.locked); assertEquals(59.9, w.fps, 0.0); assertEquals(4, w.bars); assertEquals(2, w.antennas)
        assertEquals(38.0, w.latencyMs, 0.0); assertEquals(0L, w.dropped); assertEquals("ok", w.usb)
        assertEquals(listOf(24.0, 18.0), s.antSnrDb); assertEquals(21.0, s.snrDb!!, 0.0)
        assertEquals(38.0, s.latency["total"]!!, 0.0); assertTrue(s.usb3)
        assertEquals(1, s.pilots.size); assertEquals(Native.ANALOG, s.pilots[0].kind); assertEquals(2L, s.pilots[0].ageS)
    }

    @Test fun parse_hdzero_frame_age() {
        val s = parseStatus("""{"mode":"watch","watch":{"kind":"hdzero","mhz":5658,"name":"R1"},"video":{"frame_age_ms":180},"pilots":[]}""")
        assertEquals(180L, s.frameAgeMs); assertEquals(Native.HDZERO, s.watch!!.kind)
    }

    @Test fun parse_vtx_temp_byte() {
        fun t(b: Int) = parseStatus("""{"mode":"watch","link":{"vtx_temp":$b},"pilots":[]}""")
        assertEquals(5, t(0x85).vtxTemp); assertFalse(t(0x85).vtxHot)
        assertEquals(8, t(0xCF).vtxTemp); assertTrue(t(0xCF).vtxHot)   // level clamps to 8, bit 6 = heat protect
        assertNull(t(0x05).vtxTemp); assertFalse(t(0x45).vtxHot)       // bit 7 clear: no sensor
        assertNull(t(0).vtxTemp)
    }

    @Test fun parse_ant_active() {  // Diversity "Best": the antenna receiving now
        assertEquals(1, parseStatus("""{"mode":"watch","ant_snr_db":[24,17],"ant_active":1}""").antActive)
        assertEquals(0, parseStatus("""{"mode":"watch","ant_snr_db":[24,17],"ant_active":0}""").antActive)
        assertNull(parseStatus("""{"mode":"watch","ant_snr_db":[24,17]}""").antActive)
    }

    @Test fun parse_idle_without_optional_keys() {
        val s = parseStatus("""{"mode":"idle","pilots":[]}""")
        assertNull(s.watch); assertTrue(s.antSnrDb.isEmpty()); assertNull(s.snrDb); assertNull(s.frameAgeMs)
        assertEquals(0, s.scanSteps); assertNull(s.vtxTemp)
    }
}
