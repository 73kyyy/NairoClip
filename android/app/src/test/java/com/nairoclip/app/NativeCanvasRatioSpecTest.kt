package com.nairoclip.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class NativeCanvasRatioSpecTest {
    @Test
    fun presetsMatchLegacyEditorCanvasDimensions() {
        assertEquals(NativeCanvasRatioSpec.Size(1080, 1920), NativeCanvasRatioSpec.preset("9:16"))
        assertEquals(NativeCanvasRatioSpec.Size(1080, 608), NativeCanvasRatioSpec.preset("16:9"))
        assertEquals(NativeCanvasRatioSpec.Size(1080, 1080), NativeCanvasRatioSpec.preset("1:1"))
        assertEquals(NativeCanvasRatioSpec.Size(1080, 1440), NativeCanvasRatioSpec.preset("3:4"))
        assertEquals(NativeCanvasRatioSpec.Size(1080, 810), NativeCanvasRatioSpec.preset("4:3"))
        assertEquals(NativeCanvasRatioSpec.Size(1080, 460), NativeCanvasRatioSpec.preset("2.35:1"))
    }

    @Test
    fun customCanvasDimensionsUseLegacyBounds() {
        assertEquals(NativeCanvasRatioSpec.Size(1920, 1080), NativeCanvasRatioSpec.custom(1920, 1080))
        assertNull(NativeCanvasRatioSpec.custom(15, 1080))
        assertNull(NativeCanvasRatioSpec.custom(1080, 8193))
        assertNull(NativeCanvasRatioSpec.preset("unknown"))
        assertNull(NativeCanvasRatioSpec.preset("9:16", 8193))
    }
}
