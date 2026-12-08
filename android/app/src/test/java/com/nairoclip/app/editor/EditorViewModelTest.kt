package com.nairoclip.app.editor

import androidx.lifecycle.ViewModelStore
import androidx.lifecycle.ViewModelProvider
import kotlinx.coroutines.*
import kotlinx.coroutines.test.*
import org.junit.After
import org.junit.Assert.*
import org.junit.Before
import org.junit.Test

@OptIn(ExperimentalCoroutinesApi::class)
class EditorViewModelTest {
    private val dispatcher = StandardTestDispatcher()
    private val store = ViewModelStore()
    private class Session : EditorSession {
        var snapshot = EditorSnapshot.parse(stateJson())
        var failRead = false
        var failEdit = false
        var editCount = 0
        var closeCount = 0
        override suspend fun refresh(): EditorSnapshot {
            check(!failRead) { "Read failed" }
            return snapshot
        }
        override suspend fun edit(expected: EditorSnapshot, selection: ClipSelection, edit: ClipEdit): EditOutcome {
            editCount++
            check(!failEdit) { "Readback failed after command" }
            return EditOutcome(snapshot)
        }
        override fun close() { closeCount++ }
    }

    @Before fun setup() { Dispatchers.setMain(dispatcher) }
    @After fun teardown() { store.clear(); Dispatchers.resetMain() }

    private fun model(session: Session): EditorViewModel = ViewModelProvider(
        store, EditorViewModel.Factory { session }
    )[EditorViewModel::class.java]

    @Test fun navigationBackPreservesProjectSelectionAndViewport() = runTest(dispatcher) {
        val session = Session()
        val model = model(session)
        runCurrent()
        model.select(selection)
        model.setTimelineViewport(1_000_000, 42)
        model.navigate { it.toggleCategory("effect").openEffectList("video").openPanel("blur") }
        assertTrue(model.back())
        assertEquals("video", model.state.value.navigation.effectList)
        assertNull(model.state.value.navigation.panel)
        assertTrue(model.back())
        assertEquals("effect", model.state.value.navigation.category)
        assertTrue(model.back())
        assertFalse(model.back())
        assertEquals(selection, model.state.value.selection)
        assertEquals(1_000_000L, model.state.value.playheadUs)
        assertEquals(42, model.state.value.timelineScrollPx)
    }

    @Test fun failedReadbackBlocksEditsUntilExplicitRefresh() = runTest(dispatcher) {
        val session = Session()
        val model = model(session)
        runCurrent()
        model.select(selection)
        session.failEdit = true
        model.edit(ClipEdit.Remove)
        runCurrent()
        assertTrue(model.state.value.requiresRefresh)
        assertNotNull(model.state.value.failure)
        assertFalse(model.state.value.busy)
        model.edit(ClipEdit.Remove)
        runCurrent()
        assertEquals(1, session.editCount)
        model.refresh()
        runCurrent()
        assertFalse(model.state.value.requiresRefresh)
        assertNull(model.state.value.failure)
    }

    @Test fun refreshPreservesContextButScopeChangeClearsIt() = runTest(dispatcher) {
        val session = Session()
        val model = model(session)
        runCurrent()
        model.select(selection)
        model.setTimelineViewport(2_000_000, 33)
        model.navigate { it.toggleCategory("speed") }
        model.refresh()
        runCurrent()
        assertEquals(selection, model.state.value.selection)
        assertEquals("speed", model.state.value.navigation.category)
        session.snapshot = session.snapshot.copy(projectId = 88)
        model.refresh()
        runCurrent()
        assertNull(model.state.value.selection)
        assertNull(model.state.value.navigation.category)
        assertEquals(0L, model.state.value.playheadUs)
        assertEquals(0, model.state.value.timelineScrollPx)
    }

    @Test fun deletedSelectionIsClearedOnReadback() = runTest(dispatcher) {
        val session = Session()
        val model = model(session)
        runCurrent()
        model.select(selection)
        session.snapshot = session.snapshot.copy(tracks = emptyList())
        model.edit(ClipEdit.Remove)
        runCurrent()
        assertNull(model.state.value.selection)
    }

    @Test fun failedInitialLoadAndViewModelClearReleaseOwner() = runTest(dispatcher) {
        val session = Session().apply { failRead = true }
        val model = model(session)
        runCurrent()
        assertNull(model.state.value.snapshot)
        assertTrue(model.state.value.requiresRefresh)
        assertNotNull(model.state.value.failure)
        store.clear()
        assertEquals(1, session.closeCount)
    }
}
