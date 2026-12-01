package com.nairoclip.app

import android.content.Context

data class NativeDraft(
    val name: String,
    val fileName: String,
    val bytes: Long,
    val modifiedAt: Long
)

/** Read-only project index; project mutation remains in the editor/core workflow. */
object NativeProjectRepository {
    fun listDrafts(context: Context): List<NativeDraft> = runCatching {
        context.filesDir.listFiles()
            .orEmpty()
            .asSequence()
            .filter { it.isFile && it.extension.equals("nclip", ignoreCase = true) }
            .map { file ->
                NativeDraft(
                    name = file.nameWithoutExtension.ifBlank { "未命名草稿" },
                    fileName = file.name,
                    bytes = file.length(),
                    modifiedAt = file.lastModified()
                )
            }
            .sortedByDescending { it.modifiedAt }
            .toList()
    }.getOrDefault(emptyList())

    fun formatBytes(bytes: Long): String = when {
        bytes >= 1024L * 1024L -> String.format("%.1f MB", bytes / (1024.0 * 1024.0))
        bytes >= 1024L -> "${bytes / 1024L} KB"
        else -> "$bytes B"
    }

    fun formatModified(timestamp: Long): String {
        if (timestamp <= 0L) return "时间未知"
        return java.text.SimpleDateFormat("yyyy-MM-dd HH:mm", java.util.Locale.getDefault())
            .format(java.util.Date(timestamp))
    }
}

/** Explicit hand-off contract from non-editor Compose routes to the existing editor host. */
enum class NativeEditorEntryMode {
    NEW_PROJECT, OPEN_DRAFT, REFERENCE, MUSIC_BEAT, SMART_CUTOUT
}

data class NativeEditorLaunchRequest(
    val mode: NativeEditorEntryMode,
    val projectFile: String? = null,
    val projectName: String? = null,
    val aspectRatio: String? = null,
    val resolution: String? = null,
    val frameRate: String? = null,
    val materialFiles: List<String> = emptyList()
)
