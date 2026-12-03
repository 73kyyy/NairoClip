package com.nairoclip.app

import android.content.Context

data class NativeDraft(
    val name: String,
    val fileName: String,
    val bytes: Long,
    val modifiedAt: Long
)

/** App-private project index and atomic persistence for engine-produced .nclip documents. */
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

    /**
     * Strict variant for UI surfaces that must distinguish an empty draft folder
     * from an inaccessible or unenumerable app-private directory.
     */
    fun listDraftsStrict(context: Context): List<NativeDraft> {
        val root = context.filesDir
        check(root.isDirectory && root.canRead()) { "无法读取草稿目录" }
        val files = requireNotNull(root.listFiles()) { "无法枚举草稿目录" }
        return files.asSequence()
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
    }

    /**
     * Persist an engine-produced .nclip document atomically in the app-private draft root.
     * fileName must be a basename; callers cannot select an arbitrary path.
     */
    @Synchronized
    fun saveDraft(context: Context, fileName: String, projectText: String): NativeDraft? = runCatching {
        if (fileName != java.io.File(fileName).name ||
            !fileName.endsWith(".nclip", ignoreCase = true) ||
            fileName.length !in 7..160 || projectText.isBlank()
        ) return@runCatching null
        val root = context.filesDir.canonicalFile
        val target = java.io.File(root, fileName).canonicalFile
        if (target.parentFile != root) return@runCatching null
        val atomic = android.util.AtomicFile(target)
        val stream = atomic.startWrite()
        try {
            stream.write(projectText.toByteArray(Charsets.UTF_8))
            stream.fd.sync()
            atomic.finishWrite(stream)
        } catch (error: Throwable) {
            atomic.failWrite(stream)
            throw error
        }
        NativeDraft(
            name = target.nameWithoutExtension.ifBlank { "未命名草稿" },
            fileName = target.name,
            bytes = target.length(),
            modifiedAt = target.lastModified()
        )
    }.getOrNull()

    /**
     * Create a new draft only when neither its target nor AtomicFile recovery siblings
     * exist. The check and write share one process-wide monitor, preventing two native
     * session adapters from racing and replacing an existing user's draft.
     */
    @Synchronized
    fun createDraftIfAbsent(
        context: Context,
        fileName: String,
        projectText: String
    ): NativeDraft? {
        if (fileName != java.io.File(fileName).name ||
            !fileName.endsWith(".nclip", ignoreCase = true) ||
            fileName.length !in 7..160 || projectText.isBlank()
        ) return null
        val root = context.filesDir.canonicalFile
        val target = java.io.File(root, fileName).canonicalFile
        if (target.parentFile != root) return null
        if (target.exists() ||
            java.io.File(target.path + ".bak").exists() ||
            java.io.File(target.path + ".new").exists()
        ) return null
        return saveDraft(context, fileName, projectText)
    }

    /**
     * Delete selected project documents by basename only. Imported media files are
     * intentionally retained: they may be shared by other drafts or user workflows.
     */
    @Synchronized
    fun deleteDrafts(context: Context, fileNames: List<String>): List<String> {
        val root = runCatching { context.filesDir.canonicalFile }.getOrNull() ?: return emptyList()
        return fileNames.distinct().mapNotNull { fileName ->
            if (fileName != java.io.File(fileName).name ||
                !fileName.endsWith(".nclip", ignoreCase = true)
            ) return@mapNotNull null
            val target = runCatching { java.io.File(root, fileName).canonicalFile }.getOrNull()
                ?: return@mapNotNull null
            if (target.parentFile != root || !target.isFile) return@mapNotNull null
            runCatching {
                android.util.AtomicFile(target).delete()
                if (!target.exists() && !java.io.File(target.path + ".bak").exists() &&
                    !java.io.File(target.path + ".new").exists()
                ) fileName else null
            }.getOrNull()
        }
    }

    /** Read only a draft resolved by the same basename/canonical-root policy as listDrafts. */
    fun readDraftText(context: Context, fileName: String): String? = runCatching {
        val file = resolveDraft(context, fileName) ?: return@runCatching null
        file.readText(Charsets.UTF_8).takeIf { it.isNotBlank() }
    }.getOrNull()

    /** Resolve a draft by basename only; never accept an arbitrary filesystem path. */
    fun resolveDraft(context: Context, fileName: String): java.io.File? = runCatching {
        if (fileName != java.io.File(fileName).name || !fileName.endsWith(".nclip", ignoreCase = true)) {
            return@runCatching null
        }
        val root = context.filesDir.canonicalFile
        val file = java.io.File(root, fileName).canonicalFile
        if (file.parentFile == root && file.isFile) file else null
    }.getOrNull()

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

/**
 * Explicit hand-off contract from non-editor Compose routes to the existing editor host.
 * projectFile is a .nclip basename resolved with NativeProjectRepository.resolveDraft().
 * materialFiles are basenames inside filesDir/media_assets, resolved with
 * NativeMediaRepository.resolveAsset(); neither field is an arbitrary path.
 */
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
    val materialFiles: List<String> = emptyList(),
    /** Built-in template ID to apply after selected visual media are imported. */
    val templateId: String? = null
)
