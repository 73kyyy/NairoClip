package com.nairoclip.app

/**
 * Source-of-truth presentation inventory for the native editor's first and
 * second toolbar levels. Labels and ordering mirror mobile/assets/editor.js
 * (L1/L2). Keep this as data so parity can be unit-tested without Compose.
 */
internal object NativeEditorToolbarSpec {
    data class Category(
        val id: String,
        val name: String,
        val iconId: String,
        val subTools: List<String>,
        val nativeSubTools: List<String> = emptyList()
    ) {
        val allSubTools: List<String> get() = subTools + nativeSubTools
    }


    // Level-1 and level-2 tools share one geometry contract. Keep visual
    // dimensions identical so inline expansion does not change button rhythm.
    const val ITEM_WIDTH_DP = 54
    const val ICON_SIZE_DP = 22
    const val ITEM_VERTICAL_PADDING_DP = 7
    const val ICON_LABEL_SPACING_DP = 5
    const val ROW_ITEM_SPACING_DP = 7
    const val ROW_HORIZONTAL_PADDING_DP = 8
    const val LABEL_FONT_SP = 9

    val categories: List<Category> = listOf(
        Category("clip", "剪辑", "i-clip", listOf("分割", "变速", "补帧", "音量", "删除", "复制", "倒放", "定格", "降噪", "不透明度", "波纹删除", "启用/停用", "场景检测"), listOf("变速曲线", "动画", "关键帧")),
        Category("tmpl", "模板", "i-auto", listOf("模板库", "一键套用", "AI 剪辑")),
        Category("audio", "音频", "i-audio", listOf("音乐", "音效", "提取音乐", "录音", "淡化", "人声分离"), listOf("降噪")),
        Category("text", "文字", "i-text", listOf("新建文本", "识别字幕", "识别歌词", "镜头追踪", "字幕翻译", "文本转语音"), listOf("自动字幕", "字幕", "样式", "添加文本")),
        Category("pip", "画中画", "i-pip", listOf("新增画中画", "画面", "混合模式", "蒙版"), listOf("位置", "缩放", "旋转", "锚点")),
        Category("fx", "特效", "i-fx", listOf("画面特效", "人物特效", "氛围特效", "动感特效", "转换", "超燃预设"), listOf("基础", "曲线", "LUT", "滤镜", "转场", "蒙版", "视频特效")),
        Category("trans", "转场", "i-trans", listOf("预设转场", "自定义关键帧")),
        Category("filter", "滤镜", "i-filter", listOf("滤镜库", "LUT", "应用到全部")),
        Category("adjust", "调节", "i-adjust", listOf("参数调节", "重置全部"), listOf("基础", "曲线", "LUT")),
        Category("ratio", "比例", "i-ratio", listOf("9:16", "16:9", "1:1", "3:4", "4:3", "2.35:1", "自定义")),
        Category("bg", "背景", "i-bg", listOf("颜色", "模糊", "画布样式", "填充")),
        Category("mask", "蒙版", "i-mask", listOf("形状", "羽化", "色度键")),
        Category("ai", "更多", "i-ai", listOf("参考仿剪", "深度图"))
    )

    fun nextExpandedTool(current: String?, clicked: String): String? =
        if (current == clicked) null else clicked

    val categoryNames: List<String> = categories.map { it.name }
    val allSecondLevelActions: List<String> = categories.flatMap { it.allSubTools }

    /**
     * Native vector asset mapping for every source-defined L2 action.
     * The second-level toolbar must use the repository's outline icon assets,
     * never a text initial or an emoji placeholder.
     */
    fun subToolIcon(name: String): Int = when (name) {
        "分割" -> R.drawable.ic_editor_scissors
        "变速" -> R.drawable.ic_editor_ratio
        "补帧" -> R.drawable.ic_editor_auto
        "音量" -> R.drawable.ic_editor_speaker
        "删除", "波纹删除" -> R.drawable.ic_editor_trash
        "复制", "应用到全部" -> R.drawable.ic_editor_image
        "倒放" -> R.drawable.ic_editor_prev
        "定格" -> R.drawable.ic_editor_pause
        "降噪" -> R.drawable.ic_editor_speaker_off
        "不透明度", "启用/停用" -> R.drawable.ic_editor_eye
        "场景检测" -> R.drawable.ic_editor_auto
        "变速曲线", "动画", "关键帧", "自定义关键帧" -> R.drawable.ic_editor_keyframes
        "降噪" -> R.drawable.ic_editor_speaker_off
        "自动字幕", "字幕", "样式", "添加文本" -> R.drawable.ic_editor_text
        "位置", "缩放", "旋转" -> R.drawable.ic_editor_fullscreen
        "锚点", "蒙版" -> R.drawable.ic_editor_mask
        "基础", "曲线" -> R.drawable.ic_editor_adjust
        "LUT", "滤镜" -> R.drawable.ic_editor_filter
        "转场" -> R.drawable.ic_editor_trans
        "视频特效" -> R.drawable.ic_editor_fx
        "模板库", "一键套用" -> R.drawable.ic_editor_auto
        "AI 剪辑", "参考仿剪" -> R.drawable.ic_editor_ai
        "音乐", "音效", "提取音乐", "录音", "人声分离", "文本转语音" -> R.drawable.ic_editor_audio
        "淡化" -> R.drawable.ic_editor_speaker
        "新建文本", "识别字幕", "识别歌词", "字幕翻译" -> R.drawable.ic_editor_text
        "镜头追踪", "自定义关键帧" -> R.drawable.ic_editor_keyframes
        "新增画中画", "混合模式" -> R.drawable.ic_editor_pip
        "画面" -> R.drawable.ic_editor_fullscreen
        "蒙版", "色度键" -> R.drawable.ic_editor_mask
        "画面特效", "人物特效", "氛围特效", "动感特效", "超燃预设" -> R.drawable.ic_editor_fx
        "转换" -> R.drawable.ic_editor_fullscreen
        "预设转场" -> R.drawable.ic_editor_trans
        "滤镜库", "LUT" -> R.drawable.ic_editor_filter
        "参数调节", "羽化", "自定义" -> R.drawable.ic_editor_adjust
        "重置全部" -> R.drawable.ic_editor_undo
        "9:16", "16:9", "1:1", "3:4", "4:3", "2.35:1" -> R.drawable.ic_editor_ratio
        "颜色", "模糊", "画布样式", "填充", "深度图" -> R.drawable.ic_editor_bg
        else -> R.drawable.ic_editor_clip
    }
}
