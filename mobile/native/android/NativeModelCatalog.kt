package com.nairoclip.app

import org.json.JSONArray
import org.json.JSONObject

internal enum class NativeModelInstallStatus(val wireValue: Int) {
    NOT_DOWNLOADED(0),
    DOWNLOADING(1),
    INSTALLED(2),
    CORRUPT(3),
    UPDATE_AVAILABLE(4),
    VERIFYING(5),
    UNKNOWN(-1);

    companion object {
        fun fromWire(value: Int): NativeModelInstallStatus =
            entries.firstOrNull { it.wireValue == value && it != UNKNOWN } ?: UNKNOWN
    }
}

internal data class NativeModelCatalogEntry(
    val id: String,
    val name: String,
    val version: String,
    val sizeBytes: Long,
    val requiresPro: Boolean,
    val capability: Int,
    val status: NativeModelInstallStatus,
    val allowed: Boolean
)

internal data class NativeModelCatalogSnapshot(
    val models: List<NativeModelCatalogEntry>,
    val errorMessage: String? = null
)

/**
 * Parses the stable JSON envelope emitted by NativeEngineBridge.nativeModels.
 *
 * This is deliberately a presentation/data-boundary parser only. Device tier
 * and quantization decisions remain owned by the core model-manager contract;
 * Android must not silently reimplement those rules in UI code.
 */
internal object NativeModelCatalogParser {
    fun parse(raw: String): NativeModelCatalogSnapshot {
        if (raw.isBlank()) {
            return NativeModelCatalogSnapshot(emptyList(), "模型目录响应为空")
        }
        return try {
            val root = JSONObject(raw)
            val array = root.optJSONArray("models")
                ?: return NativeModelCatalogSnapshot(emptyList(), "模型目录缺少 models 数组")
            val parsed = parseEntries(array)
            NativeModelCatalogSnapshot(parsed)
        } catch (error: Exception) {
            NativeModelCatalogSnapshot(
                emptyList(),
                "模型目录格式无效：${error.message ?: error.javaClass.simpleName}"
            )
        }
    }

    private fun parseEntries(array: JSONArray): List<NativeModelCatalogEntry> {
        val seen = HashSet<String>()
        val result = ArrayList<NativeModelCatalogEntry>(array.length())
        for (index in 0 until array.length()) {
            val item = array.optJSONObject(index) ?: continue
            val id = item.optString("id").trim()
            val name = item.optString("name").trim()
            val sizeBytes = item.optLong("size_bytes", -1L)
            if (id.isEmpty() || name.isEmpty() || sizeBytes <= 0L || !seen.add(id)) continue

            result += NativeModelCatalogEntry(
                id = id,
                name = name,
                version = item.optString("version").trim(),
                sizeBytes = sizeBytes,
                requiresPro = item.optInt("requires_pro", 0) == 1,
                capability = item.optInt("capability", -1),
                status = NativeModelInstallStatus.fromWire(item.optInt("status", -1)),
                allowed = item.optInt("allowed", 0) == 1
            )
        }
        return result
    }
}
