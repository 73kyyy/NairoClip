package com.nairoclip.app

import android.graphics.Bitmap
import android.util.Base64
import android.webkit.JavascriptInterface
import org.json.JSONObject

/**
 * NairoClip · 引擎桥（JNI 直调 C ABI，不走 HTTP）
 * ---------------------------------------------------------------------------
 * 依据 docs/UI_INTEGRATION.md §7「平台层对接（不要用 HTTP）」：
 *   · Android = Kotlin + JNI 直调 nc_*
 *   · 单个 NcEditor* 不支持多线程并发 → 本类用 @Synchronized 串行化
 *   · char 指针用 nc_free_string 释放；字节/浮点数组用 nc_free_buffer 释放
 *
 * 注入：
 *   NativeEngineBridge.loadLibrary()
 *   webView.addJavascriptInterface(NativeEngineBridge(), "NCEngine")
 *
 * 前端只认 window.NCEngine，看不到任何 URL 或端口：
 *   NCEngine.call(fn, argsJson)          -> JSON 字符串 {ok,code,message,result}
 *   NCEngine.state()                     -> 工程快照 JSON
 *   NCEngine.frameDataUrl(timeUs, w)     -> "data:image/png;base64,..."
 *   NCEngine.thumbDataUrl(assetId, i, w) -> 同上
 *   NCEngine.waveform(assetId)           -> {"buckets":[...]}
 *
 * JavascriptInterface 方法跑在 WebView 的 JavaBridge 线程，所有 nc_* 调用
 * 都在该线程串行执行，符合「平台层串行化」契约。
 */
class NativeEngineBridge(
    private val appContext: android.content.Context? = null,
    /**
     * 面板层级回调。JS 侧 push 当前层级，原生据此决定返回键是否消费。
     * 用函数而不是持有 Activity：桥是长期对象，直接持有会泄漏 Activity。
     */
    private val onPanelDepth: ((Int) -> Unit)? = null
) {

    /** C ABI 句柄。0 表示尚未创建。 */
    private var editor: Long = 0L

    /** Terminal lifecycle flag: a released bridge must never silently recreate an engine. */
    @Volatile
    private var released: Boolean = false

    /**
     * 面板层级。0 = 无面板；>0 = 面板开着。
     * 由 JS 主动推送：evaluateJavascript 是异步的，
     * 返回键处理里等不到 JS 的返回值，所以必须提前告知。
     */
    @JavascriptInterface
    fun setPanelDepth(depth: Int) {
        onPanelDepth?.invoke(depth)
    }

    /**
     * 任务看门狗（T2.2 验收补充）。
     *
     * 为什么必须独立：原实现只在 `state()`（UI 刷新）里推进 tick，
     * 一旦界面不刷新（应用进后台、页面暂停、主线程被长任务阻塞），
     * 超时检测就停了 —— 卡死的任务永远不会被判失败。
     *
     * 用单线程调度器按固定节拍推进；与引擎调用共用同一把对象锁，
     * 因为 NcEditor 明确不是线程安全的（见 editor.h 头注释）。
     * 剩余风险：UI 线程若长时间持有该锁，tick 会被延后，
     * 延后量 = 那次引擎调用耗时，不会丢事件。
     */
    private val taskWatchdog: java.util.concurrent.ScheduledExecutorService =
        java.util.concurrent.Executors.newSingleThreadScheduledExecutor { r ->
            Thread(r, "nc-task-watchdog").apply { isDaemon = true }
        }

    init {
        // JNI keeps one process-wide current editor for memory/preview forwarding.
        // Refuse a second bridge instead of silently redirecting those callbacks.
        if (!claimExclusiveInstance(this)) {
            taskWatchdog.shutdownNow()
            throw IllegalStateException("NativeEngineBridge 已有活动实例，禁止并行创建第二个引擎桥")
        }
        try {
            editor = nativeCreate()
            check(editor != 0L) { "NativeEngineBridge 无法创建有效的原生引擎句柄" }
            taskWatchdog.scheduleWithFixedDelay({
                try {
                    synchronized(this) {
                        if (!released && editor != 0L) {
                            nativeTaskTick(editor, System.currentTimeMillis())
                        }
                    }
                } catch (_: Throwable) {
                    // 看门狗自身不能把进程带崩，也不能吞掉引擎状态。
                }
            }, 1000L, 1000L, java.util.concurrent.TimeUnit.MILLISECONDS)
        } catch (error: Throwable) {
            releaseExclusiveInstance(this)
            taskWatchdog.shutdownNow()
            throw error
        }
    }

    /** 由 Activity.onDestroy 调用。 */
    @Synchronized
    fun release() {
        if (released) return
        released = true
        taskWatchdog.shutdownNow()
        if (editor != 0L) {
            nativeDestroy(editor)
            editor = 0L
        }
        // Do not leave companion forwarding methods pointing at a dead bridge.
        unbindInstance(this)
        releaseExclusiveInstance(this)
    }

    @Synchronized
    private fun ensure(): Long {
        if (released) return 0L
        if (editor == 0L) editor = nativeCreate()
        return editor
    }

    /**
     * 调用已开放的 C ABI/兼容操作。argsJson 为参数对象；非 nc_ 操作仅允许显式白名单。
     * 失败也返回结构化 JSON，绝不把异常抛给 JS。
     */
    @JavascriptInterface
    @Synchronized
    fun call(fn: String, argsJson: String): String {
        // Most operations use their exported nc_* C ABI names. A small,
        // explicit compatibility allowlist covers legacy DispatchEdit names
        // that have no nc_* spelling but are required by native project setup.
        if (fn.isEmpty() || (!fn.startsWith("nc_") && fn !in LEGACY_PROJECT_OPERATIONS)) {
            return err("不允许的引擎操作")
        }
        return try {
            nativeCall(ensure(), fn, argsJson.ifBlank { "{}" })
        } catch (e: Throwable) {
            err("引擎调用失败：${e.message}")
        }
    }

    /**
     * 契约层统一命令入口（P1/P2）。
     * 入参是 CommandRequest 的 JSON（schemaVersion/commandId/projectId/
     * expectedRevision/commandType/payload/origin/transactionId），
     * 返回 CommandResult 的 JSON。
     *
     * 与 call() 的区别：这里**不按函数名分发**，走结构化信封 +
     * 引擎侧校验 + revision 并发控制 + 事件发布。
     * 新增功能一律走这里；call() 只保留给尚未迁移的老路径（P2 逐步清空）。
     */
    @JavascriptInterface
    @Synchronized
    fun applyCommand(requestJson: String): String = try {
        nativeApplyCommand(ensure(), requestJson.ifBlank { "{}" })
            ?: err("引擎返回空结果")
    } catch (e: Throwable) {
        err("命令执行失败：${e.message}")
    }

    /**
     * Replace this bridge's editor with a fresh blank-project handle.
     * Only call when this bridge is exclusively owned by the native editor session;
     * never call on the live WebView fallback bridge.
     */
    @Synchronized
    fun startNewProjectSession(): Boolean {
        if (released) return false
        return try {
            val fresh = nativeCreate()
            if (fresh == 0L) {
                false
            } else {
                val previous = editor
                editor = fresh
                if (previous != 0L) nativeDestroy(previous)
                true
            }
        } catch (_: Throwable) {
            false
        }
    }

    /** Serialize the currently owned editor handle to the canonical .nclip text. */
    @Synchronized
    fun saveProjectText(): String? = try {
        nativeProjectSave(ensure())
    } catch (_: Throwable) {
        null
    }

    /** Load a previously validated .nclip document into this bridge's editor handle. */
    @Synchronized
    fun loadProjectText(projectText: String): String = try {
        nativeProjectLoad(ensure(), projectText.ifBlank { "" })
            ?: err("工程载入返回空结果")
    } catch (e: Throwable) {
        err("工程载入失败：${e.message}")
    }

    /**
     * 通用任务契约（T2.2）。
     *
     * 时间基准由平台层提供（System.currentTimeMillis），核心层不读系统时钟，
     * 也不起后台线程 —— 超时由 [taskTick] 驱动看门狗判定。
     *
     * 与 applyCommand 一样，这是 typed 入口，不走 call() 的函数名分发。
     */
    @JavascriptInterface
    @Synchronized
    fun taskBegin(
        type: String,
        targetId: Long,
        heartbeatTimeoutMs: Int,
        totalTimeoutMs: Long
    ): String = try {
        nativeTaskBegin(
            ensure(), type, targetId, heartbeatTimeoutMs, totalTimeoutMs,
            System.currentTimeMillis()
        )
    } catch (e: Throwable) {
        err("任务创建失败：${e.message}")
    }

    @JavascriptInterface
    @Synchronized
    fun taskHeartbeat(taskId: String, progress: Double, stageNote: String): Int = try {
        nativeTaskHeartbeat(
            ensure(), taskId, progress, stageNote, System.currentTimeMillis()
        )
    } catch (e: Throwable) {
        -1
    }

    @JavascriptInterface
    @Synchronized
    fun taskComplete(taskId: String, resultType: String, resultJson: String): Int = try {
        nativeTaskComplete(
            ensure(), taskId, resultType, resultJson, System.currentTimeMillis()
        )
    } catch (e: Throwable) {
        -1
    }

    @JavascriptInterface
    @Synchronized
    fun taskFail(taskId: String, error: String, retryable: Boolean): Int = try {
        nativeTaskFail(ensure(), taskId, error, if (retryable) 1 else 0)
    } catch (e: Throwable) {
        -1
    }

    @JavascriptInterface
    @Synchronized
    fun taskCancel(taskId: String): Int = try {
        nativeTaskCancel(ensure(), taskId)
    } catch (e: Throwable) {
        -1
    }

    /** 执行器确认已停止（配合 taskCancel），状态才进入 cancelled。 */
    @JavascriptInterface
    @Synchronized
    fun taskCancelAck(taskId: String): Int = try {
        nativeTaskCancelAck(ensure(), taskId)
    } catch (e: Throwable) {
        -1
    }

    /** 释放结果载荷（保留任务记录）。 */
    @JavascriptInterface
    @Synchronized
    fun taskClearResult(taskId: String): Int = try {
        nativeTaskClearResult(ensure(), taskId)
    } catch (e: Throwable) {
        -1
    }

    @JavascriptInterface
    @Synchronized
    fun taskQuery(taskId: String): String = try {
        nativeTaskQuery(ensure(), taskId)
    } catch (e: Throwable) {
        """{"ok":false,"message":"查询失败"}"""
    }

    /** 推进看门狗时钟；返回本次被判超时的任务数。 */
    @JavascriptInterface
    @Synchronized
    fun taskTick(): Int = try {
        nativeTaskTick(ensure(), System.currentTimeMillis())
    } catch (e: Throwable) {
        0
    }

    /**
     * 一次性取出时间轴快照（工程/轨道/片段/素材/字幕/标记），
     * 由 native 侧直接调 nc_project_*、nc_track_*、nc_clip_info、nc_asset_*
     * 组装，避免 JS 侧发几十次调用。
     */
    @JavascriptInterface
    @Synchronized
    fun state(): String = try {
        // 顺带推进任务看门狗：UI 每次刷新都是一次时钟推进，
        // 卡死的任务（长时间无真实进度）会在这里被判超时，
        // 避免用户看到永远 0% 的进度条。
        nativeTaskTick(ensure(), System.currentTimeMillis())
        nativeState(ensure())
    } catch (e: Throwable) {
        err("读取工程状态失败：${e.message}")
    }

    /** 预览帧。返回 data:URL，前端直接挂 <img>。失败返回空串。 */
    @JavascriptInterface
    @Synchronized
    fun frameDataUrl(timeUs: Long, width: Int): String =
        renderDataUrl(timeUs, width, isThumb = false, thumbIndex = 0)

    /** 素材缩略图。 */
    @JavascriptInterface
    @Synchronized
    fun thumbDataUrl(assetId: Long, index: Int, width: Int): String =
        renderDataUrl(assetId, width, isThumb = true, thumbIndex = index)

    /** 音频波形。 */
    @JavascriptInterface
    @Synchronized
    fun waveform(assetId: Long): String = try {
        nativeWaveform(ensure(), assetId)
    } catch (e: Throwable) {
        """{"buckets":[]}"""
    }

    /**
     * 预设缩略帧（滤镜/特效/蒙版宫格用）。桥内临时套预设渲染后立即还原，
     * 不改变工程状态。返回 data:URL；失败返回空串。
     */
    @JavascriptInterface
    @Synchronized
    fun presetFrame(kind: String, style: Int, timeUs: Long, width: Int): String {
        val raw: ByteArray = try {
            nativePresetFrame(ensure(), kind, style, timeUs, width.coerceIn(16, 1024))
        } catch (e: Throwable) {
            ByteArray(0)
        }
        return rgbaToDataUrl(raw)
    }

    /**
     * 草稿列表。C ABI 没有工程目录接口，草稿扫描是平台层职责：
     * 扫描应用私有目录下的 .nclip，返回 {"projects":[...]}。
     */
    @JavascriptInterface
    fun listProjects(): String {
        val out = org.json.JSONArray()
        try {
            val dir = appContext?.filesDir ?: return """{"projects":[]}"""
            dir.listFiles()?.forEach { f ->
                if (!f.isFile || !f.name.endsWith(".nclip")) return@forEach
                out.put(JSONObject().apply {
                    put("name", f.name.removeSuffix(".nclip"))
                    put("file", f.name)
                    put("bytes", f.length())
                })
            }
        } catch (e: Throwable) {
            return """{"projects":[]}"""
        }
        return JSONObject().put("projects", out).toString()
    }

    /**
     * 安装模型：读入文件字节 → 算 SHA-256 → 交给 core 校验并记录。
     * core 不碰文件系统，读写都由平台层完成。
     * 返回 {"installed":1|0,"message":"…"}。
     */
    @JavascriptInterface
    @Synchronized
    fun installModel(modelId: String, filePath: String): String {
        val f = java.io.File(filePath)
        if (!f.isFile) return err("文件不存在：$filePath")

        val bytes: ByteArray = try {
            f.readBytes()
        } catch (e: Throwable) {
            return err("读取失败：${e.message}")
        }
        if (bytes.isEmpty()) return err("文件为空")

        val sha = try {
            val md = java.security.MessageDigest.getInstance("SHA-256")
            md.digest(bytes).joinToString("") { "%02x".format(it) }
        } catch (e: Throwable) {
            return err("计算 SHA-256 失败：${e.message}")
        }

        return try {
            nativeInstallModel(ensure(), modelId, bytes, f.absolutePath, sha,
                               System.currentTimeMillis() / 1000)
        } catch (e: Throwable) {
            err("安装调用失败：${e.message}")
        }
    }

    /** 模型文件应放的目录（应用私有）。 */
    @JavascriptInterface
    fun modelsDir(): String = modelRoot()?.absolutePath ?: ""

    private fun modelRoot(): java.io.File? {
        val base = appContext?.filesDir ?: return null
        return java.io.File(base, "models").also { it.mkdirs() }
    }

    /** AI 模型目录与状态（nc_model_catalog / nc_model_info / nc_model_status）。 */
    @JavascriptInterface
    @Synchronized
    fun models(): String = try {
        nativeModels(ensure())
    } catch (e: Throwable) {
        """{"models":[]}"""
    }

    private fun renderDataUrl(
        a: Long, width: Int, isThumb: Boolean, thumbIndex: Int
    ): String {
        val raw: ByteArray = try {
            if (isThumb) nativeThumb(ensure(), a, thumbIndex, width.coerceIn(16, 1024))
            else nativeFrame(ensure(), a, width.coerceIn(16, 2048))
        } catch (e: Throwable) {
            ByteArray(0)
        }
        return rgbaToDataUrl(raw)
    }

    /**
     * native 侧返回「宽:int32 高:int32 RGBA8...」原始像素——C ABI 的
     * nc_preview_render / nc_thumbnail_generate 输出的是像素而不是 PNG，
     * 这里用 Bitmap 编码成 PNG 再转 data:URL 交给 image 标签。
     */
    private fun rgbaToDataUrl(raw: ByteArray): String {
        if (raw.size < 12) return ""
        val w = readIntLE(raw, 0)
        val h = readIntLE(raw, 4)
        if (w <= 0 || h <= 0) return ""
        if (raw.size.toLong() - 8L != w.toLong() * h.toLong() * 4L) return ""

        /* 快速路径：整块拷贝，替代原本的逐像素 Kotlin 循环。
           -----------------------------------------------------------------
           **字节序必须搞对**，这里踩过一次坑：
             · core 输出 RGBA8：偏移 0=R 1=G 2=B 3=A
             · Bitmap.Config.ARGB_8888 的 int 值是 0xAARRGGBB，
               在小端 ARM 上内存字节序是 **B,G,R,A**（低字节在前）
           ⇒ 直接把 RGBA 整块拷进去会 **R/B 互换（红蓝颠倒）**。

           正确做法二选一：
             (a) Kotlin 侧逐像素换序（原实现，200 万次操作，慢）
             (b) **C++ 侧直接输出 BGRA**，Kotlin 整块拷（本方案）

           这里用 (b)：nativeFrame 的 JNI 侧已经把 RGBA 换成 BGRA
           （见 nc_jni.cpp 的 nativeFrame，用 rgbaToBgraInPlace）。
           换序在 C++ 侧做，NEON 一次处理 16 像素，比 Kotlin 的
           boxed Int 循环快一个量级。

           兜底：若字节数不符（异常尺寸），回退到空的 ByteArray，
           下方 png.isEmpty() 会让调用方拿到空串而不是错色画面。 */
        val png = try {
            val bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
            val direct = java.nio.ByteBuffer.wrap(raw, 8, w * h * 4)
            bmp.copyPixelsFromBuffer(direct)
            val out = java.io.ByteArrayOutputStream()
            bmp.compress(Bitmap.CompressFormat.PNG, 100, out)
            bmp.recycle()
            out.toByteArray()
        } catch (e: Throwable) {
            ByteArray(0)
        }
        if (png.isEmpty()) return ""
        return "data:image/png;base64," + Base64.encodeToString(png, Base64.NO_WRAP)
    }

    /** 小端读 int32（JNI 侧直接写的是本机字节序）。 */
    private fun readIntLE(b: ByteArray, off: Int): Int =
        (b[off].toInt() and 0xFF) or
        ((b[off + 1].toInt() and 0xFF) shl 8) or
        ((b[off + 2].toInt() and 0xFF) shl 16) or
        ((b[off + 3].toInt() and 0xFF) shl 24)

    private fun err(msg: String): String =
        JSONObject().apply {
            put("ok", false); put("code", -1); put("message", msg)
            put("result", JSONObject())
        }.toString()

    private external fun nativeCreate(): Long
    private external fun nativeDestroy(handle: Long)
    private external fun nativeCall(handle: Long, fn: String, argsJson: String): String
    private external fun nativeApplyCommand(handle: Long, requestJson: String): String?
    private external fun nativeProjectSave(handle: Long): String?
    private external fun nativeProjectLoad(handle: Long, projectText: String): String?
    private external fun nativeTaskBegin(handle: Long, type: String, targetId: Long, heartbeatTimeoutMs: Int, totalTimeoutMs: Long, nowMs: Long): String
    private external fun nativeTaskHeartbeat(handle: Long, taskId: String, progress: Double, stageNote: String, nowMs: Long): Int
    private external fun nativeTaskComplete(handle: Long, taskId: String, resultType: String, resultJson: String, nowMs: Long): Int
    private external fun nativeTaskFail(handle: Long, taskId: String, error: String, retryable: Int): Int
    private external fun nativeTaskCancel(handle: Long, taskId: String): Int
    private external fun nativeTaskCancelAck(handle: Long, taskId: String): Int
    private external fun nativeTaskClearResult(handle: Long, taskId: String): Int
    private external fun nativeTaskQuery(handle: Long, taskId: String): String
    private external fun nativeTaskTick(handle: Long, nowMs: Long): Int
    private external fun nativeState(handle: Long): String
    private external fun nativeFrame(handle: Long, timeUs: Long, width: Int): ByteArray
    private external fun nativeThumb(handle: Long, assetId: Long, index: Int, width: Int): ByteArray
    private external fun nativeWaveform(handle: Long, assetId: Long): String
    private external fun nativeModels(handle: Long): String
    /** 注册/注销文本栅格化器（§4.6）。传 null 注销。 */
    private external fun nativeRegisterTextRasterizer(rasterizer: Any?)

    /* ---- SurfaceView 零拷贝（P6）---- */
    /** 附加显示 Surface。返回是否成功。 */
    private external fun nativeAttachSurface(surface: android.view.Surface?, width: Int, height: Int): Boolean
    /** 分离显示 Surface。 */
    private external fun nativeDetachSurface()
    /** 把 timeUs 时刻的帧直接写进 Surface。返回是否写入。 */
    private external fun nativeBlitFrame(handle: Long, timeUs: Long): Boolean
    /** Surface 是否已就绪。 */
    private external fun nativeSurfaceReady(): Boolean

    /* ---- 崩溃捕获与内存释放（§8.1 / §8.2）---- */
    private external fun nativeInstallCrashHandler(dir: String): Boolean
    private external fun nativeReleaseMemory(level: Int): Long
    /* ---- 帧缓存预算分级（§8.2 第 9 条）---- */
    private external fun nativePreviewSetCacheBudget(bytes: Long): Int
    private external fun nativePreviewGetCacheBudget(): Long
    private external fun nativePreviewSetCacheScale(scale: Double): Int
    private external fun nativeInstallModel(handle: Long, modelId: String, data: ByteArray,
                                            path: String, sha256: String,
                                            nowUnix: Long): String
    private external fun nativePresetFrame(handle: Long, kind: String, style: Int,
                                          timeUs: Long, width: Int): ByteArray

    companion object {
        private val LEGACY_PROJECT_OPERATIONS = setOf("rename_project", "canvas")

        @JvmStatic
        fun loadLibrary() {
            System.loadLibrary("nc_jni")
        }

        /**
         * 注册文本栅格化器（§4.6）。
         *
         * 必须在 loadLibrary() 之后、任何预览渲染之前调用。
         * 不调用也能跑 —— 文本片段不会渲染（显式降级），
         * 其余功能完全正常。这是刻意的：文本不可见比崩溃好。
         *
         * 用 object 实例而不是类引用：JNI 侧要拿它的 jmethodID，
         * object 的方法签名是实例方法 `(…)[B`，与 Kotlin object 的
         * 实际编译结果一致（object 的 @JvmStatic 才是静态方法，
         * 这里刻意不加，避免签名对不上）。
         */
        private val bindingLock = Any()

        @Volatile
        private var instanceForSurface: NativeEngineBridge? = null

        // Mirrors the single process-wide JNI editor owner. This is deliberately
        // separate from instanceForSurface because ownership starts at construction,
        // before MainActivity binds Surface/memory forwarding.
        @Volatile
        private var activeBridge: NativeEngineBridge? = null

        @Synchronized
        private fun claimExclusiveInstance(inst: NativeEngineBridge): Boolean {
            val current = activeBridge
            // Keep the slot occupied until release() has completed nativeDestroy().
            // released=true is set at the start of teardown, not its completion.
            if (current != null && current !== inst) return false
            activeBridge = inst
            return true
        }

        @Synchronized
        private fun releaseExclusiveInstance(inst: NativeEngineBridge) {
            if (activeBridge === inst) activeBridge = null
        }

        /** Engine creation may precede the first bind; retain the rasterizer request. */
        private var pendingRasterizerRegister = false

        /** Current bridge for diagnostics only; callers must not retain it past teardown. */
        val instance: NativeEngineBridge?
            get() = instanceForSurface?.takeUnless { it.released }

        /**
         * Serialize every static forwarder against release() on the bridge monitor.
         * A callback that captured the old instance before unbind will wait for
         * release and then observe released=true instead of calling a dead JNI handle.
         */
        private inline fun <T> withBoundInstance(
            fallback: T,
            action: (NativeEngineBridge) -> T
        ): T {
            val inst = instanceForSurface ?: return fallback
            return synchronized(inst) {
                if (inst.released || activeBridge !== inst) fallback
                else try {
                    action(inst)
                } catch (_: Throwable) {
                    fallback
                }
            }
        }

        fun registerTextRasterizer() {
            val shouldRegister = synchronized(bindingLock) {
                val inst = instanceForSurface
                if (inst == null || inst.released) {
                    pendingRasterizerRegister = true
                    false
                } else {
                    true
                }
            }
            if (shouldRegister) {
                withBoundInstance(Unit) { it.nativeRegisterTextRasterizer(AndroidTextRasterizer) }
            }
        }

        fun unregisterTextRasterizer() {
            synchronized(bindingLock) { pendingRasterizerRegister = false }
            withBoundInstance(Unit) { it.nativeRegisterTextRasterizer(null) }
        }

        /* ---- SurfaceView zero-copy forwarding ---- */

        fun attachSurface(surface: android.view.Surface?, width: Int, height: Int): Boolean =
            withBoundInstance(false) { it.nativeAttachSurface(surface, width, height) }

        fun detachSurface() {
            withBoundInstance(Unit) { it.nativeDetachSurface(); Unit }
        }

        fun blitFrame(handle: Long, timeUs: Long): Boolean =
            withBoundInstance(false) { it.nativeBlitFrame(handle, timeUs) }

        fun installCrashHandler(dir: String): Boolean =
            withBoundInstance(false) { it.nativeInstallCrashHandler(dir) }

        fun setPreviewCacheBudget(bytes: Long): Boolean =
            withBoundInstance(false) { it.nativePreviewSetCacheBudget(bytes) == 0 }

        fun previewCacheBudget(): Long =
            withBoundInstance(-1L) { it.nativePreviewGetCacheBudget() }

        fun releaseMemory(level: Int): Long =
            withBoundInstance(0L) { it.nativeReleaseMemory(level) }

        fun surfaceReady(): Boolean =
            withBoundInstance(false) { it.nativeSurfaceReady() }

        fun unbindInstance(inst: NativeEngineBridge) {
            synchronized(bindingLock) {
                if (instanceForSurface === inst) instanceForSurface = null
            }
        }

        fun bindInstance(inst: NativeEngineBridge, cacheBudgetBytes: Long = 0L) {
            val registerRasterizer = synchronized(bindingLock) {
                if (inst.released || activeBridge !== inst) return
                instanceForSurface = inst
                pendingRasterizerRegister.also { pendingRasterizerRegister = false }
            }

            // Never hold bindingLock while acquiring the bridge monitor. release()
            // takes the bridge monitor first and then unbinds under bindingLock.
            synchronized(inst) {
                if (inst.released || instanceForSurface !== inst) return
                if (registerRasterizer) {
                    try {
                        inst.nativeRegisterTextRasterizer(AndroidTextRasterizer)
                    } catch (_: Throwable) {
                    }
                }
                if (cacheBudgetBytes > 0L) {
                    try {
                        inst.nativePreviewSetCacheBudget(cacheBudgetBytes)
                        inst.nativePreviewSetCacheScale(0.5)
                    } catch (e: Throwable) {
                        android.util.Log.w("NcMemory", "帧缓存策略设置失败（用默认值）", e)
                    }
                }
            }
        }
    }
}
