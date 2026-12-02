package com.nairoclip.app

import kotlin.math.roundToInt

/** Source-compatible project canvas presets used by the legacy editor. */
internal object NativeCanvasRatioSpec {
    data class Size(val width: Int, val height: Int)

    private val ratios = linkedMapOf(
        "9:16" to (9 to 16),
        "16:9" to (16 to 9),
        "1:1" to (1 to 1),
        "3:4" to (3 to 4),
        "4:3" to (4 to 3),
        "2.35:1" to (235 to 100)
    )

    fun preset(label: String, width: Int = 1080): Size? {
        if (width !in 16..8192) return null
        val ratio = ratios[label] ?: return null
        val height = (width.toDouble() * ratio.second.toDouble() / ratio.first.toDouble())
            .roundToInt()
        return custom(width, height)
    }

    fun custom(width: Int, height: Int): Size? =
        if (width in 16..8192 && height in 16..8192) Size(width, height) else null

    fun presetLabels(): List<String> = ratios.keys.toList()
}
