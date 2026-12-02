package com.nairoclip.app

/** Shared validation for Android Surface buffer dimensions. */
internal object NativePreviewSurfaceSizeSpec {
    fun isUsable(width: Int, height: Int): Boolean = width > 0 && height > 0
}
