package com.nairoclip.app.editor

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.compose.material.icons.outlined.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import java.util.Locale

private val editorColors = darkColorScheme(
    primary = Color(0xFFE4E4E4), onPrimary = Color(0xFF161616),
    background = Color(0xFF101010), surface = Color(0xFF202020),
    onBackground = Color(0xFFE8E8E8), onSurface = Color(0xFFE8E8E8),
    surfaceVariant = Color(0xFF303030), onSurfaceVariant = Color(0xFFBDBDBD)
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun EditorIconButton(
    label: String, icon: ImageVector, onClick: () -> Unit,
    modifier: Modifier = Modifier, enabled: Boolean = true, rotation: Float = 0f,
    tint: Color = LocalContentColor.current
) {
    TooltipBox(positionProvider = TooltipDefaults.rememberPlainTooltipPositionProvider(),
        tooltip = { PlainTooltip { Text(label) } }, state = rememberTooltipState()) {
        IconButton(onClick, modifier.size(48.dp), enabled = enabled) {
            Icon(icon, label, Modifier.size(22.dp).rotate(rotation),
                tint = if (enabled) tint else tint.copy(alpha = .32f))
        }
    }
}

@Composable
fun EditorWorkspace(model: EditorViewModel, state: EditorUiState, onOpen: () -> Unit, onSave: () -> Unit, onExit: () -> Unit) {
    var pendingLeave by remember { mutableStateOf<String?>(null) }
    var grid by rememberSaveable { mutableStateOf(false) }
    fun requestLeave(action: String) {
        if (state.busy) return
        if (state.dirty || state.requiresRefresh && state.snapshot != null) pendingLeave = action
        else if (action == "open") onOpen() else onExit()
    }
    BackHandler {
        when {
            state.previewExpanded -> model.expandPreview()
            model.back() -> Unit
            else -> requestLeave("exit")
        }
    }
    MaterialTheme(colorScheme = editorColors) {
        Surface(Modifier.fillMaxSize()) {
            Column(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.safeDrawing)) {
                Row(Modifier.fillMaxWidth().heightIn(min = 48.dp), verticalAlignment = Alignment.CenterVertically) {
                    EditorIconButton("返回", Icons.AutoMirrored.Outlined.ArrowBack, { requestLeave("exit") }, enabled = !state.busy)
                    Text(state.snapshot?.name ?: "NairoClip", Modifier.weight(1f), maxLines = 1,
                        overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.titleSmall)
                    if (state.dirty) Text("●", Modifier.semantics { contentDescription = "工程有未保存的修改" },
                        style = MaterialTheme.typography.labelSmall)
                    EditorIconButton("打开工程", Icons.Outlined.FolderOpen, { requestLeave("open") }, enabled = !state.busy)
                    EditorIconButton("保存工程", Icons.Outlined.Save, onSave,
                        enabled = state.snapshot != null && !state.busy && !state.requiresRefresh)
                    EditorIconButton("导出", Icons.Outlined.IosShare, {}, enabled = false)
                }
                state.failure?.let { failure ->
                    Row(Modifier.fillMaxWidth().background(Color(0xFF38272A)).padding(start = 12.dp),
                        verticalAlignment = Alignment.CenterVertically) {
                        Text("${failure.code}：${failure.message}", Modifier.weight(1f),
                            maxLines = 2, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodySmall)
                        EditorIconButton("刷新工程状态", Icons.Outlined.Refresh, model::refresh, enabled = !state.busy)
                    }
                }
                Box(Modifier.fillMaxWidth().height(2.dp)) {
                    if (state.busy) LinearProgressIndicator(Modifier.fillMaxSize())
                }
                BoxWithConstraints(Modifier.weight(1f).fillMaxWidth()) {
                    val landscape = maxWidth > maxHeight * 1.3f
                    if (state.previewExpanded) {
                        EditorPreview(model, state, grid, Modifier.fillMaxSize())
                    } else if (landscape) {
                        Row(Modifier.fillMaxSize()) {
                            EditorPreviewWithTools(model, state, grid, Modifier.weight(1f).fillMaxHeight())
                            Column(Modifier.weight(1f).fillMaxHeight()) {
                                QuickActions(model, state, grid, { grid = !grid }, { requestLeave("exit") })
                                EditorTimeline(model, state, Modifier.weight(1f).fillMaxWidth())
                            }
                        }
                    } else {
                        Column(Modifier.fillMaxSize()) {
                            EditorPreviewWithTools(model, state, grid, Modifier.weight(1.55f).fillMaxWidth())
                            QuickActions(model, state, grid, { grid = !grid }, { requestLeave("exit") })
                            EditorTimeline(model, state, Modifier.weight(1f).fillMaxWidth())
                        }
                    }
                }
                TransportControls(model, state)
                EditorToolbars(model, state)
            }
            if (pendingLeave != null) AlertDialog(
                onDismissRequest = { pendingLeave = null },
                title = { Text("工程尚未保存") },
                text = { Text("离开当前工程将丢失未保存的修改。") },
                confirmButton = { TextButton(onClick = {
                    val action = pendingLeave
                    pendingLeave = null
                    if (action == "open") onOpen() else onExit()
                }) { Text("放弃修改并继续") } },
                dismissButton = { TextButton(onClick = { pendingLeave = null }) { Text("留在工程") } }
            )
        }
    }
}

@Composable
private fun QuickActions(model: EditorViewModel, state: EditorUiState, grid: Boolean, toggleGrid: () -> Unit,
                         onHome: () -> Unit) {
    Row(Modifier.fillMaxWidth().background(Color(0xFF222222)).horizontalScroll(rememberScrollState()),
        verticalAlignment = Alignment.CenterVertically) {
        EditorIconButton("导入素材", Icons.Outlined.Add, {}, enabled = false)
        EditorIconButton("返回首页", Icons.Outlined.Home, onHome, enabled = !state.busy)
        EditorIconButton("回到起点", Icons.Outlined.SkipPrevious, { model.seek(0) }, enabled = state.snapshot != null)
        EditorIconButton("标记", Icons.Outlined.OutlinedFlag, {}, enabled = false)
        EditorIconButton("预渲染", Icons.Outlined.Movie, {}, enabled = false)
        EditorIconButton("关键帧", Icons.Outlined.Key, {}, enabled = false)
        EditorIconButton(if (grid) "关闭网格" else "显示网格", Icons.Outlined.GridOn, toggleGrid,
            tint = if (grid) Color.White else Color.LightGray)
        EditorIconButton("素材库", Icons.Outlined.Image, {}, enabled = false, tint = Color(0xFFD9789A))
        EditorIconButton("AI", Icons.Outlined.AutoAwesome, {}, enabled = false, tint = Color(0xFF8AB8D3))
        EditorIconButton("撤销", Icons.Outlined.Undo, { model.history(false) },
            enabled = state.snapshot?.canUndo == true && !state.busy && !state.requiresRefresh)
        EditorIconButton("重做", Icons.Outlined.Redo, { model.history(true) },
            enabled = state.snapshot?.canRedo == true && !state.busy && !state.requiresRefresh)
    }
}

private fun EditorUiState.editableClip(): EditorClip? {
    if (busy || requiresRefresh) return null
    val track = snapshot?.tracks?.find { it.id == selection?.trackId && !it.locked } ?: return null
    return track.clips.find { it.id == selection?.clipId }
}

@Composable
private fun EditorPreviewWithTools(model: EditorViewModel, state: EditorUiState, grid: Boolean, modifier: Modifier) {
    Box(modifier) {
        EditorPreview(model, state, grid, Modifier.matchParentSize())
        if (state.navigation.effectList == "filterall") {
            key(state.snapshot?.projectId, state.snapshot?.sequenceId, state.selection) {
                EditorFilterOverlay(model, state, Modifier.align(Alignment.BottomCenter))
            }
        }
    }
}

@Composable
private fun TransportControls(model: EditorViewModel, state: EditorUiState) {
    val clip = state.editableClip()
    Row(Modifier.fillMaxWidth().height(48.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(editorTime(state.playheadUs), Modifier.weight(1f).padding(start = 12.dp),
            style = MaterialTheme.typography.labelSmall, maxLines = 1)
        EditorIconButton("分割", Icons.Outlined.ContentCut, { model.edit(ClipEdit.Split(state.playheadUs)) },
            enabled = clip != null && state.playheadUs > clip.startUs && state.playheadUs < clip.startUs + clip.durationUs,
            rotation = 90f)
        EditorIconButton("播放", Icons.Outlined.PlayArrow, {}, enabled = false)
        EditorIconButton("删除", Icons.Outlined.DeleteOutline, { model.edit(ClipEdit.Remove) }, enabled = clip != null)
        Text(editorTime(state.snapshot?.durationUs ?: 0), Modifier.weight(1f).padding(end = 12.dp),
            style = MaterialTheme.typography.labelSmall, maxLines = 1, textAlign = androidx.compose.ui.text.style.TextAlign.End)
    }
}

@Composable
private fun EditorToolbars(model: EditorViewModel, state: EditorUiState) {
    val category = editorCategories.find { it.id == state.navigation.category }
    val clip = state.editableClip()
    Row(Modifier.fillMaxWidth().background(Color(0xFF202020)), verticalAlignment = Alignment.CenterVertically) {
        if (category != null) EditorIconButton(when {
            state.navigation.panel != null -> "返回滤镜列表"
            state.navigation.effectList != null -> "返回二级工具栏"
            else -> "返回主工具栏"
        }, Icons.AutoMirrored.Outlined.ArrowBack, { model.back() })
        key(category?.id) {
            Row(Modifier.weight(1f).horizontalScroll(rememberScrollState()), verticalAlignment = Alignment.CenterVertically) {
                if (category == null) editorCategories.forEach { item ->
                    ToolButton(item.label, item.icon, true) { model.navigate { it.toggleCategory(item.id) } }
                } else category.tools.forEach { item ->
                    val enabled = when (item.id) {
                        "split" -> clip != null && state.playheadUs > clip.startUs && state.playheadUs < clip.startUs + clip.durationUs
                        "delete" -> clip != null
                        "filterall" -> !state.previewExpanded && clip?.filter != null && state.snapshot?.tracks?.any {
                            it.id == state.selection?.trackId && it.type == 0
                        } == true
                        else -> false
                    }
                    ToolButton(item.label, item.icon, enabled) {
                        when (item.id) {
                            "split" -> model.edit(ClipEdit.Split(state.playheadUs))
                            "delete" -> model.edit(ClipEdit.Remove)
                            "filterall" -> model.navigate { it.openEffectList("filterall") }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun ToolButton(label: String, icon: String, enabled: Boolean, onClick: () -> Unit) {
    TextButton(onClick, Modifier.widthIn(min = 64.dp).heightIn(min = 76.dp), enabled = enabled,
        shape = androidx.compose.ui.graphics.RectangleShape, contentPadding = PaddingValues(horizontal = 8.dp, vertical = 6.dp)) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Icon(editorIcon(icon), null, Modifier.size(22.dp).then(if (icon == "cut") Modifier.rotate(90f) else Modifier))
            Spacer(Modifier.height(6.dp))
            Text(label, style = MaterialTheme.typography.labelSmall, maxLines = 2)
        }
    }
}

internal fun editorTime(timeUs: Long): String {
    val seconds = timeUs / 1_000_000
    return String.format(Locale.ROOT, "%02d:%02d", seconds / 60, seconds % 60)
}
