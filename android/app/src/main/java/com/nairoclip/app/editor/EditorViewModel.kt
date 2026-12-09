package com.nairoclip.app.editor

import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

data class EditorUiState(
    val snapshot: EditorSnapshot? = null,
    val selection: ClipSelection? = null,
    val navigation: EditorNavigation = EditorNavigation(),
    val playheadUs: Long = 0,
    val timelineScrollPx: Int = 0,
    val pixelsPerSecond: Float = 16.55f,
    val previewTimeUs: Long? = null,
    val previewFailure: String? = null,
    val previewExpanded: Boolean = false,
    val dirty: Boolean = false,
    val busy: Boolean = false,
    val requiresRefresh: Boolean = true,
    val failure: EditorFailure? = null,
    val transitionTarget: TransitionTarget? = null
)

class EditorViewModel(private val session: EditorSession) : ViewModel() {
    private val mutableState = MutableStateFlow(EditorUiState())
    val state = mutableState.asStateFlow()

    private data class PreviewRequest(val snapshot: EditorSnapshot, val target: EditorRenderTarget, val timeUs: Long)
    private val previewRequests = Channel<PreviewRequest>(Channel.CONFLATED)
    private var previewTarget: EditorRenderTarget? = null
    private var savedRevision: Long? = null

    init {
        viewModelScope.launch {
            for (request in previewRequests) {
                try {
                    val rendered = session.render(request.snapshot, request.target, request.timeUs)
                    if (rendered && request.target === previewTarget && request.target.available &&
                        state.value.snapshot == request.snapshot && state.value.playheadUs == request.timeUs) {
                        mutableState.update { it.copy(previewTimeUs = request.timeUs, previewFailure = null) }
                    }
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (error: Exception) {
                    if (request.target === previewTarget && request.target.available &&
                        state.value.snapshot == request.snapshot && state.value.playheadUs == request.timeUs) {
                        mutableState.update { it.copy(previewTimeUs = null, previewFailure = error.message ?: "Preview failed") }
                    }
                }
            }
        }
        refresh()
    }

    fun refresh() = runOperation {
        publish(session.refresh())
    }

    internal suspend fun sourceTimes(snapshot: EditorSnapshot, track: Int, clip: Long, local: LongArray) =
        session.sourceTimes(snapshot, track, clip, local)

    fun open(readDocument: suspend () -> String) = runOperation {
        publish(session.open(readDocument()), opened = true)
    }

    fun save(writeDocument: suspend (String) -> Unit) = runOperation {
        writeDocument(session.save())
        savedRevision = state.value.snapshot?.revision
        mutableState.update { it.copy(dirty = false) }
    }

    fun reportFailure(message: String) {
        mutableState.update { it.copy(failure = EditorFailure("DOCUMENT_ACCESS_FAILED", message)) }
    }

    fun history(redo: Boolean) {
        val current = state.value
        val snapshot = current.snapshot ?: return
        if (current.requiresRefresh || (if (redo) !snapshot.canRedo else !snapshot.canUndo)) return
        runOperation { publish(session.history(snapshot, redo)) }
    }

    fun attachPreview(target: EditorRenderTarget?) {
        previewTarget = target
        mutableState.update { it.copy(previewTimeUs = null, previewFailure = null) }
        requestPreview()
    }

    fun seek(timeUs: Long) {
        val duration = state.value.snapshot?.durationUs ?: return
        mutableState.update { it.copy(playheadUs = timeUs.coerceIn(0, duration), previewTimeUs = null) }
        requestPreview()
    }

    fun zoom(scale: Float) {
        if (!scale.isFinite() || scale <= 0) return
        mutableState.update { it.copy(pixelsPerSecond = (it.pixelsPerSecond * scale).coerceIn(12f, MaxTimelineDpPerSecond)) }
    }

    fun expandPreview() { mutableState.update { it.copy(previewExpanded = !it.previewExpanded) } }

    private fun requestPreview() {
        val current = state.value
        val snapshot = current.snapshot ?: return
        val target = previewTarget ?: return
        if (!target.available || current.requiresRefresh) return
        previewRequests.trySend(PreviewRequest(snapshot, target, current.playheadUs))
    }

    fun edit(edit: ClipEdit) = editSelection(edit, state.value.selection)

    private fun editSelection(edit: ClipEdit, selection: ClipSelection?) {
        val current = state.value
        if (current.busy || current.requiresRefresh) return
        val snapshot = current.snapshot ?: return
        if (selection == null) return
        runOperation {
            val outcome = session.edit(snapshot, selection, edit)
            publish(outcome.snapshot)
            mutableState.update { it.copy(failure = outcome.failure) }
        }
    }

    fun openTransition(target: TransitionTarget) {
        val current = state.value
        if (current.busy || current.requiresRefresh || current.previewExpanded) return
        val track = current.snapshot?.tracks?.find { it.id == target.trackId } ?: return
        if (track.transitionLimit(target) <= 0) return
        mutableState.update {
            val category = if (it.navigation.category == "trans") it.navigation else it.navigation.toggleCategory("trans")
            it.copy(transitionTarget = target, navigation = category.openEffectList("transpreset"))
        }
    }

    fun setTransition(expected: EditorSnapshot, target: TransitionTarget, type: Int, durationUs: Long) {
        val current = state.value
        if (current.snapshot != expected || current.transitionTarget != target ||
            current.navigation.effectList != "transpreset") return
        editSelection(ClipEdit.SetTransition(target.toClipId, type, durationUs), ClipSelection(target.trackId, target.fromClipId))
    }

    fun select(selection: ClipSelection?) {
        val snapshot = state.value.snapshot ?: return
        require(selection == null || snapshot.contains(selection)) { "Selection is not in this project" }
        mutableState.update {
            val navigation = it.navigation
            it.copy(selection = selection, navigation = if (it.selection != selection && navigation.effectList == "filterall") {
                navigation.copy(effectList = null, panel = null)
            } else navigation)
        }
    }

    fun navigate(transform: (EditorNavigation) -> EditorNavigation) {
        mutableState.update {
            val navigation = transform(it.navigation)
            it.copy(navigation = navigation, transitionTarget = it.transitionTarget.takeIf { navigation.category == "trans" })
        }
    }

    fun back(): Boolean {
        val previous = state.value.navigation
        val next = previous.back()
        if (next == previous) return false
        mutableState.update { it.copy(navigation = next, transitionTarget = it.transitionTarget.takeIf { next.category == "trans" }) }
        return true
    }

    /** Scroll bookkeeping does not itself seek the engine. */
    fun setTimelineViewport(playheadUs: Long, scrollPx: Int) {
        require(playheadUs >= 0 && scrollPx >= 0)
        val duration = state.value.snapshot?.durationUs ?: 0
        mutableState.update { it.copy(playheadUs = playheadUs.coerceAtMost(duration), timelineScrollPx = scrollPx) }
    }

    private fun publish(snapshot: EditorSnapshot, opened: Boolean = false) {
        mutableState.update { previous ->
            val sameScope = !opened && previous.snapshot?.let {
                it.projectId == snapshot.projectId && it.sequenceId == snapshot.sequenceId
            } == true
            if (!sameScope) savedRevision = snapshot.revision
            val selection = previous.selection?.takeIf { sameScope && snapshot.contains(it) }
            val transitionTarget = previous.transitionTarget?.takeIf { target ->
                sameScope && snapshot.tracks.any { it.id == target.trackId && it.transitionLimit(target) > 0L }
            }
            previous.copy(
                snapshot = snapshot,
                selection = selection,
                transitionTarget = transitionTarget,
                navigation = when {
                    !sameScope -> EditorNavigation()
                    transitionTarget == null && previous.navigation.effectList == "transpreset" ->
                        previous.navigation.copy(effectList = null, panel = null)
                    selection == null && previous.navigation.effectList == "filterall" ->
                        previous.navigation.copy(effectList = null, panel = null)
                    else -> previous.navigation
                },
                playheadUs = if (sameScope) previous.playheadUs.coerceAtMost(snapshot.durationUs) else 0,
                timelineScrollPx = if (sameScope) previous.timelineScrollPx else 0,
                previewTimeUs = null,
                dirty = snapshot.revision != savedRevision,
                requiresRefresh = false
            )
        }
        requestPreview()
    }

    private fun runOperation(block: suspend () -> Unit) {
        if (state.value.busy) return
        mutableState.update { it.copy(busy = true, failure = null) }
        viewModelScope.launch {
            try {
                block()
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                // The mutation may have committed before readback failed. Never replay it automatically.
                mutableState.update { it.copy(requiresRefresh = true,
                    failure = EditorFailure("ENGINE_ACCESS_FAILED", error.message ?: "Engine access failed")) }
            } finally {
                mutableState.update { it.copy(busy = false) }
            }
        }
    }

    override fun onCleared() {
        previewTarget = null
        previewRequests.close()
        session.close()
    }

    class Factory(private val sessionFactory: () -> EditorSession) : ViewModelProvider.Factory {
        override fun <T : ViewModel> create(modelClass: Class<T>): T {
            require(modelClass == EditorViewModel::class.java)
            @Suppress("UNCHECKED_CAST")
            return EditorViewModel(sessionFactory()) as T
        }
    }
}

private fun EditorSnapshot.contains(selection: ClipSelection): Boolean =
    tracks.any { it.id == selection.trackId && it.clips.any { clip -> clip.id == selection.clipId } }
