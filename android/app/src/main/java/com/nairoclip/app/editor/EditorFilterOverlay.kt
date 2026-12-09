package com.nairoclip.app.editor

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.compose.material.icons.outlined.Check
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

// Indices match core FilterStyle, including None at index zero.
private val filterNames = listOf("无", "电影", "复古", "清新", "黑白", "赛博", "日系", "胶片",
    "暖阳", "冷调", "港风", "高级灰", "奶油", "负片")

@Composable
internal fun EditorFilterOverlay(model: EditorViewModel, state: EditorUiState, modifier: Modifier = Modifier) {
    val snapshot = state.snapshot ?: return
    val selection = state.selection ?: return
    val track = snapshot.tracks.find { it.id == selection.trackId } ?: return
    val filter = track.clips.find { it.id == selection.clipId }?.filter ?: return
    val style = state.navigation.panel?.toIntOrNull()?.takeIf { it in filterNames.indices }
    val listScroll = rememberScrollState()
    val editable = !track.locked && !state.busy && !state.requiresRefresh
    Card(modifier.padding(8.dp).widthIn(max = 360.dp).fillMaxWidth().heightIn(max = 240.dp),
        shape = androidx.compose.foundation.shape.RoundedCornerShape(8.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            EditorIconButton(if (style == null) "关闭滤镜列表" else "返回原滤镜列表",
                Icons.AutoMirrored.Outlined.ArrowBack, { model.back() })
            Text(style?.let { filterNames[it] } ?: "滤镜库", style = MaterialTheme.typography.titleSmall)
        }
        if (style == null) {
            Column(Modifier.verticalScroll(listScroll)) {
                filterNames.forEachIndexed { index, name ->
                    TextButton(onClick = { model.navigate { it.openPanel(index.toString()) } },
                        modifier = Modifier.fillMaxWidth(), enabled = editable) {
                        Text(name, Modifier.weight(1f))
                        if (filter.style == index) Icon(Icons.Outlined.Check, "当前滤镜", Modifier.size(18.dp))
                    }
                }
            }
        } else {
            var intensity by remember(style, snapshot.revision) {
                mutableFloatStateOf(if (filter.style == style) filter.intensity.toFloat() else 100f)
            }
            fun apply() {
                val next = ClipEdit.SetFilter(style, if (style == 0) 0.0 else intensity.roundToInt().toDouble())
                val live = model.state.value
                if (live.snapshot == snapshot && live.selection == selection && live.navigation == state.navigation &&
                    (filter.style != next.style || filter.intensity != next.intensity)) model.edit(next)
            }
            Column(Modifier.verticalScroll(rememberScrollState()).padding(horizontal = 12.dp)) {
                if (style != 0) {
                    Text("强度 ${intensity.roundToInt()}%", style = MaterialTheme.typography.labelMedium)
                    Slider(intensity, { intensity = it }, enabled = editable, valueRange = 0f..100f,
                        steps = 99, onValueChangeFinished = ::apply)
                }
                TextButton(onClick = ::apply, enabled = editable) { Text("应用滤镜") }
            }
        }
    }
}
