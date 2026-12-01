package com.nairoclip.app

import android.content.ActivityNotFoundException
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.util.Log
import android.widget.Toast

/**
 * Shared Android support actions used by the legacy WebView bridge and native Compose UI.
 * No report is uploaded automatically. Opening a mail/share sheet is not treated as sending.
 */
object NativeSupportActions {
    private const val TAG = "NcSupport"
    private const val CRASH_LOG = "crash.log"

    fun openFeedback(context: Context, report: String, email: String): Boolean {
        if (report.isBlank() || email.isBlank()) return false
        return try {
            val intent = Intent(Intent.ACTION_SENDTO).apply {
                data = Uri.fromParts("mailto", email.trim(), null)
                putExtra(Intent.EXTRA_SUBJECT, "NairoClip 意见反馈")
                putExtra(Intent.EXTRA_TEXT, report)
            }
            context.startActivity(Intent.createChooser(intent, "发送反馈").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK.takeIf { context !is android.app.Activity } ?: 0))
            true
        } catch (e: ActivityNotFoundException) {
            Log.w(TAG, "No email application available", e)
            false
        } catch (e: Throwable) {
            Log.e(TAG, "Unable to open feedback composer", e)
            false
        }
    }

    fun readCrashLog(context: Context): String = try {
        val file = java.io.File(context.filesDir, CRASH_LOG)
        if (file.isFile) file.readText(Charsets.UTF_8) else ""
    } catch (e: Throwable) {
        Log.w(TAG, "Unable to read crash log", e)
        ""
    }

    fun clearCrashLog(context: Context): Boolean = try {
        val file = java.io.File(context.filesDir, CRASH_LOG)
        if (!file.exists()) true else {
            file.writeText("", Charsets.UTF_8)
            true
        }
    } catch (e: Throwable) {
        Log.w(TAG, "Unable to clear crash log", e)
        false
    }

    fun shareCrashLog(context: Context): Boolean {
        val content = readCrashLog(context)
        if (content.isBlank()) return false
        return try {
            val send = Intent(Intent.ACTION_SEND).apply {
                type = "text/plain"
                putExtra(Intent.EXTRA_SUBJECT, "NairoClip 崩溃诊断日志")
                putExtra(Intent.EXTRA_TEXT, content)
                if (context !is android.app.Activity) addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            }
            context.startActivity(Intent.createChooser(send, "导出诊断日志"))
            true
        } catch (e: Throwable) {
            Log.w(TAG, "Unable to share crash log", e)
            false
        }
    }
}
