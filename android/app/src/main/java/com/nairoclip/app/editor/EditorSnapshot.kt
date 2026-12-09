package com.nairoclip.app.editor

import org.json.JSONObject

data class EditorClip(
    val id: Long,
    val assetId: Long,
    val startUs: Long,
    val durationUs: Long,
    val speedNumerator: Long,
    val speedDenominator: Long,
    val enabled: Boolean,
    val filter: ClipFilter? = null,
    val waveform: List<Float> = emptyList()
)

data class ClipFilter(val style: Int, val intensity: Double)
data class EditorTransition(val id: Long, val fromClipId: Long, val toClipId: Long, val type: Int, val durationUs: Long)
data class TransitionTarget(val trackId: Long, val fromClipId: Long, val toClipId: Long)

data class EditorTrack(
    val id: Long,
    val index: Int,
    val name: String,
    val type: Int,
    val locked: Boolean,
    val muted: Boolean,
    val hidden: Boolean,
    val clips: List<EditorClip>,
    val transitions: List<EditorTransition> = emptyList()
) {
    fun transitionLimit(target: TransitionTarget): Long {
        if (id != target.trackId || type != 0 || locked) return 0
        val index = clips.indexOfFirst { it.id == target.fromClipId }
        val from = clips.getOrNull(index)?.takeIf { it.enabled } ?: return 0
        val to = clips.getOrNull(index + 1)?.takeIf { it.id == target.toClipId && it.enabled } ?: return 0
        val gap = to.startUs - (from.startUs + from.durationUs)
        return if (gap < 0) 0 else minOf(from.durationUs, to.durationUs, if (gap == 0L) Long.MAX_VALUE else gap)
    }
}

data class EditorSnapshot(
    val projectId: Long,
    val sequenceId: Long,
    val revision: Long,
    val name: String,
    val width: Int,
    val height: Int,
    val durationUs: Long,
    val tracks: List<EditorTrack>,
    val canUndo: Boolean,
    val canRedo: Boolean,
    val assetNames: Map<Long, String> = emptyMap(),
    val assetPaths: Map<Long, String> = emptyMap(),
    val generation: Long = 0
) {
    companion object {
        /** JNI state() returns an envelope, not the project object itself. */
        fun parse(json: String): EditorSnapshot {
            val envelope = JSONObject(json)
            check(envelope.strictBoolean("ok")) {
                envelope.optString("message", "Engine state unavailable")
            }
            val state = envelope.getJSONObject("result")
            val project = state.getJSONObject("project")
            val projectId = project.integer("id", 1)
            val sequenceId = project.integer("sequence_id", 1)
            val revision = state.integer("revision")
            val width = project.integer("width", 1, 16384).toInt()
            val height = project.integer("height", 1, 16384).toInt()
            val duration = project.integer("duration_us")
            require(width > 0 && height > 0 && duration >= 0) {
                "Invalid project dimensions or duration"
            }
            val rows = state.getJSONArray("tracks")
            val trackIds = mutableSetOf<Long>()
            val clipIds = mutableSetOf<Long>()
            val tracks = List(rows.length()) { row ->
                val track = rows.getJSONObject(row)
                val items = track.getJSONArray("clips")
                val clips = List(items.length()) { column ->
                    val clip = items.getJSONObject(column)
                    EditorClip(
                        id = clip.integer("id", 1),
                        assetId = clip.integer("asset_id"),
                        startUs = clip.integer("start_us"),
                        durationUs = clip.integer("duration_us"),
                        speedNumerator = clip.integer("speed_num", 1),
                        speedDenominator = clip.integer("speed_den", 1),
                        enabled = clip.flag("enabled"),
                        filter = if (clip.has("filter_style") || clip.has("filter_intensity")) {
                            val intensity = clip.get("filter_intensity")
                            require(intensity is Number && intensity.toDouble() in 0.0..100.0)
                            ClipFilter(clip.integer("filter_style", 0, Int.MAX_VALUE.toLong()).toInt(), intensity.toDouble())
                        } else null
                    ).also {
                        require(clipIds.add(it.id)) { "Duplicate clip ID" }
                        require(it.startUs <= Long.MAX_VALUE - it.durationUs) { "Clip end overflow" }
                        require(it.id > 0 && it.startUs >= 0 && it.durationUs >= 0) {
                            "Invalid clip at track $row, slot $column"
                        }
                        require(it.speedNumerator > 0 && it.speedDenominator > 0) {
                            "Invalid clip speed at track $row, slot $column"
                        }
                    }
                }
                EditorTrack(
                    id = track.integer("id", 1),
                    index = track.integer("index", 0, Int.MAX_VALUE.toLong()).toInt(),
                    name = track.text("name"),
                    type = track.integer("type", 0, Int.MAX_VALUE.toLong()).toInt(),
                    locked = track.flag("locked"),
                    muted = track.flag("muted"),
                    hidden = track.flag("hidden"),
                    clips = clips,
                    transitions = track.optJSONArray("transitions")?.let { entries ->
                        List(entries.length()) { index ->
                            val entry = entries.getJSONObject(index)
                            EditorTransition(entry.integer("id", 1), entry.integer("from", 1), entry.integer("to", 1),
                                entry.integer("type", 0, Int.MAX_VALUE.toLong()).toInt(), entry.integer("duration_us", 1))
                        }
                    } ?: emptyList()
                ).also {
                    require(trackIds.add(it.id)) { "Duplicate track ID" }
                    require(it.id > 0 && it.index == row) { "Invalid track at slot $row" }
                }
            }
            return EditorSnapshot(
                projectId = projectId,
                sequenceId = sequenceId,
                revision = revision,
                name = project.text("name"),
                width = width,
                height = height,
                durationUs = duration,
                tracks = tracks,
                canUndo = state.flag("can_undo"),
                canRedo = state.flag("can_redo"),
                assetNames = buildMap {
                    state.optJSONArray("assets")?.let { assets ->
                        repeat(assets.length()) { index ->
                            val asset = assets.getJSONObject(index)
                            if (asset.has("id") && asset.has("name")) put(asset.integer("id", 1), asset.text("name"))
                        }
                    }
                },
                assetPaths = buildMap {
                    state.optJSONArray("assets")?.let { assets ->
                        repeat(assets.length()) { index ->
                            val asset = assets.getJSONObject(index)
                            if (asset.has("path")) {
                                val path = asset.text("path")
                                if (path.startsWith('/')) put(asset.integer("id", 1), path)
                            }
                        }
                    }
                }
            )
        }
    }
}

// Android's getLong/getBoolean coerce strings and decimals; engine contracts do not.
internal fun JSONObject.integer(key: String, min: Long = 0, max: Long = Long.MAX_VALUE): Long {
    val value = get(key)
    require(value is Int || value is Long) { "$key must be an integer" }
    val number = (value as Number).toLong()
    require(number in min..max) { "$key is out of range" }
    return number
}

internal fun JSONObject.flag(key: String): Boolean = integer(key, 0, 1) == 1L

internal fun JSONObject.text(key: String): String {
    val value = get(key)
    require(value is String) { "$key must be a string" }
    return value
}

internal fun JSONObject.strictBoolean(key: String): Boolean {
    val value = get(key)
    require(value is Boolean) { "$key must be a boolean" }
    return value
}
