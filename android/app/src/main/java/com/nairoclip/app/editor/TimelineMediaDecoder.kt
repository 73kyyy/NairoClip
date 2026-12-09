package com.nairoclip.app.editor

import android.graphics.Bitmap
import android.util.Log
import android.util.LruCache
import androidx.compose.runtime.*
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.sync.Semaphore
import kotlinx.coroutines.sync.withPermit
import kotlinx.coroutines.withContext

internal sealed interface TileContent {
    class Film(val frame: ImageBitmap) : TileContent
    class Wave(val peaks: List<Float>) : TileContent
    object Missing : TileContent
}

internal object TimelineMediaDecoder {
    private val slots = Semaphore(2)
    private external fun nativePeaks(path: String, times: LongArray, output: FloatArray): Int
    private external fun nativeFrame(path: String, time: Long, w: Int, h: Int, output: IntArray): Int

    suspend fun load(path: String, times: LongArray, audio: Boolean): TileContent = slots.withPermit {
        withContext(Dispatchers.IO) {
            if (audio) {
                if (times.first() == times.last()) return@withContext TileContent.Missing
                val peaks = FloatArray(times.size - 1)
                val rc = nativePeaks(path, times, peaks)
                check(rc == 0) { "peak window nc=$rc" }
                TileContent.Wave(peaks.toList())
            } else {
                val w = 128
                val h = 112
                val pixels = IntArray(w * h)
                val rc = nativeFrame(path, times.single(), w, h, pixels)
                check(rc == 0) { "filmstrip frame nc=$rc" }
                TileContent.Film(Bitmap.createBitmap(pixels, w, h, Bitmap.Config.ARGB_8888).asImageBitmap())
            }
        }
    }
}

// One cache per project generation/revision. Only visible rows hold draw-state references.
internal class TimelineMediaCache : LruCache<MediaTile, TileContent>(4 * 1024 * 1024) {
    override fun sizeOf(key: MediaTile, value: TileContent): Int = when (value) {
        is TileContent.Film -> value.frame.width * value.frame.height * 4
        is TileContent.Wave -> 128 + value.peaks.size * 20
        TileContent.Missing -> 128
    }
}

@Composable
internal fun rememberTrackMedia(model: EditorViewModel, snapshot: EditorSnapshot, track: EditorTrack,
                               tiles: List<MediaTile>, cache: TimelineMediaCache): Map<MediaTile, TileContent> {
    val visible = remember(cache, track.id) { mutableStateMapOf<MediaTile, TileContent>() }
    LaunchedEffect(cache, track.id, tiles) {
        visible.keys.toList().filterNot { it in tiles }.forEach { visible.remove(it) }
        for (tile in tiles) cache.get(tile)?.let { visible[tile] = it }
        // Coalesce continuous pinch/scroll updates before starting new seeks.
        delay(60)
        for (tile in tiles) {
            if (tile in visible) continue
            val audio = track.type == 1
            val content = try {
                val times = model.sourceTimes(snapshot, track.index, tile.clipId, tile.sampleTimes(audio)) ?: break
                TimelineMediaDecoder.load(snapshot.assetPaths.getValue(tile.assetId), times, audio)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                Log.w("NairoTimeline", "track=${track.id} clip=${tile.clipId} localUs=${tile.fromUs}", error)
                TileContent.Missing
            }
            cache.put(tile, content)
            visible[tile] = content
        }
    }
    return visible
}
