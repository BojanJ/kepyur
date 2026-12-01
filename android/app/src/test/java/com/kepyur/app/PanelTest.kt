package com.kepyur.app

import org.junit.Assert.*
import org.junit.Test

class PanelTest {
    // Diversity's first read: v0.0.1 stored a switch ("antennas2"), on = combine, off = antenna A alone (now Best)
    @Test fun diversity_first_read() {
        assertEquals("combine", diversityFrom(null, null))
        assertEquals("combine", diversityFrom(null, true))
        assertEquals("best", diversityFrom(null, false))
        assertEquals("best", diversityFrom("best", true))
        assertEquals("combine", diversityFrom("combine", false))
        assertEquals("combine", diversityFrom("sideways", false))  // unknown: the default
    }

    @Test fun scan_systems_map() {
        assertEquals(Native.SCAN_BOTH, scanSystems(0))
        assertEquals(Native.SCAN_ANALOG, scanSystems(1))
        assertEquals(Native.SCAN_HDZERO, scanSystems(2))
    }

    private fun p(age: Long) = Pilot(Native.ANALOG, 5695.0, "R2", "NTSC", 3, age)

    @Test fun row_state_watching_live_stale() {
        assertEquals("Live" to Tone.MUTED, rowState(p(3), false))
        assertEquals("Live" to Tone.MUTED, rowState(p(15), false))
        assertEquals("seen 30s ago" to Tone.CAUTION, rowState(p(30), false))
        assertEquals("Watching" to Tone.ACCENT, rowState(p(30), true))
    }

    private fun w(mhz: Double, kind: Int = Native.ANALOG) =
        Watch(kind, mhz, "R4", true, 60.0, 3, 1, 20.0, 0, "ok")

    @Test fun panel_rows_watched_not_listed() {
        val rows = panelRows(emptyList(), w(5769.0, Native.HDZERO))
        assertEquals(1, rows.size)
        assertEquals(Pilot(Native.HDZERO, 5769.0, "R4", "", 3, 0), rows[0])
    }

    @Test fun panel_rows_watched_listed_no_duplicate() {
        val ps = listOf(p(3), Pilot(Native.ANALOG, 5769.0, "R4", "PAL", 2, 1))
        assertSame(ps, panelRows(ps, w(5770.0)))
        // same MHz, other system: a different row
        assertEquals(3, panelRows(ps, w(5769.0, Native.HDZERO)).size)
    }

    @Test fun panel_rows_nothing() {
        assertTrue(panelRows(emptyList(), null).isEmpty())
        assertEquals(listOf(p(3)), panelRows(listOf(p(3)), null))
    }

    @Test fun count_text() {
        assertEquals("3 found so far", countText("scan", 3))
        assertEquals("5 found", countText("watch", 5))
        assertEquals("0 found", countText("idle", 0))
    }
}
