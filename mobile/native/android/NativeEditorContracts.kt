package com.nairoclip.app

/** Presentation-independent data and action contracts shared by the editor host. */
data class NativePreviewCacheUiStats(
    val frameHits: Long,
    val frameMisses: Long,
    val readerOpens: Long,
    val cachedFrames: Int,
    val capacity: Int
)

enum class NativeQuickAction {
    IMPORT_MEDIA,
    RETURN_HOME,
    STEP_PREVIOUS,
    STEP_PREVIOUS_TO_START,
    ADD_MARKER,
    SHOW_MARKER_LIST,
    PREVIEW_RENDER,
    KEYFRAMES,
    TOGGLE_GUIDES,
    IMAGES,
    AI_EDIT
}

data class NativeTransform(
    val x: Float = 0f,
    val y: Float = 0f,
    val scale: Float = 100f,
    val rotation: Float = 0f
)

enum class NativeParameter(val engineProperty: Int) {
    SCALE(1),
    X(2),
    Y(3),
    ROTATION(4)
}
