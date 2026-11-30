package com.nairoclip.app

import org.junit.Assert.assertEquals
import org.junit.Test

class NativeTimelineSnapSpecTest {
    @Test
    fun convertsPixelToleranceToProjectTime() {
        assertEquals(200_000L, NativeTimelineSnapSpec.thresholdUs(40f, 1f), 0L)
        assertEquals(100_000L, NativeTimelineSnapSpec.thresholdUs(80f, 1f), 0L)
        assertEquals(150_000L, NativeTimelineSnapSpec.thresholdUs(80f, 1.5f), 0L)
        assertEquals(0L, NativeTimelineSnapSpec.thresholdUs(Float.NaN, 1f), 0L)
        assertEquals(0L, NativeTimelineSnapSpec.thresholdUs(40f, 0f), 0L)
    }

    @Test
    fun snapsToNearestCandidateWithinThreshold() {
        assertEquals(
            1_000_000L,
            NativeTimelineSnapSpec.snapTimeUs(
                1_180_000L,
                listOf(500_000L, 1_000_000L, 2_000_000L),
                200_000L
            )
        )
        assertEquals(
            1_180_001L,
            NativeTimelineSnapSpec.snapTimeUs(
                1_180_001L,
                listOf(1_000_000L, 2_000_000L),
                180_000L
            )
        )
    }

    @Test
    fun equalDistanceUsesEarlierTimelineTargetDeterministically() {
        assertEquals(
            900_000L,
            NativeTimelineSnapSpec.snapTimeUs(
                1_000_000L,
                listOf(1_100_000L, 900_000L, 900_000L),
                100_000L
            )
        )
    }

    @Test
    fun rejectsNegativeCandidatesAndUnsafeInputs() {
        assertEquals(
            1_000_000L,
            NativeTimelineSnapSpec.snapTimeUs(
                1_000_000L,
                listOf(-1L, Long.MIN_VALUE),
                500_000L
            )
        )
        assertEquals(
            1_000_000L,
            NativeTimelineSnapSpec.snapTimeUs(
                1_000_000L,
                listOf(1_000_001L),
                0L
            )
        )
        assertEquals(
            1_000_000L,
            NativeTimelineSnapSpec.snapTimeUs(
                1_000_000L,
                listOf(999_999L),
                -1L
            )
        )
    }
}
