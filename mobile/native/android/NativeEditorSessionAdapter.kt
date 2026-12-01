package com.nairoclip.app

import android.content.Context
import android.media.MediaMetadataRetriever
import org.json.JSONObject

/**
 * Native editor session adapter.
 *
 * This adapter must receive a NativeEngineBridge exclusively owned by the native
 * editor session. Do not pass MainActivity's live WebView fallback bridge: resetting
 * a session would invalidate the editor handle currently used by WebView.
 *
 * It prepares the core project state only. The Activity/Compose host remains
 * responsible for navigating to the editor UI after a successful result.
 */
data class NativeEditorSessionResult(
    val success: Boolean,
    val mode: NativeEditorEntryMode,
    val message: String,
    val importedCount: Int = 0,
    val failedMaterials: List<String> = emptyList()
)

class NativeEditorSessionAdapter(
    private val context: Context,
    private val engine: NativeEngineBridge
) {
    fun prepare(request: NativeEditorLaunchRequest): NativeEditorSessionResult =
        when (request.mode) {
            NativeEditorEntryMode.OPEN_DRAFT -> openDraft(request)
            NativeEditorEntryMode.NEW_PROJECT -> createProject(request)
            NativeEditorEntryMode.REFERENCE,
            NativeEditorEntryMode.MUSIC_BEAT,
            NativeEditorEntryMode.SMART_CUTOUT -> NativeEditorSessionResult(
                success = false,
                mode = request.mode,
                message = "该快捷入口尚未接入对应编辑器工作流"
            )
        }

    fun saveCurrentDraft(projectName: String): NativeDraft? {
        val text = engine.saveProjectText() ?: return null
        val safeName = projectName
            .filter { it.isLetterOrDigit() || it == ' ' || it == '_' || it == '-' }
            .trim()
            .take(80)
            .ifBlank { "未命名项目" }
        val fileName = if (safeName.endsWith(".nclip", ignoreCase = true)) safeName else "$safeName.nclip"
        return NativeProjectRepository.saveDraft(context, fileName, text)
    }

    private fun openDraft(request: NativeEditorLaunchRequest): NativeEditorSessionResult {
        val fileName = request.projectFile ?: return failure(request.mode, "缺少草稿文件名")
        val text = NativeProjectRepository.readDraftText(context, fileName)
            ?: return failure(request.mode, "草稿不存在、为空或无法读取")
        val result = runCatching { JSONObject(engine.loadProjectText(text)) }.getOrNull()
            ?: return failure(request.mode, "引擎返回了无法解析的载入结果")
        if (!result.optBoolean("ok", false)) {
            return failure(request.mode, result.optString("message").ifBlank { "工程载入失败" })
        }
        return NativeEditorSessionResult(true, request.mode, "工程已载入")
    }

    private fun createProject(request: NativeEditorLaunchRequest): NativeEditorSessionResult {
        if (!engine.startNewProjectSession()) {
            return failure(request.mode, "无法创建新的引擎工程实例")
        }
        val imported = mutableListOf<String>()
        val failed = mutableListOf<String>()
        val library = NativeMediaRepository.listAssets(context).associateBy { it.fileName }
        request.materialFiles.distinct().forEach { fileName ->
            val asset = NativeMediaRepository.resolveAsset(context, fileName)
            val metadata = library[fileName]
            if (asset == null || metadata == null) {
                failed += fileName
                return@forEach
            }
            val mediaType = when {
                metadata.mimeType.startsWith("video/") -> 0
                metadata.mimeType.startsWith("audio/") -> 1
                metadata.mimeType.startsWith("image/") -> 2
                else -> {
                    failed += fileName
                    return@forEach
                }
            }
            val durationUs = probeDurationUs(asset.absolutePath, mediaType)
            if (durationUs <= 0L) {
                failed += fileName
                return@forEach
            }
            val args = JSONObject()
                .put("name", metadata.displayName)
                .put("path", asset.absolutePath)
                .put("type", mediaType)
                .put("duration_us", durationUs)
            val result = runCatching { JSONObject(engine.call("nc_import_asset", args.toString())) }.getOrNull()
            val assetId = result?.optJSONObject("result")?.optLong("value", 0L) ?: 0L
            if (result?.optBoolean("ok", false) == true && assetId > 0L) imported += fileName
            else failed += fileName
        }
        if (failed.isNotEmpty()) {
            return NativeEditorSessionResult(
                success = false,
                mode = request.mode,
                message = "工程已创建；${imported.size} 个素材登记成功，${failed.size} 个失败",
                importedCount = imported.size,
                failedMaterials = failed
            )
        }
        return NativeEditorSessionResult(
            success = true,
            mode = request.mode,
            message = if (imported.isEmpty()) "空白工程已创建" else "工程已创建，${imported.size} 个素材已登记",
            importedCount = imported.size
        )
    }

    private fun probeDurationUs(path: String, mediaType: Int): Long {
        if (mediaType == 2) return 5_000_000L
        val retriever = MediaMetadataRetriever()
        return try {
            retriever.setDataSource(path)
            val durationMs = retriever.extractMetadata(
                MediaMetadataRetriever.METADATA_KEY_DURATION
            )?.toLongOrNull() ?: 0L
            durationMs.coerceAtLeast(0L) * 1_000L
        } catch (_: Exception) {
            0L
        } finally {
            runCatching { retriever.release() }
        }
    }

    private fun failure(mode: NativeEditorEntryMode, message: String) =
        NativeEditorSessionResult(false, mode, message)
}
