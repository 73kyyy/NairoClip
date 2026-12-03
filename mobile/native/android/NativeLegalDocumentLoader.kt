package com.nairoclip.app

import android.content.Context
import android.webkit.WebView
import android.webkit.WebViewClient
import org.json.JSONObject
import org.json.JSONTokener

data class NativeLegalSection(val heading: String, val paragraphs: List<String>)
data class NativeLegalDocument(
    val id: String,
    val title: String,
    val updated: String,
    val sections: List<NativeLegalSection>
)

/**
 * Reads the existing versioned legal-text.js single source, then renders its
 * parsed content in Compose. The WebView is only a local JS data adapter; it
 * does not display the legal page or access the network.
 */
object NativeLegalDocumentLoader {
    private val allowedIds = setOf("terms", "privacy", "copyright", "aiNotice", "aiModels")

    /**
     * Starts a local-only document load and returns an idempotent disposer.
     * The caller must invoke the disposer when the owning UI leaves composition.
     */
    fun load(context: Context, id: String, onResult: (NativeLegalDocument?) -> Unit): () -> Unit {
        if (id !in allowedIds) {
            onResult(null)
            return {}
        }
        val web = WebView(context)
        var disposed = false
        var delivered = false
        fun dispose() {
            if (!disposed) {
                disposed = true
                web.stopLoading()
                web.webViewClient = WebViewClient()
                web.destroy()
            }
        }
        web.settings.javaScriptEnabled = true
        web.settings.allowFileAccess = true
        web.settings.allowContentAccess = false
        web.settings.blockNetworkLoads = true
        web.webViewClient = object : WebViewClient() {
            override fun onPageFinished(view: WebView, url: String) {
                if (disposed || delivered) return
                val safeId = id.replace("'", "")
                view.evaluateJavascript(
                    "(function(){return JSON.stringify(window.NCLegal && window.NCLegal.getDoc('$safeId'));})()"
                ) { encoded ->
                    if (disposed || delivered) return@evaluateJavascript
                    delivered = true
                    val parsed = runCatching {
                        val jsonText = JSONTokener(encoded).nextValue() as String
                        val root = JSONObject(jsonText)
                        val sectionsJson = root.getJSONArray("sections")
                        val sections = (0 until sectionsJson.length()).map { index ->
                            val item = sectionsJson.getJSONObject(index)
                            val paragraphsJson = item.optJSONArray("ps")
                            val paragraphs = if (paragraphsJson == null) emptyList() else
                                (0 until paragraphsJson.length()).map { paragraphsJson.optString(it) }
                            NativeLegalSection(item.optString("h"), paragraphs)
                        }
                        NativeLegalDocument(
                            id = root.optString("id"),
                            title = root.optString("title"),
                            updated = root.optString("updated"),
                            sections = sections
                        )
                    }.getOrNull()
                    delivered = true
                    web.stopLoading()
                    web.webViewClient = WebViewClient()
                    web.destroy()
                    disposed = true
                    onResult(parsed)
                }
            }
        }
        val html = "<!doctype html><html><head><meta charset='utf-8'><script src='legal-text.js'></script></head><body></body></html>"
        try {
            web.loadDataWithBaseURL(
                "file:///android_asset/assets/legal/",
                html,
                "text/html",
                "UTF-8",
                null
            )
        } catch (error: Exception) {
            dispose()
            onResult(null)
        }
        return { dispose() }
    }
}
