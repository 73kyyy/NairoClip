package com.nairoclip.app

/** Pure generation checks shared by the preview render worker and callbacks. */
internal object NativePreviewRenderRequestSpec {
    fun isCurrent(sequence: Long, currentSequence: Long, disposed: Boolean): Boolean =
        !disposed && sequence == currentSequence

    fun shouldDeliverCompletion(
        sequence: Long,
        currentSequence: Long,
        disposed: Boolean,
        hasPendingRequest: Boolean
    ): Boolean = isCurrent(sequence, currentSequence, disposed) && !hasPendingRequest
}
