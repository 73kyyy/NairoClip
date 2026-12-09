package com.nairoclip.app.editor

import android.graphics.Paint
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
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
import kotlin.math.ceil
import kotlin.math.abs

@Composable
internal fun EditorTimeline(model: EditorViewModel, state: EditorUiState, modifier: Modifier) {
    val density = LocalDensity.current
    val labelWidth = 112.dp
    val labelPx = with(density) { labelWidth.toPx() }
    val pps = state.pixelsPerSecond * density.density
    val latest by rememberUpdatedState(state)
    val textPaint = remember(density) { Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = android.graphics.Color.LTGRAY
        textSize = with(density) { 10.dp.toPx() } * density.fontScale
    } }
    BoxWithConstraints(modifier.background(Color(0xFF0B0B0B))) {
        val viewportWidth = with(density) { (maxWidth - labelWidth).toPx() }.coerceAtLeast(1f)
        val origin = viewportWidth * .35f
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
            Row(Modifier.fillMaxWidth().height(32.dp)) {
                Text("轨道", Modifier.width(labelWidth).align(Alignment.CenterVertically).padding(start = 8.dp),
                    style = MaterialTheme.typography.labelSmall)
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
                        pps >= 120 -> 1L
                        pps >= 40 -> 5L
                        else -> 10L
                    }
                    val first = geometry.time(0f) / 1_000_000 / stepSeconds * stepSeconds
                    val count = ceil(size.width / (stepSeconds * pps)).toInt() + 2
                    repeat(count) { index ->
                        val seconds = first + index * stepSeconds
                        val x = geometry.x(seconds * 1_000_000)
                        drawLine(Color(0xFF777777), Offset(x, size.height - 4.dp.toPx()), Offset(x, size.height))
                        drawContext.canvas.nativeCanvas.drawText(editorTime(seconds * 1_000_000), x + 3.dp.toPx(),
                            size.height - 9.dp.toPx(), textPaint)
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
                    Row(Modifier.fillMaxWidth().height(80.dp)) {
                        Column(Modifier.width(labelWidth).fillMaxHeight().background(Color(0xFF191919)).padding(horizontal = 4.dp)) {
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
                        var draggingClip by remember(snapshot.projectId, snapshot.sequenceId, track.id) { mutableStateOf<EditorClip?>(null) }
                        var dragPx by remember(snapshot.projectId, snapshot.sequenceId, track.id) { mutableFloatStateOf(0f) }
                        var dragSnapshot by remember(snapshot.projectId, snapshot.sequenceId, track.id) { mutableStateOf<EditorSnapshot?>(null) }
                        val currentGeometry by rememberUpdatedState(geometry)
                        fun hit(x: Float): EditorClip? = track.clips.lastOrNull {
                            val time = currentGeometry.time(x)
                            time >= it.startUs && time < it.startUs + it.durationUs
                        }
                        Canvas(Modifier.weight(1f).fillMaxHeight()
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
                                        val current = latest.snapshot
                                        val delta = dragPx
                                        draggingClip = null
                                        dragPx = 0f
                                        if (clip != null && expected != null && current != null &&
                                            current.projectId == expected.projectId && current.sequenceId == expected.sequenceId &&
                                            current.revision == expected.revision &&
                                            latest.selection == ClipSelection(track.id, clip.id)) {
                                            val start = currentGeometry.movedStart(clip.startUs, delta)
                                                .coerceAtMost(Long.MAX_VALUE - clip.durationUs)
                                            if (start != clip.startUs) model.edit(ClipEdit.Move(start))
                                        }
                                    }
                                )
                            }
                            .pointerInput(snapshot.projectId, snapshot.sequenceId, track.id, origin, density.density) {
                                timelineGestures { center, pan, zoom -> transform(center, pan, zoom) }
                            }) {
                            clipRect {
                                track.clips.forEach { clip ->
                                    val start = if (draggingClip?.id == clip.id) geometry.movedStart(clip.startUs, dragPx) else clip.startUs
                                    val left = geometry.x(start)
                                    val right = geometry.x(start + clip.durationUs.coerceAtMost(Long.MAX_VALUE - start))
                                    if (right < 0 || left > size.width) return@forEach
                                    val visibleLeft = left.coerceAtLeast(-2f)
                                    val visibleRight = right.coerceAtMost(size.width + 2f)
                                    val top = 8.dp.toPx()
                                    val height = size.height - 16.dp.toPx()
                                    val selected = state.selection == ClipSelection(track.id, clip.id)
                                    val fill = when (track.type) {
                                        1 -> Color(0xFF293A33)
                                        2 -> Color(0xFF3D3039)
                                        else -> Color(0xFF303030)
                                    }
                                    drawRect(fill.copy(alpha = if (clip.enabled) 1f else .4f), Offset(visibleLeft, top),
                                        Size((visibleRight - visibleLeft).coerceAtLeast(1f), height))
                                    drawRect(if (selected) Color(0xFFE9E9E9) else Color(0xFF656565),
                                        Offset(visibleLeft, top), Size((visibleRight - visibleLeft).coerceAtLeast(1f), height),
                                        style = Stroke(if (selected) 2.dp.toPx() else 1.dp.toPx()))
                                    clipRect(visibleLeft.coerceAtLeast(0f), top, visibleRight.coerceAtLeast(0f), top + height) {
                                        drawContext.canvas.nativeCanvas.drawText("#${clip.id} · ${clip.assetId}",
                                            maxOf(left + 6.dp.toPx(), 6.dp.toPx()), top + 18.dp.toPx(), textPaint)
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
            if (x in labelPx..size.width) drawLine(Color.White, Offset(x, 0f), Offset(x, size.height), 1.dp.toPx())
        }
    }
}

/** Horizontal pan and pinch consume motion; vertical drags remain available to LazyColumn. */
private suspend fun PointerInputScope.timelineGestures(onTransform: (Offset, Offset, Float) -> Unit) {
    awaitEachGesture {
        awaitFirstDown(requireUnconsumed = false)
        var accumulated = Offset.Zero
        var zoomMotion = 0f
        var active = false
        do {
            val event = awaitPointerEvent()
            if (event.changes.any { it.isConsumed }) break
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
