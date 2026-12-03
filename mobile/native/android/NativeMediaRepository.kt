package com.nairoclip.app

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import android.webkit.MimeTypeMap
import java.io.File
import java.util.UUID
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive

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
    private val supportedMimePattern = Regex("^(video|image|audio)/[a-z0-9!#\\x24&^_.+-]+$")

    private fun isSupportedMime(value: String): Boolean =
        supportedMimePattern.matches(value)

    fun listAssets(context: Context): List<NativeMediaAsset> =
        runCatching { listAssetsStrict(context) }.getOrDefault(emptyList())

    /**
     * Strict listing for native UI: a missing/unreadable media directory must not
     * be presented as a genuinely empty library.
     */
    fun listAssetsStrict(context: Context): List<NativeMediaAsset> {
        val dir = directory(context)
        check(dir.isDirectory && dir.canRead()) { "无法读取本机素材库目录" }
        val files = requireNotNull(dir.listFiles()) { "无法枚举本机素材库目录" }
        return files.asSequence()
            .filter { it.isFile && !it.name.startsWith(".") && !it.name.endsWith(".part") }
            .map { file ->
                val parts = file.name.split("__", limit = 3)
                val storedMime = if (parts.size == 3) decodeMimeToken(parts[1]) else null
                val originalName = if (storedMime != null) parts[2]
                    else file.name.substringAfter("__", file.name)
                val extension = originalName.substringAfterLast('.', "").lowercase()
                val inferredMime = MimeTypeMap.getSingleton().getMimeTypeFromExtension(extension)
                    ?: "application/octet-stream"
                NativeMediaAsset(
                    originalName, file.name, storedMime ?: inferredMime,
                    file.length(), file.lastModified()
                )
            }
            .sortedByDescending { it.modifiedAt }
            .toList()
    }

    private fun encodeMimeToken(mimeType: String): String =
        android.util.Base64.encodeToString(
            mimeType.toByteArray(Charsets.UTF_8),
            android.util.Base64.URL_SAFE or android.util.Base64.NO_WRAP or android.util.Base64.NO_PADDING
        )

    private fun decodeMimeToken(token: String): String? = runCatching {
        val mime = String(
            android.util.Base64.decode(
                token,
                android.util.Base64.URL_SAFE or android.util.Base64.NO_WRAP or android.util.Base64.NO_PADDING
            ),
            Charsets.UTF_8
        )
        mime.takeIf(::isSupportedMime)
    }.getOrNull()

    /** Resolve an imported media basename without allowing directory traversal. */
    fun resolveAsset(context: Context, fileName: String): File? = runCatching {
        if (fileName != File(fileName).name || fileName.contains("..")) return@runCatching null
        val root = directory(context).canonicalFile
        val file = File(root, fileName).canonicalFile
        if (file.parentFile == root && file.isFile) file else null
    }.getOrNull()

    suspend fun importUris(
        context: Context,
        uris: List<Uri>,
        cleanupCompletedOnCancellation: Boolean = false
    ): NativeMediaImportResult {
        val coroutineContext = currentCoroutineContext()
        val imported = mutableListOf<NativeMediaAsset>()
        val errors = mutableListOf<String>()
        var rejected = 0
        val dir = directory(context)

        uris.forEach { uri ->
            coroutineContext.ensureActive()
            var temporaryFile: File? = null
            try {
                val rawName = queryDisplayName(context, uri).ifBlank { "导入素材" }
                val extensionFromName = rawName.substringAfterLast('.', "")
                    .lowercase()
                    .takeIf { it.matches(Regex("[a-z0-9]{1,12}")) }
                val providerMime = context.contentResolver.getType(uri)
                    .orEmpty().substringBefore(';').trim().lowercase()
                val extensionMime = MimeTypeMap.getSingleton()
                    .getMimeTypeFromExtension(extensionFromName.orEmpty()).orEmpty().lowercase()
                val mime = when {
                    isSupportedMime(providerMime) -> providerMime
                    isSupportedMime(extensionMime) -> extensionMime
                    else -> ""
                }
                if (mime.isBlank()) {
                    rejected++
                    errors += "不支持的文件类型：${providerMime.ifBlank { "未知" }}"
                    return@forEach
                }

                val cleanedName = rawName
                    .replace('/', '_')
                    .replace('\\', '_')
                    .filterNot { it.isISOControl() }
                    .trim().trim('.').take(120)
                    .ifBlank { "导入素材" }
                val mimeExtension = MimeTypeMap.getSingleton()
                    .getExtensionFromMimeType(mime)
                    ?.lowercase()
                    ?.takeIf { it.matches(Regex("[a-z0-9]{1,12}")) }
                val safeName = if (mimeExtension != null) {
                    "${cleanedName.substringBeforeLast('.', cleanedName)}.$mimeExtension"
                } else if (cleanedName.substringAfterLast('.', "").isNotBlank()) {
                    cleanedName
                } else {
                    "$cleanedName.${extensionFromName ?: "bin"}"
                }

                val outputFile = File(
                    dir,
                    "${UUID.randomUUID()}__${encodeMimeToken(mime)}__${safeName}"
                )
                val temp = File(dir, ".${UUID.randomUUID()}.part")
                temporaryFile = temp
                val input = context.contentResolver.openInputStream(uri)
                    ?: throw IllegalStateException("无法读取所选文件")
                input.use { source ->
                    java.io.FileOutputStream(temp).use { output ->
                        val buffer = ByteArray(DEFAULT_BUFFER_SIZE)
                        while (true) {
                            coroutineContext.ensureActive()
                            val count = source.read(buffer)
                            if (count < 0) break
                            output.write(buffer, 0, count)
                        }
                        output.flush()
                        // The project may be atomically saved with this path
                        // immediately after import. Persist file contents before
                        // exposing the final name through renameTo().
                        output.fd.sync()
                    }
                }
                coroutineContext.ensureActive()
                if (temp.length() <= 0L) throw IllegalStateException("文件为空")
                if (!temp.renameTo(outputFile)) {
                    throw IllegalStateException("素材写入完成，但无法保存到素材库")
                }
                temporaryFile = null
                imported += NativeMediaAsset(
                    safeName, outputFile.name, mime, outputFile.length(), outputFile.lastModified()
                )
            } catch (error: CancellationException) {
                temporaryFile?.delete()
                if (cleanupCompletedOnCancellation) {
                    imported.forEach { completed -> deleteImportedAsset(context, completed.fileName) }
                }
                throw error
            } catch (error: Exception) {
                temporaryFile?.delete()
                rejected++
                errors += (error.message ?: "导入失败")
            }
        }
        return NativeMediaImportResult(imported, rejected, errors)
    }

    /** Delete only a validated app-private imported-media basename. */
    fun deleteImportedAsset(context: Context, fileName: String): Boolean {
        val file = resolveAsset(context, fileName) ?: return false
        return runCatching { file.delete() }.getOrDefault(false)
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
