package com.nairoclip.app

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineDispatcher
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

/**
 * First native editor host boundary.
 *
 * It owns no Activity and does not change the formal application entry point.
 * All mutations are serialized, executed off the UI thread, and published only
 * after NativeEditorCommandAdapter has read back the authoritative engine state.
 */
class NativeEditorHostController(
    private val adapter: NativeEditorCommandAdapter,
    private val scope: CoroutineScope,
    private val ioDispatcher: CoroutineDispatcher = Dispatchers.IO
) {
    data class OperationResult(
        val ok: Boolean,
        val error: String? = null,
        val stateMayHaveChanged: Boolean = false
    )

    private val operationMutex = Mutex()
    // Weak keys let completed Job/result pairs disappear after all callers release the Job.
    private val operationResults = java.util.WeakHashMap<Job, CompletableDeferred<OperationResult>>()

    private fun launchTracked(
        block: suspend (CompletableDeferred<OperationResult>) -> Unit
    ): Job {
        val completion = CompletableDeferred<OperationResult>()
        val job = scope.launch(start = CoroutineStart.LAZY) {
            try {
                block(completion)
            } catch (cancelled: CancellationException) {
                completion.cancel(cancelled)
                throw cancelled
            } catch (error: Throwable) {
                completion.complete(
                    OperationResult(false, error.message ?: error.javaClass.simpleName)
                )
            }
        }
        synchronized(operationResults) { operationResults[job] = completion }
        job.invokeOnCompletion { cause ->
            if (!completion.isCompleted) {
                if (cause is CancellationException) completion.cancel(cause)
                else completion.complete(
                    OperationResult(false, cause?.message ?: "编辑操作未返回结果")
                )
            }
        }
        job.start()
        return job
    }

    /** Returns the result belonging to this exact Job, never the shared UI error field. */
    suspend fun awaitOperationResult(job: Job): OperationResult {
        val completion = synchronized(operationResults) { operationResults[job] }
            ?: run {
                job.join()
                return OperationResult(
                    ok = job.isCompleted && !job.isCancelled,
                    error = if (job.isCancelled) "编辑操作已取消" else null
                )
            }
        return completion.await()
    }
    private enum class TrackToggle { VISIBILITY, MUTE, LOCK }
    private val trackToggleIntents = NativeTrackToggleIntents()
    private val mutableState = MutableStateFlow(NativeEditorHostState())
    val state: StateFlow<NativeEditorHostState> = mutableState.asStateFlow()

    fun refresh(): Job = scope.launch {
        operationMutex.withLock {
            dispatch(NativeEditorHostEvent.RefreshStarted)
            val result = withContext(ioDispatcher) { executeNativeEditorOperationSafely { adapter.editorStateSnapshot() } }
            val snapshot = result.value
            if (result.ok && snapshot != null) {
                dispatch(NativeEditorHostEvent.SnapshotLoaded(snapshot))
            } else {
                dispatch(
                    NativeEditorHostEvent.SnapshotLoadFailed(
                        result.error ?: "读取原生工程状态失败"
                    )
                )
            }
        }
    }

    fun setPlayhead(timeUs: Long) {
        dispatch(NativeEditorHostEvent.SetPlayhead(timeUs))
    }

    fun selectClip(trackIndex: Int, clipId: Long) {
        dispatch(
            NativeEditorHostEvent.SelectClip(
                NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
            )
        )
    }

    fun clearSelection() {
        dispatch(NativeEditorHostEvent.ClearSelection)
    }

    fun splitClip(trackIndex: Int, clipId: Long, timelineTimeUs: Long): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.splitClipAndReadEditorState(target, timelineTimeUs) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )
    }

    fun moveClip(trackIndex: Int, clipId: Long, newStartUs: Long): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.moveClipAndReadEditorState(target, newStartUs) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )
    }

    fun moveClipToTrack(
        sourceTrackIndex: Int,
        targetTrackIndex: Int,
        clipId: Long,
        newStartUs: Long
    ): Job {
        val source = NativeEditorCommandAdapter.ClipTarget(sourceTrackIndex, clipId)
        return runEditorMutation(
            operation = {
                adapter.moveClipToTrackAndReadEditorState(source, targetTrackIndex, newStartUs)
            },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )
    }

    fun trimClipStart(trackIndex: Int, clipId: Long, newStartUs: Long): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.trimClipStartAndReadEditorState(target, newStartUs) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )
    }

    fun trimClipEnd(trackIndex: Int, clipId: Long, newEndUs: Long): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.trimClipEndAndReadEditorState(target, newEndUs) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )
    }

    fun setClipEnabled(trackIndex: Int, clipId: Long, enabled: Boolean): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.setClipEnabledAndReadEditorState(target, enabled) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )
    }

    fun removeClip(trackIndex: Int, clipId: Long): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.removeClipAndReadEditorState(target) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it.editorState) }
        )
    }


    fun freezeClip(trackIndex: Int, clipId: Long, atUs: Long, durationUs: Long = 2_000_000L): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.freezeFrameAndReadEditorState(target, atUs, durationUs) },
            onSuccess = { result ->
                NativeEditorHostEvent.MutationCommitted(
                    result.editorState,
                    result.newClipId?.let { target.copy(clipId = it) }
                )
            }
        )
    }

    fun setClipOpacity(target: NativeEditorCommandAdapter.ClipTarget, opacity: Double): Job =
        runEditorMutation(
            operation = { adapter.setClipOpacityAndReadEditorState(target, opacity) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )

    fun reverseClip(trackIndex: Int, clipId: Long): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.reverseClipAndReadEditorState(target) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it.editorState) }
        )
    }

    fun duplicateClip(trackIndex: Int, clipId: Long): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.duplicateClipAndReadEditorState(target) },
            onSuccess = { result ->
                NativeEditorHostEvent.MutationCommitted(
                    result.editorState,
                    result.newClipId?.let { target.copy(clipId = it) }
                )
            }
        )
    }

    fun rippleDeleteClip(trackIndex: Int, clipId: Long): Job {
        val target = NativeEditorCommandAdapter.ClipTarget(trackIndex, clipId)
        return runEditorMutation(
            operation = { adapter.rippleDeleteClipAndReadEditorState(target) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it.editorState) }
        )
    }

    fun setTrackVisibility(trackIndex: Int, visible: Boolean): Job =
        runTimelineMutation(operation = { adapter.setTrackVisibilityAndReadSnapshot(trackIndex, visible) })

    fun setTrackMuted(trackIndex: Int, muted: Boolean): Job =
        runTimelineMutation(operation = { adapter.setTrackMutedAndReadSnapshot(trackIndex, muted) })

    fun setTrackLocked(trackIndex: Int, locked: Boolean): Job =
        runTimelineMutation(operation = { adapter.setTrackLockedAndReadSnapshot(trackIndex, locked) })

    /**
     * Reserve the next toggle synchronously before launching its coroutine.
     * Rapid taps therefore build on the latest requested value, not a stale
     * Compose/AndroidView snapshot. The pending value is retired only after
     * the matching serialized engine mutation succeeds or fails.
     */
    fun toggleTrackVisibility(trackIndex: Int): Job =
        toggleTrackControl(trackIndex, TrackToggle.VISIBILITY) { value ->
            adapter.setTrackVisibilityAndReadSnapshot(trackIndex, value)
        }

    fun toggleTrackMuted(trackIndex: Int): Job =
        toggleTrackControl(trackIndex, TrackToggle.MUTE) { value ->
            adapter.setTrackMutedAndReadSnapshot(trackIndex, value)
        }

    fun toggleTrackLocked(trackIndex: Int): Job =
        toggleTrackControl(trackIndex, TrackToggle.LOCK) { value ->
            adapter.setTrackLockedAndReadSnapshot(trackIndex, value)
        }

    private fun toggleTrackControl(
        trackIndex: Int,
        control: TrackToggle,
        operation: (Boolean) -> NativeEditorCommandAdapter.Result<NativeTimelineSnapshot>
    ): Job {
        val key = trackIndex to control.name
        val reservation = synchronized(trackToggleIntents) {
            val track = mutableState.value.timeline?.tracks?.withIndex()?.firstOrNull { (index, item) ->
                (item.engineIndex.takeIf { it >= 0 } ?: index) == trackIndex
            }?.value
            if (track == null) {
                null
            } else {
                val confirmed = when (control) {
                    TrackToggle.VISIBILITY -> track.visible
                    TrackToggle.MUTE -> track.muted
                    TrackToggle.LOCK -> track.locked
                }
                trackToggleIntents.reserve(key, confirmed)
            }
        } ?: return launchTracked { completion ->
            val message = "找不到轨道，无法切换轨道控制"
            dispatch(NativeEditorHostEvent.MutationFailed(message))
            completion.complete(OperationResult(false, message))
        }

        return runTimelineMutation(
            operation = { operation(reservation.target) },
            pendingToggle = key to reservation
        )
    }

    fun addMarker(timeUs: Long, name: String = "标记", color: String = "#FFFFFF"): Job =
        runEditorMutation(
            operation = { adapter.addMarkerAndReadEditorState(timeUs, name, color) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )

    fun removeMarker(markerId: Long): Job =
        runEditorMutation(
            operation = { adapter.removeMarkerAndReadEditorState(markerId) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )

    fun undo(): Job =
        runEditorMutation(
            operation = { adapter.undoAndReadEditorState() },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )

    fun redo(): Job =
        runEditorMutation(
            operation = { adapter.redoAndReadEditorState() },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )

    fun setTransform(
        target: NativeEditorCommandAdapter.ClipTarget,
        transform: NativeTransform,
        enabled: Boolean = true,
        anchor: Int = NativeTransformRange.ANCHOR_CENTER
    ): Job = runUnitMutation {
        adapter.setTransform(target, transform, enabled, anchor)
    }

    fun setClipSpeed(
        target: NativeEditorCommandAdapter.ClipTarget,
        numerator: Long,
        denominator: Long
    ): Job = runEditorMutation(
        operation = { adapter.setClipSpeedAndReadEditorState(target, numerator, denominator) },
        onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
    )

    fun applySpeedCurvePreset(
        target: NativeEditorCommandAdapter.ClipTarget,
        preset: Int
    ): Job = runEditorMutation(
        operation = { adapter.applySpeedCurvePresetAndReadEditorState(target, preset) },
        onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
    )

    fun setSpeedCurve(
        target: NativeEditorCommandAdapter.ClipTarget,
        points: List<NativeEditorCommandAdapter.SpeedCurvePoint>
    ): Job = runEditorMutation(
        operation = { adapter.setSpeedCurveAndReadEditorState(target, points) },
        onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
    )

    fun setClipAudio(
        target: NativeEditorCommandAdapter.ClipTarget,
        audio: NativeEditorCommandAdapter.ClipAudioState
    ): Job = runEditorMutation(
        operation = { adapter.setClipAudioAndReadEditorState(target, audio) },
        onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
    )

    fun setClipDenoise(
        target: NativeEditorCommandAdapter.ClipTarget,
        strength: Int
    ): Job = runEditorMutation(
        operation = { adapter.setClipDenoiseAndReadEditorState(target, strength) },
        onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
    )

    fun setClipFilter(
        target: NativeEditorCommandAdapter.ClipTarget,
        style: Int,
        intensity: Double
    ): Job = runRefreshMutation {
        adapter.setClipFilterAndRead(target, style, intensity)
    }

    fun setClipLut(
        target: NativeEditorCommandAdapter.ClipTarget,
        path: String,
        strength: Double
    ): Job = runRefreshMutation {
        adapter.setClipLutAndRead(target, path, strength)
    }

    fun setClipColorGrade(
        target: NativeEditorCommandAdapter.ClipTarget,
        grade: NativeEditorCommandAdapter.ClipColorGradeState
    ): Job = runEditorMutation(
        operation = { adapter.setClipColorGradeAndReadEditorState(target, grade) },
        onSuccess = { NativeEditorHostEvent.MutationCommitted(it.editorState) }
    )

    fun setClipMask(
        target: NativeEditorCommandAdapter.ClipTarget,
        mask: NativeEditorCommandAdapter.ClipMaskState
    ): Job = runRefreshMutation {
        adapter.setClipMaskAndRead(target, mask)
    }

    fun setClipChromaKey(
        target: NativeEditorCommandAdapter.ClipTarget,
        state: NativeEditorCommandAdapter.ClipChromaKeyState,
        quality: Int
    ): Job = runRefreshMutation {
        adapter.setClipChromaKeyAndRead(target, state, quality)
    }

    fun addEffect(
        target: NativeEditorCommandAdapter.ClipTarget,
        type: Int,
        value: Double
    ): Job = runRefreshMutation {
        adapter.addEffect(target, type, value)
    }

    fun updateEffect(
        target: NativeEditorCommandAdapter.ClipTarget,
        effect: NativeClipEffect,
        value: Double
    ): Job = runUnitMutation {
        adapter.updateEffect(target, effect, value)
    }

    fun setEffectEnabled(
        target: NativeEditorCommandAdapter.ClipTarget,
        effectId: Long,
        enabled: Boolean
    ): Job = runUnitMutation {
        adapter.setEffectEnabled(target, effectId, enabled)
    }

    fun moveEffect(
        target: NativeEditorCommandAdapter.ClipTarget,
        effectId: Long,
        direction: Int
    ): Job = runUnitMutation {
        adapter.moveEffect(target, effectId, direction)
    }

    fun removeEffect(
        target: NativeEditorCommandAdapter.ClipTarget,
        effectId: Long
    ): Job = runUnitMutation {
        adapter.removeEffect(target, effectId)
    }

    fun addTransition(
        trackIndex: Int,
        fromClipId: Long,
        toClipId: Long,
        type: Int,
        durationUs: Long
    ): Job = runRefreshMutation {
        adapter.addTransition(trackIndex, fromClipId, toClipId, type, durationUs)
    }

    fun removeTransition(trackIndex: Int, transitionId: Long): Job = runUnitMutation {
        adapter.removeTransition(trackIndex, transitionId)
    }

    fun addTextClip(text: String, startUs: Long, durationUs: Long): Job =
        runEditorMutation(
            operation = { adapter.addTextClipAndReadEditorState(text, startUs, durationUs) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it.editorState) }
        )

    fun setTextStyle(
        target: NativeEditorCommandAdapter.ClipTarget,
        update: NativeEditorCommandAdapter.TextStyleUpdate
    ): Job = runEditorMutation(
        operation = { adapter.setTextStyleAndReadEditorState(target, update) },
        onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
    )

    fun addSubtitle(text: String, startUs: Long, durationUs: Long): Job =
        runEditorMutation(
            operation = { adapter.addSubtitleAndReadEditorState(text, startUs, durationUs) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )

    fun removeSubtitle(subtitleId: Long): Job =
        runEditorMutation(
            operation = { adapter.removeSubtitleAndReadEditorState(subtitleId) },
            onSuccess = { NativeEditorHostEvent.MutationCommitted(it) }
        )

    fun insertTransformKeyframe(
        target: NativeEditorCommandAdapter.ClipTarget,
        parameter: NativeParameter,
        transform: NativeTransform,
        clipLocalTimeUs: Long
    ): Job = runUnitMutation {
        adapter.insertTransformKeyframe(target, parameter, transform, clipLocalTimeUs)
    }

    fun removeKeyframe(
        target: NativeEditorCommandAdapter.ClipTarget,
        parameter: NativeParameter,
        clipLocalTimeUs: Long
    ): Job = runUnitMutation {
        adapter.removeKeyframe(target, parameter, clipLocalTimeUs)
    }

    fun setKeyframeEasing(
        target: NativeEditorCommandAdapter.ClipTarget,
        parameter: NativeParameter,
        clipLocalTimeUs: Long,
        easing: Int,
        c1x: Double,
        c1y: Double,
        c2x: Double,
        c2y: Double
    ): Job = runUnitMutation {
        adapter.setKeyframeEasing(target, parameter, clipLocalTimeUs, easing, c1x, c1y, c2x, c2y)
    }

    fun clearError() {
        dispatch(NativeEditorHostEvent.ClearError)
    }

    private fun runTimelineMutation(
        operation: () -> NativeEditorCommandAdapter.Result<NativeTimelineSnapshot>,
        pendingToggle: Pair<Pair<Int, String>, NativeTrackToggleIntents.Reservation>? = null
    ): Job = launchTracked { completion ->
        try {
            operationMutex.withLock {
                dispatch(NativeEditorHostEvent.RefreshStarted)
                val result = withContext(ioDispatcher) { executeNativeEditorOperationSafely(operation) }
                val snapshot = result.value
                if (result.ok && snapshot != null) {
                    mutableState.value = mutableState.value.copy(
                        timeline = snapshot,
                        isRefreshing = false,
                        errorMessage = null
                    ).normalized()
                    completion.complete(OperationResult(true))
                } else {
                    val message = result.error ?: "轨道命令执行失败"
                    dispatch(NativeEditorHostEvent.MutationFailed(message))
                    completion.complete(OperationResult(false, message, result.stateMayHaveChanged))
                }
            }
        } finally {
            // Also release reservations when a queued coroutine is cancelled
            // before it acquires the operation mutex.
            pendingToggle?.let { (key, reservation) ->
                trackToggleIntents.finish(key, reservation)
            }
        }
    }

    private fun <T : Any> runEditorMutation(
        operation: () -> NativeEditorCommandAdapter.Result<T>,
        onSuccess: (T) -> NativeEditorHostEvent
    ): Job = launchTracked { completion ->
        operationMutex.withLock {
            dispatch(NativeEditorHostEvent.RefreshStarted)
            val result = withContext(ioDispatcher) { executeNativeEditorOperationSafely(operation) }
            val value = result.value
            if (result.ok && value != null) {
                dispatch(onSuccess(value))
                completion.complete(OperationResult(true))
            } else if (result.stateMayHaveChanged) {
                val refreshed = withContext(ioDispatcher) {
                    executeNativeEditorOperationSafely { adapter.editorStateSnapshot() }
                }
                val snapshot = refreshed.value
                val message = if (refreshed.ok && snapshot != null) {
                    dispatch(NativeEditorHostEvent.SnapshotLoaded(snapshot))
                    result.error ?: "原生编辑命令状态已刷新，请检查结果"
                } else {
                    (result.error ?: "原生编辑命令状态不确定") +
                        "；重新读取工程状态失败：" +
                        (refreshed.error ?: "未知错误")
                }
                if (refreshed.ok && snapshot != null) {
                    dispatch(NativeEditorHostEvent.MutationFailed(message))
                } else {
                    dispatch(NativeEditorHostEvent.SnapshotLoadFailed(message))
                }
                completion.complete(OperationResult(false, message, true))
            } else {
                val message = result.error ?: "原生编辑命令执行失败"
                dispatch(NativeEditorHostEvent.MutationFailed(message))
                completion.complete(OperationResult(false, message))
            }
        }
    }

    private fun <T : Any> runRefreshMutation(
        operation: () -> NativeEditorCommandAdapter.Result<T>
    ): Job = launchTracked { completion ->
        operationMutex.withLock {
            dispatch(NativeEditorHostEvent.RefreshStarted)
            val changed = withContext(ioDispatcher) { executeNativeEditorOperationSafely(operation) }
            if (!changed.ok || changed.value == null) {
                val message = changed.error ?: "原生编辑命令执行失败"
                dispatch(NativeEditorHostEvent.MutationFailed(message))
                completion.complete(OperationResult(false, message, changed.stateMayHaveChanged))
            } else {
                val refreshed = withContext(ioDispatcher) { executeNativeEditorOperationSafely { adapter.editorStateSnapshot() } }
                val snapshot = refreshed.value
                if (refreshed.ok && snapshot != null) {
                    dispatch(NativeEditorHostEvent.MutationCommitted(snapshot))
                    completion.complete(OperationResult(true))
                } else {
                    val message = refreshed.error ?: "编辑已提交，但刷新工程状态失败"
                    dispatch(NativeEditorHostEvent.SnapshotLoadFailed(message))
                    completion.complete(OperationResult(false, message, true))
                }
            }
        }
    }

    private fun runUnitMutation(
        operation: () -> NativeEditorCommandAdapter.Result<Unit>
    ): Job = launchTracked { completion ->
        operationMutex.withLock {
            dispatch(NativeEditorHostEvent.RefreshStarted)
            val changed = withContext(ioDispatcher) { executeNativeEditorOperationSafely(operation) }
            if (!changed.ok) {
                val message = changed.error ?: "原生编辑命令执行失败"
                dispatch(NativeEditorHostEvent.MutationFailed(message))
                completion.complete(OperationResult(false, message, changed.stateMayHaveChanged))
            } else {
                val refreshed = withContext(ioDispatcher) { executeNativeEditorOperationSafely { adapter.editorStateSnapshot() } }
                val snapshot = refreshed.value
                if (refreshed.ok && snapshot != null) {
                    dispatch(NativeEditorHostEvent.MutationCommitted(snapshot))
                    completion.complete(OperationResult(true))
                } else {
                    val message = refreshed.error ?: "编辑已提交，但刷新工程状态失败"
                    dispatch(NativeEditorHostEvent.SnapshotLoadFailed(message))
                    completion.complete(OperationResult(false, message, true))
                }
            }
        }
    }

    private fun dispatch(event: NativeEditorHostEvent) {
        mutableState.value = NativeEditorHostReducer.reduce(mutableState.value, event)
    }
}
