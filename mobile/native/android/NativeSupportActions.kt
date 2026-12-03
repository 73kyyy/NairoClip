package com.nairoclip.app

import android.content.ActivityNotFoundException
import android.content.Context
import android.content.ContextWrapper
import android.app.Activity
import android.content.Intent
import android.content.ClipData
import android.content.ClipboardManager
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

    private fun isActivityContext(context: Context): Boolean {
        var current = context
        while (current is ContextWrapper) {
            if (current is Activity) return true
            current = current.baseContext
        }
        return current is Activity
    }

    fun findActivity(context: Context): Activity? {
        var current = context
        while (current is ContextWrapper) {
            if (current is Activity) return current
            current = current.baseContext
        }
        return current as? Activity
    }

    fun openFeedback(context: Context, report: String): Boolean {
        if (report.isBlank()) return false
        return try {
            val send = Intent(Intent.ACTION_SEND).apply {
                type = "text/plain"
                putExtra(Intent.EXTRA_SUBJECT, "NairoClip 意见反馈")
                putExtra(Intent.EXTRA_TEXT, report)
            }
            val chooser = Intent.createChooser(send, "选择反馈发送方式")
            if (!isActivityContext(context)) chooser.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            context.startActivity(chooser)
            true
        } catch (e: Throwable) {
            Log.w(TAG, "Unable to open feedback share sheet", e)
            false
        }
    }

    data class CrashLogReadResult(
        val available: Boolean,
        val content: String,
        val errorMessage: String? = null
    )

    /**
     * Distinguishes an absent/empty log from an actual read failure.
     * The legacy string API remains available for existing WebView callers.
     */
    fun readCrashLogResult(context: Context): CrashLogReadResult = try {
        val file = java.io.File(context.filesDir, CRASH_LOG)
        if (!file.exists()) {
            CrashLogReadResult(available = true, content = "")
        } else {
            check(file.isFile && file.canRead()) {
                "诊断日志路径存在，但不是可读取的普通文件"
            }
            CrashLogReadResult(available = true, content = file.readText(Charsets.UTF_8))
        }
    } catch (e: Exception) {
        Log.w(TAG, "Unable to read crash log", e)
        CrashLogReadResult(
            available = false,
            content = "",
            errorMessage = "诊断日志读取失败"
        )
    }

    fun readCrashLog(context: Context): String =
        readCrashLogResult(context).content

    fun clearCrashLog(context: Context): Boolean = try {
        val file = java.io.File(context.filesDir, CRASH_LOG)
        if (!file.exists()) true else {
            check(file.isFile && file.canWrite()) {
                "诊断日志路径不是可写的普通文件"
            }
            file.writeText("", Charsets.UTF_8)
            true
        }
    } catch (e: Throwable) {
        Log.w(TAG, "Unable to clear crash log", e)
        false
    }

    fun openAppSettings(context: Context): Boolean = try {
        val intent = Intent(
            android.provider.Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
            Uri.fromParts("package", context.packageName, null)
        )
        if (!isActivityContext(context)) intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        context.startActivity(intent)
        true
    } catch (e: Throwable) {
        Log.w(TAG, "Unable to open application settings", e)
        false
    }

    fun copyText(context: Context, text: String): Boolean = try {
        val clipboard = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        clipboard.setPrimaryClip(ClipData.newPlainText("NairoClip", text))
        true
    } catch (e: Throwable) {
        Log.w(TAG, "Unable to copy text", e)
        false
    }

    data class CrashLogShareResult(
        val logAvailable: Boolean,
        val hasContent: Boolean,
        val chooserOpened: Boolean,
        val errorMessage: String? = null
    )

    fun shareCrashLogResult(context: Context): CrashLogShareResult =
        shareCrashLogContent(context, readCrashLogResult(context))

    /**
     * Opens the chooser for an already-read log. Compose callers can perform
     * disk I/O on Dispatchers.IO and keep only the Activity launch on Main.
     */
    fun shareCrashLogContent(
        context: Context,
        read: CrashLogReadResult
    ): CrashLogShareResult {
        if (!read.available) {
            return CrashLogShareResult(
                logAvailable = false,
                hasContent = false,
                chooserOpened = false,
                errorMessage = read.errorMessage ?: "诊断日志读取失败"
            )
        }
        if (read.content.isBlank()) {
            return CrashLogShareResult(
                logAvailable = true,
                hasContent = false,
                chooserOpened = false
            )
        }
        return try {
            val send = Intent(Intent.ACTION_SEND).apply {
                type = "text/plain"
                putExtra(Intent.EXTRA_SUBJECT, "NairoClip 崩溃诊断日志")
                putExtra(Intent.EXTRA_TEXT, read.content)
                if (!isActivityContext(context)) addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            }
            context.startActivity(Intent.createChooser(send, "导出诊断日志"))
            CrashLogShareResult(
                logAvailable = true,
                hasContent = true,
                chooserOpened = true
            )
        } catch (e: Exception) {
            Log.w(TAG, "Unable to share crash log", e)
            CrashLogShareResult(
                logAvailable = true,
                hasContent = true,
                chooserOpened = false,
                errorMessage = "无法打开系统分享面板"
            )
        }
    }

    /** Legacy WebView bridge contract: true means chooser opened, not sent. */
    fun shareCrashLog(context: Context): Boolean =
        shareCrashLogResult(context).chooserOpened
}
