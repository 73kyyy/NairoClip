package com.nairoclip.app.editor

import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.*
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathFillType
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.unit.dp

// Native paths ported from the editor symbols in mobile/assets/icons.js.
internal object EditorArtwork {
    val Share = line("Share", "M12 15.5V3.6M7.8 7.4 12 3.2l4.2 4.2M5 12.4v6.6a1.8 1.8 0 0 0 1.8 1.8h10.4a1.8 1.8 0 0 0 1.8-1.8v-6.6")
    val Add = line("Add", "M12 5.2v13.6M5.2 12h13.6")
    val Home = line("Home", "M3.6 10.4 12 3.6l8.4 6.8M5.6 9.2v10h12.8v-10M9.8 19.2v-5.2h4.4v5.2")
    val Previous = vector("Previous", solid = "M5.8 5h1.1q.7 0 .7.7v12.6q0 .7-.7.7H5.8q-.7 0-.7-.7V5.7q0-.7.7-.7z M18.9 5.6 9 12l9.9 6.4z")
    val Start = vector("Start", solid = "M5.8 5.7h2.8v12.6H5.8z M18.4 6.5 10 12l8.4 5.5z")
    val Flag = vector("Flag", "M7.4 20.2V4.2", "M7.4 4.6h10.8l-2.6 4 2.6 4H7.4z")
    val Keyframes = vector("Keyframes", "M5.4 4.6v14.8h14",
        "M12 8.4 16.4 12.8 12 17.2 7.6 12.8z M18.4 4.5a1.9 1.9 0 1 1 0 3.8 1.9 1.9 0 0 1 0-3.8z", 2.2f)
    val Guides = line("Guides", "M9.4 4.2v15.6M14.6 4.2v15.6M4.4 9.4h15.2M4.4 14.6h15.2", 2.2f)
    val Image = vector("Image", solid = "M3.4 4.6h17.2v14.8H3.4z M5.6 6.8v10.4h12.8V6.8z " +
        "M9.2 9.2a1.5 1.5 0 1 1 0 3 1.5 1.5 0 0 1 0-3z M5.6 15.6l3.4-3.2 2.6 2.2 2.4-2.8 4.4 3.8v1.6H5.6z")
    val Undo = line("Undo", "M8.8 6.6 5 10.4l3.8 3.8M5 10.4h8.4a5.2 5.2 0 0 1 0 10.4H9.2")
    val Redo = line("Redo", "M15.2 6.6 19 10.4l-3.8 3.8M19 10.4h-8.4a5.2 5.2 0 0 0 0 10.4h4.2")
    val Expand = line("Expand", "M20.2 3.8 13.8 10.2M20.2 3.8h-5.4M20.2 3.8v5.4M3.8 20.2l6.4-6.4M3.8 20.2h5.4M3.8 20.2v-5.4")
    val Collapse = line("Collapse", "M20.2 3.8l-6.4 6.4m0-5.4v5.4h5.4M3.8 20.2l6.4-6.4m0 5.4v-5.4H4.8")
    val Scissors = line("Scissors", "M9.6 18a2.6 2.6 0 1 1-5.2 0 2.6 2.6 0 1 1 5.2 0z M19.6 18a2.6 2.6 0 1 1-5.2 0 2.6 2.6 0 1 1 5.2 0z M8.9 16.1 17.4 4M15.1 16.1 6.6 4")
    val Clip = line("Clip", "M9.2 17.2a2.4 2.4 0 1 1-4.8 0 2.4 2.4 0 1 1 4.8 0z M19.6 17.2a2.4 2.4 0 1 1-4.8 0 2.4 2.4 0 1 1 4.8 0z M8.5 15.5 17.2 4.2M15.5 15.5 6.8 4.2")
    val Play = line("Play", "M7.4 4.6 19 12 7.4 19.4z")
    val Delete = line("Delete", "M4.8 7.4h14.4M9.6 7.4V5.6a1 1 0 0 1 1-1h2.8a1 1 0 0 1 1 1v1.8" +
        "M6.8 7.4l.8 11.4a1.6 1.6 0 0 0 1.6 1.5h5.6a1.6 1.6 0 0 0 1.6-1.5l.8-11.4M10.6 10.8v6M13.4 10.8v6")
    val Template = line("Template", "M4.8 5.6H13a2 2 0 0 1 2 2v8.8a2 2 0 0 1-2 2H4.8a2 2 0 0 1-2-2V7.6a2 2 0 0 1 2-2z M5.5 5.6v12.8M12.3 5.6v12.8" +
        "M18.6 3.2l.9 2.5 2.5.9-2.5.9-.9 2.5-.9-2.5-2.5-.9 2.5-.9z")
    val Audio = line("Audio", "M9 17.4V6.6l9-2v10.6M9 17.4a2.6 2.1 0 1 1-5.2 0 2.6 2.1 0 1 1 5.2 0z M18 15.2a2.6 2.1 0 1 1-5.2 0 2.6 2.1 0 1 1 5.2 0z")
    val Text = line("Text", "M5 5.6h14M12 5.6v13")
    val PictureInPicture = line("PictureInPicture", "M5 5h8.8a1.8 1.8 0 0 1 1.8 1.8v5.8a1.8 1.8 0 0 1-1.8 1.8H5a1.8 1.8 0 0 1-1.8-1.8V6.8A1.8 1.8 0 0 1 5 5z" +
        "M13 11.4h6.2a1.6 1.6 0 0 1 1.6 1.6v4.2a1.6 1.6 0 0 1-1.6 1.6H13a1.6 1.6 0 0 1-1.6-1.6V13a1.6 1.6 0 0 1 1.6-1.6z")
    val Effects = line("Effects", "M12 3.4l1.5 4.3 4.3 1.5-4.3 1.5L12 15l-1.5-4.3L6.2 9.2l4.3-1.5z" +
        "M6.4 15.2l.8 2.2 2.2.8-2.2.8-.8 2.2-.8-2.2-2.2-.8 2.2-.8z")
    val Transition = line("Transition", "M3.4 8.4h5.2l-1.9-1.9M20.6 15.6h-5.2l1.9 1.9" +
        "M9 6.6h6a1.6 1.6 0 0 1 1.6 1.6v7.6a1.6 1.6 0 0 1-1.6 1.6H9a1.6 1.6 0 0 1-1.6-1.6V8.2A1.6 1.6 0 0 1 9 6.6z")
    val Filter = line("Filter", "M14 9a5 5 0 1 1-10 0 5 5 0 1 1 10 0z M20 15a5 5 0 1 1-10 0 5 5 0 1 1 10 0z")
    val Back = line("Back", "M19.2 12H4.8m6.2-6.2L4.8 12l6.2 6.2")

    private fun line(name: String, outline: String, width: Float = 1.5f) =
        vector(name, outline, width = width)

    private fun vector(name: String, outline: String? = null, solid: String? = null, width: Float = 1.5f): ImageVector {
        val ink = SolidColor(Color.Black)
        return ImageVector.Builder(name, 24.dp, 24.dp, 24f, 24f).apply {
            outline?.let {
                addPath(PathParser().parsePathString(it).toNodes(), stroke = ink, strokeLineWidth = width,
                    strokeLineCap = StrokeCap.Round, strokeLineJoin = StrokeJoin.Round)
            }
            solid?.let {
                addPath(PathParser().parsePathString(it).toNodes(), pathFillType = PathFillType.EvenOdd, fill = ink)
            }
        }.build()
    }
}

internal fun primaryEditorIcon(category: EditorCategory): ImageVector = when (category.id) {
    "clip" -> EditorArtwork.Clip
    "tmpl" -> EditorArtwork.Template
    "audio" -> EditorArtwork.Audio
    "text" -> EditorArtwork.Text
    "pip" -> EditorArtwork.PictureInPicture
    "fx" -> EditorArtwork.Effects
    else -> editorIcon(category.icon)
}

internal fun editorIcon(name: String): ImageVector = when (name) {
    "cut" -> EditorArtwork.Scissors
    "speed" -> Icons.Outlined.Speed
    "audio" -> Icons.Outlined.VolumeUp
    "delete" -> EditorArtwork.Delete
    "copy" -> Icons.Outlined.ContentCopy
    "undo" -> EditorArtwork.Undo
    "image" -> EditorArtwork.Image
    "layers" -> Icons.Outlined.Layers
    "eye" -> Icons.Outlined.Visibility
    "movie" -> Icons.Outlined.Movie
    "spark" -> EditorArtwork.Effects
    "mic" -> Icons.Outlined.MicNone
    "adjust" -> Icons.Outlined.Tune
    "text" -> EditorArtwork.Text
    "move" -> Icons.Outlined.OpenWith
    "expand" -> EditorArtwork.Expand
    "mask" -> Icons.Outlined.Contrast
    "person" -> Icons.Outlined.PersonOutline
    "transition" -> EditorArtwork.Transition
    "key" -> Icons.Outlined.Key
    "filter" -> EditorArtwork.Filter
    "ratio" -> Icons.Outlined.AspectRatio
    "color" -> Icons.Outlined.Palette
    "add" -> EditorArtwork.Add
    else -> Icons.Outlined.MoreHoriz
}
