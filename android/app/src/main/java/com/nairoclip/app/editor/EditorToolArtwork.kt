package com.nairoclip.app.editor

import androidx.compose.ui.graphics.vector.ImageVector

// Original SVG artwork, converted to native paths without loading the legacy sprite at runtime.
private val toolArtwork by lazy {
    mapOf(
        "i-adjust" to EditorArtwork.line("i-adjust",
            "M4 6.6h16M4 12h16M4 17.4h16" +
            "M11 6.6a2 2 0 1 1 -4 0a2 2 0 1 1 4 0z" +
            "M17 12a2 2 0 1 1 -4 0a2 2 0 1 1 4 0z" +
            "M10 17.4a2 2 0 1 1 -4 0a2 2 0 1 1 4 0z"),
        "i-ai" to EditorArtwork.line("i-ai",
            "M7.2 6.4h9.6a3 3 0 0 1 3 3v6.4a3 3 0 0 1 -3 3h-9.6a3 3 0 0 1 -3 -3v-6.4a3 3 0 0 1 3 -3z" +
            "M12 3.2v3.2" +
            "M13.1 2.6a1.1 1.1 0 1 1 -2.2 0a1.1 1.1 0 1 1 2.2 0z" +
            "M10.1 12a1.1 1.1 0 1 1 -2.2 0a1.1 1.1 0 1 1 2.2 0z" +
            "M16.1 12a1.1 1.1 0 1 1 -2.2 0a1.1 1.1 0 1 1 2.2 0z" +
            "M9.6 15.8h4.8"),
        "i-audio" to EditorArtwork.Audio,
        "i-auto" to EditorArtwork.Template,
        "i-bell" to EditorArtwork.line("i-bell",
            "M8 16.6V11a4 4 0 0 1 8 0v5.6l1.6 2H6.4z" +
            "M10.4 18.6a1.8 1.8 0 0 0 3.2 0"),
        "i-bg" to EditorArtwork.line("i-bg",
            "M5.4 4.6h13.2a2 2 0 0 1 2 2v10.8a2 2 0 0 1 -2 2h-13.2a2 2 0 0 1 -2 -2v-10.8a2 2 0 0 1 2 -2z" +
            "M3.4 15.4l4.2-4.2 3.4 3.4 2.6-2.4 5.2 5.2" +
            "M9.8 9a1.4 1.4 0 1 1 -2.8 0a1.4 1.4 0 1 1 2.8 0z"),
        "i-bolt" to EditorArtwork.line("i-bolt",
            "M13.4 3.4 6.6 13.2h4.4l-1 7.4 7.2-10h-4.6z"),
        "i-caption" to EditorArtwork.line("i-caption",
            "M5.8 5.6h12.4a2.4 2.4 0 0 1 2.4 2.4v8a2.4 2.4 0 0 1 -2.4 2.4h-12.4a2.4 2.4 0 0 1 -2.4 -2.4v-8a2.4 2.4 0 0 1 2.4 -2.4z" +
            "M7 11.4h4.6M13.4 11.4h3.6M7 14.4h3.4M11.4 14.4h5.6"),
        "i-check" to EditorArtwork.line("i-check",
            "M5 12.6l4.6 4.6L19 6.6"),
        "i-chevron" to EditorArtwork.line("i-chevron",
            "M14.4 5.6 8 12l6.4 6.4"),
        "i-clap" to EditorArtwork.line("i-clap",
            "M3.8 9.8h16.4v7.6a2 2 0 0 1-2 2H5.8a2 2 0 0 1-2-2z" +
            "M3.8 9.8 5.2 5.6a1.2 1.2 0 0 1 1.5-.8l10.4 3.3a1.2 1.2 0 0 1 .8 1.5l-.3 1.2" +
            "M8.6 6.6 10.4 9.8M12.8 7.8l1.8 3.2"),
        "i-clip" to EditorArtwork.Clip,
        "i-close" to EditorArtwork.line("i-close",
            "M6 6l12 12M18 6 6 18"),
        "i-copy" to EditorArtwork.line("i-copy",
            "M10.6 8.6h7a2 2 0 0 1 2 2v7a2 2 0 0 1 -2 2h-7a2 2 0 0 1 -2 -2v-7a2 2 0 0 1 2 -2z" +
            "M15.4 8.6V6.4a2 2 0 0 0-2-2H6.4a2 2 0 0 0-2 2v7a2 2 0 0 0 2 2h2.2"),
        "i-denoise" to EditorArtwork.line("i-denoise",
            "M3.4 12h2.2l1.6-4.4L10 17l2.2-9.4L14.6 12h2.4l1.4-2.6L20.6 12"),
        "i-expand" to EditorArtwork.Expand,
        "i-eye" to EditorArtwork.line("i-eye",
            "M2.6 12S6 6.2 12 6.2 21.4 12 21.4 12 18 17.8 12 17.8 2.6 12 2.6 12z" +
            "M14.8 12a2.8 2.8 0 1 1 -5.6 0a2.8 2.8 0 1 1 5.6 0z"),
        "i-eye-off" to EditorArtwork.line("i-eye-off",
            "M4 4l16 16" +
            "M9.4 6.6A9.2 9.2 0 0 1 12 6.2c6 0 9.4 5.8 9.4 5.8a15 15 0 0 1-3 3.6" +
            "M6.4 8.2A15.4 15.4 0 0 0 2.6 12S6 17.8 12 17.8a9.6 9.6 0 0 0 3.4-.6"),
        "i-fade" to EditorArtwork.line("i-fade",
            "M3.6 17.4 12 6.6l8.4 10.8" +
            "M3.6 20.4h16.8"),
        "i-filter" to EditorArtwork.Filter,
        "i-freeze" to EditorArtwork.line("i-freeze",
            "M5.4 5.6h13.2a2 2 0 0 1 2 2v8.8a2 2 0 0 1 -2 2h-13.2a2 2 0 0 1 -2 -2v-8.8a2 2 0 0 1 2 -2z" +
            "M9.4 5.6v12.8M14.6 5.6v12.8"),
        "i-fx" to EditorArtwork.Effects,
        "i-key" to EditorArtwork.line("i-key",
            "M12.6 14.8a3.2 3.2 0 1 1 -6.4 0a3.2 3.2 0 1 1 6.4 0z" +
            "M11.7 12.4 17.8 6.3M15.4 8.6l1.7 1.7" +
            "M18.6 12.8l.6 1.7 1.7.6-1.7.6-.6 1.7-.6-1.7-1.7-.6 1.7-.6z"),
        "i-layers" to EditorArtwork.line("i-layers",
            "M12 3.6 3.8 8.2 12 12.8l8.2-4.6z" +
            "M3.8 12.4 12 17l8.2-4.6"),
        "i-lock" to EditorArtwork.line("i-lock",
            "M7 10.4h10a2 2 0 0 1 2 2v5.4a2 2 0 0 1 -2 2h-10a2 2 0 0 1 -2 -2v-5.4a2 2 0 0 1 2 -2z" +
            "M8.2 10.4V7.8a3.8 3.8 0 0 1 7.6 0v2.6"),
        "i-lyrics" to EditorArtwork.line("i-lyrics",
            "M9.6 17.4V6.8l8-1.6v10.4" +
            "M9.6 17.4a2.6 2 0 1 1 -5.2 0a2.6 2 0 1 1 5.2 0z" +
            "M17.6 15.6a2.6 2 0 1 1 -5.2 0a2.6 2 0 1 1 5.2 0z" +
            "M4 4.6h4"),
        "i-mask" to EditorArtwork.line("i-mask",
            "M8.4 3.8H6.2A2.4 2.4 0 0 0 3.8 6.2v2.2M15.6 3.8h2.2a2.4 2.4 0 0 1 2.4 2.4v2.2M8.4 20.2H6.2a2.4 2.4 0 0 1-2.4-2.4v-2.2M15.6 20.2h2.2a2.4 2.4 0 0 0 2.4-2.4v-2.2" +
            "M15.2 12 A3.2 3.2 0 0 1 14.2006 14.3232 M12.2264 15.192 A3.2 3.2 0 0 1 9.8383 14.3594 M8.832 12.4516 A3.2 3.2 0 0 1 9.4936 10.0106 M11.3255 8.8719 A3.2 3.2 0 0 1 13.8071 9.3591 M15.0725 11.1059 A3.2 3.2 0 0 1 15.2 12"),
        "i-mic" to EditorArtwork.line("i-mic",
            "M12 3.2h0a2.6 2.6 0 0 1 2.6 2.6v4.8a2.6 2.6 0 0 1 -2.6 2.6h0a2.6 2.6 0 0 1 -2.6 -2.6v-4.8a2.6 2.6 0 0 1 2.6 -2.6z" +
            "M5.8 11.6a6.2 6.2 0 0 0 12.4 0" +
            "M12 17.8v3"),
        "i-music-in" to EditorArtwork.line("i-music-in",
            "M5.4 4.8h8.2a2 2 0 0 1 2 2v10.4a2 2 0 0 1 -2 2h-8.2a2 2 0 0 1 -2 -2v-10.4a2 2 0 0 1 2 -2z" +
            "M6.4 8.6h6.2M6.4 12h6.2" +
            "M19.6 8.6v6.8M17.2 12l2.4 2.4L22 12"),
        "i-note" to EditorArtwork.line("i-note",
            "M9.6 17.4V7l8.2-1.8v10.4" +
            "M9.6 17.4a2.6 2 0 1 1 -5.2 0a2.6 2 0 1 1 5.2 0z" +
            "M17.8 15.6a2.6 2 0 1 1 -5.2 0a2.6 2 0 1 1 5.2 0z"),
        "i-opacity" to EditorArtwork.line("i-opacity",
            "M12 3.8c3.4 4 5.6 6.6 5.6 9.4A5.6 5.6 0 0 1 6.4 13.2c0-2.8 2.2-5.4 5.6-9.4z" +
            "M12 8.4v8.2"),
        "i-palette" to EditorArtwork.line("i-palette",
            "M12 3.6a8.4 8.4 0 1 0 0 16.8c1.2 0 1.8-.8 1.8-1.8 0-1.4 1-2.2 2.4-2.2h1.4a2.8 2.8 0 0 0 2.8-2.8c0-5.5-3.8-10-8.4-10z" +
            "M9.4 9.2a1 1 0 1 1 -2 0a1 1 0 1 1 2 0z" +
            "M13 7.2a1 1 0 1 1 -2 0a1 1 0 1 1 2 0z" +
            "M16.6 9.2a1 1 0 1 1 -2 0a1 1 0 1 1 2 0z"),
        "i-person" to EditorArtwork.line("i-person",
            "M15.4 8.2a3.4 3.4 0 1 1 -6.8 0a3.4 3.4 0 1 1 6.8 0z" +
            "M5.2 19.6c.6-3.6 3.4-5.6 6.8-5.6s6.2 2 6.8 5.6"),
        "i-pip" to EditorArtwork.PictureInPicture,
        "i-pip-add" to EditorArtwork.line("i-pip-add",
            "M5 5.4h8.4a1.8 1.8 0 0 1 1.8 1.8v5.4a1.8 1.8 0 0 1 -1.8 1.8h-8.4a1.8 1.8 0 0 1 -1.8 -1.8v-5.4a1.8 1.8 0 0 1 1.8 -1.8z" +
            "M15.2 11.6h5.6v7.2h-5.6z" +
            "M18 13.8v2.8M16.6 15.2h2.8"),
        "i-ratio" to EditorArtwork.line("i-ratio",
            "M5.4 6h13.2a2 2 0 0 1 2 2v8a2 2 0 0 1 -2 2h-13.2a2 2 0 0 1 -2 -2v-8a2 2 0 0 1 2 -2z" +
            "M3.4 10.4h17.2M9.2 6v12"),
        "i-reset" to EditorArtwork.line("i-reset",
            "M4.6 9.2A7.8 7.8 0 0 1 19.4 12" +
            "M4 4.6v4.8h4.8" +
            "M19.4 14.8A7.8 7.8 0 0 1 4.6 12"),
        "i-reverse" to EditorArtwork.line("i-reverse",
            "M20 8.4A8.4 8.4 0 0 0 5.2 6.6L3.6 8.4" +
            "M3.6 4.2v4.2h4.2" +
            "M4 15.6a8.4 8.4 0 0 0 14.8 1.8l1.6-1.8" +
            "M20.4 19.8v-4.2h-4.2"),
        "i-speaker" to EditorArtwork.line("i-speaker",
            "M4.4 9.6h3.2L12 6.2v11.6l-4.4-3.4H4.4z" +
            "M15.4 9.4a3.6 3.6 0 0 1 0 5.2"),
        "i-speaker-off" to EditorArtwork.line("i-speaker-off",
            "M4.4 9.6h3.2L12 6.2v11.6l-4.4-3.4H4.4z" +
            "M15.2 9.6l4 4.8M19.2 9.6l-4 4.8"),
        "i-speed" to EditorArtwork.line("i-speed",
            "M4.2 18.2 9.2 9.6l4 4.4 6.4-9" +
            "M6.2 17.8a1.6 1.6 0 1 1 -3.2 0a1.6 1.6 0 1 1 3.2 0z" +
            "M14.8 14a1.6 1.6 0 1 1 -3.2 0a1.6 1.6 0 1 1 3.2 0z"),
        "i-split" to EditorArtwork.line("i-split",
            "M12 3.4v6.2M12 14.4v6.2" +
            "M5.2 9.6h13.6M5.2 14.4h13.6"),
        "i-split-audio" to EditorArtwork.line("i-split-audio",
            "M12 3.4v17.2" +
            "M8.4 6.6 5 10l3.4 3.4M15.6 6.6 19 10l-3.4 3.4"),
        "i-text" to EditorArtwork.Text,
        "i-text-add" to EditorArtwork.line("i-text-add",
            "M4 5.6h12" +
            "M10 5.6v12.8" +
            "M17.4 15.4v5M14.9 17.9h5"),
        "i-track" to EditorArtwork.line("i-track",
            "M19.4 12a7.4 7.4 0 1 1 -14.8 0a7.4 7.4 0 1 1 14.8 0z" +
            "M14.2 12a2.2 2.2 0 1 1 -4.4 0a2.2 2.2 0 1 1 4.4 0z" +
            "M12 2.4v3M12 18.6v3M2.4 12h3M18.6 12h3"),
        "i-trans" to EditorArtwork.Transition,
        "i-translate" to EditorArtwork.line("i-translate",
            "M3.6 6.4h8.6M7.9 4.2v2.2M10 6.4c0 3.4-2.6 6.2-6 7.4" +
            "M5.4 10.4c1.4 2 3.2 3.2 5.4 3.8" +
            "M12.6 20.2 16.4 11l3.8 9.2M14 17.2h4.8"),
        "i-trash" to EditorArtwork.Delete,
        "i-tts" to EditorArtwork.line("i-tts",
            "M4.4 9.6h3l4.4-3.4v11.6l-4.4-3.4h-3z" +
            "M15 8.6l4.6 6.8M19.6 8.6 15 15.4"),
        "i-unlock" to EditorArtwork.line("i-unlock",
            "M7 10.4h10a2 2 0 0 1 2 2v5.4a2 2 0 0 1 -2 2h-10a2 2 0 0 1 -2 -2v-5.4a2 2 0 0 1 2 -2z" +
            "M8.2 10.4V7.8a3.8 3.8 0 0 1 7.2-1.4"),
        "i-volume" to EditorArtwork.line("i-volume",
            "M4.4 9.6h3.2L12 6.2v11.6l-4.4-3.4H4.4z" +
            "M15.4 9.4a3.6 3.6 0 0 1 0 5.2" +
            "M17.8 6.8a7.2 7.2 0 0 1 0 10.4"),
        "i-xform" to EditorArtwork.line("i-xform",
            "M4.8 3.4h2 M8.8 3.4h1.8a1.6 1.6 0 0 1 .2.013 M12.19 5.01v2 M12.19 9.01v1.79a1.6 1.6 0 0 1-.014.21 M10.56 12.4h-2 M6.56 12.4H4.8a1.6 1.6 0 0 1-.24-.018 M3.2 10.75v-2 M3.2 6.75V5a1.6 1.6 0 0 1 .02-.25" +
            "M13 11.2h6.2a1.6 1.6 0 0 1 1.6 1.6v6.2a1.6 1.6 0 0 1 -1.6 1.6h-6.2a1.6 1.6 0 0 1 -1.6 -1.6v-6.2a1.6 1.6 0 0 1 1.6 -1.6z" +
            "M13.6 9.6l6.6-6.6M20.2 3v3.8M20.2 3h-3.8"),
    )
}

internal fun editorToolArtwork(symbol: String): ImageVector = toolArtwork.getValue(symbol)

// The legacy motion-effects button references a symbol that was never defined.
internal fun EditorTool.artwork(): ImageVector? = if (icon == "i-anim") null else editorToolArtwork(icon)
