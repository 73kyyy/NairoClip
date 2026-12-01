package com.nairoclip.app

import android.net.Uri
import android.widget.Toast
import android.provider.OpenableColumns
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import java.util.UUID

/**
 * Feature-scoped native editor host. MainActivity can mount it only through the
 * debug-only, intent-gated S5 pilot route. The formal Activity/launcher entry
 * and the retained WebView fallback remain unchanged.
 *
 * The host connects the Compose editor to engine-backed timeline/history
 * commands and the existing Surface preview controller. It renders native
 * scrub frames; full A/V playback, export and unsupported actions continue
 * through the explicit legacy callback until their system pipelines are wired.
 */
@Composable
fun NativeEditorHost(
    bridge: NativeEngineBridge,
    projectName: String,
    onOpenLegacy: () -> Unit,
    onOpenLegacyAction: ((NativeQuickAction) -> Unit)? = null,
    suppliedPreviewView: PreviewSurfaceView? = null,
    resolveAssetUri: (Long) -> Uri? = { null },
    speechWorker: NativeSpeechSessionWorker? = null,
    speechSessionReady: Boolean = false,
    autoSubtitleState: NativeAutoSubtitleUiState? = null,
    onSelectedSpeechSourceChanged: ((Uri?, NativeSpeechSourceRange?) -> Unit)? = null,
    onStartAutoSubtitle: (() -> Unit)? = null,
    onCancelAutoSubtitle: (() -> Unit)? = null,
    modifier: Modifier = Modifier
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val adapter = remember(bridge) { NativeEditorCommandAdapter(bridge) }
    val controller = remember(bridge, scope) {
        NativeEditorHostController(adapter, scope)
    }
    val state by controller.state.collectAsState()
    val latestSelectedClip by rememberUpdatedState(state.selectedClip)
    // A token distinguishes selection lifetimes even if the user leaves a clip
    // and returns to it before an older asynchronous command completes.
    val selectedClipToken = remember(projectName, state.selectedClip) { Any() }
    val latestSelectedClipToken by rememberUpdatedState(selectedClipToken)
    var pendingTransform by remember(projectName, state.selectedClip) { mutableStateOf<NativeTransform?>(null) }
    var pendingAnchor by remember(projectName, state.selectedClip) { mutableStateOf<Int?>(null) }
    var transformIntentRevision by remember(projectName, state.selectedClip) { mutableStateOf(0L) }
    var panelMutationRevisions by remember(projectName) { mutableStateOf(emptyMap<String, Long>()) }
    var isImportingImages by remember(projectName) { mutableStateOf(false) }
    var imagePanelMessage by remember(projectName) { mutableStateOf<String?>(null) }
    var isImportingMedia by remember(projectName) { mutableStateOf(false) }
    val imageDirectory = remember(context) {
        File(context.filesDir, "nairoclip/assets/images").apply { mkdirs() }
    }
    val mediaPickerLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenMultipleDocuments()
    ) { selectedUris ->
        if (selectedUris.isNotEmpty()) {
            scope.launch {
                isImportingMedia = true
                var imported = 0
                val failures = mutableListOf<String>()
                try {
                    selectedUris.forEach { uri ->
                        try {
                            val copied = NativeMediaFileImporter.import(context, uri)
                            val result = withContext(Dispatchers.IO) {
                                adapter.importMediaAsset(
                                    copied.displayName,
                                    copied.absolutePath,
                                    copied.mediaType,
                                    copied.durationUs
                                )
                            }
                            if (!result.ok) {
                                // Keep the private copy on an ambiguous engine failure:
                                // deleting it could leave a successfully registered asset dangling.
                                throw IllegalStateException(result.error ?: "引擎拒绝导入素材")
                            }
                            imported++
                        } catch (cancelled: CancellationException) {
                            throw cancelled
                        } catch (error: Exception) {
                            failures += (error.message ?: error.javaClass.simpleName)
                        }
                    }
                    if (imported > 0) controller.refresh()
                    val message = when {
                        failures.isEmpty() && imported > 0 -> "已导入 $imported 个媒体素材"
                        imported > 0 -> "已导入 $imported 个；失败 ${failures.size} 个：${failures.first()}"
                        else -> "媒体导入失败：${failures.firstOrNull() ?: "未选择可用文件"}"
                    }
                    Toast.makeText(context, message, Toast.LENGTH_LONG).show()
                } finally {
                    isImportingMedia = false
                }
            }
        }
    }

    val imagePickerLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenMultipleDocuments()
    ) { selectedUris ->
        if (selectedUris.isNotEmpty()) {
            scope.launch {
                isImportingImages = true
                imagePanelMessage = null
                var imported = 0
                val failures = mutableListOf<String>()
                selectedUris.forEach { uri ->
                    val failure = withContext(Dispatchers.IO) {
                        runCatching {
                            val displayName = context.contentResolver.query(
                                uri,
                                arrayOf(OpenableColumns.DISPLAY_NAME),
                                null,
                                null,
                                null
                            )?.use { cursor ->
                                if (cursor.moveToFirst()) cursor.getString(0) else null
                            }?.takeIf { it.isNotBlank() }
                                ?: uri.lastPathSegment?.substringAfterLast('/')?.takeIf { it.isNotBlank() }
                                ?: "图片"
                            val safeName = displayName
                                .substringAfterLast('/')
                                .replace(Regex("[^\\p{L}\\p{N}._-]"), "_")
                                .take(120)
                                .ifBlank { "image" }
                            if (!imageDirectory.exists() && !imageDirectory.mkdirs()) {
                                throw IllegalStateException("无法创建应用图片素材目录")
                            }
                            val destination = File(imageDirectory, "${UUID.randomUUID()}_${safeName}")
                            val input = context.contentResolver.openInputStream(uri)
                                ?: throw IllegalStateException("无法读取所选图片")
                            input.use { source ->
                                destination.outputStream().use { output -> source.copyTo(output) }
                            }
                            val result = adapter.importImageAsset(displayName, destination.absolutePath)
                            if (!result.ok) {
                                destination.delete()
                                throw IllegalStateException(result.error ?: "引擎拒绝导入图片")
                            }
                        }.exceptionOrNull()?.message
                    }
                    if (failure == null) imported++ else failures += failure
                }
                if (imported > 0) controller.refresh()
                isImportingImages = false
                imagePanelMessage = when {
                    failures.isEmpty() && imported > 0 -> "已导入 $imported 张图片"
                    failures.isEmpty() -> "没有导入图片"
                    imported > 0 -> "已导入 $imported 张；失败 ${failures.size} 张：${failures.first()}"
                    else -> "导入失败：${failures.first()}"
                }
            }
        }
    }
    var localAutoSubtitleState by remember { mutableStateOf(NativeAutoSubtitleUiState()) }
    val autoSubtitleCoordinator = remember(context, speechWorker, adapter) {
        speechWorker?.let { worker ->
            NativeAutoSubtitleCoordinator(
                context = context,
                worker = worker,
                adapter = adapter,
                onStateChanged = { updated ->
                    localAutoSubtitleState = updated
                }
            )
        }
    }
    val resolvedAutoSubtitleState = if (autoSubtitleCoordinator != null) {
        localAutoSubtitleState
    } else {
        autoSubtitleState ?: localAutoSubtitleState
    }
    val previewView = remember(context, suppliedPreviewView) {
        suppliedPreviewView ?: PreviewSurfaceView(context)
    }
    val previewController = remember(previewView) {
        NativePreviewSurfaceController(previewView)
    }

    val latestPlayheadUs by rememberUpdatedState(state.playheadUs)
    var transform by remember { mutableStateOf(NativeTransform()) }
    var anchor by remember { mutableStateOf(NativeTransformRange.ANCHOR_CENTER) }
    var keyframes by remember {
        mutableStateOf<Map<NativeParameter, List<NativeEditorCommandAdapter.Keyframe>>>(emptyMap())
    }
    var speedCurvePoints by remember {
        mutableStateOf<List<NativeEditorCommandAdapter.SpeedCurvePoint>?>(null)
    }
    var clipAudio by remember { mutableStateOf<NativeEditorCommandAdapter.ClipAudioState?>(null) }
    var clipDenoiseStrength by remember { mutableStateOf<Int?>(null) }
    var clipOpacity by remember { mutableStateOf<Double?>(null) }
    var clipFilter by remember { mutableStateOf<NativeEditorCommandAdapter.ClipFilterState?>(null) }
    var clipLut by remember { mutableStateOf<NativeEditorCommandAdapter.ClipLutState?>(null) }
    var clipColorGrade by remember { mutableStateOf<NativeEditorCommandAdapter.ClipColorGradeState?>(null) }
    var clipMask by remember { mutableStateOf<NativeEditorCommandAdapter.ClipMaskState?>(null) }
    var clipChromaKey by remember { mutableStateOf<NativeEditorCommandAdapter.ClipChromaKeyState?>(null) }
    var clipChromaKeyAccess by remember { mutableStateOf<Map<Int, NativeEditorCommandAdapter.ChromaKeyAccessState>>(emptyMap()) }
    var clipPanelLoading by remember { mutableStateOf(false) }
    var clipPanelReadErrors by remember { mutableStateOf<Map<String, String>>(emptyMap()) }
    var clipEffectSpecs by remember { mutableStateOf<Map<Int, NativeEditorCommandAdapter.EffectSpec>>(emptyMap()) }
    var clipEffectSpecReadErrors by remember { mutableStateOf<Map<Int, String>>(emptyMap()) }
    var clipTransitions by remember { mutableStateOf<List<NativeEditorCommandAdapter.TransitionState>>(emptyList()) }
    var clipTransitionReadError by remember { mutableStateOf<String?>(null) }
    var transitionTypes by remember { mutableStateOf<List<Pair<Int, String>>>(emptyList()) }
    var transitionTypesReadError by remember { mutableStateOf<String?>(null) }
    var subtitleCues by remember { mutableStateOf<List<NativeEditorCommandAdapter.SubtitleCueState>>(emptyList()) }
    var subtitleCuesReadError by remember { mutableStateOf<String?>(null) }
    var textCommandError by remember(projectName) { mutableStateOf<String?>(null) }
    var subtitleCommandError by remember(projectName) { mutableStateOf<String?>(null) }
    var keyframeRevision by remember { mutableStateOf(0) }

    fun publishPanelCommand(
        field: String,
        target: NativeEditorCommandAdapter.ClipTarget,
        job: Job
    ) {
        val revision = (panelMutationRevisions[field] ?: 0L) + 1L
        panelMutationRevisions = panelMutationRevisions + (field to revision)
        scope.launch {
            val operation = controller.awaitOperationResult(job)
            currentCoroutineContext().ensureActive()
            if (latestSelectedClip != target || panelMutationRevisions[field] != revision) return@launch
            val error = operation.error.takeUnless { operation.ok }
            clipPanelReadErrors = if (error == null) {
                clipPanelReadErrors - field
            } else {
                clipPanelReadErrors + (field to error)
            }
            keyframeRevision += 1
        }
    }

    fun <T : Any> publishPanelMutation(
        field: String,
        target: NativeEditorCommandAdapter.ClipTarget,
        job: Job,
        readback: suspend () -> NativeEditorCommandAdapter.Result<T>,
        publish: (T) -> Unit
    ) {
        val revision = (panelMutationRevisions[field] ?: 0L) + 1L
        panelMutationRevisions = panelMutationRevisions + (field to revision)
        scope.launch {
            val operation = controller.awaitOperationResult(job)
            val mutationError = operation.error.takeUnless { operation.ok }
            val result = withContext(Dispatchers.IO) { readback() }
            currentCoroutineContext().ensureActive()
            if (latestSelectedClip != target || panelMutationRevisions[field] != revision) return@launch
            val confirmed = result.value
            if (result.ok && confirmed != null) {
                publish(confirmed)
                clipPanelReadErrors = if (mutationError == null) {
                    clipPanelReadErrors - field
                } else {
                    clipPanelReadErrors + (field to mutationError)
                }
            } else {
                clipPanelReadErrors = clipPanelReadErrors + (
                    field to (result.error ?: mutationError ?: "写入后读取 $field 状态失败")
                )
            }
            keyframeRevision += 1
        }
    }

    fun seekTo(timeUs: Long) {
        controller.setPlayhead(timeUs)
        previewController.requestRenderFrame(timeUs.coerceAtLeast(0L))
    }

    LaunchedEffect(bridge) {
        controller.refresh()
        previewController.onEngineReady()
    }

    LaunchedEffect(autoSubtitleCoordinator, speechSessionReady) {
        autoSubtitleCoordinator?.setSessionReady(speechSessionReady)
    }

    var previousAutoSubtitleRunning by remember { mutableStateOf(false) }
    LaunchedEffect(resolvedAutoSubtitleState.running) {
        val runningNow = resolvedAutoSubtitleState.running
        if (previousAutoSubtitleRunning && !runningNow) {
            controller.refresh()
            keyframeRevision += 1
        }
        previousAutoSubtitleRunning = runningNow
    }

    LaunchedEffect(state.timeline) {
        if (state.timeline != null) {
            previewController.requestRenderFrame(state.playheadUs)
        }
    }

    LaunchedEffect(
        state.selectedClip,
        state.timeline,
        resolveAssetUri,
        onSelectedSpeechSourceChanged,
        resolvedAutoSubtitleState.running,
        autoSubtitleCoordinator
    ) {
        if (resolvedAutoSubtitleState.running) return@LaunchedEffect
        val target = state.selectedClip
        val clip = if (target == null) {
            null
        } else {
            state.timeline?.tracks?.withIndex()?.firstOrNull { (index, item) ->
                (item.engineIndex.takeIf { it >= 0 } ?: index) == target.trackIndex
            }?.value?.clips?.firstOrNull { it.id == target.clipId }
        }
        if (clip == null) {
            autoSubtitleCoordinator?.setSource(null, null)
            onSelectedSpeechSourceChanged?.invoke(null, null)
        } else {
            // URI-grant verification may invoke a document provider. Keep
            // that I/O off the Compose main thread; an unavailable grant
            // resolves to null and the subtitle coordinator reports it honestly.
            val uri = withContext(Dispatchers.IO) {
                runCatching {
                    clip.assetId.takeIf { it > 0L }?.let(resolveAssetUri)
                }.getOrNull()
            }
            val range = NativeSpeechSourceRange.fromTimelineClip(clip.startUs, clip)
            autoSubtitleCoordinator?.setSource(uri, range)
            onSelectedSpeechSourceChanged?.invoke(uri, range)
        }
    }

    LaunchedEffect(adapter) {
        val countResult = withContext(Dispatchers.IO) { adapter.readTransitionTypeCount() }
        currentCoroutineContext().ensureActive()
        val count = countResult.value
        if (countResult.ok && count != null) {
            transitionTypesReadError = null
            val types = mutableListOf<Pair<Int, String>>()
            for (type in 0 until count) {
                val result = withContext(Dispatchers.IO) {
                    adapter.readTransitionTypeName(type)
                }
                currentCoroutineContext().ensureActive()
                val name = result.value
                if (result.ok && !name.isNullOrBlank()) types += type to name
            }
            transitionTypes = types
            if (types.size != count) transitionTypesReadError = "部分转场类型读取失败或返回空名称"
        } else {
            transitionTypes = emptyList()
            transitionTypesReadError = countResult.error ?: "读取转场类型目录失败"
        }
        val baseSpecs = linkedMapOf<Int, NativeEditorCommandAdapter.EffectSpec>()
        val baseSpecErrors = linkedMapOf<Int, String>()
        for (effectType in 0..13) {
            val result = withContext(Dispatchers.IO) { adapter.readEffectSpec(effectType) }
            currentCoroutineContext().ensureActive()
            val spec = result.value
            if (result.ok && spec != null) baseSpecs[effectType] = spec
            else baseSpecErrors[effectType] = result.error ?: "读取特效规格失败"
        }
        clipEffectSpecs = clipEffectSpecs + baseSpecs
        clipEffectSpecReadErrors = clipEffectSpecReadErrors + baseSpecErrors
    }

    LaunchedEffect(state.timeline, state.history, keyframeRevision) {
        val result = withContext(Dispatchers.IO) { adapter.readSubtitles() }
        currentCoroutineContext().ensureActive()
        if (result.ok && result.value != null) {
            subtitleCues = result.value
            subtitleCuesReadError = null
        } else {
            // Keep the last known-good cues; an empty list must mean a
            // successful read of an empty subtitle track, never a read failure.
            subtitleCuesReadError = result.error ?: "读取字幕列表失败"
        }
    }

    LaunchedEffect(state.selectedClip, state.timeline, state.history, keyframeRevision, clipEffectSpecs) {
        val target = state.selectedClip
        if (target == null) {
            clipPanelLoading = false
            clipPanelReadErrors = emptyMap()
            clipTransitionReadError = null
            transform = NativeTransform()
            anchor = NativeTransformRange.ANCHOR_CENTER
            keyframes = emptyMap()
            speedCurvePoints = null
            clipAudio = null
            clipDenoiseStrength = null
            clipOpacity = null
            clipFilter = null
            clipLut = null
            clipColorGrade = null
            clipMask = null
            clipChromaKey = null
            clipChromaKeyAccess = emptyMap()
            clipTransitions = emptyList()
            clipTransitionReadError = null
        } else {
            clipPanelLoading = true
            clipPanelReadErrors = emptyMap()
            clipTransitions = emptyList()
            clipTransitionReadError = null
            transform = NativeTransform()
            anchor = NativeTransformRange.ANCHOR_CENTER
            keyframes = emptyMap()
            speedCurvePoints = null
            clipAudio = null
            clipDenoiseStrength = null
            clipFilter = null
            clipLut = null
            clipColorGrade = null
            clipMask = null
            clipChromaKey = null
            clipChromaKeyAccess = emptyMap()
            val selectedClipForEffects = state.timeline?.tracks?.withIndex()?.firstOrNull { (index, item) ->
                (item.engineIndex.takeIf { it >= 0 } ?: index) == target.trackIndex
            }?.value?.clips?.firstOrNull { it.id == target.clipId }
            val missingEffectTypes = selectedClipForEffects?.effects
                ?.map { it.type }
                ?.distinct()
                ?.filterNot { it in clipEffectSpecs }
                .orEmpty()
            if (missingEffectTypes.isNotEmpty()) {
                val loadedEffectSpecs = clipEffectSpecs.toMutableMap()
                val loadedEffectErrors = clipEffectSpecReadErrors.toMutableMap()
                missingEffectTypes.forEach { effectType ->
                    val specResult = withContext(Dispatchers.IO) { adapter.readEffectSpec(effectType) }
                    currentCoroutineContext().ensureActive()
                    val spec = specResult.value
                    if (specResult.ok && spec != null) {
                        loadedEffectSpecs[effectType] = spec
                        loadedEffectErrors.remove(effectType)
                    } else {
                        loadedEffectErrors[effectType] = specResult.error ?: "读取特效规格失败"
                    }
                }
                clipEffectSpecs = clipEffectSpecs + loadedEffectSpecs
                clipEffectSpecReadErrors = loadedEffectErrors
            }
            val transitionsResult = withContext(Dispatchers.IO) {
                adapter.readTransitions(target.trackIndex)
            }
            currentCoroutineContext().ensureActive()
            if (transitionsResult.ok && transitionsResult.value != null) {
                clipTransitions = transitionsResult.value.orEmpty()
                clipTransitionReadError = null
            } else {
                clipTransitions = emptyList()
                clipTransitionReadError = transitionsResult.error ?: "读取片段转场失败"
            }
            val clipSnapshot = withContext(Dispatchers.IO) {
                adapter.readClipEditorPanelSnapshot(target)
            }
            currentCoroutineContext().ensureActive()
            val snapshot = clipSnapshot.value
            if (clipSnapshot.ok && snapshot != null) {
                clipPanelReadErrors = snapshot.readErrors
                snapshot.transform?.let {
                    transform = it.transform
                    anchor = it.anchor
                } ?: run {
                    transform = NativeTransform()
                    anchor = NativeTransformRange.ANCHOR_CENTER
                }
                keyframes = snapshot.keyframes
                speedCurvePoints = snapshot.speedCurve
                clipAudio = snapshot.audio
                clipDenoiseStrength = snapshot.denoiseStrength
                clipOpacity = snapshot.opacity
                clipFilter = snapshot.filter
                clipLut = snapshot.lut
                clipColorGrade = snapshot.colorGrade
                clipMask = snapshot.mask
                val chromaResult = withContext(Dispatchers.IO) { adapter.readClipChromaKey(target) }
                currentCoroutineContext().ensureActive()
                if (chromaResult.ok && chromaResult.value != null) {
                    clipChromaKey = chromaResult.value
                    clipPanelReadErrors = clipPanelReadErrors - "chromaKey"
                } else {
                    clipChromaKey = null
                    clipPanelReadErrors = clipPanelReadErrors + ("chromaKey" to (chromaResult.error ?: "读取色度抠像参数失败"))
                }
                val accessStates = linkedMapOf<Int, NativeEditorCommandAdapter.ChromaKeyAccessState>()
                val accessErrors = linkedMapOf<String, String>()
                for (quality in 0..1) {
                    val accessResult = withContext(Dispatchers.IO) { adapter.readChromaKeyAccess(quality) }
                    currentCoroutineContext().ensureActive()
                    val access = accessResult.value
                    if (accessResult.ok && access != null) accessStates[quality] = access
                    else accessErrors["chromaKeyAccess.$quality"] = accessResult.error ?: "读取色度抠像权益失败"
                }
                clipChromaKeyAccess = accessStates
                clipPanelReadErrors = (clipPanelReadErrors - "chromaKeyAccess.0" - "chromaKeyAccess.1") + accessErrors
            } else {
                clipPanelReadErrors = mapOf(
                    "panel" to (clipSnapshot.error ?: "读取所选片段参数失败")
                )
            }
            clipPanelLoading = false
        }
    }

    DisposableEffect(previewController, autoSubtitleCoordinator) {
        previewController.onSurfaceAttached = {
            previewController.requestRenderFrame(latestPlayheadUs)
        }
        onDispose {
            previewController.onSurfaceAttached = null
            previewController.dispose()
            autoSubtitleCoordinator?.close()
        }
    }

    NativeEditorScreen(
        modifier = modifier,
        previewView = previewView,
        projectName = projectName,
        timelineTracks = state.timeline?.tracks.orEmpty(),
        timelineMarkers = state.timeline?.markers.orEmpty(),
        timelineDurationUs = state.timeline?.durationUs ?: 30_000_000L,
        playheadUs = state.playheadUs,
        onPlayheadChanged = ::seekTo,
        onAddMarker = { timeUs -> controller.addMarker(timeUs) },
        onRemoveMarker = { markerId -> controller.removeMarker(markerId) },
        onClipSelected = controller::selectClip,
        onClipMoveRequested = { track, clipId, startUs ->
            controller.moveClip(track, clipId, startUs)
        },
        onClipMoveToTrackRequested = { fromTrack, toTrack, clipId, startUs ->
            controller.moveClipToTrack(fromTrack, toTrack, clipId, startUs)
        },
        onClipTrimStartRequested = { track, clipId, startUs ->
            controller.trimClipStart(track, clipId, startUs)
        },
        onClipTrimEndRequested = { track, clipId, endUs ->
            controller.trimClipEnd(track, clipId, endUs)
        },
        onClipSelectionCleared = controller::clearSelection,
        onTrackVisibilityChanged = { track -> controller.toggleTrackVisibility(track) },
        onTrackMuteChanged = { track -> controller.toggleTrackMuted(track) },
        onTrackLockChanged = { track -> controller.toggleTrackLocked(track) },
        imageAssets = state.timeline?.assets.orEmpty(),
        backgroundRgba = state.timeline?.backgroundRgba,
        isImportingImages = isImportingImages,
        imagePanelMessage = imagePanelMessage,
        onPickImages = { imagePickerLauncher.launch(arrayOf("image/*")) },
        onRemoveImage = { assetId ->
            val assetPath = state.timeline?.assets?.firstOrNull { it.id == assetId }?.path
            scope.launch {
                val result = withContext(Dispatchers.IO) { adapter.removeImageAsset(assetId) }
                if (result.ok) {
                    if (!assetPath.isNullOrBlank()) {
                        runCatching {
                            val root = imageDirectory.canonicalFile
                            val target = File(assetPath).canonicalFile
                            if (target.path.startsWith(root.path + File.separator)) target.delete()
                        }
                    }
                    controller.refresh()
                    imagePanelMessage = null
                } else {
                    imagePanelMessage = result.error ?: "删除图片失败"
                }
            }
        },
        onSetBackgroundColor = { rgba ->
            scope.launch {
                val result = withContext(Dispatchers.IO) { adapter.setCanvasBackground(rgba) }
                if (result.ok) {
                    controller.refresh()
                    imagePanelMessage = null
                } else {
                    imagePanelMessage = result.error ?: "设置背景色失败"
                }
            }
        },
        transform = transform,
        anchor = anchor,
        keyedParameters = keyframes.filterValues { it.isNotEmpty() }.keys,
        keyframes = keyframes,
        speedCurvePoints = speedCurvePoints,
        clipAudio = clipAudio,
        clipDenoiseStrength = clipDenoiseStrength,
        clipFilter = clipFilter,
        clipLut = clipLut,
        clipColorGrade = clipColorGrade,
        clipMask = clipMask,
        clipChromaKey = clipChromaKey,
        clipChromaKeyAccess = clipChromaKeyAccess,
        onClipChromaKeyChanged = { track, clipId, value, quality ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setClipChromaKey(target, value, quality)
            publishPanelMutation("chromaKey", target, job,
                readback = { adapter.readClipChromaKey(target) },
                publish = { clipChromaKey = it }
            )
        },
        clipPanelLoading = clipPanelLoading,
        clipPanelReadErrors = clipPanelReadErrors,
        clipEffectSpecs = clipEffectSpecs,
        clipEffectSpecReadErrors = clipEffectSpecReadErrors,
        clipTransitions = clipTransitions,
        clipTransitionReadError = clipTransitionReadError,
        transitionTypes = transitionTypes,
        transitionTypesReadError = transitionTypesReadError,
        subtitleCues = subtitleCues,
        subtitleCuesReadError = subtitleCuesReadError,
        textCommandError = textCommandError,
        subtitleCommandError = subtitleCommandError,
        onTransformChanged = { track, clipId, value ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val nextAnchor = pendingAnchor ?: anchor
            pendingTransform = value
            pendingAnchor = nextAnchor
            transformIntentRevision += 1L
            val revision = transformIntentRevision
            val job = controller.setTransform(target, value, anchor = nextAnchor)
            scope.launch {
                val operation = controller.awaitOperationResult(job)
                val mutationError = operation.error.takeUnless { operation.ok }
                val readback = withContext(Dispatchers.IO) { adapter.getTransform(target) }
                currentCoroutineContext().ensureActive()
                if (latestSelectedClip != target || revision != transformIntentRevision) return@launch
                val confirmed = readback.value
                pendingTransform = null
                pendingAnchor = null
                if (readback.ok && confirmed != null) {
                    transform = confirmed.transform
                    anchor = confirmed.anchor
                    clipPanelReadErrors = if (mutationError == null) {
                        clipPanelReadErrors - "transform"
                    } else {
                        clipPanelReadErrors + ("transform" to mutationError)
                    }
                } else {
                    clipPanelReadErrors = clipPanelReadErrors + (
                        "transform" to (readback.error ?: mutationError ?: "写入后读取变换状态失败")
                    )
                }
                keyframeRevision += 1
            }
        },
        onAnchorChanged = { track, clipId, value ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val nextTransform = pendingTransform ?: transform
            pendingTransform = nextTransform
            pendingAnchor = value
            transformIntentRevision += 1L
            val revision = transformIntentRevision
            val job = controller.setTransform(target, nextTransform, anchor = value)
            scope.launch {
                val operation = controller.awaitOperationResult(job)
                val mutationError = operation.error.takeUnless { operation.ok }
                val readback = withContext(Dispatchers.IO) { adapter.getTransform(target) }
                currentCoroutineContext().ensureActive()
                if (latestSelectedClip != target || revision != transformIntentRevision) return@launch
                val confirmed = readback.value
                pendingTransform = null
                pendingAnchor = null
                if (readback.ok && confirmed != null) {
                    transform = confirmed.transform
                    anchor = confirmed.anchor
                    clipPanelReadErrors = if (mutationError == null) {
                        clipPanelReadErrors - "transform"
                    } else {
                        clipPanelReadErrors + ("transform" to mutationError)
                    }
                } else {
                    clipPanelReadErrors = clipPanelReadErrors + (
                        "transform" to (readback.error ?: mutationError ?: "写入后读取变换状态失败")
                    )
                }
                keyframeRevision += 1
            }
        },
        onInsertKeyframe = { track, clipId, parameter ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val clip = state.timeline?.tracks?.withIndex()?.firstOrNull { (index, item) ->
                (item.engineIndex.takeIf { it >= 0 } ?: index) == track
            }?.value?.clips?.firstOrNull { it.id == clipId }
            if (clip != null) {
                val localTimeUs = (state.playheadUs - clip.startUs)
                    .coerceIn(0L, clip.durationUs)
                val job = controller.insertTransformKeyframe(
                    target, parameter, transform, localTimeUs
                )
                publishPanelCommand("keyframes", target, job)
            }
        },
        onRemoveKeyframe = { track, clipId, parameter, timeUs ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.removeKeyframe(target, parameter, timeUs)
            publishPanelCommand("keyframes", target, job)
        },
        onSetKeyframeEasing = { track, clipId, parameter, timeUs, easing, c1x, c1y, c2x, c2y ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setKeyframeEasing(
                target, parameter, timeUs, easing, c1x, c1y, c2x, c2y
            )
            publishPanelCommand("keyframes", target, job)
        },
        onClipSpeedChanged = { track, clipId, numerator, denominator ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setClipSpeed(target, numerator, denominator)
            publishPanelCommand("speed", target, job)
        },
        onSpeedCurvePreset = { track, clipId, preset ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.applySpeedCurvePreset(target, preset)
            publishPanelMutation(
                "speedCurve", target, job,
                readback = { adapter.readSpeedCurve(target) },
                publish = { speedCurvePoints = it }
            )
        },
        onSpeedCurveChanged = { track, clipId, points ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setSpeedCurve(target, points)
            publishPanelMutation(
                "speedCurve", target, job,
                readback = { adapter.readSpeedCurve(target) },
                publish = { speedCurvePoints = it }
            )
        },
        onClipAudioChanged = { track, clipId, audio ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setClipAudio(target, audio)
            publishPanelMutation(
                "audio", target, job,
                readback = { adapter.readClipAudio(target) },
                publish = { clipAudio = it }
            )
        },
        onClipDenoiseChanged = { track, clipId, strength ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setClipDenoise(target, strength)
            publishPanelMutation(
                "denoise", target, job,
                readback = { adapter.readClipDenoise(target) },
                publish = { clipDenoiseStrength = it }
            )
        },
        onClipFilterChanged = { track, clipId, style, intensity ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setClipFilter(target, style, intensity)
            publishPanelMutation(
                "filter", target, job,
                readback = { adapter.readClipFilter(target) },
                publish = { clipFilter = it }
            )
        },
        onClipLutChanged = { track, clipId, path, strength ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setClipLut(target, path, strength)
            publishPanelMutation(
                "lut", target, job,
                readback = { adapter.readClipLut(target) },
                publish = { clipLut = it }
            )
        },
        onValidateClipLut = { path -> adapter.validateLutFile(path) },
        onClipColorGradeChanged = { track, clipId, grade ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setClipColorGrade(target, grade)
            publishPanelMutation(
                "colorGrade", target, job,
                readback = { adapter.readClipColorGrade(target) },
                publish = { clipColorGrade = it }
            )
        },
        onClipMaskChanged = { track, clipId, mask ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setClipMask(target, mask)
            publishPanelMutation(
                "mask", target, job,
                readback = { adapter.readClipMask(target) },
                publish = { clipMask = it }
            )
        },
        onAddClipEffect = { track, clipId, effectType ->
            val spec = clipEffectSpecs[effectType]
            if (spec == null) {
                Toast.makeText(
                    context,
                    "特效参数范围尚未读取，暂时无法添加该特效",
                    Toast.LENGTH_LONG
                ).show()
            } else {
                val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
                val job = controller.addEffect(target, effectType, spec.defaultValue)
                publishPanelCommand("effects", target, job)
            }
        },
        onUpdateClipEffect = { track, clipId, effect, value ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.updateEffect(target, effect, value)
            publishPanelCommand("effects", target, job)
        },
        onSetClipEffectEnabled = { track, clipId, effectId, enabled ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setEffectEnabled(target, effectId, enabled)
            publishPanelCommand("effects", target, job)
        },
        onMoveClipEffect = { track, clipId, effectId, direction ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.moveEffect(target, effectId, direction)
            publishPanelCommand("effects", target, job)
        },
        onRemoveClipEffect = { track, clipId, effectId ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.removeEffect(target, effectId)
            publishPanelCommand("effects", target, job)
        },
        onAddTransition = { track, fromClipId, toClipId, type, durationUs ->
            val revision = (panelMutationRevisions["transitions"] ?: 0L) + 1L
            panelMutationRevisions = panelMutationRevisions + ("transitions" to revision)
            val job = controller.addTransition(track, fromClipId, toClipId, type, durationUs)
            scope.launch {
                val operation = controller.awaitOperationResult(job)
                currentCoroutineContext().ensureActive()
                if (latestSelectedClip?.trackIndex == track &&
                    panelMutationRevisions["transitions"] == revision
                ) {
                    clipTransitionReadError = operation.error.takeUnless { operation.ok }
                    keyframeRevision += 1
                }
            }
        },
        onRemoveTransition = { track, transitionId ->
            val revision = (panelMutationRevisions["transitions"] ?: 0L) + 1L
            panelMutationRevisions = panelMutationRevisions + ("transitions" to revision)
            val job = controller.removeTransition(track, transitionId)
            scope.launch {
                val operation = controller.awaitOperationResult(job)
                currentCoroutineContext().ensureActive()
                if (latestSelectedClip?.trackIndex == track &&
                    panelMutationRevisions["transitions"] == revision
                ) {
                    clipTransitionReadError = operation.error.takeUnless { operation.ok }
                    keyframeRevision += 1
                }
            }
        },
        onCreateTextClip = { text, startUs, durationUs ->
            val job = controller.addTextClip(text, startUs, durationUs)
            scope.launch {
                val operation = controller.awaitOperationResult(job)
                textCommandError = operation.error.takeUnless { operation.ok }
                keyframeRevision += 1
            }
        },
        onTextStyleChanged = { track, clipId, update ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val targetSelectionToken = selectedClipToken
            val revision = (panelMutationRevisions["textStyle"] ?: 0L) + 1L
            panelMutationRevisions = panelMutationRevisions + ("textStyle" to revision)
            val job = controller.setTextStyle(target, update)
            scope.launch {
                val operation = controller.awaitOperationResult(job)
                currentCoroutineContext().ensureActive()
                if (latestSelectedClip != target ||
                    latestSelectedClipToken !== targetSelectionToken ||
                    panelMutationRevisions["textStyle"] != revision
                ) return@launch
                textCommandError = operation.error.takeUnless { operation.ok }
                keyframeRevision += 1
            }
        },
        onCreateSubtitle = { text, startUs, durationUs ->
            val job = controller.addSubtitle(text, startUs, durationUs)
            scope.launch {
                val operation = controller.awaitOperationResult(job)
                subtitleCommandError = operation.error.takeUnless { operation.ok }
                keyframeRevision += 1
            }
        },
        onRemoveSubtitle = { subtitleId ->
            val job = controller.removeSubtitle(subtitleId)
            scope.launch {
                val operation = controller.awaitOperationResult(job)
                subtitleCommandError = operation.error.takeUnless { operation.ok }
                keyframeRevision += 1
            }
        },
        canUndo = state.canUndo,
        canRedo = state.canRedo,
        onUndo = { controller.undo() },
        onRedo = { controller.redo() },
        onOpenLegacy = onOpenLegacy,
        onQuickAction = { action ->
            when (action) {
                NativeQuickAction.IMPORT_MEDIA -> {
                    if (!isImportingMedia) {
                        mediaPickerLauncher.launch(arrayOf("video/*", "audio/*", "image/*"))
                    }
                }
                NativeQuickAction.ADD_MARKER -> controller.addMarker(state.playheadUs)
                NativeQuickAction.PREVIEW_RENDER -> previewController.requestRenderFrame(state.playheadUs)
                NativeQuickAction.STEP_PREVIOUS_TO_START -> seekTo(0L)
                NativeQuickAction.STEP_PREVIOUS -> {
                    val previous = NativeQuickActionGestureContract.previousTimelineAnchor(
                        state.timeline?.tracks.orEmpty(),
                        state.playheadUs
                    )
                    previous?.let(::seekTo)
                }
                else -> onOpenLegacyAction?.invoke(action) ?: onOpenLegacy()
            }
        },
        onSplitClip = { track, clipId, timeUs ->
            controller.splitClip(track, clipId, timeUs)
        },
        onDeleteClip = { track, clipId -> controller.removeClip(track, clipId) },
        clipOpacity = clipOpacity,
        onClipEnabledChanged = { track, clipId, enabled ->
            controller.setClipEnabled(track, clipId, enabled)
        },
        onDuplicateClip = { track, clipId -> controller.duplicateClip(track, clipId) },
        onFreezeClip = { track, clipId, atUs, durationUs ->
            controller.freezeClip(track, clipId, atUs, durationUs)
        },
        onClipOpacityChanged = { track, clipId, opacity ->
            val target = NativeEditorCommandAdapter.ClipTarget(track, clipId)
            val job = controller.setClipOpacity(target, opacity)
            publishPanelMutation(
                "opacity", target, job,
                readback = { adapter.readClipOpacity(target) },
                publish = { clipOpacity = it }
            )
        },
        onReverseClip = { track, clipId -> controller.reverseClip(track, clipId) },
        onRippleDeleteClip = { track, clipId -> controller.rippleDeleteClip(track, clipId) },
        onPrewarmPreviewFrame = { timeUs, width ->
            // Prewarming runs on Dispatchers.IO and fills the engine cache;
            // it must not present every sample to the visible Surface.
            adapter.prewarmPreviewFrame(timeUs, width).ok
        },
        onReadPreviewCacheStats = {
            adapter.previewCacheStats().let { result ->
                result.value?.takeIf { result.ok }?.let { stats ->
                    NativePreviewCacheUiStats(
                        frameHits = stats.frameHits,
                        frameMisses = stats.frameMisses,
                        readerOpens = stats.readerOpens,
                        cachedFrames = stats.cachedFrames,
                        capacity = stats.capacity
                    )
                }
            }
        },
        autoSubtitleState = resolvedAutoSubtitleState,
        onStartAutoSubtitle = onStartAutoSubtitle ?: {
            autoSubtitleCoordinator?.start()
            Unit
        },
        onCancelAutoSubtitle = onCancelAutoSubtitle ?: {
            autoSubtitleCoordinator?.cancel()
            Unit
        },
        onShareProject = onOpenLegacy,
        onExportProject = onOpenLegacy,
        onExpandPreview = onOpenLegacy
    )
}
