package com.nairoclip.app

import org.json.JSONObject

/**
 * Typed, UI-toolkit-neutral model-management facade.
 *
 * Compose and the existing WebView UI must call this same facade contract;
 * network transport, user consent, file verification and atomic installation
 * remain platform responsibilities. This class only drives the Core model
 * state machine through NativeEngineBridge and never pretends a download ran.
 */
data class ModelCatalogEntry(
    val id: String,
    val name: String,
    val description: String,
    val version: String,
    val sizeBytes: Long,
    val artifactReady: Boolean,
    val requiresPro: Boolean,
    val capability: Int,
    val status: Int,
    /** App heartbeat + membership entitlement gate; not model/runtime readiness. */
    val allowed: Boolean
) {
    val entitlementAllowed: Boolean get() = allowed
    /** No in-app signed-manifest verifier/downloader is wired yet; catalog metadata alone cannot authorize download. */
    val canDownload: Boolean get() = false
    /** No feature-to-model resolver/provider/session readiness adapter is shipped yet. */
    val runtimeReady: Boolean get() = false
}

data class ModelOperationResult(
    val ok: Boolean,
    val code: Int,
    val message: String,
    val result: JSONObject
)

data class ModelDownloadSnapshot(
    val found: Boolean,
    val phase: Int,
    val totalBytes: Long,
    val downloadedBytes: Long,
    val message: String
)

data class ModelResumePlan(
    val offsetBytes: Long,
    val counterHex: String,
    val intraBlockSkip: Int
)

data class ModelStorageStats(
    val modelBytes: Long,
    val installedCount: Int,
    val corruptCount: Int,
    val usageText: String,
    val modelText: String
)

class ModelRuntimeFacade(
    private val bridge: NativeEngineBridge
) {
    fun modelsDirectory(): String = bridge.modelsDir()

    @Synchronized
    fun catalog(): List<ModelCatalogEntry> {
        return try {
            val root = JSONObject(bridge.models())
            val models = root.optJSONArray("models") ?: return emptyList()
            buildList {
                for (i in 0 until models.length()) {
                    val item = models.optJSONObject(i) ?: continue
                    add(
                        ModelCatalogEntry(
                            id = item.optString("id"),
                            name = item.optString("name"),
                            description = item.optString("description"),
                            version = item.optString("version"),
                            sizeBytes = item.optLong("size_bytes"),
                            artifactReady = item.optBoolean("artifact_ready"),
                            requiresPro = item.optInt("requires_pro") != 0,
                            capability = item.optInt("capability"),
                            status = item.optInt("status"),
                            allowed = item.optInt("allowed") != 0
                        )
                    )
                }
            }
        } catch (_: Throwable) {
            emptyList()
        }
    }

    fun downloadBegin(
        modelId: String,
        totalBytes: Long,
        nowUnix: Long = System.currentTimeMillis() / 1000
    ) = call("nc_model_download_begin", JSONObject()
        .put("model_id", modelId)
        .put("total_bytes", totalBytes)
        .put("now_unix", nowUnix))

    fun downloadProgress(
        modelId: String,
        downloadedBytes: Long,
        nowUnix: Long = System.currentTimeMillis() / 1000
    ) = call("nc_model_download_progress", JSONObject()
        .put("model_id", modelId)
        .put("downloaded_bytes", downloadedBytes)
        .put("now_unix", nowUnix))

    fun downloadPause(
        modelId: String,
        nowUnix: Long = System.currentTimeMillis() / 1000
    ) = lifecycle("nc_model_download_pause", modelId, nowUnix)

    fun downloadResume(
        modelId: String,
        nowUnix: Long = System.currentTimeMillis() / 1000
    ) = lifecycle("nc_model_download_resume", modelId, nowUnix)

    fun downloadCancel(
        modelId: String,
        nowUnix: Long = System.currentTimeMillis() / 1000
    ) = lifecycle("nc_model_download_cancel", modelId, nowUnix)

    fun downloadFinish(
        modelId: String,
        nowUnix: Long = System.currentTimeMillis() / 1000
    ) = lifecycle("nc_model_download_finish", modelId, nowUnix)

    fun downloadFail(
        modelId: String,
        reason: String,
        nowUnix: Long = System.currentTimeMillis() / 1000
    ) = call("nc_model_download_fail", JSONObject()
        .put("model_id", modelId)
        .put("reason", reason)
        .put("now_unix", nowUnix))

    fun downloadState(modelId: String): Pair<ModelOperationResult, ModelDownloadSnapshot?> {
        val result = call("nc_model_download_state", JSONObject().put("model_id", modelId))
        if (!result.ok) return result to null
        val data = result.result
        return result to ModelDownloadSnapshot(
            found = data.optBoolean("found"),
            phase = data.optInt("phase"),
            totalBytes = data.optLong("total_bytes"),
            downloadedBytes = data.optLong("downloaded_bytes"),
            message = data.optString("message")
        )
    }

    fun resumePlan(
        modelId: String,
        downloadedBytes: Long
    ): Pair<ModelOperationResult, ModelResumePlan?> {
        val result = call("nc_model_resume_plan", JSONObject()
            .put("model_id", modelId)
            .put("downloaded_bytes", downloadedBytes))
        if (!result.ok) return result to null
        val data = result.result
        return result to ModelResumePlan(
            offsetBytes = data.optLong("offset_bytes"),
            counterHex = data.optString("counter_hex"),
            intraBlockSkip = data.optInt("intra_block_skip")
        )
    }

    fun storageStats(
        deviceTotalBytes: Long,
        deviceFreeBytes: Long
    ): Pair<ModelOperationResult, ModelStorageStats?> {
        val result = call("nc_model_storage_stats", JSONObject()
            .put("device_total_bytes", deviceTotalBytes)
            .put("device_free_bytes", deviceFreeBytes))
        if (!result.ok) return result to null
        val data = result.result
        return result to ModelStorageStats(
            modelBytes = data.optLong("model_bytes"),
            installedCount = data.optInt("installed_count"),
            corruptCount = data.optInt("corrupt_count"),
            usageText = data.optString("usage_text"),
            modelText = data.optString("model_text")
        )
    }

    /** Core still verifies the exact catalog revision and SHA-256 before accepting installation. */
    fun install(modelId: String, filePath: String): ModelOperationResult =
        parseResult(bridge.installModel(modelId, filePath))

    fun remove(modelId: String): ModelOperationResult =
        parseResult(bridge.removeModel(modelId))

    /**
     * Core task ledger only; this does not resolve models or create an inference session.
     * Call only after artifact/version/hash validation, provider checks and a real session
     * have succeeded. Never use task progress as a substitute for measured inference.
     */
    fun aiTaskBegin(feature: Int, targetId: Long = 0L): ModelOperationResult =
        ModelOperationResult(
            ok = false,
            code = 6, // NC_ERROR_UNSUPPORTED
            message = "AI 功能 $feature（目标 $targetId）的推理运行时尚未就绪：模型解析器、执行适配器或推理 Session 尚未验收",
            result = JSONObject()
        )

    fun aiTaskProgress(progress: Double, stageNote: String): ModelOperationResult =
        call("nc_ai_task_progress", JSONObject()
            .put("progress", progress.coerceIn(0.0, 1.0))
            .put("stage_note", stageNote))

    fun aiTaskSucceed(resultPayload: String): ModelOperationResult =
        call("nc_ai_task_succeed", JSONObject().put("result_payload", resultPayload))

    fun aiTaskFail(reason: String, retryable: Boolean): ModelOperationResult =
        call("nc_ai_task_fail", JSONObject()
            .put("reason", reason)
            .put("retryable", if (retryable) 1 else 0))

    fun aiTaskCancel(): ModelOperationResult =
        call("nc_ai_task_cancel", JSONObject())

    fun aiTaskReset(): ModelOperationResult =
        call("nc_ai_task_reset", JSONObject())

    fun aiTaskStatus(): ModelOperationResult =
        call("nc_ai_task_status", JSONObject())

    private fun lifecycle(
        operation: String,
        modelId: String,
        nowUnix: Long
    ) = call(operation, JSONObject()
        .put("model_id", modelId)
        .put("now_unix", nowUnix))

    private fun call(operation: String, args: JSONObject): ModelOperationResult =
        parseResult(bridge.call(operation, args.toString()))

    private fun parseResult(raw: String): ModelOperationResult {
        return try {
            val root = JSONObject(raw)
            ModelOperationResult(
                ok = root.optBoolean("ok"),
                code = root.optInt("code", -1),
                message = root.optString("message"),
                result = root.optJSONObject("result") ?: JSONObject()
            )
        } catch (e: Throwable) {
            ModelOperationResult(
                ok = false,
                code = -1,
                message = "模型接口返回无效 JSON：${e.message}",
                result = JSONObject()
            )
        }
    }
}
