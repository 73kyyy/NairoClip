package com.nairoclip.app.editor

import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.*
import androidx.compose.ui.graphics.vector.ImageVector

internal fun editorIcon(name: String): ImageVector = when (name) {
    "cut" -> Icons.Outlined.ContentCut
    "speed" -> Icons.Outlined.Speed
    "audio" -> Icons.Outlined.VolumeUp
    "delete" -> Icons.Outlined.DeleteOutline
    "copy" -> Icons.Outlined.ContentCopy
    "undo" -> Icons.Outlined.Undo
    "image" -> Icons.Outlined.Image
    "layers" -> Icons.Outlined.Layers
    "eye" -> Icons.Outlined.Visibility
    "movie" -> Icons.Outlined.Movie
    "spark" -> Icons.Outlined.AutoAwesome
    "mic" -> Icons.Outlined.MicNone
    "adjust" -> Icons.Outlined.Tune
    "text" -> Icons.Outlined.TextFields
    "move" -> Icons.Outlined.OpenWith
    "expand" -> Icons.Outlined.OpenInFull
    "mask" -> Icons.Outlined.Contrast
    "person" -> Icons.Outlined.PersonOutline
    "transition" -> Icons.Outlined.CompareArrows
    "key" -> Icons.Outlined.Key
    "filter" -> Icons.Outlined.FilterAlt
    "ratio" -> Icons.Outlined.AspectRatio
    "color" -> Icons.Outlined.Palette
    "add" -> Icons.Outlined.Add
    else -> Icons.Outlined.MoreHoriz
}
