package com.kepyur.app

import org.junit.Assert.assertEquals
import org.junit.Test

class QuestViewTest {
    // the Distance slider: 0.5-5 m in 0.1 m steps, 46 positions
    @Test fun distance_slider_ends() {
        assertEquals(45, DISTANCE_STEPS)
        assertEquals(50, distanceAt(0)); assertEquals(500, distanceAt(DISTANCE_STEPS)); assertEquals(100, distanceAt(5))
    }

    @Test fun distance_slider_position_clamps() {
        assertEquals(5, distanceStep(100)); assertEquals(0, distanceStep(20)); assertEquals(DISTANCE_STEPS, distanceStep(900))
    }

    // the Picture size slider: 30-60 degrees in 1 degree steps (50 felt too big on the 3S, 75 too wide)
    @Test fun size_slider_ends() {
        assertEquals(30, SIZE_STEPS)
        assertEquals(30, sizeAt(0)); assertEquals(60, sizeAt(SIZE_STEPS)); assertEquals(40, sizeAt(10))
    }

    @Test fun size_slider_position_clamps() {
        assertEquals(10, sizeStep(40)); assertEquals(0, sizeStep(10)); assertEquals(SIZE_STEPS, sizeStep(75))
    }

    @Test fun menu_closed_by_user_on_start_screen_stays_closed() = assertEquals(true, panelAfterMenuClosed(shown = true, held = true))
    @Test fun menu_closed_by_user_while_watching() = assertEquals(false, panelAfterMenuClosed(shown = true, held = false))
    // the app closed it (a pick, an unplug): panelHeld may still be the last render's, stale
    @Test fun menu_closed_by_app_ignores_stale_held() = assertEquals(false, panelAfterMenuClosed(shown = false, held = true))

    @Test fun fps_only_when_locked() {
        assertEquals(60, videoFps(parseStatus("""{"mode":"watch","watch":{"locked":true,"fps":59.94}}""")))
        assertEquals(0, videoFps(parseStatus("""{"mode":"watch","watch":{"locked":false,"fps":59.94}}""")))
        assertEquals(0, videoFps(parseStatus("""{"mode":"idle"}""")))
    }
}
