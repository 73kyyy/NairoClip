package com.nairoclip.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class NativeTimelineCrossTrackSpecTest {
    private val tracks = listOf(
        NativeTimelineTrack(id = 1L, name = "V1", trackType = 0, engineIndex = 0),
        NativeTimelineTrack(id = 2L, name = "V2", trackType = 0, engineIndex = 1),
        NativeTimelineTrack(id = 3L, name = "A1", trackType = 1, engineIndex = 2)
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
    fun verticalClipDragCanStartCrossTrackMoveWithoutHorizontalTravel() {
        assertEquals(true, NativeTimelineCrossTrackSpec.shouldBeginClipDrag(0f, 9f, 8f))
        assertEquals(true, NativeTimelineCrossTrackSpec.shouldBeginClipDrag(9f, 0f, 8f))
        assertEquals(false, NativeTimelineCrossTrackSpec.shouldBeginClipDrag(8f, 0f, 8f))
        assertEquals(false, NativeTimelineCrossTrackSpec.shouldBeginClipDrag(Float.NaN, 20f, 8f))
        assertEquals(false, NativeTimelineCrossTrackSpec.shouldBeginClipDrag(0f, 20f, Float.NaN))
    }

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
    fun crossTrackDropRejectsIncompatibleImageButAllowsVideoAudioExtraction() {
        val sourceImage = NativeTimelineTrack(
            id = 1L,
            name = "V1",
            clips = listOf(
                NativeTimelineClip(
                    id = 99L,
                    startUs = 0L,
                    durationUs = 100L,
                    label = "still.png",
                    mediaType = 2
                )
            ),
            trackType = 0,
            engineIndex = 0
        )
        val targetVideo = tracks[1]
        val targetAudio = tracks[2]
        val imageTracks = listOf(sourceImage, targetVideo, targetAudio)
        assertNull(
            NativeTimelineCrossTrackSpec.targetTrackIndexAt(
                y = 109f,
                rulerHeight = 20f,
                verticalScrollOffset = 0f,
                rowHeight = 40f,
                rowGap = 4f,
                tracks = imageTracks,
                sourceTrackIndex = 0,
                sourceClipId = 99L
            )
        )
        val sourceVideo = sourceImage.copy(
            clips = listOf(sourceImage.clips.single().copy(mediaType = 0))
        )
        assertEquals(
            2,
            NativeTimelineCrossTrackSpec.targetTrackIndexAt(
                y = 109f,
                rulerHeight = 20f,
                verticalScrollOffset = 0f,
                rowHeight = 40f,
                rowGap = 4f,
                tracks = listOf(sourceVideo, targetVideo, targetAudio),
                sourceTrackIndex = 0,
                sourceClipId = 99L
            )
        )
    }

    @Test
    fun rejectsIncompatibleMediaTrackPairs() {
        assertEquals(false, NativeTimelineCrossTrackSpec.acceptsClip(1, 0, 2)) // image -> audio
        assertEquals(false, NativeTimelineCrossTrackSpec.acceptsClip(0, 1, 1)) // audio -> video
        assertEquals(true, NativeTimelineCrossTrackSpec.acceptsClip(1, 0, 0)) // video -> audio
        assertEquals(true, NativeTimelineCrossTrackSpec.acceptsClip(0, 0, 2)) // image -> video
        assertEquals(true, NativeTimelineCrossTrackSpec.acceptsClip(1, 1, 1)) // audio -> audio
    }

    @Test
    fun rejectsUnknownTrackTypesFailClosed() {
        assertEquals(false, NativeTimelineCrossTrackSpec.acceptsClip(0, -1, 0))
        assertEquals(false, NativeTimelineCrossTrackSpec.acceptsClip(-1, 0, 0))
        assertEquals(false, NativeTimelineCrossTrackSpec.acceptsClip(5, 0, 0))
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
