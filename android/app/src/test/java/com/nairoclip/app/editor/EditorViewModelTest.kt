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
        var renderGate: CompletableDeferred<Unit>? = null
        var renderFailure = false
        val rendered = mutableListOf<Long>()
        override suspend fun refresh(): EditorSnapshot {
            check(!failRead) { "Read failed" }
            return snapshot
        }
        override suspend fun edit(expected: EditorSnapshot, selection: ClipSelection, edit: ClipEdit): EditOutcome {
            editCount++
            check(!failEdit) { "Readback failed after command" }
            return EditOutcome(snapshot)
        }
        override suspend fun open(document: String): EditorSnapshot = snapshot
        override suspend fun save(): String = "document"
        override suspend fun history(expected: EditorSnapshot, redo: Boolean): EditorSnapshot = snapshot
        override suspend fun render(expected: EditorSnapshot, target: EditorRenderTarget, timeUs: Long): Boolean {
            rendered += timeUs
            renderGate?.await()
            check(!renderFailure) { "Decoder failed" }
            return true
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

    @Test fun saveOnlyMarksCleanAfterDocumentWriteAndOpenResetsContext() = runTest(dispatcher) {
        val session = Session()
        val model = model(session)
        runCurrent()
        model.select(selection)
        session.snapshot = session.snapshot.copy(revision = 3)
        model.edit(ClipEdit.Move(100))
        runCurrent()
        assertTrue(model.state.value.dirty)
        val write = CompletableDeferred<Unit>()
        model.save { assertEquals("document", it); write.await() }
        runCurrent()
        assertTrue(model.state.value.dirty)
        assertTrue(model.state.value.busy)
        write.complete(Unit)
        runCurrent()
        assertFalse(model.state.value.dirty)
        model.navigate { it.toggleCategory("clip") }
        model.open { "document" }
        runCurrent()
        assertNull(model.state.value.selection)
        assertNull(model.state.value.navigation.category)
        assertFalse(model.state.value.dirty)
    }

    @Test fun failedDocumentWriteKeepsDirtyAndHistoryUsesReadback() = runTest(dispatcher) {
        val session = Session()
        val model = model(session)
        runCurrent()
        session.snapshot = session.snapshot.copy(revision = 3)
        model.history(false)
        runCurrent()
        assertTrue(model.state.value.dirty)
        model.save { error("Disk full") }
        runCurrent()
        assertTrue(model.state.value.dirty)
        assertNotNull(model.state.value.failure)
    }

    @Test fun previewIsConflatedAndOnlyTheLatestSeekBecomesVisible() = runTest(dispatcher) {
        val session = Session()
        val model = model(session)
        runCurrent()
        val target = object : EditorRenderTarget { override val available = true }
        val gate = CompletableDeferred<Unit>()
        session.renderGate = gate
        model.attachPreview(target)
        runCurrent()
        model.seek(1_000_000)
        model.seek(2_000_000)
        runCurrent()
        assertNull(model.state.value.previewTimeUs)
        gate.complete(Unit)
        runCurrent()
        assertEquals(listOf(0L, 2_000_000L), session.rendered)
        assertEquals(2_000_000L, model.state.value.previewTimeUs)
    }

    @Test fun detachedOrSupersededSurfaceCannotPublishOldFrameOrError() = runTest(dispatcher) {
        val session = Session()
        val model = model(session)
        runCurrent()
        val gate = CompletableDeferred<Unit>()
        session.renderGate = gate
        model.attachPreview(object : EditorRenderTarget { override val available = true })
        runCurrent()
        model.attachPreview(null)
        session.renderFailure = true
        gate.complete(Unit)
        runCurrent()
        assertNull(model.state.value.previewTimeUs)
        assertNull(model.state.value.previewFailure)
    }

    @Test fun seekAndZoomAreBoundedAndPreviewFailureIsVisible() = runTest(dispatcher) {
        val session = Session().apply { renderFailure = true }
        val model = model(session)
        runCurrent()
        model.seek(Long.MAX_VALUE)
        assertEquals(5_000_000L, model.state.value.playheadUs)
        model.zoom(Float.MAX_VALUE)
        assertEquals(MaxTimelineDpPerSecond, model.state.value.pixelsPerSecond, 0f)
        model.zoom(Float.NaN)
        model.zoom(-1f)
        assertEquals(MaxTimelineDpPerSecond, model.state.value.pixelsPerSecond, 0f)
        model.attachPreview(object : EditorRenderTarget { override val available = true })
        runCurrent()
        assertEquals("Decoder failed", model.state.value.previewFailure)
        assertNull(model.state.value.previewTimeUs)
    }
}
