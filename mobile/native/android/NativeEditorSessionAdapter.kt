package com.nairoclip.app

import android.content.Context
import android.media.MediaMetadataRetriever
import android.net.Uri
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.withContext
import kotlinx.coroutines.sync.Mutex
import org.json.JSONObject
import java.util.concurrent.atomic.AtomicReference

/**
 * Native editor session adapter.
 *
 * This adapter borrows the single NativeEngineBridge owned by MainActivity and
 * shared with the WebView JavaScript interface. It must only mutate that bridge
 * while NativeNonEditorSessionCoordinator has paused WebView page work and timers;
 * it must never create or own a parallel bridge.
 *
 * It prepares the core project state only. The Activity/Compose host remains
 * responsible for navigating to the editor UI after a successful result.
 */
private data class NativeMissingMaterial(
    val assetId: Long,
    val name: String,
    val expectedType: String
)

data class NativeEditorSessionResult(
    val success: Boolean,
    val mode: NativeEditorEntryMode,
    val message: String,
    val importedCount: Int = 0,
    val failedMaterials: List<String> = emptyList(),
    /** Asset paths retained in the project document but absent from local storage. */
    val missingMaterials: List<String> = emptyList(),
    val savedDraftFile: String? = null,
    /** False means the previous live engine state could not be restored; keep WebView paused. */
    val fallbackSafe: Boolean = true
) {
    /** The editor session is usable even when individual imports failed. */
    val hasPartialImportFailure: Boolean
        get() = failedMaterials.isNotEmpty()
}

data class NativeOfflineAsset(
    val assetId: Long,
    val name: String,
    val mediaType: String
)

data class NativeMediaRelinkResult(
    val success: Boolean,
    val message: String,
    val warning: String? = null,
    val engineStateSafe: Boolean = true
)

class NativeEditorSessionAdapter(
    private val context: Context,
    private val engine: NativeEngineBridge
) {
    // A session transition spans multiple JNI calls (reset, configure, import,
    // persist). Serialize the whole transaction, not just each bridge method.
    private val operationMutex = Mutex()

    /**
     * Engine calls and metadata probing are synchronous/native or file I/O work.
     * Keep them off the main thread; callers should invoke this from a lifecycle
     * coroutine. Once a session mutation begins, finish its save/load boundary
     * even if the UI lifecycle is cancelled; cancellation while waiting for the
     * adapter lock still propagates normally.
     */
    suspend fun prepare(request: NativeEditorLaunchRequest): NativeEditorSessionResult {
        operationMutex.lock()
        try {
            return withContext(Dispatchers.IO + NonCancellable) {
                if (request.mode !in setOf(
                        NativeEditorEntryMode.OPEN_DRAFT,
                        NativeEditorEntryMode.NEW_PROJECT
                    )
                ) {
                    return@withContext NativeEditorSessionResult(
                        success = false,
                        mode = request.mode,
                        message = "该快捷入口尚未接入对应编辑器工作流"
                    )
                }

                // Reject an invalid/missing draft before touching the live engine.
                // This is a read-only preflight, so an ordinary missing-file error must
                // never force an unnecessary engine-handle replacement or rollback.
                if (request.mode == NativeEditorEntryMode.OPEN_DRAFT) {
                    val fileName = request.projectFile
                    if (fileName.isNullOrBlank() ||
                        NativeProjectRepository.readDraftText(context, fileName) == null
                    ) {
                        return@withContext NativeEditorSessionResult(
                            success = false,
                            mode = request.mode,
                            message = "草稿不存在、为空或无法读取"
                        )
                    }
                }

                // The WebView fallback and Compose preview share this exact bridge.
                // Snapshot the live project before replacing its native handle so any
                // failed load/configuration can restore the engine before WebView resumes.
                val previousProject = engine.saveProjectText()?.takeIf { it.isNotBlank() }
                    ?: return@withContext NativeEditorSessionResult(
                        success = false,
                        mode = request.mode,
                        message = "无法保存当前引擎状态快照；已取消切换，原工程未修改"
                    )

                val result = when (request.mode) {
                    NativeEditorEntryMode.OPEN_DRAFT -> openDraft(request)
                    NativeEditorEntryMode.NEW_PROJECT -> createProject(request)
                    else -> error("Unsupported mode filtered above")
                }
                if (result.success) return@withContext result

                if (restoreProjectSnapshot(previousProject)) {
                    result
                } else {
                    result.copy(
                        message = result.message + "；并且原工程状态恢复失败，已保持 WebView 暂停，请勿继续操作",
                        fallbackSafe = false
                    )
                }
            }
        } finally {
            operationMutex.unlock()
        }
    }

    /**
     * Re-link one offline asset using the existing C ABI. The selected document is
     * copied into app-private storage first; the native asset ID (and therefore
     * every clip reference) remains unchanged. The previous project snapshot is
     * restored if the native update or durable draft save fails.
     */
    suspend fun relinkAsset(
        projectFileName: String,
        assetId: Long,
        selectedUri: Uri
    ): NativeMediaRelinkResult {
        if (assetId <= 0L) return NativeMediaRelinkResult(false, "素材标识无效")
        operationMutex.lock()
        var copiedFileName: String? = null
        var preserveCopyForRecovery = false
        try {
            val importedFilesOnCancellation = AtomicReference<List<String>>(emptyList())
            val imported = try {
                withContext(Dispatchers.IO) {
                    NativeMediaRepository.importUris(
                        context,
                        listOf(selectedUri),
                        cleanupCompletedOnCancellation = true
                    ).also { result ->
                        importedFilesOnCancellation.set(result.imported.map { it.fileName })
                    }
                }
            } catch (cancelled: CancellationException) {
                // withContext can discard a completed result if cancellation wins
                // while dispatching back to the caller. The import function has
                // returned at that point, so its internal cancellation handler
                // cannot see these completed files; clean them here.
                withContext(NonCancellable + Dispatchers.IO) {
                    importedFilesOnCancellation.get().forEach {
                        NativeMediaRepository.deleteImportedAsset(context, it)
                    }
                }
                throw cancelled
            }
            val selected = imported.imported.singleOrNull()
                ?: return NativeMediaRelinkResult(
                    false,
                    imported.errors.firstOrNull() ?: "所选文件无法导入到应用素材库"
                )
            copiedFileName = selected.fileName
            val file = NativeMediaRepository.resolveAsset(context, selected.fileName)
                ?: return NativeMediaRelinkResult(false, "导入文件无法安全定位")
            val previousProject = engine.saveProjectText()?.takeIf { it.isNotBlank() }
                ?: return NativeMediaRelinkResult(false, "无法备份当前工程，未执行重新链接")
            val expectedType = runCatching {
                val assets = JSONObject(previousProject).optJSONArray("assets") ?: return@runCatching ""
                (0 until assets.length()).asSequence()
                    .mapNotNull { assets.optJSONObject(it) }
                    .firstOrNull { it.optLong("id", 0L) == assetId }
                    ?.optString("type")
                    .orEmpty()
            }.getOrDefault("")
            if (expectedType !in setOf("video", "audio", "image")) {
                return NativeMediaRelinkResult(false, "工程中找不到该素材，未执行重新链接")
            }
            if (!selected.mimeType.startsWith("$expectedType/")) {
                return NativeMediaRelinkResult(false, "所选文件类型与原素材不一致，未更改工程")
            }
            return withContext(Dispatchers.IO + NonCancellable) {
                val args = JSONObject()
                    .put("asset_id", assetId)
                    .put("new_path", file.absolutePath)
                    .put("verify_digest", 1)
                    .toString()
                val nativeResult = runCatching {
                    JSONObject(engine.call("nc_media_relink", args))
                }.getOrNull()
                if (nativeResult?.optBoolean("ok", false) != true) {
                    return@withContext NativeMediaRelinkResult(
                        false,
                        nativeResult?.optString("message")
                            ?.takeIf { it.isNotBlank() } ?: "引擎拒绝重新链接；原素材引用未改变"
                    )
                }
                if (NativeProjectRepository.saveDraft(context, projectFileName, engine.saveProjectText().orEmpty()) == null) {
                    val restored = restoreProjectSnapshot(previousProject)
                    if (!restored) preserveCopyForRecovery = true
                    return@withContext NativeMediaRelinkResult(
                        false,
                        if (restored) "工程保存失败，已恢复原素材路径"
                        else "工程保存失败且引擎回滚失败；请勿继续操作",
                        engineStateSafe = restored
                    )
                }
                NativeMediaRelinkResult(
                    true,
                    "素材已重新链接，原素材 ID 和片段引用保持不变",
                    nativeResult.optJSONObject("result")?.optString("warning")
                        ?.takeIf { it.isNotBlank() }
                )
            }
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            return NativeMediaRelinkResult(false, error.message ?: "重新链接失败")
        } finally {
            if (copiedFileName != null) {
                // The imported copy is now referenced only when the relink and
                // project save succeeded. On failure remove the unreferenced copy.
                val referenced = runCatching {
                    val saved = NativeProjectRepository.readDraftText(context, projectFileName)
                    saved?.let { JSONObject(it).optJSONArray("assets") }?.let { assets ->
                        (0 until assets.length()).any { index ->
                            assets.optJSONObject(index)?.optString("path") ==
                                NativeMediaRepository.resolveAsset(context, copiedFileName!!)?.absolutePath
                        }
                    } == true
                }.getOrDefault(false)
                if (!referenced && !preserveCopyForRecovery) {
                    NativeMediaRepository.deleteImportedAsset(context, copiedFileName!!)
                }
            }
            operationMutex.unlock()
        }
    }

    suspend fun listMissingAssets(fileName: String): List<NativeOfflineAsset> =
        withContext(Dispatchers.IO) {
            val text = NativeProjectRepository.readDraftText(context, fileName) ?: return@withContext emptyList()
            val assets = runCatching { JSONObject(text).optJSONArray("assets") }.getOrNull()
                ?: return@withContext emptyList()
            buildList {
                for (index in 0 until assets.length()) {
                    val asset = assets.optJSONObject(index) ?: continue
                    val rawPath = asset.optString("path").trim()
                    val localPath = if (rawPath.startsWith("file://", ignoreCase = true)) {
                        runCatching { Uri.parse(rawPath).path }.getOrNull().orEmpty()
                    } else rawPath
                    if (localPath.isBlank() || !java.io.File(localPath).isFile) {
                        val id = asset.optLong("id", 0L)
                        if (id > 0L) add(
                            NativeOfflineAsset(
                                id,
                                asset.optString("name").ifBlank { "未命名素材" },
                                asset.optString("type").ifBlank { "unknown" }
                            )
                        )
                    }
                }
            }
        }

    suspend fun saveCurrentDraft(fileName: String): NativeDraft? {
        operationMutex.lock()
        try {
            return withContext(Dispatchers.IO + NonCancellable) { saveCurrentDraftBlocking(fileName) }
        } finally {
            operationMutex.unlock()
        }
    }

    /** Save back to the exact .nclip identity returned by prepare(), never a display-name guess. */
    private fun saveCurrentDraftBlocking(fileName: String): NativeDraft? {
        val text = engine.saveProjectText() ?: return null
        return NativeProjectRepository.saveDraft(context, fileName, text)
    }

    /**
     * New projects must never overwrite an existing draft with the same display name.
     * Subsequent saves can target the returned savedDraftFile explicitly in the host.
     */
    private fun saveNewDraftBlocking(projectName: String): NativeDraft? {
        val text = engine.saveProjectText() ?: return null
        val baseName = projectName.removeSuffix(".nclip").removeSuffix(".NCLIP")
            .filter { it.isLetterOrDigit() || it == ' ' || it == '_' || it == '-' }
            .trim()
            .take(80)
            .ifBlank { "未命名项目" }
        var suffix = 1
        while (suffix <= 10_000) {
            val candidate = if (suffix == 1) {
                "${baseName}.nclip"
            } else {
                "${baseName}_${suffix}.nclip"
            }
            val created = NativeProjectRepository.createDraftIfAbsent(context, candidate, text)
            if (created != null) return created
            // A collision (including an AtomicFile backup) is not permission to
            // overwrite; move to the next deterministic name instead.
            if (NativeProjectRepository.resolveDraft(context, candidate) == null &&
                !java.io.File(context.filesDir, candidate + ".bak").exists() &&
                !java.io.File(context.filesDir, candidate + ".new").exists()
            ) return null // creation failed for a reason other than name collision
            suffix += 1
        }
        return null
    }

    private fun openDraft(request: NativeEditorLaunchRequest): NativeEditorSessionResult {
        val fileName = request.projectFile ?: return failure(request.mode, "缺少草稿文件名")
        val text = NativeProjectRepository.readDraftText(context, fileName)
            ?: return failure(request.mode, "草稿不存在、为空或无法读取")
        val missingMaterialEntries = findMissingProjectAssets(text)
        val missingMaterials = missingMaterialEntries.map { it.name }
        // Always load into a fresh handle so a failed/partial load cannot contaminate
        // the previously active native project session.
        if (!engine.startNewProjectSession()) {
            return failure(request.mode, "无法创建用于恢复草稿的引擎实例")
        }
        val result = runCatching { JSONObject(engine.loadProjectText(text)) }.getOrNull()
            ?: return failure(request.mode, "引擎返回了无法解析的载入结果")
        if (!result.optBoolean("ok", false)) {
            return failure(request.mode, result.optString("message").ifBlank { "工程载入失败" })
        }
        return NativeEditorSessionResult(
            success = true,
            mode = request.mode,
            message = if (missingMaterials.isEmpty()) {
                "工程已载入"
            } else {
                "工程已载入，但有 " + missingMaterials.size + " 个素材文件缺失；对应片段可能无法预览或导出"
            },
            missingMaterials = missingMaterials,
            savedDraftFile = fileName
        )
    }

    private fun createProject(request: NativeEditorLaunchRequest): NativeEditorSessionResult {
        if (!engine.startNewProjectSession()) {
            return failure(request.mode, "无法创建新的引擎工程实例")
        }

        // Apply the options selected on the native create-project screen to the
        // core project itself; they must not remain UI-only state.
        val projectName = request.projectName?.trim()?.takeIf { it.isNotEmpty() } ?: "我的项目"
        val renameResult = engineResult(
            "rename_project",
            JSONObject().put("name", projectName)
        )
        if (renameResult == null) {
            return failure(request.mode, "项目名称写入引擎失败")
        }

        val (canvasWidth, canvasHeight) = canvasDimensions(
            request.aspectRatio ?: "9:16",
            request.resolution ?: "1080P"
        )
        if (engineResult("canvas", JSONObject()
                .put("width", canvasWidth)
                .put("height", canvasHeight)) == null
        ) {
            return failure(request.mode, "项目画布设置失败")
        }

        val frameRate = request.frameRate?.toLongOrNull()?.takeIf { it in setOf(24L, 30L, 60L) } ?: 30L
        if (engineResult("nc_set_project_frame_rate", JSONObject()
                .put("num", frameRate)
                .put("den", 1L)) == null
        ) {
            return failure(request.mode, "项目帧率设置失败")
        }

        val imported = mutableListOf<String>()
        val importedVisualAssetIds = mutableListOf<Long>()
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
            if (result?.optBoolean("ok", false) == true && assetId > 0L) {
                imported += fileName
                // Template slots are video-track clips. Audio assets remain imported
                // in the project, but are not offered to the visual-slot matcher.
                if (mediaType != 1) importedVisualAssetIds += assetId
            } else failed += fileName
        }

        var templateSummary: String? = null
        val templateId = request.templateId?.trim().orEmpty()
        if (templateId.isNotEmpty()) {
            if (importedVisualAssetIds.isEmpty()) {
                return failure(
                    request.mode,
                    "模板“${templateId}”需要至少一个成功导入的视频或图片素材；音频素材不会填入视频镜头槽位"
                ).copy(importedCount = imported.size, failedMaterials = failed)
            }
            val applyArgs = JSONObject()
                .put("template_id", templateId)
                .put("material_ids", org.json.JSONArray().apply {
                    importedVisualAssetIds.forEach { put(it) }
                })
            val applyResult = runCatching {
                JSONObject(engine.call("nc_template_apply", applyArgs.toString()))
            }.getOrNull()
            if (applyResult?.optBoolean("ok", false) != true) {
                val reason = applyResult?.optString("message")
                    ?.takeIf { it.isNotBlank() } ?: "引擎未能套用所选模板"
                return failure(request.mode, "模板套用失败：$reason")
                    .copy(importedCount = imported.size, failedMaterials = failed)
            }
            templateSummary = applyResult.optJSONObject("result")?.optString("summary")
                ?.takeIf { !it.isNullOrBlank() }
        }

        // Persist immediately so a newly-created project or a partially imported
        // template-filled project is not lost before the editor host's first autosave.
        val draft = saveNewDraftBlocking(request.projectName ?: "我的项目")
            ?: return NativeEditorSessionResult(
                success = false,
                mode = request.mode,
                message = "工程已创建，但草稿保存失败；请勿退出后重试素材导入",
                importedCount = imported.size,
                failedMaterials = failed
            )

        if (failed.isNotEmpty()) {
            return NativeEditorSessionResult(
                // The core project is valid and saved; let the host open it so
                // the user can continue with successful imports and retry failed ones.
                success = true,
                mode = request.mode,
                message = buildString {
                    append("工程已创建并保存；${imported.size} 个素材登记成功，${failed.size} 个失败")
                    templateSummary?.let { append("；模板结果：").append(it) }
                },
                importedCount = imported.size,
                failedMaterials = failed,
                savedDraftFile = draft.fileName
            )
        }
        return NativeEditorSessionResult(
            success = true,
            mode = request.mode,
            message = buildString {
                append(if (imported.isEmpty()) "空白工程已创建并保存" else "工程已创建、保存，${imported.size} 个素材已登记")
                templateSummary?.let { append("；模板结果：").append(it) }
            },
            importedCount = imported.size,
            savedDraftFile = draft.fileName
        )
    }

    /**
     * NCLIP stores each asset filesystem path. Loading validates project structure,
     * not file existence, so detect offline media before handing the session to UI.
     * Missing media is a warning, not a load blocker: the project remains editable.
     */
    private fun findMissingProjectAssets(projectText: String): List<NativeMissingMaterial> {
        val assets = runCatching { JSONObject(projectText).optJSONArray("assets") }.getOrNull()
            ?: return emptyList()
        val missing = linkedMapOf<Long, NativeMissingMaterial>()
        for (index in 0 until assets.length()) {
            val asset = assets.optJSONObject(index) ?: continue
            val assetId = asset.optLong("id", 0L)
            if (assetId <= 0L) continue
            val path = asset.optString("path").trim()
            val localPath = if (path.startsWith("file://", ignoreCase = true)) {
                runCatching { android.net.Uri.parse(path).path }.getOrNull().orEmpty()
            } else path
            if (localPath.isEmpty() || !java.io.File(localPath).isFile) {
                val name = asset.optString("name").ifBlank {
                    java.io.File(path).name.ifBlank { "未命名素材" }
                }
                missing[assetId] = NativeMissingMaterial(
                    assetId = assetId,
                    name = name,
                    expectedType = asset.optString("type").lowercase()
                )
            }
        }
        return missing.values.toList()
    }

    /** Restore the pre-handoff project into a fresh handle after a failed transaction. */
    private fun restoreProjectSnapshot(projectText: String): Boolean {
        if (!engine.startNewProjectSession()) return false
        val restored = runCatching { JSONObject(engine.loadProjectText(projectText)) }.getOrNull()
            ?: return false
        return restored.optBoolean("ok", false)
    }

    /** Return a successful engine response, or null for any rejected/invalid call. */
    private fun engineResult(operation: String, args: JSONObject): JSONObject? =
        runCatching { JSONObject(engine.call(operation, args.toString())) }
            .getOrNull()
            ?.takeIf { it.optBoolean("ok", false) }

    /**
     * Resolution presets define the short edge: 1080P = 1080 px,
     * 2K = 1440 px, 4K = 2160 px. Aspect ratio determines the long edge.
     */
    private fun canvasDimensions(aspectRatio: String, resolution: String): Pair<Int, Int> {
        val parts = aspectRatio.split(":")
        val numerator = parts.getOrNull(0)?.toIntOrNull()?.takeIf { it > 0 } ?: 9
        val denominator = parts.getOrNull(1)?.toIntOrNull()?.takeIf { it > 0 } ?: 16
        val shortEdge = when (resolution) {
            "2K" -> 1440
            "4K" -> 2160
            else -> 1080
        }
        return if (numerator >= denominator) {
            (shortEdge * numerator / denominator) to shortEdge
        } else {
            shortEdge to (shortEdge * denominator / numerator)
        }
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
