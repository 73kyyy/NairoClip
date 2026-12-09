package com.nairoclip.app.editor

import android.graphics.Paint
import android.graphics.Typeface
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
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.RoundRect
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipPath
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.PointerInputScope
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.*
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import kotlin.math.ceil
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.roundToInt
import kotlin.math.roundToLong

@Composable
internal fun EditorTimeline(model: EditorViewModel, state: EditorUiState, modifier: Modifier) {
    val density = LocalDensity.current
    val scale = density.density
    val pps = state.pixelsPerSecond * scale
    val latest by rememberUpdatedState(state)
    val assets = LocalContext.current.assets
    val mono = remember(assets) { Typeface.createFromAsset(assets, "assets/fonts/JetBrainsMono-Regular.ttf") }
    val monoBold = remember(assets) { Typeface.createFromAsset(assets, "assets/fonts/JetBrainsMono-Bold.ttf") }
    val sans = remember(assets) { Typeface.createFromAsset(assets, "assets/fonts/InstrumentSans-Regular.ttf") }
    val rulerPaint = remember(density, mono) { timelinePaint(mono, with(density) { 10.5.sp.toPx() }, 0xFFC8CECB.toInt()) }
    val badgePaint = remember(density, monoBold) { timelinePaint(monoBold, with(density) { 9.sp.toPx() }, 0xFF14171A.toInt()) }
    val clipPaint = remember(density, sans) { timelinePaint(sans, with(density) { 7.85.sp.toPx() }, 0xFFEDF1EE.toInt()) }
    BoxWithConstraints(modifier.background(EditorDock)) {
        val labelWidth = minOf(100.dp, maxWidth * .25f)
        val labelPx = with(density) { labelWidth.toPx() }
        val viewportWidth = with(density) { (maxWidth - labelWidth).toPx() }.coerceAtLeast(1f)
        val origin = (with(density) { maxWidth.toPx() } / 2f - labelPx).coerceAtLeast(0f)
        val geometry = EditorTimelineGeometry(pps, origin, state.timelineScrollPx)
        val cache = remember(model, state.snapshot?.generation, state.snapshot?.projectId, state.snapshot?.sequenceId,
            state.snapshot?.revision, state.snapshot?.assetPaths) { TimelineMediaCache() }
        val tileUs = (64_000_000.0 / state.pixelsPerSecond).roundToLong().coerceAtLeast(1)
        fun transform(centroid: Offset, pan: Offset, zoom: Float) {
            val current = latest
            val old = EditorTimelineGeometry(current.pixelsPerSecond * density.density, origin, current.timelineScrollPx)
            model.zoom(zoom)
            val nextPps = model.state.value.pixelsPerSecond * density.density
            val scroll = old.transformedScroll(centroid.x, pan.x, nextPps)
            model.setTimelineViewport(current.playheadUs, scroll)
        }
        Column(Modifier.fillMaxSize()) {
            Row(Modifier.fillMaxWidth().height(26.dp)) {
                Box(Modifier.width(labelWidth).fillMaxHeight().padding(start = 4.dp, top = 4.dp)) {
                    val shape = RoundedCornerShape(5.dp)
                    Box(Modifier.size(30.dp, 19.dp).background(Color(0xFF5E361A), shape)
                        .border(1.dp, Color(0xFFB86F2B), shape)
                        .clickable(role = Role.Button) { model.seek(0) }, contentAlignment = Alignment.Center) {
                        Icon(EditorArtwork.Start, "时间轴回到起点", Modifier.size(17.dp), tint = Color.White)
                    }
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
                    val fine = fineRulerStepUs(state.pixelsPerSecond)
                    val majorUs = fine ?: when {
                        pps >= 95 * scale -> 1_000_000L
                        pps >= 14 * scale -> 5_000_000L
                        else -> 10_000_000L
                    }
                    val minorUs = if (fine == null) 1_000_000L else majorUs / 5
                    val first = geometry.time(0f) / minorUs * minorUs
                    val count = ceil(size.width / pps * 1_000_000 / minorUs).toInt() + 2
                    var lastLabelEnd = Float.NEGATIVE_INFINITY
                    repeat(count) { index ->
                        val time = first + index * minorUs
                        val x = geometry.x(time)
                        val major = time % majorUs == 0L
                        val tick = if (major) Color(0xFF878D90) else Color(0xFF494F50)
                        drawLine(tick, Offset(x, size.height - if (major) 5.dp.toPx() else 3.dp.toPx()),
                            Offset(x, size.height), strokeWidth = 1.dp.toPx())
                        if (time > 0 && major) {
                            val label = if (time % 1_000_000 == 0L) "${time / 1_000_000}s"
                                else "${time / 1_000_000}.${(time % 1_000_000 / 1000).toString().padStart(3, '0')}s"
                            val halfWidth = rulerPaint.measureText(label) / 2
                            if (x - halfWidth >= lastLabelEnd) {
                                drawContext.canvas.nativeCanvas.drawText(label, x - halfWidth, 10.dp.toPx(), rulerPaint)
                                lastLabelEnd = x + halfWidth + 4.dp.toPx()
                            }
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
                    val tiles = remember(track, snapshot.assetPaths, viewportWidth, geometry, tileUs) {
                        visibleMediaTiles(track, snapshot.assetPaths, geometry.time(0f), geometry.time(viewportWidth), tileUs)
                    }
                    val media = rememberTrackMedia(model, snapshot, track, tiles, cache)
                    val byClip = remember(tiles) { tiles.groupBy { it.clipId } }
                    Row(Modifier.fillMaxWidth().height(if (track.type == 1) 44.dp else 58.dp)) {
                        Column(Modifier.width(labelWidth).fillMaxHeight().padding(horizontal = 4.dp)) {
                            if (state.selection?.trackId == track.id) {
                            Text(track.name, Modifier.padding(start = 4.dp, top = 4.dp), maxLines = 1,
                                overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.labelSmall)
                            Row(Modifier.fillMaxWidth().weight(1f), verticalAlignment = Alignment.CenterVertically) {
                                TrackStatus(if (track.hidden) "轨道已隐藏" else "轨道可见",
                                    editorToolArtwork(if (track.hidden) "i-eye-off" else "i-eye"), Modifier.weight(1f))
                                TrackStatus(if (track.locked) "轨道已锁定" else "轨道未锁定",
                                    editorToolArtwork(if (track.locked) "i-lock" else "i-unlock"), Modifier.weight(1f))
                                TrackStatus(if (track.muted) "轨道已静音" else "轨道声音启用",
                                    editorToolArtwork(if (track.muted) "i-speaker-off" else "i-speaker"), Modifier.weight(1f))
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
                                    val audio = track.type == 1
                                    val height = size.height - 2.dp.toPx()
                                    val selected = state.selection == ClipSelection(track.id, clip.id)
                                    val radius = 5.dp.toPx()
                                    val stroke = (if (selected) 2.2.dp else 2.dp).toPx()
                                    val opacity = if (clip.enabled) 1f else .4f
                                    val bodyWidth = (visibleRight - visibleLeft).coerceAtLeast(1f)
                                    val clipPath = Path().apply {
                                        addRoundRect(RoundRect(Rect(visibleLeft, 0f, visibleRight, height), CornerRadius(radius)))
                                    }
                                    clipPath(clipPath) {
                                        if (audio) {
                                            drawRect(Brush.verticalGradient(listOf(Color(0xFF212524), Color(0xFF141716)),
                                                startY = stroke, endY = height - stroke),
                                                Offset(visibleLeft, 0f), Size(bodyWidth, height), alpha = opacity)
                                        } else {
                                            drawRect(Color(0xFF1B1F20), Offset(visibleLeft, 0f), Size(bodyWidth, height), alpha = opacity)
                                        }
                                        for (tile in byClip[clip.id].orEmpty()) {
                                            val x = geometry.x(start + tile.fromUs)
                                            val endX = geometry.x(start + tile.toUs)
                                            when (val content = media[tile]) {
                                                is TileContent.Film -> clipRect(maxOf(x, visibleLeft), 0f, minOf(endX, visibleRight), height) {
                                                    val tileWidth = (tileUs / 1e6 * pps).roundToInt().coerceAtLeast(1)
                                                    drawImage(content.frame, dstOffset = IntOffset(x.roundToInt(), 0),
                                                        dstSize = IntSize(tileWidth, height.roundToInt().coerceAtLeast(1)), alpha = opacity)
                                                }
                                                is TileContent.Wave -> drawWaveform(content.peaks, x, endX, height, opacity)
                                                else -> Unit
                                            }
                                        }
                                        if (clip.waveform.isNotEmpty() && clip.assetId !in snapshot.assetPaths) {
                                            drawWaveform(clip.waveform, left + stroke, right - stroke, height, opacity)
                                        }
                                        drawRoundRect(if (selected) Color.White else Color(0xFFEDEDED),
                                            Offset(visibleLeft + stroke / 2, stroke / 2),
                                            Size((bodyWidth - stroke).coerceAtLeast(0f), height - stroke),
                                            CornerRadius(radius - stroke / 2), style = Stroke(stroke))
                                        val handleWidth = minOf(7.dp.toPx(), (right - left) / 2)
                                        val handleSize = Size(handleWidth, height - 2 * stroke)
                                        val handleColor = Color.White.copy(alpha = .4f * opacity)
                                        drawRect(handleColor, Offset(left, stroke), handleSize)
                                        drawRect(handleColor, Offset(right - handleWidth, stroke), handleSize)
                                    }
                                    snapshot.assetNames[clip.assetId]?.let { label ->
                                        clipRect(visibleLeft, 0f, visibleRight, height) {
                                        val nameX = maxOf(left + (if (audio) 10.dp else 7.dp).toPx(), 6.dp.toPx())
                                        if (audio) drawRoundRect(Color(0xFF0E1010), Offset(nameX - 3.dp.toPx(), 4.dp.toPx()),
                                            Size(clipPaint.measureText(label) + 7.dp.toPx(), 12.dp.toPx()), CornerRadius(3.dp.toPx()))
                                        drawContext.canvas.nativeCanvas.drawText(label, nameX, 13.dp.toPx(), clipPaint)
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
                                        .offset { IntOffset((x - 20.dp.toPx()).roundToInt(), -1.dp.roundToPx()) }
                                        .size(40.dp)
                                        .semantics { contentDescription = "片段间转场" }
                                        .clickable(enabled = !state.busy && !state.requiresRefresh, role = Role.Button) {
                                            model.openTransition(target)
                                        }, contentAlignment = Alignment.Center) {
                                        Box(Modifier.size(20.dp).background(if (applied) Color(0xFFC6F24E) else Color(0xFFE1E4E3), shape)
                                            .border(2.dp, Color(0xFF0B0B0C), shape), contentAlignment = Alignment.Center) {
                                            Icon(EditorArtwork.Transition, null, Modifier.size(11.dp), tint = Color(0xFF0B0B0C))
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
                val w = badgePaint.measureText(time) + 6.dp.toPx()
                val badgeX = (x - w / 2).coerceIn(0f, (size.width - w).coerceAtLeast(0f))
                val badgeY = 2.dp.toPx()
                val badgeHeight = badgePaint.fontMetrics.run { descent - ascent } + 1.33.dp.toPx()
                drawLine(Color.White, Offset(x, 0f), Offset(x, size.height), 2.dp.toPx())
                drawRoundRect(Color.White, Offset(badgeX, badgeY), Size(w, badgeHeight), CornerRadius(2.dp.toPx()))
                drawContext.canvas.nativeCanvas.drawText(time, badgeX + 3.dp.toPx(), badgeY - .33.dp.toPx() - badgePaint.ascent(), badgePaint)
            }
        }
    }
}

private fun timelinePaint(font: Typeface, sizePx: Float, argb: Int) = Paint(Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG).apply {
    typeface = font
    textSize = sizePx
    color = argb
}

private fun DrawScope.drawWaveform(peaks: List<Float>, left: Float, right: Float, height: Float, opacity: Float) {
    val step = 2.dp.toPx()
    val width = (right - left).coerceAtLeast(0f)
    val count = (width / step).toInt()
    if (count == 0) return
    val first = floor(-left / step).toInt().coerceIn(0, count)
    val end = ceil((size.width - left) / step).toInt().coerceIn(first, count)
    val barWidth = 1.dp.toPx()
    val mid = height * .512f
    for (bar in first until end) {
        val startSample = (bar.toLong() * peaks.size / count).toInt()
        val endSample = (((bar.toLong() + 1) * peaks.size / count).toInt()).coerceAtLeast(startSample + 1)
        val peak = (startSample until endSample).maxOf { peaks[it] }.coerceIn(0f, 1f)
        val amplitude = height * .13f * peak
        if (amplitude > 0f) drawRoundRect(Color(0xFF5C626A), Offset(left + bar * step, mid - amplitude),
            Size(barWidth, amplitude * 2), CornerRadius(barWidth / 2), alpha = opacity)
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
