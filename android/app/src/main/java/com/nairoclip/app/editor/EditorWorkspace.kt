package com.nairoclip.app.editor

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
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
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import java.util.Locale

private val editorColors = darkColorScheme(
    primary = Color(0xFFE4E4E4), onPrimary = Color(0xFF161616),
    background = Color(0xFF121413), surface = Color(0xFF121413),
    onBackground = Color(0xFFE8E8E8), onSurface = Color(0xFFE8E8E8),
    surfaceVariant = Color(0xFF303030), onSurfaceVariant = Color(0xFFBDBDBD)
)

// Vertical regions from the portrait reference, normalized to the usable content height.
private const val HeaderFraction = .039f
private const val ShortcutFraction = .047f
private const val TransportFraction = .055f
private const val ToolFraction = .103f
private const val PreviewToTimeline = 1.76f

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun EditorIconButton(
    label: String, icon: ImageVector, onClick: () -> Unit,
    modifier: Modifier = Modifier, enabled: Boolean = true, rotation: Float = 0f,
    tint: Color = LocalContentColor.current, iconSize: Dp = 22.dp,
    disc: Color? = null, discSize: Dp = 36.dp, discOutline: Color? = null, glyph: String? = null
) {
    Box(modifier, contentAlignment = Alignment.Center) {
    TooltipBox(positionProvider = TooltipDefaults.rememberPlainTooltipPositionProvider(),
        tooltip = { PlainTooltip { Text(label) } }, state = rememberTooltipState()) {
        IconButton(onClick, Modifier.size(48.dp), enabled = enabled) {
            Box(Modifier.size(discSize).then(if (disc != null) Modifier.background(disc, CircleShape) else Modifier)
                .then(if (discOutline != null) Modifier.border(1.dp, discOutline, CircleShape) else Modifier),
                contentAlignment = Alignment.Center) {
                val foreground = if (enabled || glyph != null) tint else tint.copy(alpha = .42f)
                if (glyph == null) Icon(icon, label, Modifier.size(iconSize).rotate(rotation), tint = foreground)
                else Text(glyph, Modifier.semantics { contentDescription = label },
                    color = foreground, style = MaterialTheme.typography.labelLarge, maxLines = 1)
            }
        }
    }
    }
}

@Composable
fun EditorWorkspace(model: EditorViewModel, state: EditorUiState, onOpen: () -> Unit, onSave: () -> Unit, onExit: () -> Unit) {
    var pendingLeave by remember { mutableStateOf<String?>(null) }
    var grid by rememberSaveable { mutableStateOf(false) }
    var projectMenu by remember { mutableStateOf(false) }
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
            BoxWithConstraints(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.safeDrawing)) {
                val landscape = maxWidth > maxHeight * 1.3f
                val headerHeight = if (landscape) 40.dp else (maxHeight * HeaderFraction).coerceAtLeast(36.dp)
                val shortcutsHeight = if (landscape) 48.dp else (maxHeight * ShortcutFraction).coerceAtLeast(40.dp)
                val transportHeight = if (landscape) 48.dp else (maxHeight * TransportFraction).coerceAtLeast(48.dp)
                val toolHeight = if (landscape) 64.dp else (maxHeight * ToolFraction).coerceAtLeast(76.dp)
                Column(Modifier.fillMaxSize()) {
                Row(Modifier.fillMaxWidth().height(headerHeight).background(Color(0xFF18191A)).padding(end = 10.dp),
                    horizontalArrangement = Arrangement.End, verticalAlignment = Alignment.CenterVertically) {
                    Box {
                        EditorIconButton("工程操作", Icons.Outlined.IosShare, { projectMenu = true })
                        DropdownMenu(expanded = projectMenu, onDismissRequest = { projectMenu = false }) {
                            Text(state.snapshot?.name ?: "NairoClip", Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
                                maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.titleSmall)
                            DropdownMenuItem(text = { Text("打开工程") }, enabled = !state.busy,
                                onClick = { projectMenu = false; requestLeave("open") })
                            DropdownMenuItem(text = { Text("保存工程") },
                                enabled = state.snapshot != null && !state.busy && !state.requiresRefresh,
                                onClick = { projectMenu = false; onSave() })
                            DropdownMenuItem(text = { Text("返回") }, enabled = !state.busy,
                                onClick = { projectMenu = false; requestLeave("exit") })
                        }
                    }
                    OutlinedButton(onClick = {}, enabled = false,
                        modifier = Modifier.height((headerHeight - 6.dp).coerceAtLeast(32.dp)),
                        border = BorderStroke(1.dp, Color(0xFFEDEDED)), contentPadding = PaddingValues(horizontal = 14.dp)) {
                        Text("导出", style = MaterialTheme.typography.labelLarge)
                    }
                }
                state.failure?.let { failure ->
                    Row(Modifier.fillMaxWidth().background(Color(0xFF38272A)).padding(start = 12.dp),
                        verticalAlignment = Alignment.CenterVertically) {
                        Text("${failure.code}：${failure.message}", Modifier.weight(1f),
                            maxLines = 2, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodySmall)
                        EditorIconButton("刷新工程状态", Icons.Outlined.Refresh, model::refresh, enabled = !state.busy)
                    }
                }
                Box(Modifier.weight(1f).fillMaxWidth()) {
                    if (state.previewExpanded) {
                        EditorPreview(model, state, grid, Modifier.fillMaxSize())
                    } else if (landscape) {
                        Row(Modifier.fillMaxSize()) {
                            EditorPreviewWithTools(model, state, grid, Modifier.weight(1f).fillMaxHeight())
                            Column(Modifier.weight(1f).fillMaxHeight()) {
                                QuickActions(model, state, grid, shortcutsHeight, { grid = !grid }, { requestLeave("exit") })
                                EditorTimeline(model, state, Modifier.weight(1f).fillMaxWidth())
                            }
                        }
                    } else {
                        Column(Modifier.fillMaxSize()) {
                            EditorPreviewWithTools(model, state, grid, Modifier.weight(PreviewToTimeline).fillMaxWidth())
                            QuickActions(model, state, grid, shortcutsHeight, { grid = !grid }, { requestLeave("exit") })
                            EditorTimeline(model, state, Modifier.weight(1f).fillMaxWidth())
                        }
                    }
                    if (state.busy) LinearProgressIndicator(Modifier.fillMaxWidth().height(2.dp).align(Alignment.TopCenter))
                }
                TransportControls(model, state, transportHeight)
                EditorToolbars(model, state, toolHeight)
                }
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
private fun QuickActions(model: EditorViewModel, state: EditorUiState, grid: Boolean, height: Dp, toggleGrid: () -> Unit,
                         onHome: () -> Unit) {
    val disc = Color(0xFF191B1C)
    BoxWithConstraints(Modifier.fillMaxWidth().height(height).background(Color(0xFF222222))) {
    val slot = (maxWidth / 11).coerceIn(37.dp, 48.dp)
    val size = (slot * .82f).coerceAtMost(36.dp)
    val item = Modifier.width(slot)
    Row(Modifier.fillMaxWidth().fillMaxHeight().horizontalScroll(rememberScrollState()),
        verticalAlignment = Alignment.CenterVertically) {
        EditorIconButton("导入素材", Icons.Outlined.Add, {}, item, enabled = false, disc = disc, discSize = size)
        EditorIconButton("返回首页", Icons.Outlined.Home, onHome, item, enabled = !state.busy, disc = disc, discSize = size)
        EditorIconButton("回到起点", Icons.Outlined.SkipPrevious, { model.seek(0) }, item, enabled = state.snapshot != null, disc = disc, discSize = size)
        EditorIconButton("标记", Icons.Outlined.OutlinedFlag, {}, item, enabled = false, disc = disc, discSize = size,
            tint = Color(0xFFE45157), discOutline = Color(0xFFF0F0F0))
        EditorIconButton("预渲染", Icons.Outlined.Movie, {}, item, enabled = false, disc = disc, discSize = size, glyph = "渲染")
        EditorIconButton("关键帧", Icons.Outlined.Key, {}, item, enabled = false, disc = disc, discSize = size, tint = Color(0xFFD5AA67))
        EditorIconButton(if (grid) "关闭网格" else "显示网格", Icons.Outlined.GridOn, toggleGrid,
            item, tint = if (grid) Color.White else Color.LightGray, disc = disc, discSize = size)
        EditorIconButton("素材库", Icons.Outlined.Image, {}, item, enabled = false, disc = Color(0xFFC459A8), discSize = size)
        EditorIconButton("AI", Icons.Outlined.AutoAwesome, {}, item, enabled = false, disc = Color(0xFF4974C9), discSize = size, glyph = "AI")
        EditorIconButton("撤销", Icons.Outlined.Undo, { model.history(false) }, item,
            enabled = state.snapshot?.canUndo == true && !state.busy && !state.requiresRefresh, disc = disc, discSize = size)
        EditorIconButton("重做", Icons.Outlined.Redo, { model.history(true) }, item,
            enabled = state.snapshot?.canRedo == true && !state.busy && !state.requiresRefresh, disc = disc, discSize = size)
    }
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
        if (state.navigation.effectList == "transpreset") {
            key(state.snapshot?.projectId, state.snapshot?.sequenceId, state.transitionTarget) {
                EditorTransitionOverlay(model, state, Modifier.align(Alignment.BottomCenter))
            }
        }
    }
}

@Composable
private fun TransportControls(model: EditorViewModel, state: EditorUiState, height: Dp) {
    val clip = state.editableClip()
    BoxWithConstraints(Modifier.fillMaxWidth().height(height).background(Color(0xFF121413))
        .semantics { contentDescription = "当前 ${editorTime(state.playheadUs)}，总时长 ${editorTime(state.snapshot?.durationUs ?: 0)}" }) {
    val gap = (maxWidth * .183f - 48.dp).coerceAtLeast(0.dp)
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.Center, verticalAlignment = Alignment.CenterVertically) {
        EditorIconButton("分割", Icons.Outlined.ContentCut, { model.edit(ClipEdit.Split(state.playheadUs)) },
            enabled = clip != null && state.playheadUs > clip.startUs && state.playheadUs < clip.startUs + clip.durationUs,
            rotation = 90f)
        Spacer(Modifier.width(gap))
        EditorIconButton("播放", Icons.Outlined.PlayArrow, {}, enabled = false)
        Spacer(Modifier.width(gap))
        EditorIconButton("删除", Icons.Outlined.DeleteOutline, { model.edit(ClipEdit.Remove) }, enabled = clip != null,
            tint = Color(0xFFD97960))
    }
    }
}

@Composable
private fun EditorToolbars(model: EditorViewModel, state: EditorUiState, height: Dp) {
    val category = editorCategories.find { it.id == state.navigation.category }
    val clip = state.editableClip()
    val primaryScroll = rememberScrollState()
    val transitionTarget = state.transitionTarget ?: state.selection?.let { selection ->
        state.snapshot?.tracks?.find { it.id == selection.trackId }?.let { track ->
            val index = track.clips.indexOfFirst { it.id == selection.clipId }
            if (index >= 0) track.clips.getOrNull(index + 1)?.let {
                TransitionTarget(track.id, selection.clipId, it.id).takeIf { target -> track.transitionLimit(target) > 0 }
            } else null
        }
    }
    BoxWithConstraints(Modifier.fillMaxWidth().height(height).background(Color(0xFF121413))) {
    val slot = (maxWidth * .136f).coerceIn(56.dp, 88.dp)
    Row(Modifier.fillMaxSize(), verticalAlignment = Alignment.CenterVertically) {
        if (category != null) EditorIconButton(when {
            state.navigation.panel != null -> "返回效果列表"
            state.navigation.effectList != null -> "返回二级工具栏"
            else -> "返回主工具栏"
        }, Icons.AutoMirrored.Outlined.ArrowBack, { model.back() })
        key(category?.id) {
            val scroll = if (category == null) primaryScroll else rememberScrollState()
            Row(Modifier.weight(1f).horizontalScroll(scroll), verticalAlignment = Alignment.CenterVertically) {
                if (category == null) editorCategories.forEach { item ->
                    ToolButton(item.label, item.icon, true, Modifier.width(slot).height(height)) { model.navigate { it.toggleCategory(item.id) } }
                } else category.tools.forEach { item ->
                    val enabled = when (item.id) {
                        "split" -> clip != null && state.playheadUs > clip.startUs && state.playheadUs < clip.startUs + clip.durationUs
                        "delete" -> clip != null
                        "filterall" -> !state.previewExpanded && clip?.filter != null && state.snapshot?.tracks?.any {
                            it.id == state.selection?.trackId && it.type == 0
                        } == true
                        "transpreset" -> !state.previewExpanded && transitionTarget != null && !state.busy && !state.requiresRefresh
                        else -> false
                    }
                    ToolButton(item.label, item.icon, enabled, Modifier.widthIn(min = slot).height(height)) {
                        when (item.id) {
                            "split" -> model.edit(ClipEdit.Split(state.playheadUs))
                            "delete" -> model.edit(ClipEdit.Remove)
                            "filterall" -> model.navigate { it.openEffectList("filterall") }
                            "transpreset" -> transitionTarget?.let(model::openTransition)
                        }
                    }
                }
            }
        }
    }
    }
}

@Composable
private fun ToolButton(label: String, icon: String, enabled: Boolean, modifier: Modifier, onClick: () -> Unit) {
    TextButton(onClick, modifier, enabled = enabled,
        shape = androidx.compose.ui.graphics.RectangleShape, contentPadding = PaddingValues(horizontal = 8.dp, vertical = 6.dp)) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Icon(editorIcon(icon), null, Modifier.size(20.dp).then(if (icon == "cut") Modifier.rotate(90f) else Modifier),
                tint = if (enabled) Color(0xFFA6AAA8) else Color(0xFF555857))
            Spacer(Modifier.height(6.dp))
            Text(label, style = MaterialTheme.typography.labelSmall, maxLines = 2)
        }
    }
}

internal fun editorTime(timeUs: Long): String {
    val seconds = timeUs / 1_000_000
    return String.format(Locale.ROOT, "%02d:%02d", seconds / 60, seconds % 60)
}
