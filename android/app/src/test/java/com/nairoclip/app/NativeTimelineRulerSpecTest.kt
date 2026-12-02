package com.nairoclip.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeTimelineRulerSpecTest {
    @Test
    fun timelineZeroIsCenteredAndCoordinatesStayBidirectional() {
        assertEquals(300f, NativeTimelineViewportSpec.originX(600f), 0f)
        assertEquals(
            300.0,
            NativeTimelineViewportSpec.xForTime(600f, 0.0, 40.0, 0.0),
            0.0
        )
        assertEquals(
            500.0,
            NativeTimelineViewportSpec.xForTime(600f, 5.0, 40.0, 0.0),
            0.0
        )
        assertEquals(
            0.0,
            NativeTimelineViewportSpec.timeAtX(300f, 600f, 40.0, 0.0),
            0.0
        )
        assertEquals(
            5.0,
            NativeTimelineViewportSpec.timeAtX(500f, 600f, 40.0, 0.0),
            0.0
        )
        // When 5s is the playhead/viewport-center time, the playhead stays at x=300.
        assertEquals(
            300.0,
            NativeTimelineViewportSpec.xForTime(600f, 5.0, 40.0, 200.0),
            0.0
        )
        assertEquals(
            5.0,
            NativeTimelineViewportSpec.timeAtX(300f, 600f, 40.0, 200.0),
            0.0
        )
        assertEquals(1200.0, NativeTimelineViewportSpec.maxScrollOffset(30_000_000L, 40.0), 0.0)
    }

    @Test
    fun programmaticPlayheadSeekKeepsViewportOffsetInSyncAndBounded() {
        assertEquals(
            800.0,
            NativeTimelineViewportSpec.scrollOffsetForTime(20_000_000L, 40.0, 1_200.0),
            0.0
        )
        assertEquals(
            1_200.0,
            NativeTimelineViewportSpec.scrollOffsetForTime(90_000_000L, 40.0, 1_200.0),
            0.0
        )
        assertEquals(
            0.0,
            NativeTimelineViewportSpec.scrollOffsetForTime(-1L, 40.0, 1_200.0),
            0.0
        )
        assertEquals(
            0.0,
            NativeTimelineViewportSpec.scrollOffsetForTime(1_000_000L, Double.NaN, 1_200.0),
            0.0
        )
    }

    @Test
    fun coordinateConversionsRejectNonFiniteInputsWithoutPropagatingNan() {
        assertEquals(0f, NativeTimelineViewportSpec.originX(Float.NaN), 0f)
        assertEquals(
            300.0,
            NativeTimelineViewportSpec.xForTime(600f, Double.NaN, 40.0, 0.0),
            0.0
        )
        assertEquals(
            300.0,
            NativeTimelineViewportSpec.xForTime(600f, 2.0, Double.POSITIVE_INFINITY, 0.0),
            0.0
        )
        assertEquals(0.0, NativeTimelineViewportSpec.timeAtX(Float.NaN, 600f, 40.0, 0.0), 0.0)
        assertEquals(0.0, NativeTimelineViewportSpec.timeAtX(400f, 600f, 40.0, Double.NaN), 0.0)
        assertEquals(
            42f,
            NativeTimelineViewportSpec.fitPixelsPerSecond(0f, Float.NaN, 12_000_000L),
            0f
        )
    }

    @Test
    fun pinchZoomPreservesTimeUnderFocusAndDoesNotRequirePlayheadMutation() {
        val oldOffset = 240.0
        val focusOffset = 120.0
        val oldScale = 40.0
        val newScale = 80.0
        val timeUnderFocus = (oldOffset + focusOffset) / oldScale

        val newOffset = NativeTimelineViewportSpec.scrollOffsetForZoom(
            currentScrollOffsetPx = oldOffset,
            focusOffsetPx = focusOffset,
            oldPixelsPerSecond = oldScale,
            newPixelsPerSecond = newScale,
            maxScrollOffsetPx = 2_400.0
        )

        assertEquals(timeUnderFocus, (newOffset + focusOffset) / newScale, 0.0)
        assertEquals(600.0, newOffset, 0.0)
        // Invalid scales must not introduce NaN/Infinity into the viewport.
        assertEquals(
            240.0,
            NativeTimelineViewportSpec.scrollOffsetForZoom(
                oldOffset, focusOffset, 0.0, newScale, 2_400.0
            ),
            0.0
        )
        assertEquals(
            500.0,
            NativeTimelineViewportSpec.scrollOffsetForZoom(
                oldOffset, focusOffset, oldScale, newScale, 500.0
            ),
            0.0
        )
    }

    @Test
    fun trackControlFeatherFadesBlurFromLeftToRightWithoutChangingControlStates() {
        assertEquals(0.88f, NativeTrackControlFeatherSpec.alphaAt(0f), 0.0001f)
        assertEquals(0.44f, NativeTrackControlFeatherSpec.alphaAt(0.5f), 0.0001f)
        assertEquals(0f, NativeTrackControlFeatherSpec.alphaAt(1f), 0.0001f)
        assertEquals(0.88f, NativeTrackControlFeatherSpec.alphaAt(-1f), 0.0001f)
        assertEquals(0f, NativeTrackControlFeatherSpec.alphaAt(2f), 0.0001f)
        assertEquals(3f, NativeTrackControlFeatherSpec.BLUR_RADIUS_DP, 0f)
    }

    @Test
    fun rulerMajorStepAdaptsToPixelDensity() {
        assertEquals(5.0, NativeTimelineRulerSpec.majorStepSeconds(18.0), 0.0)
        assertEquals(2.0, NativeTimelineRulerSpec.majorStepSeconds(42.0), 0.0)
        assertEquals(1.0, NativeTimelineRulerSpec.majorStepSeconds(63.0), 0.0)
        assertEquals(0.5, NativeTimelineRulerSpec.majorStepSeconds(270.0), 0.0)
    }

    @Test
    fun rulerLabelsUseSecondsAndMinuteFormatsLikeTheExistingEditor() {
        assertEquals("5s", NativeTimelineRulerSpec.formatLabel(5.0, 5.0))
        assertEquals("3.5s", NativeTimelineRulerSpec.formatLabel(3.5, 0.5))
        assertEquals("3.55s", NativeTimelineRulerSpec.formatLabel(3.55, 0.1))
        assertEquals("01:03", NativeTimelineRulerSpec.formatLabel(63.0, 5.0))
        assertEquals("01:03.5", NativeTimelineRulerSpec.formatLabel(63.5, 0.5))
        assertEquals("0s", NativeTimelineRulerSpec.formatLabel(-1.0, 5.0))
    }

    @Test
    fun rulerLabelsYieldSpaceToThePlayheadTimeReadout() {
        assertTrue(
            NativeTimelineRulerSpec.overlapsPlayheadReadout(
                labelCenterX = 100f,
                labelWidth = 30f,
                readoutCenterX = 120f,
                readoutWidth = 40f
            )
        )
        assertFalse(
            NativeTimelineRulerSpec.overlapsPlayheadReadout(
                labelCenterX = 80f,
                labelWidth = 20f,
                readoutCenterX = 120f,
                readoutWidth = 30f
            )
        )
        assertFalse(
            NativeTimelineRulerSpec.overlapsPlayheadReadout(
                Float.NaN, 20f, 120f, 30f
            )
        )
    }

    @Test
    fun playheadReadoutCollisionUsesItsClampedViewportCenter() {
        assertEquals(
            20f,
            NativeTimelineRulerSpec.clampedReadoutCenterX(300f, 0f, 40f),
            0f
        )
        assertEquals(
            280f,
            NativeTimelineRulerSpec.clampedReadoutCenterX(300f, 300f, 40f),
            0f
        )
        assertEquals(
            200f,
            NativeTimelineRulerSpec.clampedReadoutCenterX(300f, 150f, 400f),
            0f
        )
        assertEquals(
            0f,
            NativeTimelineRulerSpec.clampedReadoutCenterX(Float.NaN, 10f, 20f),
            0f
        )
    }

    @Test
    fun initialTimelineZoomFitsTheSequenceAroundTheCenteredPlayhead() {
        val cssPixelScale = NativeTimelineViewportSpec.fitPixelsPerSecond(
            widthPx = 692f,
            density = 1f,
            durationUs = 12_000_000L
        )
        assertEquals(322f / 12f, cssPixelScale, 0.001f)

        val highDensity = NativeTimelineViewportSpec.fitPixelsPerSecond(
            widthPx = 1038f,
            density = 1.5f,
            durationUs = 12_000_000L
        )
        assertEquals(322f / 12f * 1.5f, highDensity, 0.001f)

        val minimumZoom = NativeTimelineViewportSpec.fitPixelsPerSecond(
            widthPx = 400f,
            density = 1f,
            durationUs = 1_000_000_000L
        )
        assertEquals(4f, minimumZoom, 0f)
    }
}
