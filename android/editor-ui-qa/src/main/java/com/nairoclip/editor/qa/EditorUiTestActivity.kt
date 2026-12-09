package com.nairoclip.editor.qa

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.runtime.*
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.Density
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.nairoclip.app.editor.*

class EditorUiTestActivity : ComponentActivity() {
    val session = UiTestSession()
    var fontScale by mutableFloatStateOf(1f)
    var openCount = 0
    lateinit var model: EditorViewModel
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        WindowCompat.getInsetsController(window, window.decorView).hide(WindowInsetsCompat.Type.systemBars())
        model = ViewModelProvider(this, EditorViewModel.Factory { session })[EditorViewModel::class.java]
        setContent {
            val state by model.state.collectAsStateWithLifecycle()
            val density = LocalDensity.current.density
            CompositionLocalProvider(LocalDensity provides Density(density, fontScale)) {
                EditorWorkspace(model, state, onOpen = { openCount++ }, onSave = { model.save {} }, onExit = { finish() })
            }
        }
    }
}

/** A test double for UI routing only; cannot validate C++, decoding, audio or export. */
class UiTestSession : EditorSession {
    val edits = mutableListOf<ClipEdit>()
    private var snapshot = EditorSnapshot(
        projectId = 1, sequenceId = 2, revision = 0, name = "原生剪辑交互测试", width = 1080, height = 1920,
        durationUs = 20_000_000, canUndo = false, canRedo = false,
        tracks = listOf(
            EditorTrack(10, 0, "视频轨道", 0, false, false, false,
                listOf(EditorClip(20, 30, 0, 10_000_000, 1, 1, true, ClipFilter(0, 100.0)))),
            EditorTrack(11, 1, "音乐轨道", 1, true, false, false,
                listOf(EditorClip(21, 31, 0, 20_000_000, 1, 1, true)))
        )
    )
    override suspend fun refresh() = snapshot
    override suspend fun edit(expected: EditorSnapshot, selection: ClipSelection, edit: ClipEdit): EditOutcome {
        edits += edit
        val tracks = if (edit is ClipEdit.SetFilter) snapshot.tracks.map { track ->
            if (track.id != selection.trackId) track else track.copy(clips = track.clips.map { clip ->
                if (clip.id == selection.clipId) clip.copy(filter = ClipFilter(edit.style, edit.intensity)) else clip
            })
        } else snapshot.tracks
        snapshot = snapshot.copy(revision = snapshot.revision + 1, canUndo = true, tracks = tracks)
        return EditOutcome(snapshot)
    }
    override suspend fun history(expected: EditorSnapshot, redo: Boolean): EditorSnapshot {
        snapshot = snapshot.copy(revision = snapshot.revision + 1, canUndo = redo, canRedo = !redo)
        return snapshot
    }
    override suspend fun save() = "ui-test-only"
    override fun close() = Unit
}
