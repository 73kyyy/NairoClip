package com.nairoclip.app

import android.content.Context
import android.media.MediaMetadataRetriever
import android.net.Uri
import android.provider.OpenableColumns
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.util.UUID

internal data class NativeImportedMedia(
    val displayName: String,
    val absolutePath: String,
    val mimeType: String?,
    val byteCount: Long,
    val durationUs: Long,
    val mediaType: NativeImportedMediaType
)

/**
 * Copies a SAF content URI into app-private, durable storage before handing
 * its canonical filesystem path to the C ABI. No broad storage permission or
 * provider-specific path conversion is assumed.
 */
internal object NativeMediaFileImporter {
    suspend fun import(context: Context, uri: Uri): NativeImportedMedia =
        withContext(Dispatchers.IO) {
            require(uri.scheme.equals("content", ignoreCase = true) && !uri.authority.isNullOrBlank()) {
                "请选择系统文件选择器提供的媒体文件"
            }
            val resolver = context.contentResolver
            val providerName = resolver.query(
                uri,
                arrayOf(OpenableColumns.DISPLAY_NAME),
                null,
                null,
                null
            )?.use { cursor ->
                if (cursor.moveToFirst()) cursor.getString(0) else null
            }.orEmpty()
            val mime = resolver.getType(uri)
            val safeName = NativeMediaImportPolicy.safeDisplayName(providerName)
            val mediaType = NativeMediaImportPolicy.classify(safeName, mime)
                ?: throw IllegalArgumentException("暂不支持该媒体格式")

            val directory = File(context.filesDir, "nairoclip/media/${mediaType.folder}")
            if (!directory.exists() && !directory.mkdirs()) {
                throw IOException("无法创建应用私有媒体目录")
            }
            val destination = File(directory, "${UUID.randomUUID()}_$safeName")
            val temporary = File(directory, "${destination.name}.part")
            try {
                val input = resolver.openInputStream(uri) ?: throw IOException("无法读取所选媒体文件")
                var copied = 0L
                input.use { source ->
                    FileOutputStream(temporary).use { output ->
                        val buffer = ByteArray(DEFAULT_BUFFER_SIZE)
                        while (true) {
                            val count = source.read(buffer)
                            if (count < 0) break
                            if (count == 0) continue
                            output.write(buffer, 0, count)
                            copied += count.toLong()
                        }
                        output.fd.sync()
                    }
                }
                if (copied <= 0L || !temporary.isFile || temporary.length() != copied) {
                    throw IOException("所选媒体文件为空或复制不完整")
                }
                if (!temporary.renameTo(destination)) throw IOException("无法保存媒体文件副本")
                val canonical = destination.canonicalFile
                val durationUs = if (mediaType == NativeImportedMediaType.IMAGE) {
                    5_000_000L
                } else {
                    readDurationUs(canonical)
                }
                NativeImportedMedia(
                    displayName = safeName,
                    absolutePath = canonical.absolutePath,
                    mimeType = mime,
                    byteCount = copied,
                    durationUs = durationUs,
                    mediaType = mediaType
                )
            } catch (error: Exception) {
                temporary.delete()
                destination.delete()
                throw error
            }
        }

    private fun readDurationUs(file: File): Long {
        val retriever = MediaMetadataRetriever()
        return try {
            retriever.setDataSource(file.absolutePath)
            val durationMs = retriever.extractMetadata(
                MediaMetadataRetriever.METADATA_KEY_DURATION
            )?.toLongOrNull() ?: 0L
            if (durationMs <= 0L || durationMs > Long.MAX_VALUE / 1_000L) 0L
            else durationMs * 1_000L
        } catch (_: Exception) {
            0L
        } finally {
            runCatching { retriever.release() }
        }
    }
}
