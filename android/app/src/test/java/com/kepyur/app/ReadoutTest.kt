package com.kepyur.app

import org.junit.Assert.*
import org.junit.Test

class ReadoutTest {
    @Test fun wide_left_stacks() = assertEquals(Placement.LEFT_STACK, placeReadout("left", 170f))
    @Test fun wide_right_stacks() = assertEquals(Placement.RIGHT_STACK, placeReadout("right", 150f))
    @Test fun narrow_left_falls_back_to_top() = assertEquals(Placement.TOP_LINE, placeReadout("left", 120f))
    @Test fun narrow_right_falls_back_to_bottom() = assertEquals(Placement.BOTTOM_LINE, placeReadout("right", 120f))
    @Test fun top_is_line() = assertEquals(Placement.TOP_LINE, placeReadout("top", 300f))
    @Test fun bottom_is_line() = assertEquals(Placement.BOTTOM_LINE, placeReadout("bottom", 300f))

    @Test fun controls_opposite_readout() {
        assertEquals(Side.LEFT, controlsSide(Placement.RIGHT_STACK))
        assertEquals(Side.RIGHT, controlsSide(Placement.LEFT_STACK))
        assertEquals(Side.RIGHT, controlsSide(Placement.TOP_LINE))
    }

    @Test fun controls_overlap_when_narrow() {
        assertTrue(controlsOverPicture(157f))
        assertFalse(controlsOverPicture(158f))
    }

    @Test fun stats_lines_from_status() {
        val s = RadioStatus("watch", 0.0, 0, 0, null, emptyList(), null, null, emptyList(), 0.42, 3, 1, 20.0,
            linkedMapOf("usb_q" to 2.1, "demod" to 4.0), "", true)
        val l = statsLines(s)
        assertTrue(l.toString(), l.containsAll(listOf("CPU 42 %", "DROP 3 / 1", "usb_q 2 ms", "demod 4 ms", "GAIN 20 dB")))
    }
}
