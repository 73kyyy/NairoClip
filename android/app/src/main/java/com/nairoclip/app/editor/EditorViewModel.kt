package com.nairoclip.app.editor

import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.CancellationException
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
    val busy: Boolean = false,
    val requiresRefresh: Boolean = true,
    val failure: EditorFailure? = null
)

class EditorViewModel(private val session: EditorSession) : ViewModel() {
    private val mutableState = MutableStateFlow(EditorUiState())
    val state = mutableState.asStateFlow()

    init { refresh() }

    fun refresh() = runOperation {
        publish(session.refresh())
    }

    fun edit(edit: ClipEdit) {
        val current = state.value
        if (current.busy || current.requiresRefresh) return
        val snapshot = current.snapshot ?: return
        val selection = current.selection ?: return
        runOperation {
            val outcome = session.edit(snapshot, selection, edit)
            publish(outcome.snapshot)
            mutableState.update { it.copy(failure = outcome.failure) }
        }
    }

    fun select(selection: ClipSelection?) {
        val snapshot = state.value.snapshot ?: return
        require(selection == null || snapshot.contains(selection)) { "Selection is not in this project" }
        mutableState.update { it.copy(selection = selection) }
    }

    fun navigate(transform: (EditorNavigation) -> EditorNavigation) {
        mutableState.update { it.copy(navigation = transform(it.navigation)) }
    }

    fun back(): Boolean {
        val previous = state.value.navigation
        val next = previous.back()
        if (next == previous) return false
        mutableState.update { it.copy(navigation = next) }
        return true
    }

    /** Timeline viewport state only; actual preview seeking is wired with the Surface in G2/G4. */
    fun setTimelineViewport(playheadUs: Long, scrollPx: Int) {
        require(playheadUs >= 0 && scrollPx >= 0)
        val duration = state.value.snapshot?.durationUs ?: 0
        mutableState.update { it.copy(playheadUs = playheadUs.coerceAtMost(duration), timelineScrollPx = scrollPx) }
    }

    private fun publish(snapshot: EditorSnapshot) {
        mutableState.update { previous ->
            val sameScope = previous.snapshot?.let {
                it.projectId == snapshot.projectId && it.sequenceId == snapshot.sequenceId
            } == true
            previous.copy(
                snapshot = snapshot,
                selection = previous.selection?.takeIf { sameScope && snapshot.contains(it) },
                navigation = if (sameScope) previous.navigation else EditorNavigation(),
                playheadUs = if (sameScope) previous.playheadUs.coerceAtMost(snapshot.durationUs) else 0,
                timelineScrollPx = if (sameScope) previous.timelineScrollPx else 0,
                requiresRefresh = false
            )
        }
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

    override fun onCleared() { session.close() }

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
