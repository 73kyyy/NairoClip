package com.nairoclip.app

import org.junit.Assert.assertEquals
import org.junit.Test

class NativePlaybackClockMathTest {
    @Test
    fun convertsPlayedFramesToTimelineMicroseconds() {
        assertEquals(
            1_500_000L,
            NativePlaybackClockMath.timelineTimeUs(
                anchorTimelineUs = 500_000L,
                anchorHeadPosition = 1_000L,
                currentHeadPosition = 49_000L,
                sampleRate = 48_000
            )
        )
    }

    @Test
    fun handlesUnsignedPlaybackHeadWraparound() {
        assertEquals(
            32L,
            NativePlaybackClockMath.elapsedFrames(
                anchorHeadPosition = 0xFFFF_FFF0L,
                currentHeadPosition = 0x10L
            )
        )
    }

    @Test
    fun saturatesTimelineAdditionInsteadOfOverflowing() {
        assertEquals(
            Long.MAX_VALUE,
            NativePlaybackClockMath.timelineTimeUs(
                anchorTimelineUs = Long.MAX_VALUE - 1L,
                anchorHeadPosition = 0L,
                currentHeadPosition = 48_000L,
                sampleRate = 48_000
            )
        )
    }

    @Test(expected = IllegalArgumentException::class)
    fun rejectsPlaybackHeadValuesOutsideUnsigned32BitRange() {
        NativePlaybackClockMath.elapsedFrames(0L, 0x1_0000_0000L)
    }

    @Test(expected = IllegalArgumentException::class)
    fun rejectsInvalidSampleRate() {
        NativePlaybackClockMath.timelineTimeUs(0L, 0L, 1L, 0)
    }
}
