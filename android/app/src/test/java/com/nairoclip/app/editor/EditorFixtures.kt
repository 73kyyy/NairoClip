package com.nairoclip.app.editor

import org.json.JSONObject

internal fun stateJson(revision: Long = 2, projectId: Long = 7): String = """
    {"ok":true,"result":{"revision":$revision,
    "project":{"id":$projectId,"sequence_id":11,"name":"Test","width":1920,"height":1080,"duration_us":5000000},
    "tracks":[{"id":12,"index":0,"name":"V1","type":0,"locked":0,"muted":0,"hidden":0,
    "clips":[{"id":13,"asset_id":14,"start_us":0,"duration_us":4000000,"speed_num":1,"speed_den":1,"enabled":1}]}],
    "can_undo":1,"can_redo":0}}
""".trimIndent()

internal val selection = ClipSelection(12, 13)

internal fun reply(request: String, status: String = "accepted", revision: Long = 3): String {
    val json = JSONObject().put("commandId", JSONObject(request).getString("commandId"))
        .put("status", status).put("newRevision", revision).put("undoAvailable", true)
    if (status != "accepted") json.put("error", JSONObject().put("code", "NC-PROJECT-REVISION_CONFLICT")
        .put("message", "Changed").put("recoverable", true))
    return json.toString()
}
