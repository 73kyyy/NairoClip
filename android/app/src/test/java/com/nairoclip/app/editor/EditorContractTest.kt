package com.nairoclip.app.editor

import org.json.JSONObject
import org.junit.Assert.*
import org.junit.Test

class EditorContractTest {
    @Test fun snapshotUsesEngineScopeAndMicroseconds() {
        val state = EditorSnapshot.parse(stateJson())
        assertEquals(7L, state.projectId)
        assertEquals(11L, state.sequenceId)
        assertEquals(2L, state.revision)
        assertEquals(4_000_000L, state.tracks.single().clips.single().durationUs)
    }

    @Test fun numericCoercionAndPartialSlotsAreRejected() {
        for (bad in listOf(
            stateJson().replace("\"id\":13", "\"id\":\"13\""),
            stateJson().replace("\"id\":13", "\"id\":13.1"),
            stateJson().replace("\"id\":13", "\"id\":9223372036854775808"),
            stateJson().replace("\"speed_den\":1", "\"speed_den\":0"),
            stateJson().replace("\"locked\":0", "\"locked\":2"),
            stateJson().replace("\"revision\":2,", ""),
            stateJson().replace("\"name\":\"Test\"", "\"name\":null"),
            "{\"ok\":false,\"message\":\"failed\"}",
            stateJson().replace(Regex("\\{\\\"id\\\":13[^}]+}"), "{}")
        )) {
            assertThrows(Exception::class.java) { EditorSnapshot.parse(bad) }
        }
    }

    @Test fun duplicateStableIdsAndClipEndOverflowAreRejected() {
        val json = JSONObject(stateJson())
        val clips = json.getJSONObject("result").getJSONArray("tracks").getJSONObject(0).getJSONArray("clips")
        clips.put(clips.getJSONObject(0))
        assertThrows(Exception::class.java) { EditorSnapshot.parse(json.toString()) }
        assertThrows(Exception::class.java) {
            EditorSnapshot.parse(stateJson().replace("\"start_us\":0", "\"start_us\":9223372036854775807"))
        }
    }

    @Test fun moveBuildsExactNativeEnvelope() {
        val request = JSONObject(ClipEdit.Move(1_234_567).request(EditorSnapshot.parse(stateJson()), selection, "move-1"))
        assertEquals(7L, request.getLong("projectId"))
        assertEquals(2L, request.getLong("expectedRevision"))
        assertEquals("clip.move", request.getString("commandType"))
        val payload = request.getJSONObject("payload")
        assertEquals(11L, payload.getLong("sequenceId"))
        assertEquals(12L, payload.getLong("trackId"))
        assertEquals(13L, payload.getLong("clipId"))
        assertEquals(1_234_567L, payload.getJSONObject("targetStart").getLong("ticks"))
        assertEquals(1_000_000L, payload.getJSONObject("targetStart").getJSONObject("timebase").getLong("den"))
    }

    @Test fun staleSelectionLockedTrackAndBoundarySplitsFailBeforeMutation() {
        val snapshot = EditorSnapshot.parse(stateJson())
        for (edit in listOf(ClipEdit.Split(0), ClipEdit.Split(4_000_000), ClipEdit.Move(-1))) {
            assertThrows(Exception::class.java) { edit.request(snapshot, selection, "test") }
        }
        assertThrows(Exception::class.java) { ClipEdit.Remove.request(snapshot, ClipSelection(12, 99), "test") }
        val locked = EditorSnapshot.parse(stateJson().replace("\"locked\":0", "\"locked\":1"))
        assertThrows(Exception::class.java) { ClipEdit.Remove.request(locked, selection, "test") }
    }

    @Test fun filterRoundTripsSnapshotAndValidatesCommand() {
        val json = stateJson().replace("\"speed_den\":1", "\"speed_den\":1,\"filter_style\":2,\"filter_intensity\":42.5")
        val snapshot = EditorSnapshot.parse(json)
        assertEquals(ClipFilter(2, 42.5), snapshot.tracks.single().clips.single().filter)
        val request = JSONObject(ClipEdit.SetFilter(3, 25.0).request(snapshot, selection, "filter-1"))
        assertEquals("clip.filter", request.getString("commandType"))
        assertEquals(25.0, request.getJSONObject("payload").getDouble("intensity"), 0.0)
        assertThrows(IllegalArgumentException::class.java) {
            ClipEdit.SetFilter(3, Double.NaN).request(snapshot, selection, "bad-filter")
        }
        assertThrows(IllegalArgumentException::class.java) { EditorSnapshot.parse(json.replace("42.5", "\"42.5\"")) }
    }

    @Test fun transitionCommandTargetsTheExactAdjacentClips() {
        val snapshot = EditorSnapshot.parse(stateJson())
        val track = snapshot.tracks.single()
        val first = track.clips.single()
        val second = first.copy(id = 14, startUs = first.startUs + first.durationUs + 250_000)
        val withNeighbor = snapshot.copy(tracks = listOf(track.copy(clips = listOf(first, second))))
        val request = JSONObject(ClipEdit.SetTransition(second.id, 0, 200_000).request(withNeighbor, selection, "trans-1"))
        assertEquals("transition.set", request.getString("commandType"))
        assertEquals(second.id, request.getJSONObject("payload").getLong("toClipId"))
        assertThrows(IllegalArgumentException::class.java) {
            ClipEdit.SetTransition(second.id, 0, 300_000).request(withNeighbor, selection, "too-long")
        }
        assertThrows(IllegalArgumentException::class.java) {
            ClipEdit.SetTransition(99, 0, 100_000).request(withNeighbor, selection, "no-neighbor")
        }
    }

    @Test fun commandRepliesFailClosed() {
        val request = ClipEdit.Remove.request(EditorSnapshot.parse(stateJson()), selection, "remove-1")
        assertTrue(CommandReply.parse(reply(request), "remove-1").accepted)
        assertFalse(CommandReply.parse(reply(request, "rejected", 0), "remove-1").accepted)
        for (bad in listOf("{}", "{\"ok\":false}", reply(request).replace("accepted", "unknown"),
            reply(request).replace("remove-1", "other"), reply(request, "rejected").replace("\"error\"", "\"missing\""))) {
            assertThrows(Exception::class.java) { CommandReply.parse(bad, "remove-1") }
        }
    }
}
