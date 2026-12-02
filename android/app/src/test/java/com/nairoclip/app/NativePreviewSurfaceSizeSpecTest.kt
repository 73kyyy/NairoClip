package com.nairoclip.app

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class NativePreviewSurfaceSizeSpecTest {
    @Test
    fun acceptsOnlyPositiveBufferDimensions() {
        assertTrue(NativePreviewSurfaceSizeSpec.isUsable(1, 1))
        assertTrue(NativePreviewSurfaceSizeSpec.isUsable(1080, 2400))
        assertFalse(NativePreviewSurfaceSizeSpec.isUsable(0, 2400))
        assertFalse(NativePreviewSurfaceSizeSpec.isUsable(1080, 0))
        assertFalse(NativePreviewSurfaceSizeSpec.isUsable(-1, 2400))
        assertFalse(NativePreviewSurfaceSizeSpec.isUsable(1080, -1))
    }
}
