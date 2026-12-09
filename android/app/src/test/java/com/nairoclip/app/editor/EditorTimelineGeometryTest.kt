package com.nairoclip.app.editor

import org.junit.Assert.*
import org.junit.Test

class EditorTimelineGeometryTest {
    @Test fun frameScaleCanResolveAdjacentFramesWithoutChangingTheDefaultRuler() {
        assertNull(fineRulerStepUs(16.55f))
        assertEquals(10_000L, fineRulerStepUs(MaxTimelineDpPerSecond))
        val geometry = EditorTimelineGeometry(MaxTimelineDpPerSecond, 0f, 0)
        assertTrue(geometry.x(33_333) - geometry.x(16_667) > 64f)
        assertEquals(500_000L, geometry.time(geometry.x(500_000)))
    }

    @Test fun mediaTilesAreClipLocalStableAcrossPanAndDenserAtHigherZoom() {
        val track = EditorTrack(1, 0, "V", 0, false, false, false,
            listOf(EditorClip(3, 4, 10_000, 1550, 1, 1, true)))
        val paths = mapOf(4L to "/media.mp4")
        fun tiles(start: Long, end: Long, step: Long) = visibleMediaTiles(track, paths, start, end, step)
        val first = tiles(10_030, 11_400, 1000)
        assertEquals(listOf(0L, 1000L), first.map { it.fromUs })
        assertEquals(first, tiles(10_120, 11_440, 1000))
        assertArrayEquals(longArrayOf(1275), first.last().sampleTimes(false))
        val edges = first.last().sampleTimes(true)
        assertEquals(33, edges.size)
        assertEquals(1000L, edges.first())
        assertEquals(1550L, edges.last())
        assertEquals(3, tiles(10_030, 11_400, 500).size)
        assertTrue(tiles(11_550, 12_000, 500).isEmpty())
        assertTrue(visibleMediaTiles(track, emptyMap(), 0, 20_000, 500).isEmpty())
    }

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
