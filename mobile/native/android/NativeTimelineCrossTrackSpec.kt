package com.nairoclip.app

/**
 * Resolves a vertical drag position to an eligible cross-track destination.
 * Track row geometry mirrors NativeTimelineView's lane layout; gaps, hidden
 * lanes, locked lanes and the source lane are deliberately not drop targets.
 */
internal object NativeTimelineCrossTrackSpec {
    fun targetTrackIndexAt(
        y: Float,
        rulerHeight: Float,
        verticalScrollOffset: Float,
        rowHeight: Float,
        rowGap: Float,
        tracks: List<NativeTimelineTrack>,
        sourceTrackIndex: Int
    ): Int? {
        if (!y.isFinite() || !rulerHeight.isFinite() ||
            !verticalScrollOffset.isFinite() || !rowHeight.isFinite() ||
            !rowGap.isFinite() || rowHeight <= 0f || rowGap < 0f ||
            sourceTrackIndex < 0 || y < rulerHeight
        ) return null
        val stride = rowHeight + rowGap
        if (!stride.isFinite() || stride <= 0f) return null
        val rowOffset = y - rulerHeight + verticalScrollOffset
        if (!rowOffset.isFinite() || rowOffset < 0f) return null
        val row = kotlin.math.floor(rowOffset / stride).toInt()
        val withinRow = rowOffset - row * stride
        if (withinRow < 0f || withinRow >= rowHeight) return null
        val target = tracks.getOrNull(row) ?: return null
        if (!target.visible || target.locked || target.engineIndex < 0 ||
            target.engineIndex == sourceTrackIndex
        ) return null
        return target.engineIndex
    }
}
