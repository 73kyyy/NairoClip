package com.nairoclip.app.editor

data class EditorTool(val id: String, val label: String, val icon: String)
data class EditorCategory(val id: String, val label: String, val icon: String, val tools: List<EditorTool>)

// Matches the audited L1/L2 inventory. Availability is separate from the inventory.
val editorCategories = listOf(
    EditorCategory("clip", "剪辑", "cut", listOf(
        EditorTool("split", "分割", "cut"), EditorTool("speed", "变速", "speed"),
        EditorTool("interp", "补帧", "speed"), EditorTool("volume", "音量", "audio"),
        EditorTool("delete", "删除", "delete"), EditorTool("copy", "复制", "copy"),
        EditorTool("reverse", "倒放", "undo"), EditorTool("freeze", "定格", "image"),
        EditorTool("denoise", "降噪", "audio"), EditorTool("opacity", "不透明度", "layers"),
        EditorTool("ripple", "波纹删除", "delete"), EditorTool("toggle", "启用/停用", "eye"),
        EditorTool("scene", "场景检测", "movie"))),
    EditorCategory("tmpl", "模板", "movie", listOf(
        EditorTool("tmpllist", "模板库", "movie"), EditorTool("tmplauto", "一键套用", "spark"),
        EditorTool("aiedit", "AI 剪辑", "spark"))),
    EditorCategory("audio", "音频", "audio", listOf(
        EditorTool("music", "音乐", "audio"), EditorTool("sfx", "音效", "audio"),
        EditorTool("extract", "提取音乐", "audio"), EditorTool("record", "录音", "mic"),
        EditorTool("fade", "淡化", "adjust"), EditorTool("stem", "人声分离", "audio"))),
    EditorCategory("text", "文字", "text", listOf(
        EditorTool("newtext", "新建文本", "text"), EditorTool("subtitle", "识别字幕", "text"),
        EditorTool("lyrics", "识别歌词", "text"), EditorTool("ctrack", "镜头追踪", "move"),
        EditorTool("translate", "字幕翻译", "text"), EditorTool("tts", "文本转语音", "audio"))),
    EditorCategory("pip", "画中画", "layers", listOf(
        EditorTool("pipadd", "新增画中画", "add"), EditorTool("piptransform", "画面", "expand"),
        EditorTool("pipmix", "混合模式", "layers"), EditorTool("pipmask", "蒙版", "mask"))),
    EditorCategory("fx", "特效", "spark", listOf(
        EditorTool("fxscreen", "画面特效", "spark"), EditorTool("fxperson", "人物特效", "person"),
        EditorTool("fxatmo", "氛围特效", "spark"), EditorTool("fxmotion", "动感特效", "speed"),
        EditorTool("xform", "转换", "move"), EditorTool("surge", "超燃预设", "spark"))),
    EditorCategory("trans", "转场", "transition", listOf(
        EditorTool("transpreset", "预设转场", "transition"), EditorTool("transkf", "自定义关键帧", "key"))),
    EditorCategory("filter", "滤镜", "filter", listOf(
        EditorTool("filterall", "滤镜库", "filter"), EditorTool("lut", "LUT", "adjust"),
        EditorTool("filterall2", "应用到全部", "copy"))),
    EditorCategory("adjust", "调节", "adjust", listOf(
        EditorTool("adj", "参数调节", "adjust"), EditorTool("reset", "重置全部", "undo"))),
    EditorCategory("ratio", "比例", "ratio", listOf(
        EditorTool("ratio916", "9:16", "ratio"), EditorTool("ratio169", "16:9", "ratio"),
        EditorTool("ratio11", "1:1", "ratio"), EditorTool("ratio34", "3:4", "ratio"),
        EditorTool("ratio43", "4:3", "ratio"), EditorTool("ratio235", "2.35:1", "ratio"),
        EditorTool("ratiocustom", "自定义", "adjust"))),
    EditorCategory("bg", "背景", "image", listOf(
        EditorTool("bgcolor", "颜色", "color"), EditorTool("bgblur", "模糊", "image"),
        EditorTool("bgstyle", "画布样式", "layers"), EditorTool("bgfill", "填充", "color"))),
    EditorCategory("mask", "蒙版", "mask", listOf(
        EditorTool("maskshape", "形状", "mask"), EditorTool("maskfeather", "羽化", "adjust"),
        EditorTool("chroma", "色度键", "color"))),
    EditorCategory("ai", "更多", "more", listOf(
        EditorTool("refclip", "参考仿剪", "spark"), EditorTool("depth", "深度图", "layers")))
)
