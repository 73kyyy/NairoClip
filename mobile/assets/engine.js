/* NairoClip Mobile · 引擎数据层
   ---------------------------------------------------------------------------
   依据 docs/UI_INTEGRATION.md §7「平台层对接（不要用 HTTP）」：

     Android  Kotlin + JNI 直调 nc_*      →  window.NCEngine（@JavascriptInterface）
     iOS      Swift + C interop           →  window.NCEngine（WKScriptMessageHandler）
     桌面 Qt  C++ 直调                     →  window.NCEngine
     Web/WASM 当前不支持                   →  这里如实报「无引擎」

   前端只认平台注入的 NCEngine；代码里不出现任何 URL、端口或 HTTP 请求。
   桥是同步的：NCEngine.call / state / frameDataUrl 都直接返回结果，
   因此不会再有「端点打到静态服务器、收到 HTML 再喂给 JSON.parse」这类故障。

   没有引擎时明确告知，不用假数据填充。
   ------------------------------------------------------------------------- */
'use strict';

/* 平台桥检测。同步、无网络。 */
function engineBridge() {
  const b = window.NCEngine;
  if (!b) return null;
  // 必须有 call 与 state，否则视为不完整实现
  if (typeof b.call !== 'function' || typeof b.state !== 'function') return null;
  return b;
}

/* 安全解析桥返回的 JSON。桥约定返回字符串；某些平台会直接返回对象。 */
function parseBridge(v) {
  if (v === null || v === undefined) return null;
  if (typeof v === 'object') return v;
  const text = String(v);
  if (!text.trim()) return null;
  try {
    return JSON.parse(text);
  } catch (err) {
    // 桥返回了非 JSON（例如异常堆栈），转换成人能看懂的信息
    throw new Error(`引擎返回内容无法解析：${text.slice(0, 80)}`);
  }
}

const Engine = {
  base: 'native',          // 不再是 URL；只为兼容旧的 apiBase() 调用
  apiBase() { return this.base; },
  state: null,
  online: false,
  lastError: '',
  bridge: null,

  /* 同步探测：平台是否注入了引擎桥 */
  boot() {
    const b = engineBridge();
    if (!b) {
      this.online = false;
      this.state = null;
      this.bridge = null;
      this.lastError = /Android/i.test(navigator.userAgent)
        ? '原生桥未注入：请在 WebView 中 addJavascriptInterface(new NativeEngineBridge(), "NCEngine")'
        : '当前环境没有 NairoClip 引擎桥（Web/WASM 版不支持 C ABI，见 docs/UI_INTEGRATION.md §7）';
      return false;
    }
    try {
      const s = parseBridge(b.state());
      if (!s || !s.project) throw new Error('桥返回的工程状态不完整');
      this.bridge = b;
      this.state = s;
      this.online = true;
      this.lastError = '';
      return true;
    } catch (err) {
      this.online = false;
      this.state = null;
      this.bridge = b;
      this.lastError = `读取工程状态失败：${err.message}`;
      return false;
    }
  },

  refresh() {
    if (!this.bridge) return this.state;
    try {
      const s = parseBridge(this.bridge.state());
      if (s && s.project) { this.state = s; this.online = true; }
      return this.state;
    } catch (err) {
      this.lastError = err.message;
      return this.state;
    }
  },

  /* 编辑：直接调桥，同步拿到结果 */
  edit(payload) {
    if (!this.bridge) throw new Error('引擎未连接');
    const op = payload && payload.op;
    const args = Object.assign({}, payload);
    delete args.op;
    const r = parseBridge(this.bridge.call(op, JSON.stringify(args)));
    if (!r || !r.ok) {
      throw new Error((r && r.message) || `操作失败（${(r && r.code) ?? '未知'}）`);
    }
    this.refresh();
    return r;
  },

  /* ---- SurfaceView 零拷贝（P6）----
     ----------------------------------------------------------------
     为什么要有两条路径：
       · 有 Surface 时 → blitFrame 直接写显存，传输段 <2ms；
       · 没有（Web 预览 / 老设备）→ 退回 frameUrl 的 data:URL 路径。

     surfaceRect(left, top, w, h)：把预览区在页面中的位置告诉原生层。
     SurfaceView 是独立窗口，位置必须由 JS 上报 —— 它自己不知道
     WebView 里预览区在哪。折叠屏/键盘弹出/旋转后要重新上报。 */

  /** 原生层是否支持 Surface 直写。 */
  hasSurface() {
    return typeof window.NCPreview !== 'undefined' &&
           typeof window.NCPreview.setPreviewRect === 'function';
  },

  /** 上报预览区矩形（CSS 像素）。 */
  surfaceRect(left, top, width, height) {
    if (!this.hasSurface()) return false;
    try {
      window.NCPreview.setPreviewRect(
        Math.round(left), Math.round(top),
        Math.round(width), Math.round(height));
      return true;
    } catch (err) {
      return false;
    }
  },

  /** 请求把某时刻的帧直接写进 Surface。返回是否成功。 */
  blitFrame(timeUs) {
    if (!this.online || typeof window.NCEngine.blitFrame !== 'function') return false;
    try {
      return window.NCEngine.blitFrame(Math.max(0, Math.round(timeUs))) === true;
    } catch (err) {
      return false;
    }
  },

  /** 预览帧：桥直接给 data:URL，<img> 无需任何网络请求 */
  frameUrl(timeUs, width = 282) {
    if (!this.bridge || typeof this.bridge.frameDataUrl !== 'function') return '';
    try {
      const u = this.bridge.frameDataUrl(Math.max(0, Math.round(timeUs)), width);
      return (typeof u === 'string' && u.slice(0, 5) === 'data:') ? u : '';
    } catch (err) {
      return '';
    }
  },

  thumbUrl(assetId, index = 0, width = 120) {
    if (!this.bridge || typeof this.bridge.thumbDataUrl !== 'function') return '';
    try {
      const u = this.bridge.thumbDataUrl(assetId, index, width);
      return (typeof u === 'string' && u.slice(0, 5) === 'data:') ? u : '';
    } catch (err) {
      return '';
    }
  },

  /**
   * 契约层统一命令入口（P1/P2）。
   * 传入 CommandRequest 的 JSON 字符串，返回 CommandResult 的 JSON 对象。
   * 平台未提供 applyCommand 时返回 null（调用方应回退或明确报错，
   * 不要假装成功）。
   */
  applyCommand(request) {
    const b = this.bridge;
    if (!b || typeof b.applyCommand !== 'function') return null;
    try {
      return parseBridge(b.applyCommand(JSON.stringify(request)));
    } catch (err) {
      return {
        status: 'rejected',
        error: { code: 'NC-SERVICE-REMOTE_FAILURE', message: String(err && err.message || err) }
      };
    }
  },

  /* ---- 通用任务契约（T2.2）----
     平台不支持时一律返回 null，调用方必须显式处理，不能假装成功。 */
  taskBegin(type, targetId = 0, heartbeatTimeoutMs = 60000, totalTimeoutMs = 0) {
    const b = this.bridge;
    if (!b || typeof b.taskBegin !== 'function') return null;
    try { return parseBridge(b.taskBegin(type, targetId, heartbeatTimeoutMs, totalTimeoutMs)); }
    catch (e) { return { ok: false, message: String((e && e.message) || e) }; }
  },

  /** 真实进度上报（禁止定时器伪造）。 */
  taskHeartbeat(taskId, progress, stageNote = '') {
    const b = this.bridge;
    if (!b || typeof b.taskHeartbeat !== 'function') return -1;
    try { return b.taskHeartbeat(taskId, progress, stageNote); } catch (e) { return -1; }
  },

  taskComplete(taskId, resultType, resultJson) {
    const b = this.bridge;
    if (!b || typeof b.taskComplete !== 'function') return -1;
    try { return b.taskComplete(taskId, resultType, resultJson); } catch (e) { return -1; }
  },

  taskFail(taskId, error, retryable = true) {
    const b = this.bridge;
    if (!b || typeof b.taskFail !== 'function') return -1;
    try { return b.taskFail(taskId, error, retryable); } catch (e) { return -1; }
  },

  taskCancel(taskId) {
    const b = this.bridge;
    if (!b || typeof b.taskCancel !== 'function') return -1;
    try { return b.taskCancel(taskId); } catch (e) { return -1; }
  },

  /** 执行器确认已停止（配合 taskCancel）。 */
  taskCancelAck(taskId) {
    const b = this.bridge;
    if (!b || typeof b.taskCancelAck !== 'function') return -1;
    try { return b.taskCancelAck(taskId); } catch (e) { return -1; }
  },

  /** 释放结果载荷（保留任务记录）。 */
  taskClearResult(taskId) {
    const b = this.bridge;
    if (!b || typeof b.taskClearResult !== 'function') return -1;
    try { return b.taskClearResult(taskId); } catch (e) { return -1; }
  },

  taskQuery(taskId) {
    const b = this.bridge;
    if (!b || typeof b.taskQuery !== 'function') return null;
    try { return parseBridge(b.taskQuery(taskId)); } catch (e) { return null; }
  },

  taskTick() {
    const b = this.bridge;
    if (!b || typeof b.taskTick !== 'function') return 0;
    try { return b.taskTick(); } catch (e) { return 0; }
  },

  /* ---- AI 模型管理契约（Native UI / WebView 共用同一 C ABI）----
     下载传输仍由平台层执行；这些方法只驱动 core 状态机，不伪造网络下载。 */
  modelDirectory() {
    const b = this.bridge;
    if (!b || typeof b.modelsDir !== 'function') return '';
    try { return String(b.modelsDir() || ''); } catch (_) { return ''; }
  },

  modelCatalog() {
    const b = this.bridge;
    if (!b || typeof b.models !== 'function') return null;
    try { return parseBridge(b.models()); }
    catch (e) { this.lastError = String((e && e.message) || e); return null; }
  },

  modelAction(op, args = {}) {
    const b = this.bridge;
    if (!b || typeof b.call !== 'function') {
      return { ok: false, message: '模型管理桥未连接' };
    }
    try {
      const result = parseBridge(b.call(op, JSON.stringify(args)));
      if (!result || result.ok !== true) {
        return { ok: false, message: (result && result.message) || '模型操作失败' };
      }
      return result;
    } catch (e) {
      return { ok: false, message: String((e && e.message) || e) };
    }
  },

  modelDownloadBegin(modelId, totalBytes, nowUnix) {
    return this.modelAction('nc_model_download_begin',
      { model_id: modelId, total_bytes: totalBytes, now_unix: nowUnix });
  },
  modelDownloadProgress(modelId, downloadedBytes, nowUnix) {
    return this.modelAction('nc_model_download_progress',
      { model_id: modelId, downloaded_bytes: downloadedBytes, now_unix: nowUnix });
  },
  modelDownloadPause(modelId, nowUnix) {
    return this.modelAction('nc_model_download_pause', { model_id: modelId, now_unix: nowUnix });
  },
  modelDownloadResume(modelId, nowUnix) {
    return this.modelAction('nc_model_download_resume', { model_id: modelId, now_unix: nowUnix });
  },
  modelDownloadCancel(modelId, nowUnix) {
    return this.modelAction('nc_model_download_cancel', { model_id: modelId, now_unix: nowUnix });
  },
  modelDownloadFinish(modelId, nowUnix) {
    return this.modelAction('nc_model_download_finish', { model_id: modelId, now_unix: nowUnix });
  },
  modelDownloadFail(modelId, reason, nowUnix) {
    return this.modelAction('nc_model_download_fail',
      { model_id: modelId, reason: reason, now_unix: nowUnix });
  },
  modelDownloadState(modelId) {
    return this.modelAction('nc_model_download_state', { model_id: modelId });
  },
  modelResumePlan(modelId, downloadedBytes) {
    return this.modelAction('nc_model_resume_plan',
      { model_id: modelId, downloaded_bytes: downloadedBytes });
  },
  modelStorageStats(deviceTotalBytes, deviceFreeBytes) {
    return this.modelAction('nc_model_storage_stats',
      { device_total_bytes: deviceTotalBytes, device_free_bytes: deviceFreeBytes });
  },
  modelRemove(modelId) {
    const b = this.bridge;
    if (!b || typeof b.removeModel !== 'function') {
      return { ok: false, message: '平台未提供安全模型文件清理入口' };
    }
    try { return parseBridge(b.removeModel(modelId)); }
    catch (e) { return { ok: false, message: String((e && e.message) || e) }; }
  },

  /* AI 工具统一任务状态：所有模型功能共用 Core 的单活动任务状态机。 */
  aiTaskAction(op, args = {}) {
    return this.modelAction(op, args);
  },
  aiTaskBegin(feature, targetId = 0) {
    return this.aiTaskAction('nc_ai_task_begin', { feature, target_id: targetId });
  },
  aiTaskProgress(progress, stageNote = '') {
    return this.aiTaskAction('nc_ai_task_progress',
      { progress: Math.max(0, Math.min(1, Number(progress) || 0)), stage_note: stageNote });
  },
  aiTaskSucceed(resultPayload = '') {
    return this.aiTaskAction('nc_ai_task_succeed', { result_payload: resultPayload });
  },
  aiTaskFail(reason, retryable = false) {
    return this.aiTaskAction('nc_ai_task_fail',
      { reason: reason || '平台层未提供原因', retryable: retryable ? 1 : 0 });
  },
  aiTaskCancel() {
    return this.aiTaskAction('nc_ai_task_cancel');
  },
  aiTaskReset() {
    return this.aiTaskAction('nc_ai_task_reset');
  },
  aiTaskStatus() {
    return this.aiTaskAction('nc_ai_task_status');
  },
  modelInstall(modelId, filePath) {
    const b = this.bridge;
    if (!b || typeof b.installModel !== 'function') {
      return { ok: false, message: '平台未提供模型安装入口' };
    }
    try {
      // Android and iOS bridges own file reading + SHA-256; desktop will
      // implement this same semantic contract in its native facade.
      return parseBridge(b.installModel(modelId, filePath));
    } catch (e) {
      return { ok: false, message: String((e && e.message) || e) };
    }
  },

  waveform(assetId) {
    if (!this.bridge || typeof this.bridge.waveform !== 'function') {
      return { buckets: [] };
    }
    try {
      const r = parseBridge(this.bridge.waveform(assetId));
      return (r && Array.isArray(r.buckets)) ? r : { buckets: [] };
    } catch (err) {
      return { buckets: [] };
    }
  }
};

window.Engine = Engine;
