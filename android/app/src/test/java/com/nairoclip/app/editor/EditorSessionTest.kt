package com.nairoclip.app.editor

import java.util.Collections
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import kotlinx.coroutines.*
import org.junit.Assert.*
import org.junit.Test

class EditorSessionTest {
    private class Engine : EditorTransport {
        var revision = 2L
        var projectId = 7L
        var reject = false
        var malformed = false
        val calls = Collections.synchronizedList(mutableListOf<String>())
        val threads = Collections.synchronizedSet(mutableSetOf<Long>())
        val closed = CountDownLatch(1)
        var readEntered: CountDownLatch? = null
        var allowRead: CountDownLatch? = null
        var previewEntered: CountDownLatch? = null
        var allowPreview: CountDownLatch? = null
        override fun state(): String {
            calls.add("state")
            threads.add(Thread.currentThread().id)
            readEntered?.countDown()
            check(allowRead?.await(5, TimeUnit.SECONDS) != false)
            return stateJson(revision, projectId)
        }
        override fun applyCommand(request: String): String {
            calls.add("command")
            threads.add(Thread.currentThread().id)
            if (!reject) revision++
            return if (malformed) "{}" else reply(request, if (reject) "rejected" else "accepted", if (reject) 0 else revision)
        }
        override fun open(document: String) { calls.add("open"); threads.add(Thread.currentThread().id); projectId++ }
        override fun save(): String { calls.add("save"); threads.add(Thread.currentThread().id); return "saved-document" }
        override fun history(redo: Boolean) { calls.add(if (redo) "redo" else "undo"); threads.add(Thread.currentThread().id); revision++ }
        override fun render(target: EditorRenderTarget, timeUs: Long) {
            calls.add("render:$timeUs")
            threads.add(Thread.currentThread().id)
            previewEntered?.countDown()
            check(allowPreview?.await(5, TimeUnit.SECONDS) != false)
        }
        override fun close() {
            calls.add("close")
            threads.add(Thread.currentThread().id)
            closed.countDown()
        }
    }

    @Test fun createReadCommandReadbackAndCloseUseOneWorker() = runBlocking {
        val engine = Engine()
        var creationThread = 0L
        val session = SerialEditorSession { creationThread = Thread.currentThread().id; engine }
        try {
            val result = session.edit(session.refresh(), selection, ClipEdit.Split(2_000_000))
            assertEquals(3L, result.snapshot.revision)
            assertNull(result.failure)
        } finally { session.close() }
        assertTrue(engine.closed.await(5, TimeUnit.SECONDS))
        assertEquals(listOf("state", "state", "command", "state", "close"), engine.calls)
        assertEquals(setOf(creationThread), engine.threads)
        assertNotEquals(Thread.currentThread().id, creationThread)
    }

    @Test fun staleRevisionIncludingZeroAndWrongScopeNeverSendMutation() = runBlocking {
        val engine = Engine()
        val session = SerialEditorSession { engine }
        try {
            val initial = session.refresh()
            engine.revision++
            assertEquals("NC-PROJECT-REVISION_CONFLICT", session.edit(initial, selection, ClipEdit.Remove).failure?.code)
            assertEquals("NC-PROJECT-REVISION_CONFLICT", session.edit(initial.copy(revision = 0), selection, ClipEdit.Remove).failure?.code)
            engine.projectId++
            assertEquals("SCOPE_CHANGED", session.edit(initial, selection, ClipEdit.Remove).failure?.code)
            assertFalse(engine.calls.contains("command"))
        } finally { session.close() }
        assertTrue(engine.closed.await(5, TimeUnit.SECONDS))
    }

    @Test fun rejectionRefreshesStateWithoutAdoptingRejectedRevisionZero() = runBlocking {
        val engine = Engine().apply { reject = true }
        val session = SerialEditorSession { engine }
        try {
            val result = session.edit(session.refresh(), selection, ClipEdit.Remove)
            assertEquals(2L, result.snapshot.revision)
            assertNotNull(result.failure)
            assertEquals(1, engine.calls.count { it == "command" })
        } finally { session.close() }
        assertTrue(engine.closed.await(5, TimeUnit.SECONDS))
    }

    @Test fun malformedResultIsNotSuccessOrAutomaticallyReplayed() = runBlocking {
        val engine = Engine().apply { malformed = true }
        val session = SerialEditorSession { engine }
        try {
            val expected = session.refresh()
            try {
                session.edit(expected, selection, ClipEdit.Remove)
                fail("Malformed result must fail")
            } catch (_: IllegalArgumentException) { }
            catch (_: org.json.JSONException) { }
            assertEquals(3L, session.refresh().revision)
            assertEquals(1, engine.calls.count { it == "command" })
        } finally { session.close() }
        assertTrue(engine.closed.await(5, TimeUnit.SECONDS))
    }

    @Test fun closeBeforeFirstUseDoesNotCreateEngine() = runBlocking {
        val creations = AtomicInteger()
        val session = SerialEditorSession { creations.incrementAndGet(); Engine() }
        session.close()
        session.close()
        try { session.refresh(); fail("Closed session must reject access") } catch (_: IllegalStateException) { }
        assertEquals(0, creations.get())
    }

    @Test fun closeWaitsForRunningReadAndRejectsQueuedMutation() = runBlocking {
        val engine = Engine()
        val session = SerialEditorSession { engine }
        val expected = session.refresh()
        engine.readEntered = CountDownLatch(1)
        engine.allowRead = CountDownLatch(1)
        val read = async(Dispatchers.Default) { session.refresh() }
        assertTrue(engine.readEntered!!.await(5, TimeUnit.SECONDS))
        val queued = async(Dispatchers.Default) {
            try { session.edit(expected, selection, ClipEdit.Remove); false }
            catch (_: IllegalStateException) { true }
        }
        session.close()
        assertEquals(1L, engine.closed.count)
        engine.allowRead!!.countDown()
        read.await()
        assertTrue(queued.await())
        assertTrue(engine.closed.await(5, TimeUnit.SECONDS))
        assertFalse(engine.calls.contains("command"))
        assertEquals(1, engine.calls.count { it == "close" })
    }

    @Test fun openSaveHistoryAndPreviewShareTheOwnedWorker() = runBlocking {
        val engine = Engine()
        val session = SerialEditorSession { engine }
        val target = object : EditorRenderTarget { override val available = true }
        try {
            val opened = session.open("document")
            assertEquals(8L, opened.projectId)
            assertEquals("saved-document", session.save())
            val updated = session.history(opened, false)
            assertEquals(3L, updated.revision)
            assertTrue(session.render(updated, target, 1234))
            try { session.history(opened, false); fail("Stale history must fail") } catch (_: IllegalStateException) { }
            try { session.history(updated, true); fail("Empty redo must fail") } catch (_: IllegalStateException) { }
            assertEquals(1, engine.calls.count { it == "undo" })
            assertFalse(engine.calls.contains("redo"))
        } finally { session.close() }
        assertTrue(engine.closed.await(5, TimeUnit.SECONDS))
        assertEquals(1, engine.threads.size)
        assertFalse(engine.threads.contains(Thread.currentThread().id))
    }

    @Test fun staleOrDetachedPreviewDoesNotRender() = runBlocking {
        val engine = Engine()
        val session = SerialEditorSession { engine }
        var active = true
        val target = object : EditorRenderTarget { override val available get() = active }
        try {
            val expected = session.refresh()
            assertFalse(session.render(expected.copy(projectId = 77), target, 0))
            assertFalse(session.render(expected.copy(sequenceId = 77), target, 0))
            assertFalse(session.render(expected.copy(revision = 0), target, 0))
            active = false
            assertFalse(session.render(expected, target, 0))
            assertFalse(engine.calls.any { it.startsWith("render:") })
        } finally { session.close() }
        assertTrue(engine.closed.await(5, TimeUnit.SECONDS))
    }

    @Test fun closeWaitsForActiveRenderAndInvalidationDiscardsItsResult() = runBlocking {
        val engine = Engine()
        val session = SerialEditorSession { engine }
        val active = java.util.concurrent.atomic.AtomicBoolean(true)
        val target = object : EditorRenderTarget { override val available get() = active.get() }
        val expected = session.refresh()
        engine.previewEntered = CountDownLatch(1)
        engine.allowPreview = CountDownLatch(1)
        val render = async(Dispatchers.Default) { session.render(expected, target, 0) }
        assertTrue(engine.previewEntered!!.await(5, TimeUnit.SECONDS))
        active.set(false)
        session.close()
        assertEquals(1L, engine.closed.count)
        engine.allowPreview!!.countDown()
        assertFalse(render.await())
        assertTrue(engine.closed.await(5, TimeUnit.SECONDS))
        assertEquals(listOf("render:0", "close"), engine.calls.takeLast(2))
    }
}
