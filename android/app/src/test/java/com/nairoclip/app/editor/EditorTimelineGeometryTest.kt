package com.nairoclip.app.editor

import org.junit.Assert.*
import org.junit.Test

class EditorTimelineGeometryTest {
    @Test fun timeCoordinatesAndMoveUseTheSameMicrosecondScale() {
        val geometry = EditorTimelineGeometry(100f, 120f, 250)
        assertEquals(70f, geometry.x(2_000_000), .001f)
        assertEquals(2_000_000L, geometry.time(70f))
        assertEquals(2_500_000L, geometry.movedStart(2_000_000, 50f))
        assertEquals(0L, geometry.movedStart(2_000_000, -500f))
        assertEquals(0L, geometry.time(-500f))
    }

    @Test fun zoomAndPanKeepTheTimeUnderTheFingersStable() {
        val before = EditorTimelineGeometry(52f, 100f, 400)
        val anchor = before.time(180f)
        val scroll = before.transformedScroll(180f, 25f, 104f)
        val after = EditorTimelineGeometry(104f, 100f, scroll)
        assertEquals(205f, after.x(anchor), .51f)
        assertEquals(0, before.transformedScroll(180f, 10_000f, 52f))
    }

    @Test fun longProjectsClampInsteadOfWrappingPixelOrTimeValues() {
        val geometry = EditorTimelineGeometry(300f, 100f, Int.MAX_VALUE)
        assertTrue(geometry.time(100f) > 7_000_000_000_000L)
        assertEquals(Long.MAX_VALUE, geometry.movedStart(Long.MAX_VALUE - 1, Float.MAX_VALUE))
        assertEquals(Int.MAX_VALUE, geometry.transformedScroll(100f, -Float.MAX_VALUE, 300f))
        assertEquals(0L, geometry.time(Float.NaN))
    }

    @Test fun catalogueContainsEveryAuditedCategoryAndUniqueTool() {
        assertEquals(13, editorCategories.size)
        val tools = editorCategories.flatMap { it.tools }
        assertEquals(61, tools.size)
        assertEquals(tools.size, tools.map { it.id }.toSet().size)
    }
}
