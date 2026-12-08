package com.nairoclip.app.editor

import java.io.Closeable
import java.util.UUID
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean
import kotlinx.coroutines.asCoroutineDispatcher
import kotlinx.coroutines.withContext

/** An owned transport must never also be handed to WebView or the global Surface bridge. */
interface EditorTransport : Closeable {
    fun state(): String
    fun applyCommand(request: String): String
    fun open(document: String): Unit = error("Project loading is unavailable")
    fun save(): String = error("Project saving is unavailable")
    fun history(redo: Boolean): Unit = error("History is unavailable")
    fun render(target: EditorRenderTarget, timeUs: Long): Unit = error("Preview is unavailable")
}

interface EditorRenderTarget { val available: Boolean }

data class EditOutcome(val snapshot: EditorSnapshot, val failure: EditorFailure? = null)

interface EditorSession : Closeable {
    suspend fun refresh(): EditorSnapshot
    suspend fun edit(expected: EditorSnapshot, selection: ClipSelection, edit: ClipEdit): EditOutcome
    suspend fun open(document: String): EditorSnapshot = error("Project loading is unavailable")
    suspend fun save(): String = error("Project saving is unavailable")
    suspend fun history(expected: EditorSnapshot, redo: Boolean): EditorSnapshot = error("History is unavailable")
    suspend fun render(expected: EditorSnapshot, target: EditorRenderTarget, timeUs: Long): Boolean = false
}

/** Creation, preflight, mutation, readback and destruction share one worker. */
class SerialEditorSession(private val factory: () -> EditorTransport) : EditorSession {
    private val executor = Executors.newSingleThreadExecutor { task ->
        Thread(task, "nc-native-editor").apply { isDaemon = true }
    }
    private val dispatcher = executor.asCoroutineDispatcher()
    private val closed = AtomicBoolean(false)
    private var transport: EditorTransport? = null

    private suspend fun <T> access(block: (EditorTransport) -> T): T {
        check(!closed.get()) { "Editor session is closed" }
        return withContext(dispatcher) {
            check(!closed.get()) { "Editor session is closed" }
            val engine = transport ?: factory().also { transport = it }
            block(engine)
        }
    }

    override suspend fun refresh(): EditorSnapshot = access { EditorSnapshot.parse(it.state()) }

    override suspend fun open(document: String): EditorSnapshot = access {
        require(document.isNotBlank())
        it.open(document)
        EditorSnapshot.parse(it.state())
    }

    override suspend fun save(): String = access { it.save() }

    override suspend fun history(expected: EditorSnapshot, redo: Boolean): EditorSnapshot = access {
        val current = EditorSnapshot.parse(it.state())
        check(current.projectId == expected.projectId && current.sequenceId == expected.sequenceId &&
            current.revision == expected.revision) { "Project changed; refresh before changing history" }
        check(if (redo) current.canRedo else current.canUndo) { "History is empty" }
        it.history(redo)
        EditorSnapshot.parse(it.state())
    }

    override suspend fun render(expected: EditorSnapshot, target: EditorRenderTarget, timeUs: Long): Boolean = access {
        require(timeUs >= 0)
        if (!target.available) return@access false
        val current = EditorSnapshot.parse(it.state())
        if (current.projectId != expected.projectId || current.sequenceId != expected.sequenceId ||
            current.revision != expected.revision) return@access false
        it.render(target, timeUs)
        target.available
    }

    override suspend fun edit(
        expected: EditorSnapshot,
        selection: ClipSelection,
        edit: ClipEdit
    ): EditOutcome = access { engine ->
        val current = EditorSnapshot.parse(engine.state())
        if (current.projectId != expected.projectId || current.sequenceId != expected.sequenceId) {
            return@access EditOutcome(current, EditorFailure("SCOPE_CHANGED", "Project or sequence changed"))
        }
        // The native contract treats revision zero as opt-out. Preflight also checks zero.
        if (current.revision != expected.revision) {
            return@access EditOutcome(current, EditorFailure("NC-PROJECT-REVISION_CONFLICT", "Project changed; refresh the edit"))
        }
        val id = UUID.randomUUID().toString()
        val request = edit.request(current, selection, id)
        val reply = CommandReply.parse(engine.applyCommand(request), id)
        val updated = EditorSnapshot.parse(engine.state())
        check(updated.projectId == current.projectId && updated.sequenceId == current.sequenceId) {
            "Project changed during command"
        }
        if (reply.accepted) {
            check(reply.revision > current.revision && updated.revision == reply.revision) {
                "Command revision does not match readback"
            }
        }
        EditOutcome(updated, reply.failure)
    }

    override fun close() {
        if (!closed.compareAndSet(false, true)) return
        // Already running work completes. Queued work checks closed before touching the handle.
        executor.execute {
            try {
                transport?.close()
            } finally {
                transport = null
                dispatcher.close()
            }
        }
    }
}
