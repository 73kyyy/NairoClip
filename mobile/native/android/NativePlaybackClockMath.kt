package com.nairoclip.app

/**
 * Pure math for an AudioTrack playback-head clock.
 *
 * AudioTrack exposes a 32-bit playback-head frame counter. The transport layer
 * must sample it often enough that fewer than 2^32 frames elapse between
 * samples, and must establish a new anchor after flush/stop/recreation.
 *
 * This helper deliberately models only normal-speed playback. It is not a
 * scheduler, decoder, audio sink, or playback implementation.
 */
internal object NativePlaybackClockMath {
    private const val FRAME_COUNTER_MODULUS = 1L shl 32
    private const val FRAME_COUNTER_MASK = FRAME_COUNTER_MODULUS - 1L
    private const val MICROS_PER_SECOND = 1_000_000L

    fun elapsedFrames(anchorHeadPosition: Long, currentHeadPosition: Long): Long {
        require(anchorHeadPosition in 0L..FRAME_COUNTER_MASK)
        require(currentHeadPosition in 0L..FRAME_COUNTER_MASK)
        return (currentHeadPosition - anchorHeadPosition) and FRAME_COUNTER_MASK
    }

    fun timelineTimeUs(
        anchorTimelineUs: Long,
        anchorHeadPosition: Long,
        currentHeadPosition: Long,
        sampleRate: Int
    ): Long {
        require(anchorTimelineUs >= 0L)
        require(sampleRate in 8_000..192_000)
        val frames = elapsedFrames(anchorHeadPosition, currentHeadPosition)
        val elapsedUs = frames * MICROS_PER_SECOND / sampleRate.toLong()
        return if (Long.MAX_VALUE - anchorTimelineUs < elapsedUs) {
            Long.MAX_VALUE
        } else {
            anchorTimelineUs + elapsedUs
        }
    }
}
