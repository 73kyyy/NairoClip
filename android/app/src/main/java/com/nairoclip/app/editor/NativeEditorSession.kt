package com.nairoclip.app.editor

import android.content.Context
import android.view.Surface
import java.util.concurrent.atomic.AtomicBoolean

class SurfaceRenderTarget(val surface: Surface) : EditorRenderTarget {
    private val active = AtomicBoolean(true)
    override val available: Boolean get() = active.get() && surface.isValid
    fun invalidate() { active.set(false) }
}

/** All methods, including construction and destruction, run on the session worker. */
internal class NativeEditorEngine(cacheBudgetBytes: Int) : EditorTransport {
    private var handle: Long

    init {
        try {
            System.loadLibrary("nc_jni")
        } catch (error: LinkageError) {
            throw IllegalStateException("Native editor library is unavailable", error)
        }
        handle = nativeCreate(cacheBudgetBytes)
        check(handle != 0L) { "Could not create native editor" }
    }

    override fun state(): String = nativeState(handle)
    override fun sourceTimes(track: Int, clip: Long, local: LongArray): LongArray = local.copyOf().also {
        val code = nativeSourceTimes(handle, track, clip, it)
        check(code == 0) { "Media timing failed (nc=$code)" }
    }
    override fun applyCommand(request: String): String = nativeApplyCommand(handle, request)
    override fun open(document: String) {
        val error = nativeOpen(handle, document)
        check(error.isEmpty()) { error }
    }
    override fun save(): String = checkNotNull(nativeSave(handle)) { "Could not save project" }
    override fun history(redo: Boolean) {
        val code = nativeHistory(handle, redo)
        check(code == 0) { "History operation failed (nc=$code)" }
    }
    override fun render(target: EditorRenderTarget, timeUs: Long) {
        require(target is SurfaceRenderTarget)
        val code = nativeRender(handle, target.surface, timeUs)
        check(code == 0) { "Preview rendering failed (nc=$code)" }
    }
    override fun close() {
        if (handle != 0L) {
            nativeDestroy(handle)
            handle = 0
        }
    }

    private external fun nativeCreate(cacheBudgetBytes: Int): Long
    private external fun nativeDestroy(handle: Long)
    private external fun nativeState(handle: Long): String
    private external fun nativeSourceTimes(handle: Long, track: Int, clip: Long, times: LongArray): Int
    private external fun nativeApplyCommand(handle: Long, request: String): String
    private external fun nativeOpen(handle: Long, document: String): String
    private external fun nativeSave(handle: Long): String?
    private external fun nativeHistory(handle: Long, redo: Boolean): Int
    private external fun nativeRender(handle: Long, surface: Surface, timeUs: Long): Int
}

fun nativeEditorSession(context: Context): EditorSession {
    val manager = context.applicationContext.getSystemService(Context.ACTIVITY_SERVICE) as android.app.ActivityManager
    val budget = (manager.memoryClass.toLong() * 1024 * 1024 / 4)
        .coerceIn(24L * 1024 * 1024, 96L * 1024 * 1024).toInt()
    return SerialEditorSession { NativeEditorEngine(budget) }
}
