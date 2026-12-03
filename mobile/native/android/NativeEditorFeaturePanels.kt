package com.nairoclip.app

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.weight
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

internal enum class NativeFeatureControlKind { SLIDER, SWITCH, SEGMENT, COLOR, NUMBER, TEXT, ACTION, ANCHOR }

internal data class NativeFeatureControlSpec(
    val label: String,
    val kind: NativeFeatureControlKind,
    val min: Float = 0f,
    val max: Float = 100f,
    val value: Float = 0f,
    val unit: String = "",
    val options: List<String> = emptyList(),
    val hint: String? = null
)

internal data class NativeEditorFeaturePanelSpec(
    val title: String,
    val controls: List<NativeFeatureControlSpec> = emptyList(),
    val gridItems: List<String> = emptyList(),
    val gridAssetPaths: List<String> = emptyList(),
    val maskGlyphs: Boolean = false,
    val pageNames: List<String> = emptyList(),
    val showCurve: Boolean = false,
    val note: String? = null,
    val showReset: Boolean = false
)

private fun slider(label: String, min: Float, max: Float, value: Float, unit: String = "") =
    NativeFeatureControlSpec(label, NativeFeatureControlKind.SLIDER, min, max, value, unit)
private fun segment(label: String, vararg options: String) =
    NativeFeatureControlSpec(label, NativeFeatureControlKind.SEGMENT, options = options.toList())
private fun toggle(label: String) = NativeFeatureControlSpec(label, NativeFeatureControlKind.SWITCH)
private fun anchor(label: String) = NativeFeatureControlSpec(label, NativeFeatureControlKind.ANCHOR)
private fun action(label: String) = NativeFeatureControlSpec(label, NativeFeatureControlKind.ACTION)
private fun number(label: String, value: String, unit: String = "") =
    NativeFeatureControlSpec(label, NativeFeatureControlKind.NUMBER, hint = value, unit = unit)
private fun textField(label: String, hint: String) =
    NativeFeatureControlSpec(label, NativeFeatureControlKind.TEXT, hint = hint)
private fun colors(label: String, values: List<String>) =
    NativeFeatureControlSpec(label, NativeFeatureControlKind.COLOR, options = values)

private fun panel(
    title: String,
    vararg controls: NativeFeatureControlSpec,
    note: String? = null,
    pages: List<String> = emptyList(),
    curve: Boolean = false,
    reset: Boolean = false
) = NativeEditorFeaturePanelSpec(title, controls.toList(), pageNames = pages, showCurve = curve, note = note, showReset = reset)

private fun gridAssets(prefix: String, ids: List<Int>) = ids.map { "static/grid/${prefix}_${it}.jpg" }

private fun grid(title: String, items: List<String>, assets: List<String> = emptyList(), note: String? = null, maskGlyphs: Boolean = false) =
    NativeEditorFeaturePanelSpec(title, gridItems = items, gridAssetPaths = assets, maskGlyphs = maskGlyphs, note = note)

/**
 * Native presentation catalogue for every repository-defined L2 action.
 * This is deliberately a presentation-only migration layer: controls are
 * rendered but disabled until the next phase wires their real state/commands.
 */
internal object NativeEditorFeaturePanelCatalog {
    private val entries = listOf(
        ("剪辑" to "分割") to panel("分割", action("在播放头位置分割片段"), note = "需要选中片段，播放头须位于片段内部"),
        ("剪辑" to "变速") to panel("变速", slider("速度", .25f, 4f, 1f, "x"), toggle("保持音调不变"), pages = listOf("常规", "曲线"), curve = true),
        ("剪辑" to "补帧") to panel("光流补帧", segment("目标帧率", "60", "120", "240"), segment("算法模式", "标准", "高精度"), action("开始补帧"), note = "逐对插帧，时长不变；处理耗时随片段长度增加"),
        ("剪辑" to "音量") to panel("音量", slider("音量", 0f, 200f, 100f, "%"), pages = listOf("常规", "区间"), curve = true),
        ("剪辑" to "删除") to panel("删除片段", action("删除所选片段")),
        ("剪辑" to "复制") to panel("复制片段", action("复制所选片段")),
        ("剪辑" to "倒放") to panel("倒放", toggle("开启倒放"), note = "反转画面顺序，时间轴时长不变"),
        ("剪辑" to "定格") to panel("定格", slider("定格时长", .5f, 3f, 2f, "s"), action("创建定格片段")),
        ("剪辑" to "降噪") to panel("降噪", toggle("开启降噪"), segment("强度", "关", "弱", "中", "强"), slider("灵敏度", 0f, 100f, 50f)),
        ("剪辑" to "不透明度") to panel("不透明度", slider("不透明度", 0f, 100f, 100f, "%"), pages = listOf("常规", "区间"), curve = true),
        ("剪辑" to "波纹删除") to panel("波纹删除", action("删除并前移后续片段")),
        ("剪辑" to "启用/停用") to panel("片段启用状态", toggle("启用所选片段")),
        ("剪辑" to "场景检测") to panel("场景检测", action("开始场景检测"), note = "检测结果以分割建议呈现，不会自动删除素材"),

        ("模板" to "模板库") to panel("模板库", note = "模板清单由引擎提供，下一阶段接入工程数据"),
        ("模板" to "一键套用") to panel("一键套用", note = "模板数据由引擎提供，下一阶段接入工程状态"),
        ("模板" to "AI 剪辑") to panel("AI 剪辑", action("选择参考视频"), action("开始分析"), note = "分析与生成流程将在后续阶段接入"),

        ("音频" to "音乐") to grid("音乐", listOf("夜幕铺底音乐"), assets = listOf("static/audio_sm/au_music.jpg"), note = "音频素材库"),
        ("音频" to "音效") to grid("音效", listOf("转场风声"), assets = listOf("static/audio_sm/au_sfx.jpg"), note = "音效素材库"),
        ("音频" to "提取音乐") to panel("人声分离", segment("输出", "人声", "伴奏", "两者"), action("开始分离"), note = "与人声分离共用本地音频分离面板"),
        ("音频" to "录音") to panel("录音", slider("输入增益", -12f, 6f, 0f, "dB"), action("开始录音"), note = "麦克风权限由系统控制"),
        ("音频" to "淡化") to panel("淡化", slider("淡入", 0f, 3f, 0f, "s"), slider("淡出", 0f, 3f, 0f, "s"), pages = listOf("常规", "区间"), curve = true),
        ("音频" to "人声分离") to panel("人声分离", segment("输出", "人声", "伴奏", "两者"), action("开始分离"), note = "本地推理任务"),

        ("文字" to "新建文本") to panel("新建文本", textField("文本内容", "输入文字…"), segment("字幕样式", "默认", "冲击大字", "底部弹幕", "荧光描边", "红黑燃系"), slider("字号", 12f, 120f, 48f, "px"), colors("文字颜色", listOf("#FFFFFF", "#F0A63E", "#E5484D", "#2D8CFF", "#7ED957", "#16171C")), slider("描边", 0f, 10f, 0f, "px"), action("创建文本")),
        ("文字" to "识别字幕") to panel("识别字幕", slider("时间偏移", -2f, 2f, 0f, "s"), toggle("覆盖原字幕"), action("开始识别"), note = "本地语音识别"),
        ("文字" to "识别歌词") to panel("识别歌词", slider("时间偏移", -2f, 2f, 0f, "s"), action("开始识别"), note = "本地语音识别"),
        ("文字" to "镜头追踪") to panel("镜头追踪", segment("跟踪点", "自动", "手动"), slider("灵敏度", 0f, 100f, 50f), toggle("跟随镜头"), action("开始追踪")),
        ("文字" to "字幕翻译") to panel("字幕翻译", toggle("覆盖原字幕"), action("开始翻译"), note = "翻译模型在本地运行"),
        ("文字" to "文本转语音") to panel("文本转语音", slider("语速", .5f, 2f, 1f, "x"), slider("音调", -12f, 12f, 0f), action("生成语音")),

        ("画中画" to "新增画中画") to panel("新增画中画", action("添加画中画轨道"), note = "从媒体素材中选择要叠加的视频或图片"),
        ("画中画" to "画面") to panel("画面", slider("缩放", .1f, 4f, 1f, "x"), slider("X 位移", -1f, 1f, 0f), slider("Y 位移", -1f, 1f, 0f), slider("旋转", -180f, 180f, 0f, "°"), anchor("锚点")),
        ("画中画" to "混合模式") to NativeEditorFeaturePanelSpec(title = "混合模式", controls = listOf(slider("不透明度", 0f, 100f, 100f, "%")), gridItems = listOf("正常", "滤色", "叠加", "变暗", "强光", "正片叠底", "变亮", "颜色减淡", "颜色加深", "线性加深", "线性减淡", "柔光", "线性光", "点光", "差值", "排除")),
        ("画中画" to "蒙版") to grid("画中画蒙版", listOf("线性", "镜面", "圆形", "矩形", "星形", "爱心"), maskGlyphs = true),

        ("特效" to "画面特效") to grid("画面特效", listOf("故障", "分屏", "镜像", "旋转模糊", "扫描线", "RGB 分离", "闪光", "马赛克"), assets = gridAssets("effect", listOf(13, 14, 15, 16, 17, 18, 29, 30))),
        ("特效" to "人物特效") to grid("人物特效", listOf("抖动", "放大", "边缘检测", "瘦身", "发光轮廓"), assets = gridAssets("effect", listOf(31, 32, 33, 34, 35))),
        ("特效" to "氛围特效") to grid("氛围特效", listOf("雪花", "下雨", "光斑", "老电影", "星光"), assets = gridAssets("effect", listOf(19, 20, 21, 22, 23))),
        ("特效" to "动感特效") to grid("动感特效", listOf("缩放冲击", "甩镜", "变速闪烁", "节奏律动", "运动模糊"), assets = gridAssets("effect", listOf(24, 25, 26, 27, 28))),
        ("特效" to "转换") to panel("转换", slider("X 位移", -10f, 10f, 0f), slider("Y 位移", -10f, 10f, 0f), slider("缩放", 5f, 1000f, 100f, "%"), slider("旋转", -3600f, 3600f, 0f, "°")),
        ("特效" to "超燃预设") to panel("超燃预设", slider("强度", 10f, 100f, 60f, "%"), action("应用预设"), note = "预设名称由引擎动态提供"),

        ("转场" to "预设转场") to grid("预设转场", listOf("交叉溶解", "淡入黑场", "从黑场淡入", "闪白", "左向擦除", "右向擦除", "上滑", "缩放", "硬切", "色彩叠化", "模糊叠化", "拉远", "旋转", "甩镜", "缩放冲击", "波纹", "液化", "鱼眼", "故障扭曲", "RGB 分离", "信号干扰", "数字噪点", "光晕扫过", "镜头光斑", "曝光闪烁", "圆形擦除", "百叶窗", "马赛克分割", "像素化", "粒子消散", "烟雾过渡", "光点聚散", "胶片闪烁", "老电影划痕转场"), assets = gridAssets("transition", (0..33).toList())),
        ("转场" to "自定义关键帧") to panel("自定义转场", slider("时长", .2f, 2f, .5f, "s"), pages = listOf("常规", "曲线"), curve = true),

        ("滤镜" to "滤镜库") to grid("滤镜库", listOf("电影", "复古", "清新", "黑白", "赛博", "日系", "胶片", "暖阳", "冷调", "港风", "高级灰", "奶油", "负片"), assets = gridAssets("filter", (1..13).toList())),
        ("滤镜" to "LUT") to panel("LUT 调色", slider("强度", 0f, 100f, 100f, "%"), pages = listOf("常规", "区间"), curve = true),
        ("滤镜" to "应用到全部") to panel("应用到全部", action("应用当前滤镜到全部片段"), note = "一次性批量操作"),

        ("调节" to "参数调节") to panel("参数调节", slider("亮度", -1f, 1f, 0f), slider("对比度", 0f, 3f, 1f), slider("饱和度", 0f, 3f, 1f), slider("色温", -1f, 1f, 0f), slider("色调", -1f, 1f, 0f), slider("锐化", 0f, 5f, 0f), slider("暗角", 0f, 1f, 0f), slider("颗粒", 0f, 1f, 0f), pages = listOf("常规", "区间"), curve = true, reset = true),
        ("调节" to "重置全部") to panel("重置全部", action("重置全部调节参数"), note = "将八项基础调节恢复为默认值"),

        ("比例" to "9:16") to grid("比例", listOf("9:16", "16:9", "1:1", "3:4", "4:3", "2.35:1")),
        ("比例" to "16:9") to grid("比例", listOf("9:16", "16:9", "1:1", "3:4", "4:3", "2.35:1")),
        ("比例" to "1:1") to grid("比例", listOf("9:16", "16:9", "1:1", "3:4", "4:3", "2.35:1")),
        ("比例" to "3:4") to grid("比例", listOf("9:16", "16:9", "1:1", "3:4", "4:3", "2.35:1")),
        ("比例" to "4:3") to grid("比例", listOf("9:16", "16:9", "1:1", "3:4", "4:3", "2.35:1")),
        ("比例" to "2.35:1") to grid("比例", listOf("9:16", "16:9", "1:1", "3:4", "4:3", "2.35:1")),
        ("比例" to "自定义") to panel("自定义比例", number("宽", "1080", "px"), number("高", "1920", "px")),

        ("背景" to "颜色") to panel("背景颜色", colors("背景色", listOf("#000000", "#FFFFFF", "#232323", "#1B3A46", "#3A2A18", "#2A1B3A")), segment("填充方式", "适应", "拉伸", "填充组合区域"), colors("画布色", listOf("#000000", "#FFFFFF", "#111413", "#202224")), slider("不透明度", 0f, 100f, 100f, "%")),
        ("背景" to "模糊") to panel("背景模糊", slider("模糊", 0f, 100f, 40f)),
        ("背景" to "画布样式") to grid("画布样式", listOf("无", "纸纹", "布纹", "磨砂", "网格", "渐变")),
        ("背景" to "填充") to panel("背景颜色", colors("背景色", listOf("#000000", "#FFFFFF", "#232323", "#1B3A46", "#3A2A18", "#2A1B3A")), segment("填充方式", "适应", "拉伸", "填充组合区域"), colors("画布色", listOf("#000000", "#FFFFFF", "#111413", "#202224")), slider("不透明度", 0f, 100f, 100f, "%")),

        ("蒙版" to "形状") to grid("蒙版形状", listOf("线性", "镜面", "圆形", "矩形", "星形", "爱心"), maskGlyphs = true),
        ("蒙版" to "羽化") to panel("蒙版羽化", slider("羽化", 0f, 100f, 2f, "%"), toggle("反转蒙版")),
        ("蒙版" to "色度键") to panel("色度键", colors("抠像色", listOf("#00FF00", "#00A8FF", "#0000FF", "#FFFFFF")), slider("内阈值", 0f, 1f, .35f), slider("外阈值", 0f, 1f, .55f), slider("溢色抑制", 0f, 1f, .3f), segment("精度", "快速", "标准", "精细"), toggle("启用抠像")),

        ("更多" to "参考仿剪") to panel("参考仿剪", slider("原创度", 0f, 100f, 60f, "%"), action("选择参考视频"), action("开始分析"), note = "分析节奏、转场、字幕样式、调色和构图，不复刻画面内容"),
        ("更多" to "深度图") to panel("深度图", segment("模式", "景深", "人像描边", "背景虚化"), slider("强度", 0f, 100f, 50f), action("生成深度图"), note = "单目深度估计为本地推理"),

        // Native-only L2 entries retained alongside the source-defined legacy inventory.
        ("剪辑" to "变速曲线") to panel("变速曲线", slider("速度", .25f, 4f, 1f, "x"), pages = listOf("预设", "曲线"), curve = true),
        ("剪辑" to "动画") to panel("动画", segment("动画类型", "入场", "出场", "组合"), slider("时长", .1f, 5f, .5f, "s"), action("应用动画")),
        ("剪辑" to "关键帧") to panel("关键帧", action("在当前播放头添加关键帧"), note = "位置、缩放、锚点、旋转和不透明度通道"),
        ("音频" to "降噪") to panel("音频降噪", segment("降噪模式", "自动", "轻度", "中度", "强力"), slider("强度", 0f, 100f, 50f)),
        ("文字" to "自动字幕") to panel("自动字幕", slider("时间偏移", -2f, 2f, 0f, "s"), toggle("覆盖原字幕"), action("开始识别")),
        ("文字" to "字幕") to panel("字幕", textField("字幕内容", "输入字幕…"), slider("字号", 12f, 120f, 48f, "px"), action("添加字幕")),
        ("文字" to "样式") to panel("文字样式", segment("样式", "默认", "粗体", "描边", "阴影"), colors("文字颜色", listOf("#FFFFFF", "#F0A63E", "#E5484D", "#2D8CFF", "#7ED957", "#16171C")), slider("描边", 0f, 10f, 0f, "px")),
        ("文字" to "添加文本") to panel("添加文本", textField("文本内容", "输入文字…"), slider("字号", 12f, 120f, 48f, "px"), action("创建文本")),
        ("画中画" to "位置") to panel("位置", slider("X 位置", -10f, 10f, 0f), slider("Y 位置", -10f, 10f, 0f)),
        ("画中画" to "缩放") to panel("缩放", slider("缩放", .05f, 10f, 1f, "x")),
        ("画中画" to "旋转") to panel("旋转", slider("旋转", -360f, 360f, 0f, "°")),
        ("画中画" to "锚点") to panel("锚点", anchor("锚点")),
        ("特效" to "基础") to panel("基础特效参数", slider("强度", 0f, 100f, 50f, "%"), slider("速度", .1f, 4f, 1f, "x")),
        ("特效" to "曲线") to panel("特效曲线", pages = listOf("曲线", "控制点"), curve = true),
        ("特效" to "LUT") to panel("特效 LUT", slider("强度", 0f, 100f, 100f, "%")),
        ("特效" to "滤镜") to grid("特效滤镜", listOf("电影", "复古", "清新", "黑白", "赛博", "日系", "胶片", "暖阳", "冷调", "港风", "高级灰", "奶油", "负片"), assets = gridAssets("filter", (1..13).toList())),
        ("特效" to "转场") to grid("特效转场", listOf("交叉溶解", "淡入黑场", "从黑场淡入", "闪白", "左向擦除", "右向擦除", "上滑", "缩放", "硬切", "色彩叠化", "模糊叠化", "拉远", "旋转", "甩镜", "缩放冲击", "波纹", "液化", "鱼眼", "故障扭曲", "RGB 分离", "信号干扰", "数字噪点", "光晕扫过", "镜头光斑", "曝光闪烁", "圆形擦除", "百叶窗", "马赛克分割", "像素化", "粒子消散", "烟雾过渡", "光点聚散", "胶片闪烁", "老电影划痕转场"), assets = gridAssets("transition", (0..33).toList())),
        ("特效" to "蒙版") to grid("特效蒙版", listOf("线性", "镜面", "圆形", "矩形", "星形", "爱心"), maskGlyphs = true),
        ("特效" to "视频特效") to grid("视频特效", listOf("故障", "分屏", "镜像", "旋转模糊", "扫描线", "RGB 分离", "闪光", "马赛克"), assets = gridAssets("effect", listOf(13, 14, 15, 16, 17, 18, 29, 30))),
        ("调节" to "基础") to panel("基础调节", slider("曝光", -4f, 4f, 0f), slider("对比度", 0f, 2f, 1f), slider("高光", -1f, 1f, 0f), slider("阴影", -1f, 1f, 0f), slider("饱和度", 0f, 2f, 1f), slider("色温", -1f, 1f, 0f), slider("色调", -1f, 1f, 0f)),
        ("调节" to "曲线") to panel("颜色曲线", segment("通道", "RGB", "红", "绿", "蓝"), pages = listOf("曲线", "控制点"), curve = true),
        ("调节" to "LUT") to panel("调色 LUT", slider("强度", 0f, 100f, 100f, "%"))
    )

    private val panels = entries.toMap()

    fun resolve(tool: String, subTool: String): NativeEditorFeaturePanelSpec? = panels[tool to subTool]

    fun hasCompleteToolbarCoverage(): Boolean =
        NativeEditorToolbarSpec.categories.all { category ->
            category.allSubTools.all { subTool -> resolve(category.name, subTool) != null }
        }
}

@Composable
internal fun NativeEditorFeaturePanel(
    spec: NativeEditorFeaturePanelSpec,
    onDismiss: () -> Unit,
    modifier: Modifier = Modifier
) {
    Column(
        modifier = modifier.fillMaxWidth().heightIn(max = 248.dp)
            .background(Color(0xFF1E2023), RoundedCornerShape(topStart = 14.dp, topEnd = 14.dp))
            .border(1.dp, Color(0xFF303438), RoundedCornerShape(topStart = 14.dp, topEnd = 14.dp))
            .padding(horizontal = 12.dp, vertical = 7.dp)
    ) {
        Box(Modifier.align(Alignment.CenterHorizontally).width(36.dp).height(4.dp)
            .background(Color(0xFF5A6065), RoundedCornerShape(2.dp)))
        Row(Modifier.fillMaxWidth().height(38.dp), verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(36.dp).clickable(onClick = onDismiss), contentAlignment = Alignment.Center) {
                Text("×", color = Color(0xFFE4E8EA), fontSize = 22.sp)
            }
            Text(spec.title, Modifier.weight(1f), color = Color(0xFFF4F5F6), fontSize = 13.sp,
                fontWeight = FontWeight.SemiBold, textAlign = TextAlign.Center)
            if (spec.showReset) {
                Text("重置", color = Color(0xFF9BA3A8), fontSize = 10.sp, modifier = Modifier.width(36.dp), textAlign = TextAlign.Center)
            } else Spacer(Modifier.width(36.dp))
        }
        if (spec.pageNames.isNotEmpty()) {
            Row(Modifier.fillMaxWidth().padding(bottom = 7.dp)
                .background(Color(0xFF292D31), RoundedCornerShape(9.dp)).padding(3.dp),
                horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                spec.pageNames.forEachIndexed { index, name ->
                    Box(Modifier.weight(1f).height(29.dp)
                        .background(if (index == 0) Color(0xFF3B4045) else Color.Transparent, RoundedCornerShape(7.dp)),
                        contentAlignment = Alignment.Center) {
                        Text(name, color = if (index == 0) Color.White else Color(0xFF9BA3A8), fontSize = 11.sp)
                    }
                }
            }
        }
        Column(Modifier.fillMaxWidth().heightIn(max = 184.dp).verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(4.dp)) {
            if (spec.gridItems.isEmpty() && spec.controls.isEmpty()) {
                Column(
                    Modifier.fillMaxWidth().height(92.dp).background(Color(0xFF24282C), RoundedCornerShape(9.dp))
                        .padding(10.dp),
                    verticalArrangement = Arrangement.Center,
                    horizontalAlignment = Alignment.CenterHorizontally
                ) {
                    Text(if (spec.title.contains("模板")) "模板列表" else "暂无可用内容",
                        color = Color(0xFFDDE2E5), fontSize = 12.sp, fontWeight = FontWeight.Medium)
                    spec.note?.let { Text(it, color = Color(0xFF81898E), fontSize = 9.sp, textAlign = TextAlign.Center) }
                }
            } else {
                if (spec.gridItems.isNotEmpty()) NativeFeatureGrid(spec.gridItems, spec.gridAssetPaths, spec.maskGlyphs)
                spec.controls.forEach { NativeFeatureControl(it) }
                if (spec.showCurve) NativeFeatureCurvePreview()
                spec.note?.let {
                    Text(it, color = Color(0xFF81898E), fontSize = 9.sp, lineHeight = 13.sp,
                        modifier = Modifier.padding(horizontal = 2.dp, vertical = 4.dp))
                }
            }
        }
    }
}

@Composable
private fun NativeFeatureGrid(items: List<String>, assetPaths: List<String>, maskGlyphs: Boolean) {
    val context = LocalContext.current
    items.chunked(5).forEach { rowItems ->
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            rowItems.forEach { item ->
                val itemIndex = (items.indexOf(item)).coerceAtLeast(0)
                val assetPath = assetPaths.getOrNull(itemIndex)
                val bitmap by produceState<Bitmap?>(initialValue = null, key1 = assetPath) {
                    value = assetPath?.let { path ->
                        withContext(Dispatchers.IO) {
                            runCatching { context.assets.open(path).use { input -> BitmapFactory.decodeStream(input) } }.getOrNull()
                        }
                    }
                }
                Column(Modifier.weight(1f).border(1.dp, Color(0xFF34393D), RoundedCornerShape(9.dp))
                    .background(Color(0xFF24282C), RoundedCornerShape(9.dp)).padding(4.dp),
                    horizontalAlignment = Alignment.CenterHorizontally) {
                    Box(Modifier.fillMaxWidth().aspectRatio(1f).background(Color(0xFF30363B), RoundedCornerShape(6.dp)),
                        contentAlignment = Alignment.Center) {
                        when {
                            bitmap != null -> Image(bitmap!!.asImageBitmap(), contentDescription = item,
                                modifier = Modifier.fillMaxWidth().aspectRatio(1f), contentScale = ContentScale.Crop)
                            maskGlyphs -> NativeMaskPresetGlyph(item)
                            else -> Text(item.take(2), color = Color(0xFFB9C0C4), fontSize = 11.sp, fontWeight = FontWeight.Medium)
                        }
                    }
                    Text(item, color = Color(0xFFB5BDC1), fontSize = 9.sp, maxLines = 1, textAlign = TextAlign.Center,
                        modifier = Modifier.padding(top = 4.dp))
                }
            }
            repeat(5 - rowItems.size) { Spacer(Modifier.weight(1f)) }
        }
    }
}


@Composable
private fun NativeMaskPresetGlyph(name: String) {
    val resource = when (name) {
        "线性" -> R.drawable.ic_mask_preset_linear
        "镜面" -> R.drawable.ic_mask_preset_mirror
        "圆形" -> R.drawable.ic_mask_preset_circle
        "矩形" -> R.drawable.ic_mask_preset_rect
        "星形" -> R.drawable.ic_mask_preset_star
        "爱心" -> R.drawable.ic_mask_preset_heart
        else -> R.drawable.ic_mask_preset_rect
    }
    Image(painterResource(resource), contentDescription = name, modifier = Modifier.size(38.dp))
}

@Composable
private fun NativeFeatureControl(control: NativeFeatureControlSpec) {
    when (control.kind) {
        NativeFeatureControlKind.SLIDER -> Row(Modifier.fillMaxWidth().height(38.dp),
            verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(7.dp)) {
            Text(control.label, color = Color(0xFFADB5BA), fontSize = 10.sp, modifier = Modifier.width(48.dp), maxLines = 1)
            Slider(value = control.value.coerceIn(control.min, control.max), onValueChange = {},
                valueRange = control.min..control.max, enabled = false, modifier = Modifier.weight(1f))
            Text("${control.value}${control.unit}", color = Color(0xFFE1E5E7), fontSize = 10.sp,
                modifier = Modifier.width(52.dp), textAlign = TextAlign.Center)
        }
        NativeFeatureControlKind.SWITCH -> Row(Modifier.fillMaxWidth().height(34.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(control.label, color = Color(0xFFD8DDE0), fontSize = 11.sp, modifier = Modifier.weight(1f))
            Switch(checked = false, onCheckedChange = {}, enabled = false)
        }
        NativeFeatureControlKind.SEGMENT -> Column(Modifier.fillMaxWidth().padding(vertical = 3.dp)) {
            Text(control.label, color = Color(0xFFADB5BA), fontSize = 10.sp, modifier = Modifier.padding(bottom = 5.dp))
            Row(Modifier.fillMaxWidth().background(Color(0xFF292D31), RoundedCornerShape(8.dp)).padding(3.dp),
                horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                control.options.forEachIndexed { index, option ->
                    Box(Modifier.weight(1f).height(26.dp)
                        .background(if (index == 0) Color(0xFF3B4045) else Color.Transparent, RoundedCornerShape(6.dp)),
                        contentAlignment = Alignment.Center) {
                        Text(option, color = if (index == 0) Color.White else Color(0xFF9BA3A8), fontSize = 9.sp, maxLines = 1)
                    }
                }
            }
        }
        NativeFeatureControlKind.COLOR -> Row(Modifier.fillMaxWidth().height(38.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(control.label, color = Color(0xFFADB5BA), fontSize = 10.sp, modifier = Modifier.width(62.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(7.dp)) {
                control.options.forEachIndexed { index, value ->
                    val swatch = runCatching { Color(android.graphics.Color.parseColor(value)) }.getOrDefault(Color.White)
                    Box(Modifier.size(21.dp).background(swatch, CircleShape)
                        .border(if (index == 0) 1.5.dp else .5.dp, if (index == 0) Color.White else Color(0xFF555D62), CircleShape))
                }
            }
        }
        NativeFeatureControlKind.NUMBER -> Row(Modifier.fillMaxWidth().height(36.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(control.label, color = Color(0xFFADB5BA), fontSize = 10.sp, modifier = Modifier.weight(1f))
            Box(Modifier.width(76.dp).height(27.dp).border(1.dp, Color(0xFF3A4044), RoundedCornerShape(6.dp)),
                contentAlignment = Alignment.Center) {
                Text("${control.hint ?: "—"} ${control.unit}".trim(), color = Color(0xFFE1E5E7), fontSize = 10.sp)
            }
        }
        NativeFeatureControlKind.TEXT -> Column(Modifier.fillMaxWidth().padding(vertical = 3.dp)) {
            Text(control.label, color = Color(0xFFADB5BA), fontSize = 10.sp)
            Box(Modifier.fillMaxWidth().height(52.dp).padding(top = 5.dp)
                .background(Color(0xFF151719), RoundedCornerShape(7.dp))
                .border(1.dp, Color(0xFF353B40), RoundedCornerShape(7.dp)).padding(8.dp)) {
                Text(control.hint ?: "", color = Color(0xFF70797E), fontSize = 10.sp)
            }
        }
        NativeFeatureControlKind.ACTION -> TextButton(onClick = {}, enabled = false,
            modifier = Modifier.fillMaxWidth().height(34.dp).border(1.dp, Color(0xFF3A4044), RoundedCornerShape(8.dp))) {
            Text(control.label, color = Color(0xFF8C959A), fontSize = 11.sp)
        }
        NativeFeatureControlKind.ANCHOR -> Row(
            Modifier.fillMaxWidth().padding(vertical = 4.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(control.label, color = Color(0xFFADB5BA), fontSize = 10.sp, modifier = Modifier.width(48.dp))
            Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                listOf(listOf("↖", "↑", "↗"), listOf("←", "●", "→"), listOf("↙", "↓", "↘")).forEach { row ->
                    Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                        row.forEach { glyph ->
                            Box(
                                Modifier.size(25.dp).background(
                                    if (glyph == "●") Color(0xFF444B50) else Color(0xFF292D31),
                                    RoundedCornerShape(5.dp)
                                ),
                                contentAlignment = Alignment.Center
                            ) {
                                Text(glyph, color = Color(0xFFCAD1D5), fontSize = 11.sp)
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun NativeFeatureCurvePreview() {
    Column(Modifier.fillMaxWidth().padding(top = 4.dp)) {
        Canvas(Modifier.fillMaxWidth().height(112.dp).background(Color(0xFF111315), RoundedCornerShape(9.dp))) {
            val path = Path().apply {
                moveTo(8f, size.height - 8f)
                cubicTo(size.width * .24f, size.height * .78f, size.width * .72f, size.height * .22f, size.width - 8f, 8f)
            }
            drawPath(path, Color(0xFFD5DADD), style = Stroke(width = 2.dp.toPx()))
            drawLine(Color(0xFF343A3F), Offset(0f, size.height / 2f), Offset(size.width, size.height / 2f), 1.dp.toPx())
        }
        Row(Modifier.fillMaxWidth().padding(horizontal = 2.dp, vertical = 4.dp), horizontalArrangement = Arrangement.SpaceBetween) {
            Text("0", color = Color(0xFF778187), fontSize = 9.sp)
            Text("时间", color = Color(0xFF778187), fontSize = 9.sp)
            Text("100%", color = Color(0xFF778187), fontSize = 9.sp)
        }
    }
}
