package com.nairoclip.app

import java.util.Locale
import kotlin.math.floor
import kotlin.math.round

/**
 * Timeline coordinates and ruler labels are ported from the existing editor.js
 * contract: project time zero sits at viewport center, and ruler density adapts
 * to zoom while the playhead readout remains stable MM:SS.
 */
internal object NativeTimelineViewportSpec {
    fun originX(widthPx: Float): Float =
        (widthPx.takeIf { it.isFinite() }?.coerceAtLeast(0f) ?: 0f) / 2f

    fun xForTime(widthPx: Float, seconds: Double, pixelsPerSecond: Double, scrollOffsetPx: Double): Double {
        val origin = originX(widthPx).toDouble()
        if (!seconds.isFinite() || !pixelsPerSecond.isFinite() || pixelsPerSecond <= 0.0 ||
            !scrollOffsetPx.isFinite()
        ) return origin
        val x = origin + seconds * pixelsPerSecond - scrollOffsetPx
        return x.takeIf { it.isFinite() } ?: origin
    }

    fun timeAtX(xPx: Float, widthPx: Float, pixelsPerSecond: Double, scrollOffsetPx: Double): Double {
        if (!xPx.isFinite() || !widthPx.isFinite() || !pixelsPerSecond.isFinite() ||
            pixelsPerSecond <= 0.0 || !scrollOffsetPx.isFinite()
        ) return 0.0
        val seconds = (scrollOffsetPx + xPx.toDouble() - originX(widthPx).toDouble()) / pixelsPerSecond
        return seconds.takeIf { it.isFinite() } ?: 0.0
    }

    /** Center a project timestamp in the timeline viewport using a bounded offset. */
    fun scrollOffsetForTime(
        timeUs: Long,
        pixelsPerSecond: Double,
        maxScrollOffsetPx: Double
    ): Double {
        val maxOffset = maxScrollOffsetPx.takeIf { it.isFinite() }?.coerceAtLeast(0.0) ?: 0.0
        if (timeUs < 0L || !pixelsPerSecond.isFinite() || pixelsPerSecond <= 0.0) return 0.0
        val requested = timeUs.toDouble() / 1_000_000.0 * pixelsPerSecond
        return requested.takeIf { it.isFinite() }?.coerceIn(0.0, maxOffset) ?: maxOffset
    }

    /** Preserve the project time under the pinch focus while changing zoom. */
    fun scrollOffsetForZoom(
        currentScrollOffsetPx: Double,
        focusOffsetPx: Double,
        oldPixelsPerSecond: Double,
        newPixelsPerSecond: Double,
        maxScrollOffsetPx: Double
    ): Double {
        val maxOffset = maxScrollOffsetPx.takeIf { it.isFinite() }?.coerceAtLeast(0.0) ?: 0.0
        if (!currentScrollOffsetPx.isFinite() || !focusOffsetPx.isFinite() ||
            !oldPixelsPerSecond.isFinite() || oldPixelsPerSecond <= 0.0 ||
            !newPixelsPerSecond.isFinite() || newPixelsPerSecond <= 0.0
        ) return currentScrollOffsetPx.takeIf { it.isFinite() }?.coerceIn(0.0, maxOffset) ?: 0.0
        val focusTimeSeconds = (currentScrollOffsetPx + focusOffsetPx) / oldPixelsPerSecond
        val requestedOffset = focusTimeSeconds * newPixelsPerSecond - focusOffsetPx
        return requestedOffset.takeIf { it.isFinite() }?.coerceIn(0.0, maxOffset) ?: 0.0
    }

    fun maxScrollOffset(durationUs: Long, pixelsPerSecond: Double): Double {
        if (durationUs <= 0L || !pixelsPerSecond.isFinite() || pixelsPerSecond <= 0.0) return 0.0
        return durationUs.toDouble() / 1_000_000.0 * pixelsPerSecond
    }

    fun fitPixelsPerSecond(widthPx: Float, density: Float, durationUs: Long): Float {
        val safeDensity = density.takeIf { it.isFinite() && it > 0f } ?: 1f
        if (widthPx <= 0f || !widthPx.isFinite() || durationUs <= 0L) return 42f * safeDensity
        val halfViewport = maxOf(60f * safeDensity, widthPx / 2f - 24f * safeDensity)
        val durationSeconds = durationUs.toDouble() / 1_000_000.0
        return (halfViewport.toDouble() / durationSeconds)
            .toFloat()
            .coerceIn(4f * safeDensity, 400f * safeDensity)
    }
}

internal object NativeTimelineRulerSpec {
    private val majorStepsSeconds = listOf(
        0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0
    )

    fun majorStepSeconds(pixelsPerSecond: Double): Double {
        if (!pixelsPerSecond.isFinite() || pixelsPerSecond <= 0.0) return 600.0
        return majorStepsSeconds.firstOrNull { it * pixelsPerSecond >= 56.0 } ?: 600.0
    }

    /** Center used by the readout after clamping it to the viewport edges. */
    fun clampedReadoutCenterX(
        viewportWidth: Float,
        desiredCenterX: Float,
        readoutWidth: Float
    ): Float {
        if (!viewportWidth.isFinite() || !desiredCenterX.isFinite() || !readoutWidth.isFinite()) {
            return 0f
        }
        val safeViewport = viewportWidth.coerceAtLeast(0f)
        val safeReadout = readoutWidth.coerceAtLeast(0f)
        val left = (desiredCenterX - safeReadout / 2f)
            .coerceIn(0f, (safeViewport - safeReadout).coerceAtLeast(0f))
        return left + safeReadout / 2f
    }

    /**
     * Suppress ruler labels whose text bounds would collide with the fixed
     * playhead time chip. The chip is drawn last and remains unobstructed.
     */
    fun overlapsPlayheadReadout(
        labelCenterX: Float,
        labelWidth: Float,
        readoutCenterX: Float,
        readoutWidth: Float,
        gapPx: Float = 2f
    ): Boolean {
        if (!labelCenterX.isFinite() || !labelWidth.isFinite() ||
            !readoutCenterX.isFinite() || !readoutWidth.isFinite() || !gapPx.isFinite()
        ) return false
        val safeLabelHalf = labelWidth.coerceAtLeast(0f) / 2f
        val safeReadoutHalf = readoutWidth.coerceAtLeast(0f) / 2f
        val gap = gapPx.coerceAtLeast(0f)
        return kotlin.math.abs(labelCenterX - readoutCenterX) <
            safeLabelHalf + safeReadoutHalf + gap
    }

    fun formatLabel(seconds: Double, stepSeconds: Double): String {
        val safe = if (seconds.isFinite()) seconds.coerceAtLeast(0.0) else 0.0
        val minutes = floor(safe / 60.0).toLong()
        val needMinute = stepSeconds >= 60.0 || safe >= 60.0 || minutes > 0L
        if (!needMinute) {
            return if (stepSeconds < 1.0) {
                val decimals = if (stepSeconds < 0.15) 2 else 1
                String.format(Locale.US, "%.${decimals}f", safe % 60.0) + "s"
            } else {
                "${round(safe % 60.0).toLong()}s"
            }
        }
        return if (stepSeconds < 1.0) {
            val secondsText = String.format(Locale.US, "%.1f", safe % 60.0).padStart(4, '0')
            "${minutes.toString().padStart(2, '0')}:$secondsText"
        } else {
            val secondsText = floor(safe % 60.0).toLong().toString().padStart(2, '0')
            "${minutes.toString().padStart(2, '0')}:$secondsText"
        }
    }
}
