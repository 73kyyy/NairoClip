package com.nairoclip.app

import android.os.Bundle
import android.webkit.WebView
import androidx.activity.OnBackPressedCallback
import androidx.activity.result.ActivityResultLauncher
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.ComposeView
import androidx.compose.ui.platform.ViewCompositionStrategy
import androidx.lifecycle.lifecycleScope
import androidx.webkit.WebViewAssetLoader
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import androidx.webkit.WebViewClientCompat
import androidx.webkit.WebResourceErrorCompat

/**
 * NairoClip 主界面：全屏 WebView + 两个原生桥。
 *
 * 页面资源经 WebViewAssetLoader 以
 * https://appassets.androidplatform.net/assets/ 提供。
 * 不用 file://，否则跨页 location.href 与相对路径都不对。
 *
 * 引擎桥：window.NCEngine  -> JNI 直调 nc_*（不走 HTTP）
 * 登录桥：window.NCAndroid -> 微信 / QQ 授权
 */
class MainActivity : AppCompatActivity() {

    private lateinit var webView: WebView
    /// 预览 Surface（P6 零拷贝）。垫在 WebView 下层，预览画面直接写显存。
    private lateinit var previewSurface: PreviewSurfaceView
    /// 内存压力监听（§8.2 第 11 条）
    private var memoryGuard: MemoryGuard? = null
    /** 正常状态下的帧缓存预算（字节）；压力兜底时按比例下调。 */
    private var cacheBudgetBase: Long = 0L
    private var engine: NativeEngineBridge? = null
    private var sessionCoordinator: NativeNonEditorSessionCoordinator? = null
    private lateinit var nativeComposeView: ComposeView
    private var nativeUiRefreshKey by mutableIntStateOf(0)
    private var nativeUiPreviewEnabled = false
    private var nativeUiShowing = false
    private var nativeConsentGatePassed = false
    private var activeDraftFile: String? = null
    private var editorHandoffInProgress = false
    private var editorExitSaveInProgress = false
    private lateinit var relinkDocumentPicker: ActivityResultLauncher<Array<String>>
    private val pendingOfflineRelinks = mutableListOf<NativeOfflineAsset>()

    /** Keep the fallback page paused until the newly requested editor document finishes loading. */
    private var pendingEditorPageLoad = false
    private lateinit var relinkPickerLauncher: ActivityResultLauncher<Array<String>>
    private var pendingRelinkMaterials: List<NativeMissingMaterial> = emptyList()
    private var pendingRelinkIndex = 0

    /**
     * 面板层级（由 JS 通过 NCEngine.setPanelDepth 推送）。
     * 0 = 没有面板；>0 = 面板开着，返回键应先交给页面处理。
     *
     * 为什么用「JS 推」而不是「原生问 JS」：
     * evaluateJavascript 是异步的，onBackPressed 里等不到结果；
     * 而返回值必须同步决定（消费掉还是交给系统）。
     */
    @Volatile
    private var panelDepth: Int = 0

    fun updatePanelDepth(depth: Int) {
        panelDepth = depth.coerceAtLeast(0)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        relinkDocumentPicker = registerForActivityResult(
            ActivityResultContracts.OpenDocument()
        ) { uri ->
            val asset = pendingOfflineRelinks.firstOrNull()
            val draftFile = activeDraftFile
            if (uri != null && asset != null && !draftFile.isNullOrBlank()) {
                lifecycleScope.launch {
                    val coordinator = sessionCoordinator
                    // Freeze WebView timers while the shared editor is changed and its draft is saved.
                    webView.onPause()
                    webView.pauseTimers()
                    val result = coordinator?.relinkAsset(draftFile, asset.assetId, uri)
                        ?: NativeMediaRelinkResult(false, "工程会话不可用")
                    if (result.engineStateSafe) {
                        webView.onResume()
                        webView.resumeTimers()
                    } else {
                        webView.visibility = android.view.View.GONE
                        nativeComposeView.visibility = android.view.View.VISIBLE
                    }
                    android.widget.Toast.makeText(
                        this@MainActivity,
                        result.message + (result.warning?.let { "；" + it } ?: ""),
                        android.widget.Toast.LENGTH_LONG
                    ).show()
                    if (result.success) pendingOfflineRelinks.removeAt(0)
                    if (result.engineStateSafe) showNextOfflineRelinkPrompt()
                }
            } else if (uri == null) {
                android.widget.Toast.makeText(this, "未选择文件，素材仍保持离线状态", android.widget.Toast.LENGTH_SHORT).show()
            }
        }
        nativeUiPreviewEnabled = intent.getBooleanExtra(EXTRA_ENABLE_NATIVE_NON_EDITOR_UI, false)

        // libnc_jni.so：NativeEngineBridge 里 external 方法的实现
        NativeEngineBridge.loadLibrary()
        // Crash handler registration is deferred until the bridge has been
        // created and bound below; the companion forwarder has no instance yet.

        /* ---- 先算基准预算（内存压力回调要用它算下调比例）----
           必须早于 memoryGuard 创建：否则在 66~170 行之间若收到
           onTrimMemory，cacheBudgetBase 还是 0，预算调整会被跳过。 */
        cacheBudgetBase = try {
            MemoryGuard.frameCacheBudgetBytes(applicationContext)
        } catch (e: Throwable) {
            0L   // 算不出来就让 core 用默认 96MB
        }

        /* ---- 内存压力响应（§8.2 第 11 条）----
           registerComponentCallbacks 后系统会在杀进程前回调 onTrimMemory。
           这是我们最后一次主动释放的机会。 */
        memoryGuard = MemoryGuard(applicationContext) { level ->
            try {
                /* releaseMemory 是 **companion object** 成员（内部自己取
                   instanceForSurface），不是实例成员 —— 写成
                   `instance?.releaseMemory(...)` 会 Unresolved reference。 */
                val freed = NativeEngineBridge.releaseMemory(level)
                /* 内存压力下**同时下调缓存预算**（否则清空后会按原预算
                   重新填满，等于白清）。压力解除后不主动恢复 ——
                   下次启动会重新按设备算，避免短期反复抖动。 */
                if (cacheBudgetBase > 0 && (level == 0 || level == 1)) {
                    val reduced = MemoryGuard.budgetUnderPressure(cacheBudgetBase, level)
                    NativeEngineBridge.setPreviewCacheBudget(reduced)
                    android.util.Log.i("NcMemory",
                        "压力下调整缓存预算 ${cacheBudgetBase / (1024 * 1024)}MB → " +
                        "${reduced / (1024 * 1024)}MB (level=$level)")
                }
                freed
            } catch (e: Throwable) {
                0L
            }
        }
        registerComponentCallbacks(memoryGuard)

        /* 注册文本栅格化器（§4.6）：之后文本片段才能渲染。
           放在 loadLibrary 之后、WebView 加载之前 ——
           晚于这个时机会出现「首次预览没有文字」。
           失败不影响启动（文本不显示，其余功能正常）。 */
        NativeEngineBridge.registerTextRasterizer()

        val assetLoader = WebViewAssetLoader.Builder()
            .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(this))
            .setDomain("appassets.androidplatform.net")
            .build()

        webView = WebView(this)
        webView.settings.javaScriptEnabled = true
        webView.settings.domStorageEnabled = true
        webView.settings.allowFileAccess = false
        webView.settings.allowContentAccess = true
        webView.settings.mediaPlaybackRequiresUserGesture = false

        /* ---- 渲染性能（"更接近原生"的关键几项）----
         *
         * 1) HARDWARE 层：让整棵 DOM 走 GPU 合成，滚动/位移不再走软件绘制。
         *    剪辑页有大量绝对定位元素（时间轴、轨道行、播放头），
         *    软件层下每次更新都要重绘整块，这是"拖起来发涩"的主因之一。
         *
         * 2) rendererPriorityPolicy：把渲染进程优先级提到 FOREGROUND，
         *    避免系统在内存压力下先降 WebView 渲染进程的频。
         *
         * 3) setBackgroundColor 黑：WebView 默认白底，首帧到达前会闪白。
         *    剪辑页底色是 #000，直接对齐，省掉一次整屏重绘。
         *
         * 4) overScrollMode = NEVER：关掉边缘拉伸光效。
         *    时间轴是横向可滚的，越界回弹会额外触发一次合成。
         */
        webView.setLayerType(android.view.View.LAYER_TYPE_HARDWARE, null)
        webView.setBackgroundColor(android.graphics.Color.BLACK)
        webView.overScrollMode = android.view.View.OVER_SCROLL_NEVER

        /* 渲染进程优先级：API 33 引入 rendererPriorityPolicy，
           **API 34 已移除**（compileSdk=34 的 android.jar 里没有这个符号，
           Kotlin 编译期直接报 Unresolved reference）。
           所以不能直接引用，只能用反射在 API 33 上尝试；
           拿不到就跳过 —— 这是纯优化项，缺失不影响功能。 */
        if (android.os.Build.VERSION.SDK_INT == android.os.Build.VERSION_CODES.TIRAMISU) {
            try {
                val policyClass =
                    Class.forName("android.webkit.WebSettings\$RendererPriorityPolicy")
                val important = policyClass.getField("RENDERER_PRIORITY_IMPORTANT").get(null)
                val m = android.webkit.WebSettings::class.java
                    .getMethod("setRendererPriorityPolicy", Int::class.javaPrimitiveType!!, Boolean::class.javaPrimitiveType!!)
                m.invoke(webView.settings, important, false)
            } catch (ignored: Throwable) {
                // 反射失败（厂商 ROM 裁剪等）不影响主流程
            }
        }

        /* 长按不再触发系统的文本选择/放大镜 —— 时间轴长按是"拖动排序"，
           系统选择菜单会抢走触摸，表现为"按下去没反应"。 */
        webView.isLongClickable = false
        webView.setOnLongClickListener { true }
        webView.settings.setSupportZoom(false)
        webView.settings.builtInZoomControls = false

        webView.webViewClient = object : WebViewClientCompat() {
            override fun shouldInterceptRequest(
                view: WebView,
                request: android.webkit.WebResourceRequest
            ) = assetLoader.shouldInterceptRequest(request.url)

            override fun shouldOverrideUrlLoading(
                view: WebView,
                request: android.webkit.WebResourceRequest
            ): Boolean {
                val url = request.url
                val isHomeReturn = request.isForMainFrame &&
                    url.host == "appassets.androidplatform.net" &&
                    url.path?.endsWith("/assets/pages/01-home.html") == true
                if (nativeUiPreviewEnabled && !nativeUiShowing &&
                    activeDraftFile != null && isHomeReturn
                ) {
                    saveEditorDraftAndShowNativeHome()
                    return true
                }
                return false
            }

            override fun onPageFinished(view: WebView, url: String) {
                super.onPageFinished(view, url)
                val uri = android.net.Uri.parse(url)
                val isEditorDocument = uri.host == "appassets.androidplatform.net" &&
                    uri.path?.endsWith("/assets/pages/10-editor.html") == true
                if (pendingEditorPageLoad && isEditorDocument) {
                    // Resume timers only after the old fallback document has been replaced.
                    // Otherwise its delayed JS callbacks can mutate the newly prepared project.
                    pendingEditorPageLoad = false
                    nativeUiShowing = false
                    view.visibility = android.view.View.VISIBLE
                    view.onResume()
                    view.resumeTimers()
                    promptNextMissingMaterialRelink()
                }
            }

            override fun onReceivedError(
                view: WebView,
                request: android.webkit.WebResourceRequest,
                error: WebResourceErrorCompat
            ) {
                super.onReceivedError(view, request, error)
                handleEditorDocumentLoadFailure(view, request.isForMainFrame, request.url)
            }

            override fun onReceivedHttpError(
                view: WebView,
                request: android.webkit.WebResourceRequest,
                errorResponse: android.webkit.WebResourceResponse
            ) {
                super.onReceivedHttpError(view, request, errorResponse)
                // HTTP 4xx/5xx responses do not reliably arrive through onReceivedError.
                handleEditorDocumentLoadFailure(view, request.isForMainFrame, request.url)
            }
        }

        val eng = NativeEngineBridge(applicationContext, ::updatePanelDepth)
        engine = eng
        sessionCoordinator = NativeNonEditorSessionCoordinator(applicationContext, eng)
        webView.addJavascriptInterface(eng, "NCEngine")
        webView.addJavascriptInterface(
            NativeConsentHostBridge(this) {
                val current = webView.url
                if (nativeUiPreviewEnabled &&
                    !nativeConsentGatePassed &&
                    current?.startsWith("https://appassets.androidplatform.net/assets/pages/01-home.html") == true
                ) {
                    nativeConsentGatePassed = true
                    showNativeHome()
                }
            },
            "NCNativeHost"
        )
        /* 登记实例供 Surface 相关 companion 方法转发（P6）。
           必须在 WebView 加载页面之前 —— JS 一加载就可能请求帧。

           同时把帧缓存预算推给引擎（§8.2 第 9 条）。
           预算是**按设备算的**（MemoryGuard.frameCacheBudgetBytes:
           物理内存分档 + memoryClass 约束），在引擎刚创建时设置一次即可 ——
           运行中不需要改（设备内存不会变）。 */
        val cacheBudget = cacheBudgetBase   // 已在上面算过，复用
        android.util.Log.i("NcMemory",
            "帧缓存预算 ${cacheBudget / (1024 * 1024)} MB " +
            "（memoryClass=${(getSystemService(ACTIVITY_SERVICE) as android.app.ActivityManager).memoryClass}MB）")
        NativeEngineBridge.bindInstance(eng, cacheBudget)
        /* 崩溃处理器依赖已绑定的 bridge 实例；不能在 nativeCreate/bind 前调用。 */
        try {
            val crashDir = filesDir.absolutePath
            val ok = NativeEngineBridge.installCrashHandler(crashDir)
            if (ok) android.util.Log.i("NcCrash", "崩溃处理器已安装: $crashDir/crash.log")
            else android.util.Log.w("NcCrash", "崩溃处理器未安装（不影响启动）")
        } catch (e: Throwable) {
            android.util.Log.w("NcCrash", "安装失败（不影响启动）", e)
        }
        webView.addJavascriptInterface(NativeAuthBridge(this, webView), "NCAndroid")
        /* 预览区坐标桥（P6）：JS 上报预览区位置，SurfaceView 据此定位。
           独立命名空间，不与认证桥混用。 */
        webView.addJavascriptInterface(PreviewBridge(this, webView), "NCPreview")

        /* 返回键 / 侧滑返回。
           语义：面板开着时先关面板（退一层），关到没有面板才让系统退出。
           侧滑手势与导航返回键在 Android 上都汇聚到 OnBackPressedCallback，
           所以这里一处拦截即可覆盖两种入口。 */
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                // Compose BackHandler owns inner native routes. At native HOME,
                // do not query the paused/hidden WebView; fall through to Android.
                if (nativeUiShowing) {
                    isEnabled = false
                    onBackPressedDispatcher.onBackPressed()
                    isEnabled = true
                    return
                }
                /* 按层级由内到外退：三级面板 → 二级工具栏 → 系统退出。
                   一次只退一层，符合用户对「返回上一步」的预期。 */
                if (panelDepth > 0) {
                    // 面板自己退一层；退完它会重新推送新的 depth
                    webView.evaluateJavascript("window.NCL3BACK && window.NCL3BACK()", null)
                    return
                }
                /* 面板已关：可能是二级工具栏。用返回字符串判断
                   （evaluateJavascript 异步，但这里只需要「稍后」执行一次，
                   不必等它的结果来决定是否退出——若它处理了，
                   下一次按返回时 panelDepth 仍为 0，会再走这条分支，
                   NCBARBACK 返回 false 后自然落到退出）。 */
                webView.evaluateJavascript(
                    "window.NCBARBACK ? window.NCBARBACK() : false"
                ) { result ->
                    if (result != "true") {
                        isEnabled = false
                        onBackPressedDispatcher.onBackPressed()
                        isEnabled = true
                    }
                }
            }
        })

        /* ---- SurfaceView 零拷贝布局（P6）----
         *
         * 层级（从下到上）：
         *   previewSurface （SurfaceView，独立窗口，只能在最下层）
         *   webView        （全屏，预览区背景透明，露出下面的 Surface）
         *
         * 为什么必须这样：
         *   SurfaceView 是**独立窗口**，不能夹在 WebView 的两个图层之间。
         *   要么全在下面、要么全在上面。放下面 + WebView 预览区透明，
         *   就能让「预览画面来自 Surface、UI 来自 WebView」共存。
         *
         * 为什么用 FrameLayout 而不是直接 setContentView(webView)：
         *   需要两个子 View 叠放。FrameLayout 的后添加者在上层，
         *   所以先加 Surface、后加 WebView。
         *
         * 已知限制（文档 §P6 标注的风险）：
         *   · SurfaceView 不支持圆角 —— 预览区那 8px 圆角靠 WebView 画遮罩；
         *   · 折叠屏/键盘弹出时坐标要重新上报（setPreviewRect）。
         */
        val root = android.widget.FrameLayout(this)
        previewSurface = PreviewSurfaceView(this).apply {
            onSurfaceAvailable = { surface ->
                NativeEngineBridge.attachSurface(surface, width, height)
            }
            onSurfaceDestroyed = {
                NativeEngineBridge.detachSurface()
            }
            // 初始给一个占位尺寸，JS 上报后会被 setPreviewRect 覆盖
            layout(0, 0, 1080, 1920)
        }
        root.addView(previewSurface)
        // WebView 背景透明：让下层 Surface 的画面透出来
        webView.setBackgroundColor(android.graphics.Color.TRANSPARENT)
        root.addView(webView)

        // Compose non-editor routes are opt-in preview only. The WebView remains
        // the formal entry and first runs the existing versioned legal-consent gate.
        nativeComposeView = ComposeView(this).apply {
            visibility = android.view.View.GONE
            setViewCompositionStrategy(ViewCompositionStrategy.DisposeOnViewTreeLifecycleDestroyed)
            if (nativeUiPreviewEnabled) {
                setContent {
                    NativeNonEditorUi(
                        refreshKey = nativeUiRefreshKey,
                        onOpenEditor = ::launchNativeEditor
                    )
                }
            }
        }
        root.addView(nativeComposeView)
        setContentView(root)

        // Load only after the host hierarchy and NCNativeHost bridge are ready.
        webView.loadUrl("https://appassets.androidplatform.net/assets/pages/01-home.html")
    }

    private fun handleEditorDocumentLoadFailure(
        view: WebView,
        isMainFrame: Boolean,
        uri: android.net.Uri
    ) {
        val isEditorDocument = isMainFrame &&
            uri.host == "appassets.androidplatform.net" &&
            uri.path?.endsWith("/assets/pages/10-editor.html") == true
        if (!pendingEditorPageLoad || !isEditorDocument) return

        pendingEditorPageLoad = false
        // Keep the native home available and the failed WebView document paused.
        // The prepared draft remains addressable so the user can retry.
        nativeUiShowing = true
        view.stopLoading()
        view.onPause()
        view.pauseTimers()
        view.visibility = android.view.View.GONE
        nativeUiRefreshKey += 1
        nativeComposeView.visibility = android.view.View.VISIBLE
        android.widget.Toast.makeText(
            this,
            "编辑器页面加载失败，工程草稿已保留；请重试打开",
            android.widget.Toast.LENGTH_LONG
        ).show()
    }

    private fun showNativeHome() {
        if (!nativeUiPreviewEnabled || !this::nativeComposeView.isInitialized) return
        nativeUiShowing = true
        if (this::webView.isInitialized) {
            webView.stopLoading()
            webView.onPause()
            webView.pauseTimers()
            webView.visibility = android.view.View.GONE
        }
        nativeUiRefreshKey += 1
        nativeComposeView.visibility = android.view.View.VISIBLE
    }

    private fun showNextOfflineRelinkPrompt() {
        val asset = pendingOfflineRelinks.firstOrNull() ?: return
        val mimeTypes = when (asset.mediaType) {
            "video" -> arrayOf("video/*")
            "audio" -> arrayOf("audio/*")
            "image" -> arrayOf("image/*")
            else -> arrayOf("video/*", "audio/*", "image/*")
        }
        androidx.appcompat.app.AlertDialog.Builder(this)
            .setTitle("素材文件缺失")
            .setMessage("“" + asset.name + "”无法在原路径找到。请选择对应的原始文件；系统会校验已记录的内容摘要，并保留原素材 ID 与片段引用。")
            .setPositiveButton("选择文件") { _, _ -> relinkDocumentPicker.launch(mimeTypes) }
            .setNegativeButton("稍后处理") { _, _ -> pendingOfflineRelinks.clear() }
            .show()
    }

    private fun launchNativeEditor(request: NativeEditorLaunchRequest) {
        val coordinator = sessionCoordinator ?: return
        if (editorHandoffInProgress) return
        editorHandoffInProgress = true
        lifecycleScope.launch {
            try {
                val result = coordinator.prepareForEditor(
                request = request,
                pauseFallback = {
                    withContext(Dispatchers.Main.immediate) {
                        webView.stopLoading()
                        webView.onPause()
                        webView.pauseTimers()
                        webView.visibility = android.view.View.GONE
                        true
                    }
                },
                resumeFallback = {
                    withContext(Dispatchers.Main.immediate) {
                        nativeUiShowing = false
                        // A failed handoff may have reset/replaced the engine.
                        // Never let WebView fallback save into a stale draft identity.
                        activeDraftFile = null
                        nativeComposeView.visibility = android.view.View.GONE
                        webView.visibility = android.view.View.VISIBLE
                        webView.onResume()
                        webView.resumeTimers()
                    }
                }
            )
            if (!result.success) {
                android.widget.Toast.makeText(this@MainActivity, result.message, android.widget.Toast.LENGTH_LONG).show()
                return@launch
            }

            activeDraftFile = result.savedDraftFile ?: request.projectFile
            // Keep the old home document paused/hidden until WebView confirms that
            // the editor document has replaced it. This closes a stale-JS race window.
            pendingEditorPageLoad = true
            nativeComposeView.visibility = android.view.View.GONE
            webView.visibility = android.view.View.GONE
            if (result.hasPartialImportFailure) {
                android.widget.Toast.makeText(
                    this@MainActivity,
                    result.message + "；失败素材：" + result.failedMaterials.joinToString("、"),
                    android.widget.Toast.LENGTH_LONG
                ).show()
            }
            if (result.missingMaterials.isNotEmpty()) {
                android.widget.Toast.makeText(
                    this@MainActivity,
                    "草稿中有素材文件缺失：" + result.missingMaterials.joinToString("、") +
                        "。工程已打开，可继续编辑；缺失素材相关片段可能无法预览或导出。",
                    android.widget.Toast.LENGTH_LONG
                ).show()
            }
            if (result.missingMaterials.isNotEmpty()) {
                val draftFile = activeDraftFile
                if (!draftFile.isNullOrBlank()) {
                    lifecycleScope.launch {
                        pendingOfflineRelinks.clear()
                        pendingOfflineRelinks.addAll(
                            sessionCoordinator?.listMissingAssets(draftFile).orEmpty()
                        )
                        showNextOfflineRelinkPrompt()
                    }
                }
            }
                webView.loadUrl("https://appassets.androidplatform.net/assets/pages/10-editor.html")
            } catch (error: kotlinx.coroutines.CancellationException) {
                if (pendingEditorPageLoad) {
                    pendingEditorPageLoad = false
                    nativeUiShowing = true
                    nativeComposeView.visibility = android.view.View.VISIBLE
                }
                throw error
            } catch (error: Throwable) {
                if (pendingEditorPageLoad) {
                    pendingEditorPageLoad = false
                    nativeUiShowing = true
                    nativeComposeView.visibility = android.view.View.VISIBLE
                }
                android.widget.Toast.makeText(
                    this@MainActivity,
                    "打开编辑器失败：${error.message ?: "未知错误"}",
                    android.widget.Toast.LENGTH_LONG
                ).show()
            } finally {
                editorHandoffInProgress = false
            }
        }
    }

    /**
     * Ask for each missing source through Android's system document picker.
     * The selected file is copied into app-private storage before the existing
     * C ABI relink command updates the original asset ID/path in the project.
     */
    private fun promptNextMissingMaterialRelink() {
        if (!this::relinkPickerLauncher.isInitialized ||
            pendingRelinkIndex !in pendingRelinkMaterials.indices
        ) return
        val missing = pendingRelinkMaterials[pendingRelinkIndex]
        val typeLabel = when (missing.expectedType) {
            "video" -> "视频"
            "audio" -> "音频"
            "image" -> "图片"
            else -> "素材"
        }
        androidx.appcompat.app.AlertDialog.Builder(this)
            .setTitle("重新链接$typeLabel")
            .setMessage("找不到「${missing.name}」。请选择原素材文件；重新链接会保留工程中的素材 ID 和时间轴引用。")
            .setPositiveButton("选择文件") { _, _ ->
                val mime = when (missing.expectedType) {
                    "video" -> "video/*"
                    "audio" -> "audio/*"
                    "image" -> "image/*"
                    else -> "*/*"
                }
                relinkPickerLauncher.launch(arrayOf(mime))
            }
            .setNegativeButton("稍后") { _, _ ->
                pendingRelinkIndex += 1
                promptNextMissingMaterialRelink()
            }
            .setOnCancelListener {
                pendingRelinkIndex += 1
                promptNextMissingMaterialRelink()
            }
            .show()
    }

    private fun handleMissingMaterialSelection(uri: android.net.Uri?) {
        if (pendingRelinkIndex !in pendingRelinkMaterials.indices) return
        val missing = pendingRelinkMaterials[pendingRelinkIndex]
        if (uri == null) {
            pendingRelinkIndex += 1
            promptNextMissingMaterialRelink()
            return
        }
        lifecycleScope.launch {
            var advanceQueue = true
            try {
                val imported = withContext(Dispatchers.IO) {
                    NativeMediaRepository.importUris(this@MainActivity, listOf(uri))
                }.imported.singleOrNull()
                val importedFile = imported?.let {
                    NativeMediaRepository.resolveAsset(this@MainActivity, it.fileName)
                }
                val expectedPrefix = missing.expectedType
                if (imported == null || importedFile == null ||
                    (expectedPrefix in setOf("video", "audio", "image") &&
                        !imported.mimeType.startsWith("$expectedPrefix/"))
                ) {
                    imported?.let { NativeMediaRepository.deleteImportedAsset(this@MainActivity, it.fileName) }
                    android.widget.Toast.makeText(
                        this@MainActivity,
                        "所选文件无法读取或类型不匹配，原素材引用未更改",
                        android.widget.Toast.LENGTH_LONG
                    ).show()
                } else {
                    val response = withContext(Dispatchers.IO) {
                        engine?.call(
                            "nc_media_relink",
                            JSONObject()
                                .put("asset_id", missing.assetId)
                                .put("new_path", importedFile.absolutePath)
                                .put("verify_digest", 1)
                                .toString()
                        )
                    }
                    val relinked = runCatching {
                        response?.let { JSONObject(it).optBoolean("ok", false) } == true
                    }.getOrDefault(false)
                    if (relinked) {
                        val draftName = activeDraftFile
                        val saved = if (draftName != null) {
                            sessionCoordinator?.saveCurrentDraft(draftName)
                        } else null
                        android.widget.Toast.makeText(
                            this@MainActivity,
                            if (saved != null) "「${missing.name}」已重新链接并保存工程"
                            else "「${missing.name}」路径已更新，但草稿保存失败；请留在当前工程并立即重试保存",
                            android.widget.Toast.LENGTH_LONG
                        ).show()
                    } else {
                        NativeMediaRepository.deleteImportedAsset(this@MainActivity, imported.fileName)
                        android.widget.Toast.makeText(
                            this@MainActivity,
                            "「${missing.name}」重新链接失败；原素材路径和时间轴引用保持不变",
                            android.widget.Toast.LENGTH_LONG
                        ).show()
                    }
                }
            } catch (error: kotlinx.coroutines.CancellationException) {
                advanceQueue = false
                throw error
            } catch (error: Throwable) {
                android.widget.Toast.makeText(
                    this@MainActivity,
                    "重新链接失败：${error.message ?: "未知错误"}",
                    android.widget.Toast.LENGTH_LONG
                ).show()
            } finally {
                if (advanceQueue && !isFinishing && !isDestroyed) {
                    pendingRelinkIndex += 1
                    promptNextMissingMaterialRelink()
                }
            }
        }
    }
    private fun saveEditorDraftAndShowNativeHome() {
        val fileName = activeDraftFile ?: return
        if (editorExitSaveInProgress) return
        editorExitSaveInProgress = true
        webView.stopLoading()
        webView.onPause()
        webView.pauseTimers()
        lifecycleScope.launch {
            try {
                val saved = sessionCoordinator?.saveCurrentDraft(fileName)
                if (saved == null) {
                    // Do not leave the editor if its latest state cannot be persisted.
                    webView.visibility = android.view.View.VISIBLE
                    webView.onResume()
                    webView.resumeTimers()
                    android.widget.Toast.makeText(
                        this@MainActivity,
                        "草稿保存失败，仍停留在编辑器；请重试后再退出",
                        android.widget.Toast.LENGTH_LONG
                    ).show()
                    return@launch
                }
                activeDraftFile = saved.fileName
                showNativeHome()
            } catch (error: kotlinx.coroutines.CancellationException) {
                throw error
            } catch (error: Throwable) {
                webView.visibility = android.view.View.VISIBLE
                webView.onResume()
                webView.resumeTimers()
                android.widget.Toast.makeText(
                    this@MainActivity,
                    "草稿保存失败，仍停留在编辑器：${error.message ?: "未知错误"}",
                    android.widget.Toast.LENGTH_LONG
                ).show()
            } finally {
                editorExitSaveInProgress = false
            }
        }
    }

    override fun onResume() {
        super.onResume()
        if (this::webView.isInitialized && webView.visibility == android.view.View.VISIBLE) {
            webView.onResume()
            webView.resumeTimers()
        }
    }

    override fun onPause() {
        if (this::webView.isInitialized && webView.visibility == android.view.View.VISIBLE) {
            webView.onPause()
            webView.pauseTimers()
            // Persist the active editor project when the app backgrounds. The
            // coordinator serializes this with handoff/save operations.
            val fileName = activeDraftFile
            val coordinator = sessionCoordinator
            if (nativeUiPreviewEnabled && fileName != null && coordinator != null) {
                lifecycleScope.launch {
                    runCatching { coordinator.saveCurrentDraft(fileName) }
                        .onFailure { android.util.Log.w("NcDraft", "后台保存草稿失败", it) }
                }
            }
        }
        super.onPause()
    }

    override fun onDestroy() {
        // Stop platform callbacks before releasing the engine they forward to.
        memoryGuard?.let { unregisterComponentCallbacks(it) }
        memoryGuard = null

        if (this::webView.isInitialized) {
            // Prevent new page work from being scheduled while native resources
            // and the JavaScript bridge are being torn down.
            webView.stopLoading()
            webView.removeJavascriptInterface("NCEngine")
            webView.removeJavascriptInterface("NCAndroid")
            webView.removeJavascriptInterface("NCPreview")
            webView.removeJavascriptInterface("NCNativeHost")
        }

        // SurfaceView owns an ANativeWindow reference in JNI. Detach it while
        // the bound bridge is still alive; do not rely solely on the eventual
        // SurfaceHolder callback, whose ordering relative to Activity teardown
        // is not guaranteed.
        NativeEngineBridge.detachSurface()
        NativeEngineBridge.unregisterTextRasterizer()

        // release() is terminal and synchronized with bridge calls/watchdog.
        engine?.release()
        engine = null

        if (this::webView.isInitialized) {
            webView.destroy()
        }
        sessionCoordinator = null
        super.onDestroy()
    }

    companion object {
        const val EXTRA_ENABLE_NATIVE_NON_EDITOR_UI =
            "com.nairoclip.app.extra.ENABLE_NATIVE_NON_EDITOR_UI"
    }
}
