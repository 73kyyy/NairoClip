package com.nairoclip.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class NativeTimelineCrossTrackSpecTest {
    private val tracks = listOf(
        NativeTimelineTrack(id = 1L, name = "V1", engineIndex = 0),
        NativeTimelineTrack(id = 2L, name = "V2", engineIndex = 1),
        NativeTimelineTrack(id = 3L, name = "A1", engineIndex = 2)
    )

    private fun targetAt(y: Float, source: Int = 0, lanes: List<NativeTimelineTrack> = tracks) =
        NativeTimelineCrossTrackSpec.targetTrackIndexAt(
            y = y,
            rulerHeight = 20f,
            verticalScrollOffset = 0f,
            rowHeight = 40f,
            rowGap = 4f,
            tracks = lanes,
            sourceTrackIndex = source
        )

    @Test
    fun resolvesVisibleUnlockedDifferentTrack() {
        assertEquals(1, targetAt(65f))
        assertEquals(2, targetAt(109f))
    }

    @Test
    fun rejectsSourceLockedHiddenAndUnmappedTracks() {
        assertNull(targetAt(25f))
        assertNull(targetAt(65f, lanes = tracks.mapIndexed { index, track ->
            if (index == 1) track.copy(locked = true) else track
        }))
        assertNull(targetAt(65f, lanes = tracks.mapIndexed { index, track ->
            if (index == 1) track.copy(visible = false) else track
        }))
        assertNull(targetAt(65f, lanes = tracks.mapIndexed { index, track ->
            if (index == 1) track.copy(engineIndex = -1) else track
        }))
    }

    @Test
    fun rejectsLaneGapsInvalidCoordinatesAndMissingRows() {
        assertNull(targetAt(62f))
        assertNull(targetAt(Float.NaN))
        assertNull(targetAt(65f, lanes = tracks.take(1)))
        assertNull(
            NativeTimelineCrossTrackSpec.targetTrackIndexAt(
                y = 65f,
                rulerHeight = 20f,
                verticalScrollOffset = Float.POSITIVE_INFINITY,
                rowHeight = 40f,
                rowGap = 4f,
                tracks = tracks,
                sourceTrackIndex = 0
            )
        )
    }
}
