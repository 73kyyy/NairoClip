package com.nairoclip.app.editor

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.compose.material.icons.outlined.Check
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import java.util.Locale
import kotlin.math.roundToLong

private val transitionNames = listOf(
    "交叉溶解", "淡入黑场", "从黑场淡入", "闪白", "左向擦除", "右向擦除", "上滑", "推近",
    "硬切", "色彩叠化", "模糊叠化", "拉远", "旋转", "甩镜", "缩放冲击", "波纹", "液化",
    "鱼眼", "故障扭曲", "RGB 分离", "信号干扰", "数字噪点", "光晕扫过", "镜头光斑",
    "曝光闪烁", "圆形擦除", "百叶窗", "马赛克分割", "像素化", "粒子消散", "烟雾过渡",
    "光点聚散", "胶片闪烁", "老电影划痕"
)

@Composable
internal fun EditorTransitionOverlay(model: EditorViewModel, state: EditorUiState, modifier: Modifier = Modifier) {
    val snapshot = state.snapshot ?: return
    val target = state.transitionTarget ?: return
    val track = snapshot.tracks.find { it.id == target.trackId } ?: return
    val limit = track.transitionLimit(target)
    if (limit <= 0L) return
    val applied = track.transitions.find { it.fromClipId == target.fromClipId && it.toClipId == target.toClipId }
    val style = state.navigation.panel?.toIntOrNull()?.takeIf { it in transitionNames.indices }
    val listScroll = rememberScrollState()
    val enabled = !state.busy && !state.requiresRefresh
    Card(modifier.padding(8.dp).widthIn(max = 360.dp).fillMaxWidth().heightIn(max = 240.dp), shape = RoundedCornerShape(8.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            EditorIconButton(if (style == null) "关闭转场列表" else "返回原转场列表",
                Icons.AutoMirrored.Outlined.ArrowBack, { model.back() })
            Text(style?.let { transitionNames[it] } ?: "转场", style = MaterialTheme.typography.titleSmall)
        }
        if (style == null) {
            Column(Modifier.fillMaxWidth().verticalScroll(listScroll)) {
                if (applied != null) TextButton(
                    onClick = { model.setTransition(snapshot, target, -1, 0L) }, enabled = enabled
                ) { Text("移除转场") }
                transitionNames.forEachIndexed { index, name ->
                    TextButton(onClick = { model.navigate { it.openPanel(index.toString()) } },
                        modifier = Modifier.fillMaxWidth(), enabled = enabled) {
                        Text(name, Modifier.weight(1f))
                        if (applied?.type == index) Icon(Icons.Outlined.Check, "当前转场", Modifier.size(18.dp))
                    }
                }
            }
        } else {
            val max = minOf(2_000_000L, limit)
            val min = minOf(200_000L, max)
            var duration by remember(style, snapshot.revision) {
                mutableLongStateOf((applied?.durationUs ?: 500_000L).coerceIn(min, max))
            }
            Column(Modifier.verticalScroll(rememberScrollState()).padding(horizontal = 12.dp)) {
                Text(String.format(Locale.ROOT, "时长 %.2f s", duration / 1_000_000.0), style = MaterialTheme.typography.labelMedium)
                if (max > min) Slider(duration.toFloat(), { duration = (it / 50_000).roundToLong().times(50_000).coerceIn(min, max) },
                    enabled = enabled, valueRange = min.toFloat()..max.toFloat())
                TextButton(onClick = { model.setTransition(snapshot, target, style, duration) }, enabled = enabled) {
                    Text("应用转场")
                }
            }
        }
    }
}
