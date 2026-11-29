package com.nairoclip.app

import java.util.Locale

internal enum class NativeImportedMediaType(val wireValue: Int, val folder: String) {
    VIDEO(0, "video"),
    AUDIO(1, "audio"),
    IMAGE(2, "image")
}

/** Deterministic file classification shared by SAF import and its JVM tests. */
internal object NativeMediaImportPolicy {
    private val videoExtensions = setOf("mp4", "mov", "m4v", "3gp", "mkv", "webm", "avi")
    private val audioExtensions = setOf("mp3", "m4a", "aac", "wav", "flac", "ogg", "opus", "aiff")
    private val imageExtensions = setOf("jpg", "jpeg", "png", "webp", "heic", "heif", "bmp")

    fun classify(displayName: String, mimeType: String?): NativeImportedMediaType? {
        val extension = displayName.substringAfterLast('.', "").lowercase(Locale.ROOT)
        val mime = mimeType?.substringBefore(';')?.trim()?.lowercase(Locale.ROOT).orEmpty()
        return when {
            extension in videoExtensions || mime.startsWith("video/") -> NativeImportedMediaType.VIDEO
            extension in audioExtensions || mime.startsWith("audio/") -> NativeImportedMediaType.AUDIO
            extension in imageExtensions || mime.startsWith("image/") -> NativeImportedMediaType.IMAGE
            else -> null
        }
    }

    fun safeDisplayName(raw: String): String {
        val leaf = raw.substringAfterLast('/').substringAfterLast('\\')
        val cleaned = leaf.map { char ->
            if (char.isLetterOrDigit() || char == '.' || char == '_' || char == '-') char else '_'
        }.joinToString("").trim('.', '_', '-')
        return cleaned.take(120).ifBlank { "imported_media" }
    }
}
