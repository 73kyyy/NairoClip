package com.nairoclip.app.editor

import android.content.Context
import com.nairoclip.app.NativeEngineBridge

/** New native editor ownership; never wraps the Activity's existing Web editor handle. */
fun nativeEditorSession(context: Context): EditorSession {
    val appContext = context.applicationContext
    return SerialEditorSession {
        try {
            NativeEngineBridge.loadLibrary()
        } catch (error: LinkageError) {
            throw IllegalStateException("Native editor library is unavailable", error)
        }
        val bridge = NativeEngineBridge(appContext)
        object : EditorTransport {
            override fun state(): String = bridge.state()
            override fun applyCommand(request: String): String = bridge.applyCommand(request)
            override fun close() = bridge.release()
        }
    }
}
