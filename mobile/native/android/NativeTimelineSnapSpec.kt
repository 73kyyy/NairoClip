package com.nairoclip.app

import kotlin.math.roundToLong

/**
 * Pixel-consistent timeline snapping. The renderer supplies candidate project
 * timestamps (clip edges, markers and the playhead); the helper converts the
 * screen-space tolerance to project microseconds and chooses one deterministic
 * nearest target. It does not mutate editor state.
 */
internal object NativeTimelineSnapSpec {
    const val DEFAULT_THRESHOLD_DP = 8f

    /** Marker timestamps can align either a moving clip's start or its end. */
    fun markerCandidates(
        markers: Iterable<NativeTimelineMarker>,
        movingDurationUs: Long,
        projectDurationUs: Long,
        includeClipEndAlignment: Boolean = true
    ): List<Long> = buildList {
        if (projectDurationUs <= 0L) return@buildList
        markers.forEach { marker ->
            val timeUs = marker.timeUs
            if (timeUs !in 0L..projectDurationUs) return@forEach
            add(timeUs)
            if (includeClipEndAlignment && movingDurationUs > 0L &&
                timeUs >= movingDurationUs
            ) {
                add(timeUs - movingDurationUs)
            }
        }
    }

    fun thresholdUs(
        pixelsPerSecond: Float,
        density: Float,
        thresholdDp: Float = DEFAULT_THRESHOLD_DP
    ): Long {
        if (!pixelsPerSecond.isFinite() || pixelsPerSecond <= 0f ||
            !density.isFinite() || density <= 0f ||
            !thresholdDp.isFinite() || thresholdDp <= 0f
        ) return 0L
        val value = thresholdDp.toDouble() * density.toDouble() /
            pixelsPerSecond.toDouble() * 1_000_000.0
        if (!value.isFinite() || value <= 0.0) return 0L
        return value.coerceAtMost(Long.MAX_VALUE.toDouble()).roundToLong()
    }

    fun snapTimeUs(
        proposedTimeUs: Long,
        candidateTimesUs: Iterable<Long>,
        thresholdUs: Long
    ): Long {
        if (proposedTimeUs < 0L || thresholdUs <= 0L) return proposedTimeUs
        var bestTime = proposedTimeUs
        var bestDistance = Long.MAX_VALUE
        for (candidate in candidateTimesUs) {
            if (candidate < 0L) continue
            val distance = if (candidate >= proposedTimeUs) {
                candidate - proposedTimeUs
            } else {
                proposedTimeUs - candidate
            }
            if (distance <= thresholdUs &&
                (distance < bestDistance ||
                    (distance == bestDistance && candidate < bestTime))
            ) {
                bestDistance = distance
                bestTime = candidate
            }
        }
        return bestTime
    }
}
