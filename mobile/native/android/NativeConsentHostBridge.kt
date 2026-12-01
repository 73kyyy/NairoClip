package com.nairoclip.app

import android.app.Activity
import android.webkit.JavascriptInterface

/**
 * One-way notification from the existing WebView legal-consent gate.
 *
 * The WebView remains responsible for the versioned consent decision. This bridge
 * only tells the Activity that the gate has passed; it cannot accept/reject consent
 * and it is inert unless the Activity's explicit native-UI preview flag is enabled.
 */
class NativeConsentHostBridge(
    private val activity: Activity,
    private val onConsentAccepted: () -> Unit
) {
    @JavascriptInterface
    fun onConsentAccepted() {
        activity.runOnUiThread { onConsentAccepted() }
    }
}
