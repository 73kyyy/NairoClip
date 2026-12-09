package com.nairoclip.app.editor

import kotlin.math.roundToLong
import kotlin.math.roundToInt

internal const val MaxTimelineDpPerSecond = 7680f // A 64 dp cell spans 1/120 s at normal speed.

internal fun fineRulerStepUs(dpPerSecond: Float): Long? = when {
    dpPerSecond >= 5000f -> 10_000L
    dpPerSecond >= 1500f -> 50_000L
    dpPerSecond >= 500f -> 100_000L
    else -> null
}

/** Coordinates stay local to the viewport, so a long project never allocates a huge Canvas. */
data class EditorTimelineGeometry(val pixelsPerSecond: Float, val originPx: Float, val scrollPx: Int) {
    init { require(pixelsPerSecond.isFinite() && pixelsPerSecond > 0 && originPx.isFinite() && scrollPx >= 0) }
    fun x(timeUs: Long): Float = originPx + (timeUs / 1_000_000.0 * pixelsPerSecond - scrollPx).toFloat()
    fun time(x: Float): Long {
        if (!x.isFinite()) return 0
        return (((x.toDouble() - originPx + scrollPx) / pixelsPerSecond) * 1_000_000)
            .coerceIn(0.0, Long.MAX_VALUE.toDouble()).roundToLong()
    }
    fun movedStart(startUs: Long, deltaPx: Float): Long =
        (startUs.toDouble() + deltaPx / pixelsPerSecond * 1_000_000.0)
            .coerceIn(0.0, Long.MAX_VALUE.toDouble()).roundToLong()

    fun transformedScroll(centroidPx: Float, panPx: Float, nextPixelsPerSecond: Float): Int {
        require(centroidPx.isFinite() && panPx.isFinite() && nextPixelsPerSecond.isFinite() && nextPixelsPerSecond > 0)
        val anchorUs = time(centroidPx)
        return (originPx + anchorUs / 1_000_000.0 * nextPixelsPerSecond - centroidPx - panPx)
            .coerceIn(0.0, Int.MAX_VALUE.toDouble()).roundToInt()
    }
}

internal data class MediaTile(val clipId: Long, val assetId: Long, val fromUs: Long, val toUs: Long) {
    fun sampleTimes(audio: Boolean): LongArray {
        val span = toUs - fromUs
        if (!audio) return longArrayOf(fromUs + span / 2)
        val bars = span.coerceAtMost(32).toInt()
        return LongArray(bars + 1) { fromUs + span / bars * it + (span % bars) * it / bars }
    }
}

internal fun visibleMediaTiles(track: EditorTrack, paths: Map<Long, String>, firstUs: Long, endUs: Long,
                              tileUs: Long): List<MediaTile> = buildList {
    require(tileUs > 0)
    if (track.type !in 0..1 || endUs <= firstUs) return@buildList
    for (clip in track.clips) {
        if (clip.assetId !in paths) continue
        val from = (firstUs - clip.startUs).coerceAtLeast(0)
        val to = minOf(endUs - clip.startUs, clip.durationUs)
        if (from >= to) continue
        var start = from / tileUs * tileUs
        while (start < to) {
            val end = start + minOf(tileUs, clip.durationUs - start)
            add(MediaTile(clip.id, clip.assetId, start, end))
            start = end
        }
    }
}
