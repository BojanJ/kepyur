package com.kepyur.app

import kotlin.math.roundToInt

/** The Picture size slider: the picture's width in the view, 30-60 degrees in 1 degree steps (50 felt too big on
 *  the 3S, 75 too wide); its position <-> degrees. */
const val SIZE_STEPS = 30
fun sizeAt(step: Int): Int = 30 + step.coerceIn(0, SIZE_STEPS)
fun sizeStep(deg: Int): Int = (deg - 30).coerceIn(0, SIZE_STEPS)

/** The Distance slider: 0.5-5 m in 0.1 m steps; its position <-> cm. */
const val DISTANCE_STEPS = 45
fun distanceAt(step: Int): Int = 50 + 10 * step.coerceIn(0, DISTANCE_STEPS)
fun distanceStep(cm: Int): Int = ((cm - 50) / 10).coerceIn(0, DISTANCE_STEPS)

/** The camera's rate for the headset's refresh: while a picture is coming, else 0 (nothing to follow). */
fun videoFps(rs: RadioStatus): Int = rs.watch?.takeIf { it.locked && it.fps > 0 }?.fps?.roundToInt() ?: 0

/** The Quest's menu window went: `panelShown` after it. Closed by the user on the start screen ([held]) it counts
 *  as still shown, so the next status does not reopen it; closed by the app ([shown] already false) nothing
 *  changes, as [held] is the last render's and may be stale. */
fun panelAfterMenuClosed(shown: Boolean, held: Boolean): Boolean = shown && held

/** What the Quest's Settings adds: its section is shown only when these are given. */
class QuestOptions(val passthroughAvailable: Boolean, val statsOn: Boolean, val onStats: (Boolean) -> Unit)
