package com.nairoclip.app

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.util.Log
import android.webkit.JavascriptInterface
import android.webkit.WebView
import com.tencent.mm.opensdk.modelmsg.SendAuth
import com.tencent.mm.opensdk.openapi.IWXAPI
import com.tencent.mm.opensdk.openapi.WXAPIFactory
import com.tencent.tauth.IUiListener
import com.tencent.tauth.Tencent
import com.tencent.tauth.UiError
import org.json.JSONObject

/**
 * NairoClip · 第三方登录原生桥（Android）
 * ---------------------------------------------------------------------------
 * 注入方式（在 Activity.onCreate 里）：
 *
 *   webView.settings.javaScriptEnabled = true
 *   webView.addJavascriptInterface(NativeAuthBridge(this, webView), "NCAndroid")
 *
 * 前端调用（assets/auth.js）：
 *   window.NCAndroid.authorize('wechat' | 'qq' | 'apple')
 *
 * 回调前端：
 *   window.NC_AUTH_DONE('<provider>', {ok:true, uid, nickname, avatar})  成功
 *   window.NC_AUTH_DONE('<provider>', {ok:false, error:'用户取消'})      失败/取消
 *
 * 关于 Apple：Android 平台**没有**「通过 Apple 登录」。前端已按平台移除该入口，
 * 这里仍保留分支以明确拒绝，避免被直开的页面绕过。
 * ---------------------------------------------------------------------------
 * 需要在 build.gradle 声明的依赖（SDK 已随仓库提供，见 native/libs/）：
 *   implementation files('libs/wechat-sdk-6.8.40.aar')
 *   implementation files('libs/open_sdk_3.5.19_r9483ffc7_lite.jar')
 *
 * AndroidManifest.xml 必须声明（微信要求固定目录，否则回调收不到）：
 *   <activity
 *       android:name=".wxapi.WXEntryActivity"
 *       android:exported="true"
 *       android:taskAffinity="你的包名"
 *       android:launchMode="singleTask" />
 */
class NativeAuthBridge(
    private val activity: Activity,
    private val webView: WebView? = null,
    private val onAuthResult: ((String, Boolean, String?, String?, String?, String?) -> Unit)? = null
) {
    private val tag = "NcAuthBridge"
    @Volatile private var disposed = false
    private var ownedWeChatCallback: ((Result) -> Unit)? = null
    private var ownedQqListener: IUiListener? = null

    /** 微信开放平台 AppID（与包名+签名绑定） */
    private val wxAppId: String = BuildConfig.WECHAT_APP_ID

    /** QQ 互联 AppID（纯数字） */
    private val qqAppId: String = BuildConfig.QQ_APP_ID

    private val wxApi: IWXAPI by lazy {
        WXAPIFactory.createWXAPI(activity, wxAppId, true).also { it.registerApp(wxAppId) }
    }

    private val qqTencent: Tencent by lazy {
        Tencent.createInstance(qqAppId, activity.applicationContext)
    }

    /** 供 WXEntryActivity 回调使用（单例持有，进程内唯一） */
    companion object {
        @Volatile
        var pendingWeChatAuth: ((Result) -> Unit)? = null

        @Volatile
        var pendingWeChatState: String? = null

        @Volatile
        var qqListener: IUiListener? = null

        private val pendingAuthLock = Any()

        /** Consume only the callback whose request state matches this SDK response. */
        fun takePendingWeChatAuth(responseState: String?): Pair<((Result) -> Unit), String>? =
            synchronized(pendingAuthLock) {
                if (responseState.isNullOrBlank() || pendingWeChatState != responseState) {
                    return@synchronized null
                }
                val callback = pendingWeChatAuth ?: return@synchronized null
                val state = pendingWeChatState ?: return@synchronized null
                pendingWeChatAuth = null
                pendingWeChatState = null
                callback to state
            }
    }

    data class Result(
        val ok: Boolean,
        val uid: String? = null,
        val nickname: String? = null,
        val avatar: String? = null,
        val error: String? = null
    )

    /**
     * 前端入口。同步返回接受与否，真实结果走 JavaScript 回调。
     * 这里必须切回主线程：JavascriptInterface 方法运行在 WebView 的 JavaBridge 线程。
     */
    @JavascriptInterface
    fun authorize(provider: String) {
        if (disposed) return
        activity.runOnUiThread {
            if (disposed) return@runOnUiThread
            try {
                when (provider.lowercase()) {
                    "wechat" -> startWeChat()
                    "qq" -> startQQ()
                    "apple" -> finish("apple", Result(ok = false, error = "Apple 登录仅在 iOS 设备可用"))
                    else -> finish(provider, Result(ok = false, error = "未知登录方式"))
                }
            } catch (error: Exception) {
                Log.e(tag, "Unable to start $provider authorization", error)
                finish(provider, Result(ok = false, error = "调起授权失败：${error.message ?: "请稍后重试"}"))
            }
        }
    }

    // ---------------------------------------------------------------- 微信
    private fun startWeChat() {
        if (wxAppId.isBlank()) {
            finish("wechat", Result(ok = false, error = "微信 AppID 未配置"))
            return
        }
        if (!wxApi.isWXAppInstalled) {
            finish("wechat", Result(ok = false, error = "未安装微信客户端"))
            return
        }
        val callback: (Result) -> Unit = { r -> finish("wechat", r) }
        val requestState = java.util.UUID.randomUUID().toString()
        ownedWeChatCallback = callback
        synchronized(pendingAuthLock) {
            pendingWeChatAuth = callback
            pendingWeChatState = requestState
        }
        val req = SendAuth.Req().apply {
            scope = "snsapi_userinfo"
            state = requestState
        }
        val sent = wxApi.sendReq(req)
        if (!sent) {
            synchronized(pendingAuthLock) {
                if (pendingWeChatAuth === callback) {
                    pendingWeChatAuth = null
                    pendingWeChatState = null
                }
            }
            ownedWeChatCallback = null
            finish("wechat", Result(ok = false, error = "调起微信失败"))
        }
    }

    // ---------------------------------------------------------------- QQ
    private fun startQQ() {
        if (qqAppId.isBlank()) {
            finish("qq", Result(ok = false, error = "QQ AppID 未配置"))
            return
        }
        val listener = object : IUiListener {
            override fun onComplete(response: Any?) {
                val json = runCatching { JSONObject(response.toString()) }.getOrNull()
                if (json == null) {
                    finish("qq", Result(ok = false, error = "QQ 返回数据无法解析"))
                    return
                }
                // 客户端授权只拿到 openid + access_token；
                // 昵称/头像需再用 access_token 调 OpenAPI（见 fetchQQProfile）。
                val openid = json.optString("openid").ifBlank { null }
                val token = json.optString("access_token").ifBlank { null }
                if (openid == null || token == null) {
                    finish("qq", Result(ok = false, error = "QQ 授权信息不完整"))
                    return
                }
                fetchQQProfile(openid, token)
            }

            override fun onError(err: UiError?) {
                finish("qq", Result(
                    ok = false,
                    error = err?.errorMessage ?: "QQ 授权失败（错误码 ${err?.errorCode}）"
                ))
            }

            override fun onCancel() {
                finish("qq", Result(ok = false, error = "用户取消"))
            }

            // QQ SDK 3.5.19 的 IUiListener 要求实现 onWarning（低风险提示，
            // 不中断流程，仅记录）。
            override fun onWarning(code: Int) {
                Log.w(tag, "QQ onWarning: $code")
            }
        }
        ownedQqListener = listener
        synchronized(pendingAuthLock) { qqListener = listener }
        qqTencent.login(activity, "get_user_info", listener)
    }

    /**
     * 用 access_token 拉 QQ 用户资料。
     * 注意：这是腾讯 OpenAPI 的 HTTPS 调用，与「引擎不提供 HTTP 接口」无关——
     * 文档说的是**本地剪辑引擎**对平台层不要走 HTTP（应 JNI 直调 C ABI），
     * 第三方登录本身就必须走对方服务器的 HTTPS。
     */
    private fun fetchQQProfile(openid: String, token: String) {
        Thread {
            val url = "https://graph.qq.com/user/get_user_info" +
                    "?access_token=$token&oauth_consumer_key=$qqAppId&openid=$openid"
            val body = runCatching {
                (java.net.URL(url).openConnection() as java.net.HttpURLConnection).run {
                    connectTimeout = 8000; readTimeout = 8000
                    inputStream.bufferedReader().use { it.readText() }
                }
            }.getOrElse { null }

            val r = if (body == null) {
                Result(ok = false, error = "获取 QQ 资料失败")
            } else {
                val j = runCatching { JSONObject(body) }.getOrNull()
                if (j?.optInt("ret", -1) == 0) {
                    Result(
                        ok = true,
                        uid = openid,
                        nickname = j.optString("nickname").ifBlank { null },
                        avatar = j.optString("figureurl_qq_2").ifBlank { null }
                    )
                } else {
                    // 拿到 openid 但资料失败：仍视为登录成功，只是没有昵称头像
                    Result(ok = true, uid = openid)
                }
            }
            activity.runOnUiThread { finish("qq", r) }
        }.start()
    }

    // ---------------------------------------------------------------- 回调前端
    private fun finish(provider: String, r: Result) {
        if (disposed) return
        when {
            provider.equals("wechat", ignoreCase = true) -> {
                val callback = ownedWeChatCallback
                synchronized(pendingAuthLock) {
                    if (callback != null && pendingWeChatAuth === callback) {
                        pendingWeChatAuth = null
                        pendingWeChatState = null
                    }
                }
                ownedWeChatCallback = null
            }
            provider.equals("qq", ignoreCase = true) -> {
                val listener = ownedQqListener
                synchronized(pendingAuthLock) {
                    if (listener != null && qqListener === listener) qqListener = null
                }
                ownedQqListener = null
            }
        }
        val payload = JSONObject().apply {
            put("ok", r.ok)
            r.uid?.let { put("uid", it) }
            r.nickname?.let { put("nickname", it) }
            r.avatar?.let { put("avatar", it) }
            r.error?.let { put("error", it) }
        }
        val js = "window.NC_AUTH_DONE && window.NC_AUTH_DONE(" +
                "${JSONObject.quote(provider)}, $payload);"
        Log.i(tag, "auth result: $provider ok=${r.ok} ${r.error ?: ""}")
        activity.runOnUiThread {
            if (disposed) return@runOnUiThread
            onAuthResult?.invoke(provider, r.ok, r.uid, r.nickname, r.avatar, r.error)
            webView?.evaluateJavascript(js, null)
        }
    }

    /**
     * Release only callbacks owned by this bridge instance. A WebView bridge or a
     * newer authorization request must never be cleared by a stale Compose host.
     */
    fun dispose() {
        if (disposed) return
        disposed = true
        synchronized(pendingAuthLock) {
            val weChatCallback = ownedWeChatCallback
            if (weChatCallback != null && pendingWeChatAuth === weChatCallback) {
                pendingWeChatAuth = null
                pendingWeChatState = null
            }
            val listener = ownedQqListener
            if (listener != null && qqListener === listener) qqListener = null
        }
        ownedWeChatCallback = null
        ownedQqListener = null
    }
    /** 打开系统邮件客户端准备反馈；true 仅表示编辑器已打开，不代表发送成功。 */
    @JavascriptInterface
    fun sendFeedback(report: String, email: String): Boolean =
        NativeSupportActions.openFeedback(activity, report)

    /** 读取应用私有崩溃日志，不会自动上传。 */
    @JavascriptInterface
    fun readCrashLog(): String = NativeSupportActions.readCrashLog(activity)

    /** 清空崩溃日志，不影响草稿、素材或模型。 */
    @JavascriptInterface
    fun clearCrashLog(): Boolean = NativeSupportActions.clearCrashLog(activity)

}
