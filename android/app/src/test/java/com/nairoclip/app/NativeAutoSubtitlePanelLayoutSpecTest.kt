package com.nairoclip.app

import org.junit.Assert.assertEquals
import org.junit.Test

class NativeAutoSubtitlePanelLayoutSpecTest {
    @Test
    fun stacksActionsBelowCompactWidthThreshold() {
        assertEquals(true, NativeAutoSubtitlePanelLayoutSpec.useStackedActions(279.9f))
        assertEquals(false, NativeAutoSubtitlePanelLayoutSpec.useStackedActions(280f))
        assertEquals(false, NativeAutoSubtitlePanelLayoutSpec.useStackedActions(360f))
    }

    @Test
    fun invalidWidthFailsSafeToStackedActions() {
        assertEquals(true, NativeAutoSubtitlePanelLayoutSpec.useStackedActions(Float.NaN))
        assertEquals(true, NativeAutoSubtitlePanelLayoutSpec.useStackedActions(Float.POSITIVE_INFINITY))
    }
}
