package com.nairoclip.app.editor

import org.json.JSONObject

data class ClipSelection(val trackId: Long, val clipId: Long)

sealed interface ClipEdit {
    data class Move(val startUs: Long) : ClipEdit
    data class Split(val atUs: Long) : ClipEdit
    data class SetFilter(val style: Int, val intensity: Double) : ClipEdit
    data class SetTransition(val toClipId: Long, val type: Int, val durationUs: Long) : ClipEdit
    data object Remove : ClipEdit
}

internal fun ClipEdit.request(snapshot: EditorSnapshot, selection: ClipSelection, id: String): String {
    val track = snapshot.tracks.single { it.id == selection.trackId }
    val clip = track.clips.single { it.id == selection.clipId }
    check(!track.locked) { "Track is locked" }
    val payload = JSONObject()
        .put("sequenceId", snapshot.sequenceId)
        .put("trackId", track.id)
        .put("clipId", clip.id)
    fun time(key: String, us: Long) {
        require(us >= 0) { "Time must be nonnegative" }
        payload.put(key, JSONObject().put("ticks", us).put("timebase",
            JSONObject().put("num", 1).put("den", 1_000_000)))
    }
    val type = when (this) {
        is ClipEdit.Move -> {
            require(startUs <= Long.MAX_VALUE - clip.durationUs) { "Clip end overflow" }
            time("targetStart", startUs)
            "clip.move"
        }
        is ClipEdit.Split -> {
            require(atUs > clip.startUs && atUs < clip.startUs + clip.durationUs) {
                "Split must be inside the clip"
            }
            time("at", atUs)
            "clip.split"
        }
        ClipEdit.Remove -> "clip.remove"
        is ClipEdit.SetFilter -> {
            require(track.type == 0 && style in 0..13 && intensity in 0.0..100.0) { "Invalid clip filter" }
            payload.put("style", style).put("intensity", intensity)
            "clip.filter"
        }
        is ClipEdit.SetTransition -> {
            val target = TransitionTarget(track.id, clip.id, toClipId)
            val limit = track.transitionLimit(target)
            val durationValid = if (type == -1) durationUs == 0L else durationUs in 1L..limit
            require(limit > 0 && type in -1..33 && durationValid) { "Invalid clip transition" }
            payload.put("toClipId", toClipId).put("type", type).put("durationUs", durationUs)
            "transition.set"
        }
    }
    return JSONObject().put("schemaVersion", 1).put("commandId", id)
        .put("projectId", snapshot.projectId).put("expectedRevision", snapshot.revision)
        .put("commandType", type).put("origin", "user").put("payload", payload).toString()
}

data class EditorFailure(val code: String, val message: String, val recoverable: Boolean = true)

internal data class CommandReply(val accepted: Boolean, val revision: Long, val failure: EditorFailure?) {
    companion object {
        fun parse(json: String, commandId: String): CommandReply {
            val result = JSONObject(json)
            require(result.text("commandId") == commandId) { "Command response ID mismatch" }
            val status = result.text("status")
            require(status in setOf("accepted", "rejected", "partially_applied")) { "Unknown command status" }
            val revision = result.integer("newRevision")
            result.strictBoolean("undoAvailable")
            val failure = if (status == "accepted") {
                require(!result.has("error")) { "Accepted command contains an error" }
                null
            } else {
                val error = result.getJSONObject("error")
                EditorFailure(error.text("code"), error.text("message"), error.strictBoolean("recoverable"))
            }
            return CommandReply(status == "accepted", revision, failure)
        }
    }
}
