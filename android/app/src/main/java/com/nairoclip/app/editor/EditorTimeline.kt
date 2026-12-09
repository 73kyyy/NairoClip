package com.nairoclip.app.editor

import android.graphics.Paint
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectDragGesturesAfterLongPress
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.calculateCentroid
import androidx.compose.foundation.gestures.calculatePan
import androidx.compose.foundation.gestures.calculateZoom
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.PointerInputScope
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.*
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.IntOffset
import kotlin.math.ceil
import kotlin.math.abs
import kotlin.math.roundToInt

@Composable
internal fun EditorTimeline(model: EditorViewModel, state: EditorUiState, modifier: Modifier) {
    val density = LocalDensity.current
    val labelWidth = 100.dp
    val labelPx = with(density) { labelWidth.toPx() }
    val scale = density.density
    val pps = state.pixelsPerSecond * scale
    val latest by rememberUpdatedState(state)
    val textPaint = remember(density) { Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = android.graphics.Color.LTGRAY
        textSize = with(density) { 10.dp.toPx() } * density.fontScale
    } }
    BoxWithConstraints(modifier.background(Color(0xFF131514))) {
        val viewportWidth = with(density) { (maxWidth - labelWidth).toPx() }.coerceAtLeast(1f)
        val origin = (with(density) { maxWidth.toPx() } / 2f - labelPx).coerceAtLeast(0f)
        val geometry = EditorTimelineGeometry(pps, origin, state.timelineScrollPx)
        fun transform(centroid: Offset, pan: Offset, zoom: Float) {
            val current = latest
            val old = EditorTimelineGeometry(current.pixelsPerSecond * density.density, origin, current.timelineScrollPx)
            model.zoom(zoom)
            val nextPps = model.state.value.pixelsPerSecond * density.density
            val scroll = old.transformedScroll(centroid.x, pan.x, nextPps)
            model.setTimelineViewport(current.playheadUs, scroll)
        }
        Column(Modifier.fillMaxSize()) {
            Row(Modifier.fillMaxWidth().height(28.dp)) {
                Box(Modifier.width(labelWidth).fillMaxHeight().padding(start = 4.dp), contentAlignment = Alignment.CenterStart) {
                    EditorIconButton("时间轴回到起点", Icons.Outlined.SkipPrevious, { model.seek(0) },
                        tint = Color(0xFFD29E61), iconSize = 16.dp)
                }
                Canvas(Modifier.weight(1f).fillMaxHeight()
                    .semantics {
                        contentDescription = "时间刻度，当前 ${editorTime(state.playheadUs)}"
                        progressBarRangeInfo = ProgressBarRangeInfo(state.playheadUs.toFloat(), 0f..(state.snapshot?.durationUs ?: 0).toFloat())
                        setProgress { model.seek(it.toLong()); true }
                    }
                    .pointerInput(geometry) { detectTapGestures { model.seek(geometry.time(it.x)) } }
                    .pointerInput(geometry) { detectDragGestures { change, _ ->
                        change.consume()
                        model.seek(geometry.time(change.position.x))
                    } }) {
                    val stepSeconds = when {
                        pps >= 95 * scale -> 1L
                        pps >= 14 * scale -> 5L
                        else -> 10L
                    }
                    val first = geometry.time(0f) / 1_000_000 / stepSeconds * stepSeconds
                    val count = ceil(size.width / pps).toInt() + stepSeconds.toInt() + 1
                    repeat(count) { index ->
                        val seconds = first + index
                        val x = geometry.x(seconds * 1_000_000)
                        val major = seconds % stepSeconds == 0L
                        drawLine(Color(0xFF777777), Offset(x, size.height - if (major) 4.dp.toPx() else 2.dp.toPx()), Offset(x, size.height))
                        if (seconds > 0 && major) {
                            val label = "${seconds}s"
                            drawContext.canvas.nativeCanvas.drawText(label, x - textPaint.measureText(label) / 2,
                                size.height - 10.dp.toPx(), textPaint)
                        }
                    }
                }
            }
            val snapshot = state.snapshot
            if (snapshot == null || snapshot.tracks.isEmpty()) {
                Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                    Text(if (state.busy) "正在读取工程" else if (snapshot == null) "工程不可用" else "暂无轨道",
                        style = MaterialTheme.typography.bodySmall, color = Color.Gray)
                }
            } else LazyColumn(Modifier.fillMaxSize()) {
                items(snapshot.tracks, key = { it.id }) { track ->
                    Row(Modifier.fillMaxWidth().height(if (track.type == 1) 44.dp else 58.dp)) {
                        Column(Modifier.width(labelWidth).fillMaxHeight().padding(horizontal = 4.dp)) {
                            if (state.selection?.trackId == track.id) {
                            Text(track.name, Modifier.padding(start = 4.dp, top = 4.dp), maxLines = 1,
                                overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.labelSmall)
                            Row(Modifier.fillMaxWidth().weight(1f), verticalAlignment = Alignment.CenterVertically) {
                                TrackStatus(if (track.hidden) "轨道已隐藏" else "轨道可见",
                                    if (track.hidden) Icons.Outlined.VisibilityOff else Icons.Outlined.Visibility, Modifier.weight(1f))
                                TrackStatus(if (track.locked) "轨道已锁定" else "轨道未锁定",
                                    if (track.locked) Icons.Outlined.Lock else Icons.Outlined.LockOpen, Modifier.weight(1f))
                                TrackStatus(if (track.muted) "轨道已静音" else "轨道声音启用",
                                    if (track.muted) Icons.Outlined.VolumeOff else Icons.Outlined.VolumeUp, Modifier.weight(1f))
                            }
                            }
                        }
                        var draggingClip by remember(snapshot.projectId, snapshot.sequenceId, track.id) { mutableStateOf<EditorClip?>(null) }
                        var dragPx by remember(snapshot.projectId, snapshot.sequenceId, track.id) { mutableFloatStateOf(0f) }
                        var dragSnapshot by remember(snapshot.projectId, snapshot.sequenceId, track.id) { mutableStateOf<EditorSnapshot?>(null) }
                        val currentGeometry by rememberUpdatedState(geometry)
                        fun hit(x: Float): EditorClip? = track.clips.lastOrNull {
                            val time = currentGeometry.time(x)
                            time >= it.startUs && time < it.startUs + it.durationUs
                        }
                        Box(Modifier.weight(1f).fillMaxHeight()) {
                        Canvas(Modifier.fillMaxSize()
                            .semantics {
                                contentDescription = "${track.name}，${track.clips.size} 个片段"
                                customActions = track.clips.map { clip ->
                                    CustomAccessibilityAction("选择片段 ${clip.id}") {
                                        model.select(ClipSelection(track.id, clip.id)); true
                                    }
                                }
                            }
                            .pointerInput(snapshot.projectId, snapshot.sequenceId, track, state.busy, state.requiresRefresh) {
                                detectTapGestures { point ->
                                    val clip = hit(point.x)
                                    model.select(clip?.let { ClipSelection(track.id, it.id) })
                                    model.seek(currentGeometry.time(point.x))
                                }
                            }
                            .pointerInput(snapshot.projectId, snapshot.sequenceId, track, state.busy, state.requiresRefresh) {
                                detectDragGesturesAfterLongPress(
                                    onDragStart = { point ->
                                        val current = latest
                                        draggingClip = hit(point.x)?.takeUnless { track.locked || current.busy || current.requiresRefresh }
                                        draggingClip?.let { model.select(ClipSelection(track.id, it.id)) }
                                        dragPx = 0f
                                        dragSnapshot = current.snapshot
                                    },
                                    onDrag = { change, delta ->
                                        if (draggingClip != null) { change.consume(); dragPx += delta.x }
                                    },
                                    onDragCancel = { draggingClip = null; dragPx = 0f },
                                    onDragEnd = {
                                        val clip = draggingClip
                                        val expected = dragSnapshot
                                        val live = model.state.value
                                        val current = live.snapshot
                                        val delta = dragPx
                                        draggingClip = null
                                        dragPx = 0f
                                        if (clip != null && expected != null && current != null &&
                                            current.projectId == expected.projectId && current.sequenceId == expected.sequenceId &&
                                            current.revision == expected.revision &&
                                            live.selection == ClipSelection(track.id, clip.id)) {
                                            val start = currentGeometry.movedStart(clip.startUs, delta)
                                                .coerceAtMost(Long.MAX_VALUE - clip.durationUs)
                                            if (start != clip.startUs) model.edit(ClipEdit.Move(start))
                                        }
                                    }
                                )
                            }
                            .pointerInput(snapshot.projectId, snapshot.sequenceId, track.id, origin, density.density) {
                                timelineGestures(clipDragActive = { draggingClip != null }) { center, pan, zoom ->
                                    transform(center, pan, zoom)
                                }
                            }) {
                            clipRect {
                                track.clips.forEach { clip ->
                                    val start = if (draggingClip?.id == clip.id) geometry.movedStart(clip.startUs, dragPx) else clip.startUs
                                    val left = geometry.x(start)
                                    val right = geometry.x(start + clip.durationUs.coerceAtMost(Long.MAX_VALUE - start))
                                    if (right < 0 || left > size.width) return@forEach
                                    val visibleLeft = left.coerceAtLeast(-2f)
                                    val visibleRight = right.coerceAtMost(size.width + 2f)
                                    val top = 2.dp.toPx()
                                    val height = size.height - 4.dp.toPx()
                                    val selected = state.selection == ClipSelection(track.id, clip.id)
                                    val fill = if (track.type == 1) Color(0xFF232726) else Color(0xFF202223)
                                    val radius = CornerRadius(5.dp.toPx())
                                    val clipSize = Size((visibleRight - visibleLeft).coerceAtLeast(1f), height)
                                    drawRoundRect(fill.copy(alpha = if (clip.enabled) 1f else .4f), Offset(visibleLeft, top),
                                        clipSize, radius)
                                    drawRoundRect(if (selected) Color.White else Color(0xFFE1E4E3),
                                        Offset(visibleLeft, top), clipSize, radius,
                                        style = Stroke(if (selected) 2.2.dp.toPx() else 1.7.dp.toPx()))
                                    clipRect(visibleLeft.coerceAtLeast(0f), top, visibleRight.coerceAtLeast(0f), top + height) {
                                        if (clip.waveform.isNotEmpty()) {
                                            val middle = top + height * .55f
                                            clip.waveform.forEachIndexed { index, peak ->
                                                val x = left + (right - left) * (index + .5f) / clip.waveform.size
                                                val amplitude = height * .16f * peak.coerceIn(0f, 1f)
                                                drawLine(Color(0xFF6B777E), Offset(x, middle - amplitude),
                                                    Offset(x, middle + amplitude), 1.dp.toPx())
                                            }
                                        }
                                        snapshot.assetNames[clip.assetId]?.let { label ->
                                            drawContext.canvas.nativeCanvas.drawText(label,
                                                maxOf(left + 6.dp.toPx(), 6.dp.toPx()), top + 12.dp.toPx(), textPaint)
                                        }
                                    }
                                }
                            }
                        }
                        if (track.type == 0 && draggingClip == null) track.clips.zipWithNext().forEach { (from, to) ->
                            val target = TransitionTarget(track.id, from.id, to.id)
                            val fromEnd = from.startUs + from.durationUs
                            val gap = to.startUs - fromEnd
                            val applied = track.transitions.any { it.fromClipId == from.id && it.toClipId == to.id }
                            if (track.transitionLimit(target) > 0L && (applied || gap <= 2_000_000L)) {
                                val x = geometry.x(fromEnd + gap / 2)
                                if (x in 0f..viewportWidth) {
                                    val shape = RoundedCornerShape(6.dp)
                                    Box(Modifier.align(Alignment.CenterStart)
                                        .offset { IntOffset((x - 20.dp.toPx()).roundToInt(), 0) }
                                        .size(40.dp)
                                        .semantics { contentDescription = "片段间转场" }
                                        .clickable(enabled = !state.busy && !state.requiresRefresh, role = Role.Button) {
                                            model.openTransition(target)
                                        }, contentAlignment = Alignment.Center) {
                                        Box(Modifier.size(20.dp).background(if (applied) Color(0xFFCEFA4B) else Color(0xFFE1E4E3), shape)
                                            .border(1.5.dp, Color(0xFF121413), shape), contentAlignment = Alignment.Center) {
                                            Icon(Icons.Outlined.CompareArrows, null, Modifier.size(12.dp), tint = Color(0xFF161810))
                                        }
                                    }
                                }
                            }
                        }
                        }
                    }
                }
            }
        }
        Canvas(Modifier.fillMaxSize()) {
            val x = labelPx + geometry.x(state.playheadUs)
            if (x in labelPx..size.width) {
                val time = editorTime(state.playheadUs)
                val w = textPaint.measureText(time) + 8.dp.toPx()
                val badgeX = (x - w / 2).coerceIn(0f, (size.width - w).coerceAtLeast(0f))
                val badgeY = 3.dp.toPx()
                drawLine(Color.White, Offset(x, badgeY), Offset(x, size.height), 1.5.dp.toPx())
                drawRoundRect(Color(0xFFF3F3F3), Offset(badgeX, badgeY), Size(w, 15.dp.toPx()), CornerRadius(2.dp.toPx()))
                val color = textPaint.color
                textPaint.color = android.graphics.Color.BLACK
                drawContext.canvas.nativeCanvas.drawText(time, badgeX + 4.dp.toPx(), badgeY + 11.dp.toPx(), textPaint)
                textPaint.color = color
            }
        }
    }
}

/** Horizontal pan and pinch consume motion; vertical drags remain available to LazyColumn. */
private suspend fun PointerInputScope.timelineGestures(
    clipDragActive: () -> Boolean,
    onTransform: (Offset, Offset, Float) -> Unit
) {
    awaitEachGesture {
        awaitFirstDown(requireUnconsumed = false)
        var accumulated = Offset.Zero
        var zoomMotion = 0f
        var active = false
        do {
            val event = awaitPointerEvent()
            if (clipDragActive() || event.changes.any { it.isConsumed }) break
            if (event.changes.none { it.pressed }) break
            if (event.changes.none { it.pressed && it.previousPressed }) continue
            val pan = event.calculatePan()
            val zoom = event.calculateZoom()
            accumulated += pan
            zoomMotion += abs(1f - zoom) * size.width
            if (!active) {
                if (event.changes.count { it.pressed } < 2 && abs(accumulated.y) > viewConfiguration.touchSlop &&
                    abs(accumulated.y) > abs(accumulated.x)) break
                active = abs(accumulated.x) > viewConfiguration.touchSlop || zoomMotion > viewConfiguration.touchSlop
            }
            if (active) {
                onTransform(event.calculateCentroid(useCurrent = false), pan, zoom)
                event.changes.forEach { if (it.pressed && it.position != it.previousPosition) it.consume() }
            }
        } while (event.changes.any { it.pressed })
    }
}

@Composable
private fun TrackStatus(label: String, icon: androidx.compose.ui.graphics.vector.ImageVector, modifier: Modifier) {
    Box(modifier.height(48.dp).semantics { contentDescription = label; disabled() }, contentAlignment = Alignment.Center) {
        Icon(icon, null, Modifier.size(18.dp), tint = Color(0xFF999999))
    }
}
