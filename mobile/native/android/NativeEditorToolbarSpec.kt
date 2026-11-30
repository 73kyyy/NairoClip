package com.nairoclip.app

/**
 * Stable native editor toolbar inventory.
 *
 * Labels/order mirror mobile/assets/editor.js. actionIds retain the legacy
 * dispatch identifiers so UI presentation never becomes the business key.
 * A listed ID is an inventory mapping only; execution availability is defined
 * separately by the Host/command coverage audit.
 */
internal object NativeEditorToolbarSpec {
    data class Category(
        val id: String,
        val name: String,
        val iconId: String,
        val subTools: List<String>,
        val actionIds: List<String>
    ) {
        init {
            require(subTools.size == actionIds.size) {
                "Every editor subtool must have exactly one stable action ID"
            }
            require(actionIds.distinct().size == actionIds.size) {
                "Editor subtool action IDs must be unique within a category"
            }
        }
    }

    val categories: List<Category> = listOf(
        Category("clip", "剪辑", "i-clip",
            listOf("分割", "变速", "补帧", "音量", "删除", "复制", "倒放", "定格", "降噪", "不透明度", "波纹删除", "启用/停用", "场景检测"),
            listOf("split", "speed", "interp", "volume", "delete", "copy", "reverse", "freeze", "denoise", "opacity", "ripple", "toggle", "scene")),
        Category("tmpl", "模板", "i-auto",
            listOf("模板库", "一键套用", "AI 剪辑"),
            listOf("tmpllist", "tmplauto", "aiedit")),
        Category("audio", "音频", "i-audio",
            listOf("音乐", "音效", "提取音乐", "录音", "淡化", "人声分离"),
            listOf("music", "sfx", "extract", "record", "fade", "stem")),
        Category("text", "文字", "i-text",
            listOf("新建文本", "识别字幕", "识别歌词", "镜头追踪", "字幕翻译", "文本转语音"),
            listOf("newtext", "subtitle", "lyrics", "ctrack", "translate", "tts")),
        Category("pip", "画中画", "i-pip",
            listOf("新增画中画", "画面", "混合模式", "蒙版"),
            listOf("pipadd", "piptransform", "pipmix", "pipmask")),
        Category("fx", "特效", "i-fx",
            listOf("画面特效", "人物特效", "氛围特效", "动感特效", "转换", "超燃预设"),
            listOf("fxscreen", "fxperson", "fxatmo", "fxmotion", "xform", "surge")),
        Category("trans", "转场", "i-trans",
            listOf("预设转场", "自定义关键帧"),
            listOf("transpreset", "transkf")),
        Category("filter", "滤镜", "i-filter",
            listOf("滤镜库", "LUT", "应用到全部"),
            listOf("filterall", "lut", "filterall2")),
        Category("adjust", "调节", "i-adjust",
            listOf("参数调节", "重置全部"),
            listOf("adj", "reset")),
        Category("ratio", "比例", "i-ratio",
            listOf("9:16", "16:9", "1:1", "3:4", "4:3", "2.35:1", "自定义"),
            listOf("ratio916", "ratio169", "ratio11", "ratio34", "ratio43", "ratio235", "ratiocustom")),
        Category("bg", "背景", "i-bg",
            listOf("颜色", "模糊", "画布样式", "填充"),
            listOf("bgcolor", "bgblur", "bgstyle", "bgfill")),
        Category("mask", "蒙版", "i-mask",
            listOf("形状", "羽化", "色度键"),
            listOf("maskshape", "maskfeather", "chroma")),
        Category("ai", "更多", "i-ai",
            listOf("参考仿剪", "深度图"),
            listOf("refclip", "depth"))
    )

    fun nextExpandedTool(current: String?, clicked: String): String? =
        if (current == clicked) null else clicked

    val categoryNames: List<String> = categories.map { it.name }
}
