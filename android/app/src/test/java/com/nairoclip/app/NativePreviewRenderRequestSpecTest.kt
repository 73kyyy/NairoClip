package com.nairoclip.app

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class NativePreviewRenderRequestSpecTest {
    @Test
    fun rejectsSupersededOrDisposedRenderBeforeJni() {
        assertTrue(NativePreviewRenderRequestSpec.isCurrent(4L, 4L, disposed = false))
        assertFalse(NativePreviewRenderRequestSpec.isCurrent(4L, 5L, disposed = false))
        assertFalse(NativePreviewRenderRequestSpec.isCurrent(4L, 4L, disposed = true))
    }

    @Test
    fun completionRequiresCurrentGenerationAndEmptyMailbox() {
        assertTrue(
            NativePreviewRenderRequestSpec.shouldDeliverCompletion(
                7L, 7L, disposed = false, hasPendingRequest = false
            )
        )
        assertFalse(
            NativePreviewRenderRequestSpec.shouldDeliverCompletion(
                7L, 8L, disposed = false, hasPendingRequest = false
            )
        )
        assertFalse(
            NativePreviewRenderRequestSpec.shouldDeliverCompletion(
                7L, 7L, disposed = true, hasPendingRequest = false
            )
        )
        assertFalse(
            NativePreviewRenderRequestSpec.shouldDeliverCompletion(
                7L, 7L, disposed = false, hasPendingRequest = true
            )
        )
    }
}
