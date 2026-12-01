package com.nairoclip.app

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import android.webkit.MimeTypeMap
import java.io.File
import java.util.UUID

data class NativeMediaAsset(
    val displayName: String,
    val fileName: String,
    val mimeType: String,
    val bytes: Long,
    val modifiedAt: Long
)

data class NativeMediaImportResult(
    val imported: List<NativeMediaAsset>,
    val rejected: Int,
    val errors: List<String>
)

/**
 * Imports user-selected media into the app-private media_assets directory.
 * The Android document picker grants access only for the selected URIs;
 * copying them here avoids retaining broad media-library permissions.
 */
object NativeMediaRepository {
    private const val DIRECTORY = "media_assets"

    fun listAssets(context: Context): List<NativeMediaAsset> = runCatching {
        directory(context).listFiles().orEmpty()
            .asSequence()
            .filter { it.isFile && !it.name.startsWith(".") && !it.name.endsWith(".part") }
            .map { file ->
                val originalName = file.name.substringAfter("__", file.name)
                val extension = originalName.substringAfterLast('.', "").lowercase()
                val mime = MimeTypeMap.getSingleton().getMimeTypeFromExtension(extension)
                    ?: "application/octet-stream"
                NativeMediaAsset(originalName, file.name, mime, file.length(), file.lastModified())
            }
            .sortedByDescending { it.modifiedAt }
            .toList()
    }.getOrDefault(emptyList())

    /** Resolve an imported media basename without allowing directory traversal. */
    fun resolveAsset(context: Context, fileName: String): File? = runCatching {
        if (fileName != File(fileName).name || fileName.contains("..")) return@runCatching null
        val root = directory(context).canonicalFile
        val file = File(root, fileName).canonicalFile
        if (file.parentFile == root && file.isFile) file else null
    }.getOrNull()

    fun importUris(context: Context, uris: List<Uri>): NativeMediaImportResult {
        val imported = mutableListOf<NativeMediaAsset>()
        val errors = mutableListOf<String>()
        var rejected = 0
        val dir = directory(context)

        uris.forEach { uri ->
            var target: File? = null
            try {
                val rawName = queryDisplayName(context, uri).ifBlank { "导入素材" }
                val extensionFromName = rawName.substringAfterLast('.', "").lowercase()
                    .takeIf { it.isNotBlank() && it.length <= 12 }
                val mime = context.contentResolver.getType(uri).orEmpty().lowercase().ifBlank {
                    MimeTypeMap.getSingleton().getMimeTypeFromExtension(extensionFromName.orEmpty()).orEmpty()
                }
                if (!(mime.startsWith("video/") || mime.startsWith("image/") || mime.startsWith("audio/"))) {
                    rejected++
                    errors += "不支持的文件类型：${mime.ifBlank { "未知" }}"
                    return@forEach
                }

                val displayName = rawName
                    .replace('/', '_')
                    .replace('\\', '_')
                    .take(120)
                val extension = extensionFromName
                    ?: MimeTypeMap.getSingleton().getExtensionFromMimeType(mime)
                    ?: "bin"
                val safeName = if (displayName.contains('.')) displayName else "$displayName.$extension"
                val outputFile = File(dir, "${UUID.randomUUID()}__${safeName}")
                target = outputFile
                val input = context.contentResolver.openInputStream(uri)
                    ?: throw IllegalStateException("无法读取所选文件")
                input.use { source -> outputFile.outputStream().use { output -> source.copyTo(output) } }
                if (outputFile.length() <= 0L) {
                    outputFile.delete()
                    throw IllegalStateException("文件为空")
                }
                imported += NativeMediaAsset(
                    displayName = safeName,
                    fileName = outputFile.name,
                    mimeType = mime,
                    bytes = outputFile.length(),
                    modifiedAt = outputFile.lastModified()
                )
            } catch (error: Throwable) {
                target?.delete()
                rejected++
                errors += (error.message ?: "导入失败")
            }
        }
        return NativeMediaImportResult(imported, rejected, errors)
    }

    private fun queryDisplayName(context: Context, uri: Uri): String = runCatching {
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
            ?.use { cursor ->
                if (cursor.moveToFirst()) cursor.getString(0).orEmpty() else ""
            }.orEmpty()
    }.getOrDefault("")

    private fun directory(context: Context): File =
        File(context.filesDir, DIRECTORY).also { it.mkdirs() }
}
