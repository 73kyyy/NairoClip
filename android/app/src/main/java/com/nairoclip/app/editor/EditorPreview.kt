package com.nairoclip.app.editor

import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner

/** A Surface belongs to this view generation, never to the legacy global bridge. */
private class PreviewBinding(private val model: EditorViewModel) : SurfaceHolder.Callback {
    private var holder: SurfaceHolder? = null
    private var target: SurfaceRenderTarget? = null
    private var started = false

    fun start(value: Boolean) {
        started = value
        replaceTarget()
    }

    private fun replaceTarget() {
        target?.invalidate()
        target = holder?.surface?.takeIf { started && it.isValid }?.let(::SurfaceRenderTarget)
        model.attachPreview(target)
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        this.holder = holder
        replaceTarget()
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        this.holder = holder
        replaceTarget()
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        this.holder = null
        replaceTarget()
    }

    fun release() {
        holder?.removeCallback(this)
        holder = null
        started = false
        replaceTarget()
    }
}

@Composable
internal fun EditorPreview(model: EditorViewModel, state: EditorUiState, grid: Boolean, modifier: Modifier) {
    val binding = remember(model) { PreviewBinding(model) }
    val lifecycle = LocalLifecycleOwner.current.lifecycle
    DisposableEffect(binding, lifecycle) {
        val observer = LifecycleEventObserver { _, _ ->
            binding.start(lifecycle.currentState.isAtLeast(Lifecycle.State.STARTED))
        }
        lifecycle.addObserver(observer)
        binding.start(lifecycle.currentState.isAtLeast(Lifecycle.State.STARTED))
        onDispose {
            lifecycle.removeObserver(observer)
            binding.release()
        }
    }
    BoxWithConstraints(modifier.background(EditorStage).padding(start = .67.dp, bottom = .33.dp), contentAlignment = Alignment.Center) {
        val snapshot = state.snapshot
        val ratio = snapshot?.let { it.width.toFloat() / it.height } ?: (9f / 16f)
        val frameWidth = minOf((maxWidth - 16.dp).coerceAtLeast(0.dp), maxHeight * ratio)
        val frameHeight = frameWidth / ratio
        val frameShape = RoundedCornerShape(8.dp)
        Box(Modifier.size(frameWidth, frameHeight).clip(frameShape).background(Color.Black)
            .border(1.dp, Color(0xFF1A1A1A), frameShape)) {
            AndroidView(
                factory = { context -> SurfaceView(context).apply { holder.addCallback(binding) } },
                modifier = Modifier.fillMaxSize()
            )
            // Do not present the previous project's frame as the current frame while decoding.
            if (state.previewTimeUs != state.playheadUs || state.requiresRefresh) {
                Box(Modifier.fillMaxSize().background(Color.Black), contentAlignment = Alignment.Center) {
                    if (state.previewFailure != null) Text(
                        "预览失败：${state.previewFailure}", Modifier.padding(12.dp),
                        style = MaterialTheme.typography.bodySmall, color = Color.LightGray
                    )
                }
            }
            if (grid) Canvas(Modifier.fillMaxSize()) {
                for (part in 1..2) {
                    val x = size.width * part / 3
                    val y = size.height * part / 3
                    drawLine(Color.White.copy(alpha = .4f), Offset(x, 0f), Offset(x, size.height))
                    drawLine(Color.White.copy(alpha = .4f), Offset(0f, y), Offset(size.width, y))
                }
            }
        }
        EditorIconButton(
            if (state.previewExpanded) "收起预览" else "展开预览",
            if (state.previewExpanded) EditorArtwork.Collapse else EditorArtwork.Expand,
            onClick = model::expandPreview,
            modifier = Modifier.align(Alignment.BottomEnd).padding(end = 2.5.dp, bottom = 1.33.dp),
            iconSize = 19.dp,
            tint = Color.White,
            disc = EditorStage
        )
    }
}
