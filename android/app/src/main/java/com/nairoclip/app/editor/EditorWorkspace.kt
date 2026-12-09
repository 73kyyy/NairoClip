package com.nairoclip.app.editor

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Refresh
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.util.Locale

internal val EditorDock = Color(0xFF111413)
internal val EditorStage = Color(0xFF232323)

private val editorColors = darkColorScheme(
    primary = Color(0xFFE4E4E4), onPrimary = Color(0xFF161616),
    background = EditorDock, surface = EditorDock,
    onBackground = Color(0xFFE8E8E8), onSurface = Color(0xFFE8E8E8),
    surfaceVariant = Color(0xFF303030), onSurfaceVariant = Color(0xFFBDBDBD)
)

// Vertical regions from the portrait reference, normalized to the usable content height.
private const val HeaderFraction = .039f
private const val ShortcutFraction = .0532f
private const val TransportFraction = .05355f
private const val ToolFraction = .1049f
private const val PreviewToTimeline = 1.7634f

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun EditorIconButton(
    label: String, icon: ImageVector?, onClick: () -> Unit,
    modifier: Modifier = Modifier, enabled: Boolean = true,
    tint: Color = LocalContentColor.current, iconSize: Dp = 22.dp,
    disc: Color? = null, discSize: Dp = 36.dp, discOutline: Color? = null,
    outlineWidth: Dp = .9.dp, discGradient: Brush? = null, dimWhenDisabled: Boolean = true,
    content: (@Composable () -> Unit)? = null
) {
    Box(modifier, contentAlignment = Alignment.Center) {
    TooltipBox(positionProvider = TooltipDefaults.rememberPlainTooltipPositionProvider(),
        tooltip = { PlainTooltip { Text(label) } }, state = rememberTooltipState()) {
        IconButton(onClick, Modifier.size(48.dp), enabled = enabled) {
            Box(Modifier.size(discSize).then(when {
                discGradient != null -> Modifier.background(discGradient, CircleShape)
                disc != null -> Modifier.background(disc, CircleShape)
                else -> Modifier
            }).then(if (discOutline != null) Modifier.border(outlineWidth, discOutline, CircleShape) else Modifier),
                contentAlignment = Alignment.Center) {
                val foreground = if (enabled || !dimWhenDisabled) tint else tint.copy(alpha = .3f)
                if (icon != null) Icon(icon, label, Modifier.size(iconSize), tint = foreground)
                else Box(Modifier.semantics { contentDescription = label }) { content?.invoke() }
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
                val toolHeight = maxOf(if (landscape) 64.dp else (maxHeight * ToolFraction).coerceAtLeast(76.dp),
                    with(LocalDensity.current) { 45.dp + 15.sp.toDp() })
                val exportHeight = with(LocalDensity.current) { (14.sp.toDp() + 10.dp).coerceIn(30.dp, headerHeight) }
                val minTimeline = 26.dp + 58.dp
                val minBody = if (landscape) maxOf(120.dp, shortcutsHeight + minTimeline)
                    else 116.dp + shortcutsHeight + minTimeline
                val minHeight = headerHeight + toolHeight + transportHeight + minBody + if (state.failure != null) 72.dp else 0.dp
                // A very short freeform window cannot fit all touch targets simultaneously.
                val workspace = if (maxHeight < minHeight) Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).height(minHeight)
                    else Modifier.fillMaxSize()
                Column(workspace) {
                Row(Modifier.fillMaxWidth().height(headerHeight).background(Color(0xFF18191B)).padding(end = 11.dp),
                    horizontalArrangement = Arrangement.End, verticalAlignment = Alignment.CenterVertically) {
                    Box {
                        EditorIconButton("工程操作", EditorArtwork.Share, { projectMenu = true },
                            Modifier.width(40.dp).offset(x = (-.67).dp, y = (-.67).dp),
                            tint = Color(0xFFE8EBE9), iconSize = 19.dp)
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
                        modifier = Modifier.widthIn(min = 58.dp).height(exportHeight),
                        border = BorderStroke(1.dp, Color.White), contentPadding = PaddingValues(horizontal = 12.dp),
                        colors = ButtonDefaults.outlinedButtonColors(disabledContentColor = Color.White)) {
                        Text("导出", Modifier.offset(x = (-.33).dp, y = (-1).dp), fontSize = 12.sp,
                            lineHeight = 14.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.sp)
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
                        BoxWithConstraints(Modifier.fillMaxSize()) {
                        val available = (maxHeight - shortcutsHeight).coerceAtLeast(0.dp)
                        val timelineHeight = maxOf(available / (1f + PreviewToTimeline), minTimeline).coerceAtMost(available)
                        Column(Modifier.fillMaxSize()) {
                            EditorPreviewWithTools(model, state, grid, Modifier.weight(1f).fillMaxWidth())
                            QuickActions(model, state, grid, shortcutsHeight, { grid = !grid }, { requestLeave("exit") })
                            EditorTimeline(model, state, Modifier.height(timelineHeight).fillMaxWidth())
                        }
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
    val disc = Color(0xFF1C1D1F)
    val outline = Color(0xFF26282A)
    val neutral = Color(0xFFA7AEAC)
    Column(Modifier.fillMaxWidth().height(height).background(EditorStage)) {
        BoxWithConstraints(Modifier.fillMaxWidth().weight(1f)) {
            val slot = (maxWidth / 10.94f).coerceIn(34.dp, 48.dp)
            val size = minOf(slot * .82f, maxHeight, 31.dp)
            val item = Modifier.width(slot).offset(x = (-1.67).dp, y = (-.33).dp)
            Row(Modifier.fillMaxSize().horizontalScroll(rememberScrollState()), verticalAlignment = Alignment.CenterVertically) {
                EditorIconButton("导入素材", EditorArtwork.Add, {}, item, enabled = false, disc = disc, discSize = size,
                    discOutline = outline, iconSize = 18.dp, tint = neutral, dimWhenDisabled = false)
                EditorIconButton("返回首页", EditorArtwork.Home, onHome, item, enabled = !state.busy, disc = disc, discSize = size,
                    discOutline = outline, iconSize = 18.dp, tint = neutral)
                EditorIconButton("回到起点", EditorArtwork.Previous, { model.seek(0) }, item,
                    enabled = state.snapshot != null, disc = disc, discSize = size, discOutline = outline, iconSize = 18.dp, tint = neutral)
                EditorIconButton("标记", EditorArtwork.Flag, {}, item, enabled = false, disc = disc, discSize = size,
                    tint = Color(0xFFE5484D), discOutline = Color.White, iconSize = 18.dp, dimWhenDisabled = false)
                EditorIconButton("预渲染", null, {}, item, enabled = false, disc = disc, discSize = size, discOutline = outline) {
                    Column(Modifier.offset(y = (-1).dp), horizontalAlignment = Alignment.CenterHorizontally) {
                        Text("渲染", color = neutral, fontSize = 8.sp, fontWeight = FontWeight.Bold,
                            lineHeight = 8.sp, letterSpacing = 0.sp, maxLines = 1)
                        Spacer(Modifier.height(3.dp))
                        Box(Modifier.size(15.dp, 5.dp).background(
                            Brush.horizontalGradient(listOf(Color(0xFF1A2629), Color(0xFF202B33))), CircleShape))
                    }
                }
                EditorIconButton("关键帧", EditorArtwork.Keyframes, {}, item, enabled = false, disc = disc, discSize = size,
                    discOutline = outline, iconSize = 18.dp, tint = Color(0xFFE8A33D), dimWhenDisabled = false)
                EditorIconButton(if (grid) "关闭网格" else "显示网格", EditorArtwork.Guides, toggleGrid, item,
                    tint = if (grid) Color.White else neutral, disc = disc, discSize = size, discOutline = outline, iconSize = 18.dp)
                EditorIconButton("素材库", EditorArtwork.Image, {}, item, enabled = false, discSize = size, iconSize = 17.dp,
                    discGradient = Brush.linearGradient(
                        0f to Color(0xFFAB59E4), .5f to Color(0xFFD569C3), 1f to Color(0xFFEB70B5)),
                    discOutline = Color(0xFFF495D2).copy(alpha = .46f), outlineWidth = 1.5.dp, tint = Color.White, dimWhenDisabled = false)
                EditorIconButton("AI", null, {}, item, enabled = false, discSize = size,
                    discGradient = Brush.verticalGradient(listOf(Color(0xFF5286E1), Color(0xFF4D76D2))),
                    discOutline = Color(0xFF82A9EF).copy(alpha = .48f), outlineWidth = 1.5.dp) {
                    Text("AI", color = Color.White, fontSize = 10.sp, fontWeight = FontWeight.ExtraBold,
                        letterSpacing = 0.sp, maxLines = 1)
                }
                EditorIconButton("撤销", EditorArtwork.Undo, { model.history(false) }, item,
                    enabled = state.snapshot?.canUndo == true && !state.busy && !state.requiresRefresh,
                    disc = Color(0xFF202021), discSize = size, iconSize = 18.dp,
                    discOutline = Color(0xFF242425), tint = if (state.snapshot?.canUndo == true) neutral else Color(0xFF4D4D4E),
                    dimWhenDisabled = false)
                EditorIconButton("重做", EditorArtwork.Redo, { model.history(true) }, item,
                    enabled = state.snapshot?.canRedo == true && !state.busy && !state.requiresRefresh,
                    disc = Color(0xFF202021), discSize = size, iconSize = 18.dp,
                    discOutline = Color(0xFF242425), tint = if (state.snapshot?.canRedo == true) neutral else Color(0xFF4D4D4E),
                    dimWhenDisabled = false)
            }
        }
        Spacer(Modifier.fillMaxWidth().height(4.dp).background(Color(0xFF1A1C1C)))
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
    BoxWithConstraints(Modifier.fillMaxWidth().height(height).background(EditorDock)
        .semantics { contentDescription = "当前 ${editorTime(state.playheadUs)}，总时长 ${editorTime(state.snapshot?.durationUs ?: 0)}" }) {
    val gap = (maxWidth * .183f - 48.dp).coerceAtLeast(0.dp)
    Row(Modifier.fillMaxSize().offset(y = (-.33).dp), horizontalArrangement = Arrangement.Center, verticalAlignment = Alignment.CenterVertically) {
        EditorIconButton("分割", EditorArtwork.Scissors, { model.edit(ClipEdit.Split(state.playheadUs)) },
            enabled = clip != null && state.playheadUs > clip.startUs && state.playheadUs < clip.startUs + clip.durationUs,
            tint = Color.White, iconSize = 19.dp, dimWhenDisabled = false)
        Spacer(Modifier.width(gap))
        EditorIconButton("播放", EditorArtwork.Play, {}, enabled = false, tint = Color.White, iconSize = 23.dp,
            dimWhenDisabled = false)
        Spacer(Modifier.width(gap))
        EditorIconButton("删除", EditorArtwork.Delete, { model.edit(ClipEdit.Remove) }, enabled = clip != null,
            tint = Color(0xFFEA6A45), iconSize = 19.dp, dimWhenDisabled = false)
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
    BoxWithConstraints(Modifier.fillMaxWidth().height(height).background(EditorDock)) {
    val slot = (maxWidth * .136f).coerceIn(56.dp, 88.dp)
    Row(Modifier.fillMaxSize(), verticalAlignment = Alignment.CenterVertically) {
        if (category != null) EditorIconButton(when {
            state.navigation.panel != null -> "返回效果列表"
            state.navigation.effectList != null -> "返回二级工具栏"
            else -> "返回主工具栏"
        }, editorToolArtwork("i-chevron"), { model.back() })
        key(category?.id) {
            val scroll = if (category == null) primaryScroll else rememberScrollState()
            Row(Modifier.weight(1f).horizontalScroll(scroll), verticalAlignment = Alignment.CenterVertically) {
                if (category == null) editorCategories.forEach { item ->
                    ToolButton(item.label, editorToolArtwork(item.icon), true, Modifier.width(slot).height(height), primary = true) {
                        model.navigate { it.toggleCategory(item.id) }
                    }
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
                    ToolButton(item.label, item.artwork(), enabled, Modifier.widthIn(min = slot).height(height)) {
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
private fun ToolButton(label: String, icon: ImageVector?, enabled: Boolean, modifier: Modifier,
                       primary: Boolean = false, onClick: () -> Unit) {
    val color = if (primary) Color(0xFF9B9B9E) else Color(0xFFCDD2CF)
    val tint = if (enabled) color else color.copy(alpha = .38f)
    TextButton(onClick, modifier, enabled = enabled,
        shape = androidx.compose.ui.graphics.RectangleShape, contentPadding = PaddingValues(horizontal = 8.dp, vertical = 6.dp)) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            val iconSlot = Modifier.size(if (primary) 23.dp else 22.dp)
            if (icon != null) Icon(icon, null, iconSlot.then(if (primary) Modifier.offset(x = .33.dp) else Modifier), tint = tint)
            else Spacer(iconSlot)
            Spacer(Modifier.height(if (primary) 10.dp else 8.dp))
            Text(label, if (primary) Modifier.offset(x = (-.33).dp, y = (-.67).dp) else Modifier,
                color = tint, fontSize = 10.sp, lineHeight = 13.sp, letterSpacing = 0.sp, maxLines = 2)
        }
    }
}

internal fun editorTime(timeUs: Long): String {
    val seconds = timeUs / 1_000_000
    return String.format(Locale.ROOT, "%02d:%02d", seconds / 60, seconds % 60)
}
