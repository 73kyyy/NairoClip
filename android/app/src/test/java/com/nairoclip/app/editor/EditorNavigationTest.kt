package com.nairoclip.app.editor

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class EditorNavigationTest {
    @Test fun effectParametersReturnToListBeforeSecondaryToolbar() {
        val state = EditorNavigation().toggleCategory("fx")
            .openEffectList("fxscreen").openPanel("effect:13").setMode("Normal")
        val list = state.back()
        assertNull(list.panel)
        assertEquals("fxscreen", list.effectList)
        assertEquals("fx", list.category)
        val toolbar = list.back()
        assertNull(toolbar.effectList)
        assertNull(toolbar.panel)
        assertEquals("fx", toolbar.category)
        assertEquals("Normal", toolbar.panelModes["effect:13"])
    }

    @Test fun switchingEffectListsClosesOldParameters() {
        val state = EditorNavigation().toggleCategory("fx")
            .openEffectList("fxscreen").openPanel("effect:13")
        val switched = state.openEffectList("fxperson")
        assertEquals("fxperson", switched.effectList)
        assertNull(switched.panel)
        val category = state.toggleCategory("audio")
        assertNull(category.effectList)
        assertNull(category.panel)
    }

    @Test fun categoryToggleClosesPanel() {
        val state = EditorNavigation().toggleCategory("clip").openPanel("speed")
        assertEquals(EditorNavigation(), state.toggleCategory("clip"))
        assertEquals("audio", state.toggleCategory("audio").category)
        assertNull(state.toggleCategory("audio").panel)
    }

    @Test fun backConsumesOneLevelAndRetainsMode() {
        val state = EditorNavigation().toggleCategory("clip")
            .openPanel("speed").setMode("Curve")
        val closed = state.back()
        assertEquals("clip", closed.category)
        assertNull(closed.panel)
        assertEquals("Curve", closed.openPanel("speed").panelModes["speed"])
        assertNull(closed.back().category)
    }

    @Test fun switchingPanelsPreservesIndependentModes() {
        val state = EditorNavigation().toggleCategory("clip")
            .openPanel("speed").setMode("Curve")
            .openPanel("volume").setMode("Normal")
        assertEquals("Curve", state.panelModes["speed"])
        assertEquals("Normal", state.panelModes["volume"])
        assertEquals("volume", state.panel)
    }

    @Test(expected = IllegalStateException::class)
    fun panelRequiresCategory() {
        EditorNavigation().openPanel("speed")
    }
}
