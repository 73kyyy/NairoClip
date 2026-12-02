package com.nairoclip.app

/**
 * Resolves a vertical drag position to an eligible cross-track destination.
 * Track row geometry mirrors NativeTimelineView's lane layout; gaps, hidden
 * lanes, locked lanes and the source lane are deliberately not drop targets.
 */
internal object NativeTimelineCrossTrackSpec {
    /**
     * A clip-body drag may be vertical when moving between tracks. Once a
     * clip has been hit-tested, either axis can initiate the move; vertical
     * gestures elsewhere remain available for lane scrolling.
     */
    internal fun shouldBeginClipDrag(deltaX: Float, deltaY: Float, touchSlop: Float): Boolean =
        deltaX.isFinite() && deltaY.isFinite() && touchSlop.isFinite() && touchSlop >= 0f &&
            (kotlin.math.abs(deltaX) > touchSlop || kotlin.math.abs(deltaY) > touchSlop)

    fun targetTrackIndexAt(
        y: Float,
        rulerHeight: Float,
        verticalScrollOffset: Float,
        rowHeight: Float,
        rowGap: Float,
        tracks: List<NativeTimelineTrack>,
        sourceTrackIndex: Int,
        sourceClipId: Long? = null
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
        if (sourceClipId != null) {
            val sourceTrack = tracks.firstOrNull { it.engineIndex == sourceTrackIndex } ?: return null
            val sourceClip = sourceTrack.clips.firstOrNull { it.id == sourceClipId } ?: return null
            if (!isCompatible(target.trackType, sourceTrack.trackType, sourceClip.mediaType)) return null
        }
        return target.engineIndex
    }

    /** Mirrors core trackAcceptsClipType/validateClipPlacement for media-backed clips. */
    internal fun acceptsClip(targetTrackType: Int, sourceTrackType: Int, mediaType: Int): Boolean =
        isCompatible(targetTrackType, sourceTrackType, mediaType)

    private fun isCompatible(targetTrackType: Int, sourceTrackType: Int, mediaType: Int): Boolean {
        if (targetTrackType !in 0..4 || sourceTrackType !in 0..4) return false
        return when (mediaType) {
            0 -> targetTrackType == 0 || targetTrackType == 1 // video carries picture and optional audio
            1 -> targetTrackType == 1
            2 -> targetTrackType == 0
            3 -> true // Unknown media is explicitly allowed by the core compatibility contract
            -1 -> targetTrackType == sourceTrackType // text/compound records without an asset type
            else -> false
        }
    }
}
