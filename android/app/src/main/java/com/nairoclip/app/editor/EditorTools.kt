package com.nairoclip.app.editor

data class EditorTool(val id: String, val label: String, val icon: String)
data class EditorCategory(val id: String, val label: String, val icon: String, val tools: List<EditorTool>)

// Matches the audited L1/L2 inventory. Availability is separate from the inventory.
val editorCategories = listOf(
    EditorCategory("clip", "剪辑", "i-clip", listOf(
        EditorTool("split", "分割", "i-split"), EditorTool("speed", "变速", "i-speed"),
        EditorTool("interp", "补帧", "i-speed"), EditorTool("volume", "音量", "i-volume"),
        EditorTool("delete", "删除", "i-trash"), EditorTool("copy", "复制", "i-copy"),
        EditorTool("reverse", "倒放", "i-reverse"), EditorTool("freeze", "定格", "i-freeze"),
        EditorTool("denoise", "降噪", "i-denoise"), EditorTool("opacity", "不透明度", "i-opacity"),
        EditorTool("ripple", "波纹删除", "i-trash"), EditorTool("toggle", "启用/停用", "i-eye"),
        EditorTool("scene", "场景检测", "i-clap"))),
    EditorCategory("tmpl", "模板", "i-auto", listOf(
        EditorTool("tmpllist", "模板库", "i-auto"), EditorTool("tmplauto", "一键套用", "i-bolt"),
        EditorTool("aiedit", "AI 剪辑", "i-auto"))),
    EditorCategory("audio", "音频", "i-audio", listOf(
        EditorTool("music", "音乐", "i-note"), EditorTool("sfx", "音效", "i-bell"),
        EditorTool("extract", "提取音乐", "i-music-in"), EditorTool("record", "录音", "i-mic"),
        EditorTool("fade", "淡化", "i-fade"), EditorTool("stem", "人声分离", "i-split-audio"))),
    EditorCategory("text", "文字", "i-text", listOf(
        EditorTool("newtext", "新建文本", "i-text-add"), EditorTool("subtitle", "识别字幕", "i-caption"),
        EditorTool("lyrics", "识别歌词", "i-lyrics"), EditorTool("ctrack", "镜头追踪", "i-track"),
        EditorTool("translate", "字幕翻译", "i-translate"), EditorTool("tts", "文本转语音", "i-tts"))),
    EditorCategory("pip", "画中画", "i-pip", listOf(
        EditorTool("pipadd", "新增画中画", "i-pip-add"), EditorTool("piptransform", "画面", "i-expand"),
        EditorTool("pipmix", "混合模式", "i-layers"), EditorTool("pipmask", "蒙版", "i-mask"))),
    EditorCategory("fx", "特效", "i-fx", listOf(
        EditorTool("fxscreen", "画面特效", "i-fx"), EditorTool("fxperson", "人物特效", "i-person"),
        EditorTool("fxatmo", "氛围特效", "i-bolt"), EditorTool("fxmotion", "动感特效", "i-anim"),
        EditorTool("xform", "转换", "i-xform"), EditorTool("surge", "超燃预设", "i-bolt"))),
    EditorCategory("trans", "转场", "i-trans", listOf(
        EditorTool("transpreset", "预设转场", "i-trans"), EditorTool("transkf", "自定义关键帧", "i-key"))),
    EditorCategory("filter", "滤镜", "i-filter", listOf(
        EditorTool("filterall", "滤镜库", "i-filter"), EditorTool("lut", "LUT", "i-adjust"),
        EditorTool("filterall2", "应用到全部", "i-copy"))),
    EditorCategory("adjust", "调节", "i-adjust", listOf(
        EditorTool("adj", "参数调节", "i-adjust"), EditorTool("reset", "重置全部", "i-reset"))),
    EditorCategory("ratio", "比例", "i-ratio", listOf(
        EditorTool("ratio916", "9:16", "i-ratio"), EditorTool("ratio169", "16:9", "i-ratio"),
        EditorTool("ratio11", "1:1", "i-ratio"), EditorTool("ratio34", "3:4", "i-ratio"),
        EditorTool("ratio43", "4:3", "i-ratio"), EditorTool("ratio235", "2.35:1", "i-ratio"),
        EditorTool("ratiocustom", "自定义", "i-adjust"))),
    EditorCategory("bg", "背景", "i-bg", listOf(
        EditorTool("bgcolor", "颜色", "i-palette"), EditorTool("bgblur", "模糊", "i-bg"),
        EditorTool("bgstyle", "画布样式", "i-layers"), EditorTool("bgfill", "填充", "i-bg"))),
    EditorCategory("mask", "蒙版", "i-mask", listOf(
        EditorTool("maskshape", "形状", "i-mask"), EditorTool("maskfeather", "羽化", "i-adjust"),
        EditorTool("chroma", "色度键", "i-palette"))),
    EditorCategory("ai", "更多", "i-ai", listOf(
        EditorTool("refclip", "参考仿剪", "i-ai"), EditorTool("depth", "深度图", "i-layers")))
)
