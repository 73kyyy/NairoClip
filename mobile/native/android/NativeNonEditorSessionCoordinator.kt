package com.nairoclip.app

import android.content.Context
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock

/**
 * Serializes the boundary between the non-editor Compose host and the existing
 * WebView fallback/editor host.
 *
 * The coordinator never constructs or owns a NativeEngineBridge. The caller must
 * pass the same single bridge already used by MainActivity's WebView JavaScript
 * interface. Before prepare() mutates the engine, pauseFallback must stop page
 * work and suspend WebView timers. On a failed preparation, resumeFallback is
 * invoked so the fallback remains usable.
 *
 * A successful preparation intentionally leaves the fallback paused: the caller
 * must navigate the WebView to the existing editor page and then make it visible.
 * If editor navigation fails, the caller should call resumeFallback explicitly.
 */
class NativeNonEditorSessionCoordinator(
    context: Context,
    engine: NativeEngineBridge
) {
    private val adapter = NativeEditorSessionAdapter(context.applicationContext, engine)
    private val handoffMutex = Mutex()

    suspend fun prepareForEditor(
        request: NativeEditorLaunchRequest,
        pauseFallback: suspend () -> Boolean,
        resumeFallback: suspend () -> Unit
    ): NativeEditorSessionResult = handoffMutex.withLock {
        val paused = runCatching { pauseFallback() }.getOrDefault(false)
        if (!paused) {
            return@withLock NativeEditorSessionResult(
                success = false,
                mode = request.mode,
                message = "无法暂停 WebView fallback；为避免两个宿主同时操作引擎，已取消本次切换"
            )
        }

        var handoffReady = false
        try {
            val result = adapter.prepare(request)
            handoffReady = result.success
            result
        } finally {
            if (!handoffReady) {
                // A failed preparation must not strand the production fallback.
                runCatching { resumeFallback() }
            }
        }
    }

    suspend fun saveCurrentDraft(fileName: String): NativeDraft? =
        handoffMutex.withLock { adapter.saveCurrentDraft(fileName) }
}
