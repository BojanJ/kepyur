package com.kepyur.app

import org.junit.Assert.*
import org.junit.Test

class TuneTest {
    @Test fun band_grid_order_and_sort() {
        val names = listOf("A3", "L1", "R8", "E2", "B1", "R1", "F4", "R3", "A1", "F1", "E1")
        val grid = bandGrid(names.mapIndexed { i, n -> Channel(n, 5600 + i) })
        assertEquals(listOf('R', 'F', 'E', 'B', 'A'), grid.map { it.first })
        assertEquals(listOf("R1", "R3", "R8"), grid[0].second.map { it.name })
        assertEquals(listOf("A1", "A3"), grid[4].second.map { it.name })
        assertEquals(listOf('R', 'A'), bandGrid(listOf(Channel("A1", 1), Channel("R1", 2))).map { it.first })
    }
}
