package com.nairoclip.app.editor

import kotlin.math.roundToLong
import kotlin.math.roundToInt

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
