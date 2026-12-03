package com.nairoclip.app

import android.content.Context
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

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
        var pauseAttempted = false
        var handoffReady = false
        var fallbackCanResume = true
        try {
            pauseAttempted = true
            val paused = try {
                pauseFallback()
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                android.util.Log.w("NcSessionCoordinator", "Unable to pause WebView fallback", error)
                false
            }

            if (!paused) {
                return@withLock NativeEditorSessionResult(
                    success = false,
                    mode = request.mode,
                    message = "无法暂停 WebView fallback；为避免两个宿主同时操作引擎，已取消本次切换"
                )
            }

            val result = adapter.prepare(request)
            handoffReady = result.success
            fallbackCanResume = result.fallbackSafe
            result
        } finally {
            if (pauseAttempted && !handoffReady && fallbackCanResume) {
                withContext(NonCancellable) {
                    try {
                        resumeFallback()
                    } catch (error: Exception) {
                        android.util.Log.e(
                            "NcSessionCoordinator",
                            "Unable to resume WebView fallback after failed handoff",
                            error
                        )
                    }
                }
            } else if (pauseAttempted && !handoffReady) {
                android.util.Log.e(
                    "NcSessionCoordinator",
                    "Previous engine state was not restored; keeping WebView fallback paused"
                )
            }
        }
    }

    suspend fun listMissingAssets(fileName: String): List<NativeOfflineAsset> =
        handoffMutex.withLock { adapter.listMissingAssets(fileName) }

    suspend fun relinkAsset(
        fileName: String,
        assetId: Long,
        uri: android.net.Uri
    ): NativeMediaRelinkResult = handoffMutex.withLock {
        adapter.relinkAsset(fileName, assetId, uri)
    }

    suspend fun saveCurrentDraft(fileName: String): NativeDraft? =
        handoffMutex.withLock { adapter.saveCurrentDraft(fileName) }
}
