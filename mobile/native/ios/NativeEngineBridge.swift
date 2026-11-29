import Foundation
import UIKit
import WebKit
import CryptoKit

/// NairoClip · 引擎桥（iOS，C interop 直调 C ABI，不走 HTTP）
/// ---------------------------------------------------------------------------
/// 依据 docs/UI_INTEGRATION.md §7：
///   · iOS = Swift + C interop 直调 nc_*
///   · 单个 NcEditor* 不支持多线程并发 → 本类用 NSLock 串行化
///   · char* 用 nc_free_string 释放；uint8_t* 用 nc_free_buffer 释放
///   · 长任务（导出/AI 推理）必须在工作线程执行
///
/// 注意：WKWebView 的 messageHandlers 是**异步**的，而前端 NCEngine 需要同步
/// 返回（与 Android 的 @JavascriptInterface 保持一致）。因此这里不通过
/// postMessage 来回传，而是在 WKUserScript 里把同步实现注入到页面：
///
///     let bridge = NativeEngineBridge()
///     let config = WKWebViewConfiguration()
///     config.userContentController.addUserScript(
///         WKUserScript(source: bridge.injectedScript(),
///                      injectionTime: .atDocumentStart, forMainFrameOnly: true))
///
/// 注入脚本内部用 `prompt("ncjni:" + payload)` 同步回调到原生
/// （WKUIDelegate.webView(_:runJavaScriptTextInputPanelWithPrompt:)），
/// 这是 WebKit 下唯一可靠的同步 JS→Native 通道。
final class NativeEngineBridge: NSObject {

    private var editor: OpaquePointer?
    private let lock = NSLock()

    /// 注入到 JS 的同步桥：window.NCEngine
    func injectedScript() -> String {
        return """
        (function () {
          if (window.NCEngine) return;

          function ask(payload) {
            // 同步：由 WKUIDelegate 的 prompt 回调立即返回字符串
            var r = window.prompt('ncjni:' + JSON.stringify(payload), '');
            return (r === null || r === undefined) ? '' : String(r);
          }

          window.NCEngine = {
            call: function (fn, argsJson) {
              return ask({ op: 'call', fn: fn, args: argsJson || '{}' });
            },
            state: function () {
              return ask({ op: 'state' });
            },
            frameDataUrl: function (timeUs, width) {
              return ask({ op: 'frame', t: timeUs, w: width });
            },
            thumbDataUrl: function (assetId, index, width) {
              return ask({ op: 'thumb', id: assetId, i: index, w: width });
            },
            presetFrame: function (kind, style, timeUs, width) {
              return ask({ op: 'preset', kind: kind, s: style, t: timeUs, w: width });
            },
            waveform: function (assetId) {
              return ask({ op: 'wave', id: assetId });
            },
            models: function () {
              return ask({ op: 'models' });
            },
            installModel: function (modelId, filePath) {
              return ask({ op: 'installModel', modelId: modelId, path: filePath });
            },
            removeModel: function (modelId) {
              return ask({ op: 'removeModel', modelId: modelId });
            },
            modelsDir: function () {
              return ask({ op: 'modelsDir' });
            },
            listProjects: function () {
              return ask({ op: 'projects' });
            }
          };
        })();
        """
    }

    // MARK: - App-wide online access gate (native-only; never exposed to WebView)

    func setAppNetworkConnected(_ connected: Bool) -> Int32 {
        lock.lock()
        defer { lock.unlock() }
        guard let ed = ensure() else { return NC_ERROR_INVALID_ARGUMENT }
        return nc_app_access_set_network_state(ed, connected ? 1 : 0)
    }

    func appAccessStatus(nowUnix: Int64 = Int64(Date().timeIntervalSince1970),
                         maxHeartbeatAgeSeconds: Int64 = 1800) -> String {
        lock.lock()
        defer { lock.unlock() }
        guard let ed = ensure() else { return errJSON("引擎未初始化") }
        var allowed: Int32 = 0
        var reason: UnsafeMutablePointer<CChar>?
        let rc = nc_app_access_status(ed, nowUnix, maxHeartbeatAgeSeconds, &allowed, &reason)
        defer { if let reason { nc_free_string(reason) } }
        guard rc == NC_OK else { return errJSON("查询应用在线授权状态失败") }
        let message = reason.map { String(cString: $0) } ?? ""
        return okJSON("{\"allowed\":\(allowed == 1 ? "true" : "false"),\"reason\":\"\(esc(message))\"}")
    }

    /// 仅由原生 MembershipVerifier 在验证 HTTPS 响应签名后调用；不可从 WebView 调用。
    func applyVerifiedHeartbeat(serverTimeUnix: Int64, tier: Int32, lifetime: Int32,
                                expiresAtUnix: Int64, activeDevices: Int32, deviceLimit: Int32,
                                signatureValid: Bool, serverLocked: Bool,
                                message: String) -> String {
        lock.lock()
        defer { lock.unlock() }
        guard let ed = ensure() else { return errJSON("引擎未初始化") }
        var verdict: Int32 = -1
        var rawMessage: UnsafeMutablePointer<CChar>?
        let rc = message.withCString { text in
            nc_heartbeat_handle(ed, serverTimeUnix, tier, lifetime, expiresAtUnix,
                                activeDevices, deviceLimit, signatureValid ? 1 : 0,
                                serverLocked ? 1 : 0, text, &verdict, &rawMessage)
        }
        defer { if let rawMessage { nc_free_string(rawMessage) } }
        guard rc == NC_OK else { return errJSON("处理服务端会员校验结果失败") }
        let resultMessage = rawMessage.map { String(cString: $0) } ?? ""
        return okJSON("{\"verdict\":\(verdict),\"message\":\"\(esc(resultMessage))\"}")
    }

    func markHeartbeatNetworkError() -> Int32 {
        lock.lock()
        defer { lock.unlock() }
        guard let ed = ensure() else { return NC_ERROR_INVALID_ARGUMENT }
        return nc_heartbeat_network_error(ed, nil)
    }

    // MARK: - Shared model runtime facade entry points

    func modelCatalogJSON() -> String {
        lock.lock()
        defer { lock.unlock() }
        guard let ed = ensure() else { return "{\"models\":[]}" }
        return modelsJSON(ed)
    }

    func modelActionJSON(_ operation: String, argsJSON: String) -> String {
        lock.lock()
        defer { lock.unlock() }
        guard let ed = ensure() else { return errJSON("引擎未初始化") }
        guard operation.hasPrefix("nc_model_") || operation.hasPrefix("nc_ai_task_") else { return errJSON("非法 AI/模型操作") }
        return dispatchEdit(ed, fn: operation, args: argsJSON)
    }

    func modelInstallJSON(modelId: String, filePath: String) -> String {
        lock.lock()
        defer { lock.unlock() }
        guard let ed = ensure() else { return errJSON("引擎未初始化") }
        return installModelJSON(ed, modelId: modelId, filePath: filePath)
    }

    func modelRemoveJSON(modelId: String) -> String {
        lock.lock()
        defer { lock.unlock() }
        guard let ed = ensure() else { return errJSON("引擎未初始化") }
        return removeModelJSON(ed, modelId: modelId)
    }

    func modelDirectoryPath() -> String {
        lock.lock()
        defer { lock.unlock() }
        return modelRootURL().path
    }

    // MARK: - 生命周期

    override init() {
        super.init()
        editor = nc_editor_create()
    }

    deinit {
        if let e = editor { nc_editor_destroy(e) }
        editor = nil
    }

    private func ensure() -> OpaquePointer? {
        if editor == nil { editor = nc_editor_create() }
        return editor
    }

    // MARK: - prompt 分发
    //
    // 在 WKUIDelegate 里这样接：
    //   func webView(_ webView: WKWebView,
    //                runJavaScriptTextInputPanelWithPrompt prompt: String,
    //                defaultText: String?,
    //                initiatedByFrame frame: WKFrameInfo,
    //                completionHandler: @escaping (String?) -> Void) {
    //       completionHandler(bridge.handle(prompt: prompt))
    //   }

    /// 处理 `ncjni:{...}` 形式的同步请求，返回给 JS 的字符串。
    func handle(prompt: String) -> String {
        let prefix = "ncjni:"
        guard prompt.hasPrefix(prefix) else { return "" }
        let body = String(prompt.dropFirst(prefix.count))
        guard let data = body.data(using: .utf8),
              let obj = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any],
              let op = obj["op"] as? String else {
            return errJSON("请求格式非法")
        }

        lock.lock()
        defer { lock.unlock() }

        guard let ed = ensure() else { return errJSON("引擎未初始化") }
        if let denial = appAccessDenialReason(ed) { return errJSON(denial) }

        switch op {
        case "state":
            return buildState(ed)
        case "call":
            let fn = (obj["fn"] as? String) ?? ""
            let args = (obj["args"] as? String) ?? "{}"
            return dispatchEdit(ed, fn: fn, args: args)
        case "frame":
            let t = (obj["t"] as? NSNumber)?.int64Value ?? 0
            let w = (obj["w"] as? NSNumber)?.int32Value ?? 282
            return frameDataUrl(ed, timeUs: t, width: w)
        case "thumb":
            let id = (obj["id"] as? NSNumber)?.uint64Value ?? 0
            let i = (obj["i"] as? NSNumber)?.int32Value ?? 0
            let w = (obj["w"] as? NSNumber)?.int32Value ?? 120
            return thumbDataUrl(ed, assetId: id, index: i, width: w)
        case "preset":
            let kind = (obj["kind"] as? String) ?? "filter"
            let s = (obj["s"] as? NSNumber)?.int32Value ?? 0
            let t = (obj["t"] as? NSNumber)?.int64Value ?? 1_600_000
            let w = (obj["w"] as? NSNumber)?.int32Value ?? 160
            return presetFrameDataUrl(ed, kind: kind, style: s, timeUs: t, width: w)
        case "wave":
            let id = (obj["id"] as? NSNumber)?.uint64Value ?? 0
            return waveformJSON(ed, assetId: id)
        case "models":
            return modelsJSON(ed)
        case "installModel":
            return installModelJSON(ed, modelId: obj["modelId"] as? String ?? "",
                                    filePath: obj["path"] as? String ?? "")
        case "removeModel":
            return removeModelJSON(ed, modelId: obj["modelId"] as? String ?? "")
        case "modelsDir":
            return modelRootURL().path
        case "projects":
            return projectsJSON()
        default:
            return errJSON("未开放的操作：\(op)")
        }
    }

    // MARK: - 快照

    private func buildState(_ ed: OpaquePointer) -> String {
        var w: Int32 = 0, h: Int32 = 0
        nc_project_canvas(ed, &w, &h)
        // 只取一次：char* 由库分配，读取后立刻释放（避免二次调用漏释放）
        let rawName = nc_project_name(ed)
        let pname = rawName.map { String(cString: $0) } ?? "未命名项目"
        if let p = rawName { nc_free_string(p) }

        var json = "{\"project\":{"
        json += "\"name\":\"\(esc(pname))\","
        json += "\"width\":\(w),\"height\":\(h),"
        json += "\"duration_us\":\(nc_project_duration_us(ed))},"

        json += "\"tracks\":["
        let tn = nc_track_count(ed)
        for ti in 0..<tn {
            if ti > 0 { json += "," }
            var tid: UInt64 = 0
            var tname: UnsafeMutablePointer<CChar>?
            var ttype: Int32 = 0
            var locked: Int32 = 0, muted: Int32 = 0, hidden: Int32 = 0, solo: Int32 = 0
            var gain: Double = 0
            let rc = nc_track_get(ed, ti, &tid, &tname, &ttype,
                                  &locked, &muted, &hidden, &solo, &gain)
            if rc != NC_OK { json += "{}"; continue }
            let name = tname.map { String(cString: $0) } ?? ""
            if let n = tname { nc_free_string(n) }

            json += "{\"id\":\(tid),\"index\":\(ti),\"name\":\"\(esc(name))\","
            json += "\"type\":\(ttype),\"locked\":\(locked),\"muted\":\(muted),"
            json += "\"hidden\":\(hidden),\"solo\":\(solo),\"gain_db\":\(gain),"

            json += "\"clips\":["
            let cn = nc_clip_count(ed, ti)
            for ci in 0..<cn {
                if ci > 0 { json += "," }
                var cid: UInt64 = 0, aid: UInt64 = 0
                var start: Int64 = 0, dur: Int64 = 0
                var sn: Int64 = 1, sd: Int64 = 1
                var en: Int32 = 1
                let crc = nc_clip_info(ed, ti, UInt32(ci), &cid, &start, &dur,
                                       &aid, &sn, &sd, &en)
                if crc != NC_OK { json += "{}"; continue }
                json += "{\"id\":\(cid),\"asset_id\":\(aid),\"start_us\":\(start),"
                json += "\"duration_us\":\(dur),\"speed_num\":\(sn),"
                json += "\"speed_den\":\(sd),\"enabled\":\(en)}"
            }
            json += "]}"
        }
        json += "],\"assets\":["

        let an = nc_asset_count(ed)
        for ai in 0..<an {
            if ai > 0 { json += "," }
            var aid: UInt64 = 0
            var aname: UnsafeMutablePointer<CChar>?
            var apath: UnsafeMutablePointer<CChar>?
            var atype: Int32 = 0
            var adur: Int64 = 0
            if nc_asset_get(ed, ai, &aid, &aname, &apath, &atype, &adur) != NC_OK {
                json += "{}"; continue
            }
            let nm = aname.map { String(cString: $0) } ?? ""
            let pt = apath.map { String(cString: $0) } ?? ""
            if let n = aname { nc_free_string(n) }
            if let p = apath { nc_free_string(p) }
            json += "{\"id\":\(aid),\"name\":\"\(esc(nm))\",\"path\":\"\(esc(pt))\","
            json += "\"type\":\(atype),\"duration_us\":\(adur)}"
        }
        json += "],\"can_undo\":\(nc_can_undo(ed)),\"can_redo\":\(nc_can_redo(ed))}"
        return okJSON(json)
    }

    private func appAccessDenialReason(_ ed: OpaquePointer) -> String? {
        var allowed: Int32 = 0
        var reason: UnsafeMutablePointer<CChar>?
        let rc = nc_app_access_status(ed, Int64(Date().timeIntervalSince1970), 1800,
                                      &allowed, &reason)
        defer { if let reason { nc_free_string(reason) } }
        guard rc == NC_OK else { return "无法读取应用在线授权状态" }
        guard allowed == 1 else {
            return reason.map { String(cString: $0) }.flatMap { $0.isEmpty ? nil : $0 }
                ?? "NairoClip 必须联网并完成账号/会员验证后才能使用"
        }
        return nil
    }

    // MARK: - 写入

    private func dispatchEdit(_ ed: OpaquePointer, fn: String, args: String) -> String {
        if let denial = appAccessDenialReason(ed) { return errJSON(denial) }
        let a = Args(args)
        let ti = Int32(a.int("track", a.int("track_index", 0)))
        let cid = UInt64(a.int("clip_id", a.int("clip", 0)))

        // Unified AI task lifecycle shared with Android JNI.
        switch fn {
        case "nc_ai_task_begin":
            var error: UnsafeMutablePointer<CChar>?
            let rc = nc_ai_task_begin(ed, Int32(a.int("feature", 0)),
                                      UInt64(a.int("target_id", 0)), &error)
            defer { if let error { nc_free_string(error) } }
            return rc == NC_OK ? okJSON("{}") :
                errJSON(error.map { String(cString: $0) } ?? "AI 任务开始失败")
        case "nc_ai_task_progress":
            let rc = nc_ai_task_progress(ed, a.dbl("progress", 0), a.str("stage_note"))
            return rc == NC_OK ? okJSON("{}") : errJSON("AI 任务进度更新失败，错误码 \(rc)")
        case "nc_ai_task_succeed":
            let rc = nc_ai_task_succeed(ed, a.str("result_payload"))
            return rc == NC_OK ? okJSON("{}") : errJSON("AI 任务成功状态写入失败，错误码 \(rc)")
        case "nc_ai_task_fail":
            let reason = a.str("reason").isEmpty ? "平台层未提供原因" : a.str("reason")
            let rc = nc_ai_task_fail(ed, reason, Int32(a.int("retryable", 0)))
            return rc == NC_OK ? okJSON("{}") : errJSON("AI 任务失败状态写入失败，错误码 \(rc)")
        case "nc_ai_task_cancel":
            let rc = nc_ai_task_cancel(ed)
            return rc == NC_OK ? okJSON("{}") : errJSON("AI 任务取消失败，错误码 \(rc)")
        case "nc_ai_task_reset":
            let rc = nc_ai_task_reset(ed)
            return rc == NC_OK ? okJSON("{}") : errJSON("AI 任务复位失败，错误码 \(rc)")
        case "nc_ai_task_status":
            var feature: Int32 = 0
            var state: Int32 = 0
            var progress: Double = 0
            var stage: UnsafeMutablePointer<CChar>?
            var reason: UnsafeMutablePointer<CChar>?
            var retryable: Int32 = 0
            var payload: UnsafeMutablePointer<CChar>?
            let rc = nc_ai_task_status(ed, &feature, &state, &progress, &stage,
                                       &reason, &retryable, &payload)
            defer {
                if let stage { nc_free_string(stage) }
                if let reason { nc_free_string(reason) }
                if let payload { nc_free_string(payload) }
            }
            if rc != NC_OK { return errJSON("AI 任务状态查询失败，错误码 \(rc)") }
            let stageText = stage.map { String(cString: $0) } ?? ""
            let reasonText = reason.map { String(cString: $0) } ?? ""
            let payloadText = payload.map { String(cString: $0) } ?? ""
            return okJSON("{\"feature\":\(feature),\"state\":\(state),\"progress\":\(progress),\"stage_note\":\"\(esc(stageText))\",\"failure_reason\":\"\(esc(reasonText))\",\"retryable\":\(retryable),\"result_payload\":\"\(esc(payloadText))\"}")
        default:
            break
        }

        // Model lifecycle is part of the same Core C ABI contract on Android/iOS.
        let modelId = a.str("model_id")
        let nowUnix = a.int("now_unix", Int64(Date().timeIntervalSince1970))
        switch fn {
        case "nc_model_download_begin":
            let rc = nc_model_download_begin(ed, modelId, a.int("total_bytes", 0), nowUnix)
            return rc == NC_OK ? okJSON("{}") : errJSON("模型下载开始失败，错误码 \(rc)")
        case "nc_model_download_progress":
            let rc = nc_model_download_progress(ed, modelId, a.int("downloaded_bytes", 0), nowUnix)
            return rc == NC_OK ? okJSON("{}") : errJSON("模型下载进度更新失败，错误码 \(rc)")
        case "nc_model_download_pause":
            let rc = nc_model_download_pause(ed, modelId, nowUnix)
            return rc == NC_OK ? okJSON("{}") : errJSON("模型下载暂停失败，错误码 \(rc)")
        case "nc_model_download_resume":
            let rc = nc_model_download_resume(ed, modelId, nowUnix)
            return rc == NC_OK ? okJSON("{}") : errJSON("模型下载恢复失败，错误码 \(rc)")
        case "nc_model_download_cancel":
            let rc = nc_model_download_cancel(ed, modelId, nowUnix)
            return rc == NC_OK ? okJSON("{}") : errJSON("模型下载取消失败，错误码 \(rc)")
        case "nc_model_download_finish":
            let rc = nc_model_download_finish(ed, modelId, nowUnix)
            return rc == NC_OK ? okJSON("{}") : errJSON("模型下载完成状态更新失败，错误码 \(rc)")
        case "nc_model_download_fail":
            let rc = nc_model_download_fail(ed, modelId, a.str("reason"), nowUnix)
            return rc == NC_OK ? okJSON("{}") : errJSON("模型下载失败状态记录失败，错误码 \(rc)")
        case "nc_model_download_state":
            var phase: Int32 = 0
            var total: Int64 = 0
            var downloaded: Int64 = 0
            var message: UnsafeMutablePointer<CChar>?
            let found = nc_model_download_state(ed, modelId, &phase, &total, &downloaded, &message)
            defer { if let message { nc_free_string(message) } }
            if found < 0 { return errJSON("读取模型下载状态失败") }
            return okJSON("{\"found\":\(found == 1 ? "true" : "false"),\"phase\":\(phase),\"total_bytes\":\(total),\"downloaded_bytes\":\(downloaded),\"message\":\"\(esc(message.map { String(cString: $0) } ?? ""))\"}")
        case "nc_model_resume_plan":
            var offset: Int64 = 0
            var counter = [UInt8](repeating: 0, count: 16)
            var skip: Int32 = 0
            let rc = counter.withUnsafeMutableBufferPointer { ptr in
                nc_model_resume_plan(ed, modelId, a.int("downloaded_bytes", 0),
                                     &offset, ptr.baseAddress, &skip)
            }
            if rc != NC_OK { return errJSON("读取模型断点续传坐标失败，错误码 \(rc)") }
            let counterHex = counter.map { String(format: "%02x", $0) }.joined()
            return okJSON("{\"offset_bytes\":\(offset),\"counter_hex\":\"\(counterHex)\",\"intra_block_skip\":\(skip)}")
        case "nc_model_storage_stats":
            var modelBytes: Int64 = 0
            var installed: Int32 = 0
            var corrupt: Int32 = 0
            var usage: UnsafeMutablePointer<CChar>?
            var models: UnsafeMutablePointer<CChar>?
            let rc = nc_model_storage_stats(ed, a.int("device_total_bytes", 0),
                a.int("device_free_bytes", 0), &modelBytes, &installed, &corrupt, &usage, &models)
            defer {
                if let usage { nc_free_string(usage) }
                if let models { nc_free_string(models) }
            }
            if rc != NC_OK { return errJSON("读取模型存储统计失败，错误码 \(rc)") }
            let usageText = usage.map { String(cString: $0) } ?? ""
            let modelText = models.map { String(cString: $0) } ?? ""
            return okJSON("{\"model_bytes\":\(modelBytes),\"installed_count\":\(installed),\"corrupt_count\":\(corrupt),\"usage_text\":\"\(esc(usageText))\",\"model_text\":\"\(esc(modelText))\"}")
        case "nc_model_remove":
            let rc = nc_model_remove(ed, modelId)
            return rc == NC_OK ? okJSON("{}") : errJSON("删除模型记录失败，错误码 \(rc)")
        default:
            break
        }

        switch fn {
        case "split":
            let rc = nc_split_clip(ed, ti, cid, a.int("time_us", 0))
            return rc == NC_OK ? okJSON("") : errJSON("分割失败，错误码 \(rc)")
        case "delete":
            let rc = nc_remove_clip(ed, ti, cid)
            return rc == NC_OK ? okJSON("") : errJSON("删除失败，错误码 \(rc)")
        case "trim_start":
            let rc = nc_trim_clip_start(ed, ti, cid, a.int("time_us", 0))
            return rc == NC_OK ? okJSON("") : errJSON("裁剪失败，错误码 \(rc)")
        case "trim_end":
            let rc = nc_trim_clip_end(ed, ti, cid, a.int("time_us", 0))
            return rc == NC_OK ? okJSON("") : errJSON("裁剪失败，错误码 \(rc)")
        case "move":
            let rc = nc_move_clip(ed, ti, cid, a.int("start_us", 0))
            return rc == NC_OK ? okJSON("") : errJSON("移动失败，错误码 \(rc)")
        case "enabled":
            let rc = nc_set_clip_enabled(ed, ti, cid, Int32(a.int("enabled", 1)))
            return rc == NC_OK ? okJSON("") : errJSON("切换失败，错误码 \(rc)")
        case "opacity":
            let rc = nc_set_clip_opacity(ed, ti, cid, a.dbl("value", 1.0))
            return rc == NC_OK ? okJSON("") : errJSON("设置不透明度失败，错误码 \(rc)")
        case "filter":
            let rc = nc_set_clip_filter(ed, ti, cid, Int32(a.int("style", 0)),
                                        a.dbl("intensity", 60.0))
            return rc == NC_OK ? okJSON("") : errJSON("设置滤镜失败，错误码 \(rc)")
        case "rename_project":
            let rc = nc_set_project_name(ed, a.str("name"))
            return rc == NC_OK ? okJSON("") : errJSON("重命名失败，错误码 \(rc)")
        case "rename_track":
            let rc = nc_rename_track(ed, ti, a.str("name"))
            return rc == NC_OK ? okJSON("") : errJSON("重命名轨道失败，错误码 \(rc)")
        case "add_track":
            let id = nc_add_track(ed, a.str("name"), Int32(a.int("type", 0)))
            return id != 0 ? okJSON("{\"track_id\":\(id)}") : errJSON("添加轨道失败")
        case "undo":
            let rc = nc_undo(ed)
            return rc == NC_OK ? okJSON("") : errJSON("无可撤销操作，错误码 \(rc)")
        case "redo":
            let rc = nc_redo(ed)
            return rc == NC_OK ? okJSON("") : errJSON("无可重做操作，错误码 \(rc)")
        default:
            return errJSON("未开放的操作：\(fn)")
        }
    }

    // MARK: - 图像

    private func frameDataUrl(_ ed: OpaquePointer, timeUs: Int64, width: Int32) -> String {
        var rgba: UnsafeMutablePointer<UInt8>?
        var w: Int32 = 0, h: Int32 = 0
        var clipId: UInt64 = 0
        var op: Double = 1, sc: Double = 1, px: Double = 0, py: Double = 0, rot: Double = 0
        var tt: Int32 = -1
        var tp: Double = 0
        let rc = nc_preview_render(ed, timeUs, &w, &h, &rgba, &clipId,
                                   &op, &sc, &px, &py, &rot, &tt, &tp)
        guard rc == NC_OK, let buf = rgba, w > 0, h > 0 else { return "" }
        defer { nc_free_buffer(buf) }
        return rgbaToDataUrl(buf, width: Int(w), height: Int(h))
    }

    private func thumbDataUrl(_ ed: OpaquePointer, assetId: UInt64,
                              index: Int32, width: Int32) -> String {
        var images: UnsafeMutablePointer<UnsafeMutablePointer<UInt8>?>?
        var times: UnsafeMutablePointer<Int64>?
        var count: Int32 = 0
        let rc = nc_thumbnail_generate(ed, assetId, 1, width, width * 2,
                                       &images, times, &count)
        guard rc == NC_OK, let arr = images, count > 0 else { return "" }
        defer {
            for i in 0..<Int(count) {
                if let p = arr[i] { nc_free_buffer(p) }
            }
        }
        var tw: Int32 = 0, th: Int32 = 0
        nc_thumbnail_size(ed, &tw, &th)
        let idx = (index >= 0 && index < count) ? Int(index) : 0
        guard tw > 0, th > 0, let pix = arr[idx] else { return "" }
        return rgbaToDataUrl(pix, width: Int(tw), height: Int(th))
    }

    /// 预设缩略帧：临时套预设→渲染→还原（与设计桥 /api/preset_frame 等价）
    private func presetFrameDataUrl(_ ed: OpaquePointer, kind: String,
                                    style: Int32, timeUs: Int64, width: Int32) -> String {
        // 找第一条有片段的主轨
        var ti: Int32 = -1
        var cid: UInt64 = 0
        let tn = nc_track_count(ed)
        for i in 0..<tn {
            if nc_clip_count(ed, i) <= 0 { continue }
            var id: UInt64 = 0, aid: UInt64 = 0
            var st: Int64 = 0, du: Int64 = 0, sn: Int64 = 1, sd: Int64 = 1
            var en: Int32 = 1
            if nc_clip_info(ed, i, 0, &id, &st, &du, &aid, &sn, &sd, &en) == NC_OK {
                ti = i; cid = id; break
            }
        }
        if ti < 0 { return "" }

        var oldStyle: Int32 = 0
        var oldInt: Double = 0
        let wasOn = nc_get_clip_filter(ed, ti, cid, &oldStyle, &oldInt)

        var tempEffect: UInt64 = 0
        var touchedFilter = false
        var touchedMask = false

        switch kind {
        case "filter":
            nc_set_clip_filter(ed, ti, cid, style, 100.0)
            touchedFilter = true
        case "effect":
            tempEffect = nc_add_effect(ed, ti, cid, style, 0.85)
        case "mask":
            nc_set_clip_mask(ed, ti, cid, style, 0.5, 0.5, 0, 1.0, 1.0, 0.06, 0.0, 0)
            touchedMask = true
        default:
            break
        }

        var rgba: UnsafeMutablePointer<UInt8>?
        var w: Int32 = 0, h: Int32 = 0
        var clipId: UInt64 = 0
        var op: Double = 1, sc: Double = 1, px: Double = 0, py: Double = 0, rot: Double = 0
        var tt: Int32 = -1
        var tp: Double = 0
        let rc = nc_preview_render(ed, timeUs, &w, &h, &rgba, &clipId,
                                   &op, &sc, &px, &py, &rot, &tt, &tp)

        // 还原
        if touchedFilter {
            nc_set_clip_filter(ed, ti, cid, wasOn > 0 ? oldStyle : 0,
                               wasOn > 0 ? oldInt : 0.0)
        }
        if tempEffect != 0 { nc_remove_effect(ed, ti, cid, tempEffect) }
        if touchedMask {
            nc_set_clip_mask(ed, ti, cid, 0, 0.5, 0.5, 0, 1.0, 1.0, 0.0, 0.0, 0)
        }
        nc_preview_invalidate(ed)

        guard rc == NC_OK, let buf = rgba, w > 0, h > 0 else { return "" }
        defer { nc_free_buffer(buf) }
        return rgbaToDataUrl(buf, width: Int(w), height: Int(h))
    }

    /// RGBA8 → PNG → data:URL
    private func rgbaToDataUrl(_ buf: UnsafeMutablePointer<UInt8>,
                               width: Int, height: Int) -> String {
        let count = width * height
        guard count > 0 else { return "" }

        var pixels = [UInt8](repeating: 0, count: count * 4)
        for i in 0..<count {
            let s = i * 4
            // 统一成 RGBA 顺序（C ABI 已按 RGBA 输出）
            pixels[s] = buf[s]
            pixels[s + 1] = buf[s + 1]
            pixels[s + 2] = buf[s + 2]
            pixels[s + 3] = buf[s + 3]
        }

        guard let provider = CGDataProvider(data: Data(pixels) as CFData),
              let cg = CGImage(width: width, height: height,
                               bitsPerComponent: 8, bitsPerPixel: 32,
                               bytesPerRow: width * 4,
                               space: CGColorSpaceCreateDeviceRGB(),
                               bitmapInfo: CGBitmapInfo(rawValue:
                                   CGImageAlphaInfo.premultipliedLast.rawValue),
                               provider: provider, decode: nil,
                               shouldInterpolate: false,
                               intent: .defaultIntent) else { return "" }

        let ui = UIImage(cgImage: cg)
        guard let png = ui.pngData() else { return "" }
        return "data:image/png;base64," + png.base64EncodedString()
    }

    // MARK: - JSON 小工具

    private func okJSON(_ inner: String) -> String {
        "{\"ok\":true,\"code\":0,\"message\":\"\",\"result\":\(inner.isEmpty ? "{}" : inner)}"
    }
    private func errJSON(_ msg: String) -> String {
        "{\"ok\":false,\"code\":-1,\"message\":\"\(esc(msg))\",\"result\":{}}"
    }
    private func esc(_ s: String) -> String {
        var o = ""
        for c in s.unicodeScalars {
            switch c {
            case "\"": o += "\\\""
            case "\\": o += "\\\\"
            case "\n": o += "\\n"
            case "\r": o += "\\r"
            case "\t": o += "\\t"
            default:
                if c.value < 0x20 {
                    o += String(format: "\\u%04x", c.value)
                } else {
                    o.unicodeScalars.append(c)
                }
            }
        }
        return o
    }}

// MARK: - 参数读取

/// 极简扁平 JSON 读取（与 JNI 侧同语义）
private struct Args {
    private let raw: String
    init(_ s: String) { raw = s }

    private func find(_ key: String) -> Int? {
        guard let r = raw.range(of: "\"\(key)\"") else { return nil }
        guard let colon = raw.range(of: ":", range: r.upperBound..<raw.endIndex) else { return nil }
        return raw.distance(from: raw.startIndex, to: colon.upperBound)
    }

    func int(_ key: String, _ def: Int64) -> Int64 {
        guard let at = find(key) else { return def }
        let rest = String(raw.dropFirst(at)).trimmingCharacters(in: .whitespaces)
        var num = ""
        for ch in rest {
            if ch.isNumber || ch == "-" || ch == "+" { num.append(ch) } else { break }
        }
        return Int64(num) ?? def
    }

    func dbl(_ key: String, _ def: Double) -> Double {
        guard let at = find(key) else { return def }
        let rest = String(raw.dropFirst(at)).trimmingCharacters(in: .whitespaces)
        var num = ""
        for ch in rest {
            if ch.isNumber || ch == "-" || ch == "+" || ch == "." { num.append(ch) } else { break }
        }
        return Double(num) ?? def
    }

    func str(_ key: String) -> String { str(key, "") }

    func str(_ key: String, _ def: String) -> String {
        guard let at = find(key) else { return def }
        let rest = raw.dropFirst(at)
        guard let q = rest.firstIndex(of: "\"") else { return def }
        let after = rest.index(after: q)
        guard let end = rest[after...].firstIndex(of: "\"") else { return def }
        return String(rest[after..<end])
    }
}

// MARK: - 工程列表（平台层职责，C ABI 无目录接口）

extension NativeEngineBridge {
    fileprivate func modelRootURL() -> URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory,
                                            in: .userDomainMask).first!
        let root = base.appendingPathComponent("NairoClip/Models", isDirectory: true)
        try? FileManager.default.createDirectory(at: root, withIntermediateDirectories: true)
        return root
    }

    fileprivate func removeModelJSON(_ ed: OpaquePointer, modelId: String) -> String {
        guard modelId.range(of: "^[a-z0-9][a-z0-9_.-]{1,63}$",
                            options: .regularExpression) != nil else {
            return errJSON("非法模型 ID")
        }
        let result = dispatchEdit(ed, fn: "nc_model_remove",
                                  args: "{\"model_id\":\"\(esc(modelId))\"}")
        guard let data = result.data(using: .utf8),
              let root = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any],
              root["ok"] as? Bool == true else { return result }
        let target = modelRootURL().appendingPathComponent(modelId, isDirectory: true)
        do {
            if FileManager.default.fileExists(atPath: target.path) {
                try FileManager.default.removeItem(at: target)
            }
            return okJSON("{\"files_removed\":true}")
        } catch {
            return errJSON("模型记录已删除，但模型文件清理失败：\(error.localizedDescription)")
        }
    }

    fileprivate func modelsJSON(_ ed: OpaquePointer) -> String {
        var count: Int32 = 0
        var ids: UnsafeMutablePointer<UnsafeMutablePointer<CChar>?>?
        let first = nc_model_catalog(&ids, 0, &count)
        if first != NC_OK || count <= 0 { return "{\"models\":[]}" }
        var actual: Int32 = 0
        let rc = nc_model_catalog(&ids, count, &actual)
        guard rc == NC_OK, let values = ids else {
            if let ids { nc_free_string_array(ids, actual) }
            return "{\"models\":[]}"
        }
        defer { nc_free_string_array(values, actual) }

        var models: [[String: Any]] = []
        for index in 0..<actual {
            guard let rawId = values[Int(index)] else { continue }
            let modelId = String(cString: rawId)
            var name: UnsafeMutablePointer<CChar>?
            var description: UnsafeMutablePointer<CChar>?
            var size: Int32 = 0
            var version: UnsafeMutablePointer<CChar>?
            var requiresPro: Int32 = 0
            var capability: Int32 = 0
            let infoRc = nc_model_info(rawId, &name, &description, &size, &version,
                                       &requiresPro, &capability)
            defer {
                if let name { nc_free_string(name) }
                if let description { nc_free_string(description) }
                if let version { nc_free_string(version) }
            }
            if infoRc != NC_OK { continue }
            let versionText = version.map { String(cString: $0) } ?? ""
            models.append([
                "id": modelId,
                "name": name.map { String(cString: $0) } ?? "",
                "description": description.map { String(cString: $0) } ?? "",
                "version": versionText,
                "size_bytes": Int64(size),
                "artifact_ready": size > 0 && versionText != "pending-artifact-validation",
                "requires_pro": requiresPro,
                "capability": capability,
                "status": nc_model_status(ed, rawId),
                "allowed": nc_model_access_allowed(ed, rawId)
            ])
        }
        guard let data = try? JSONSerialization.data(withJSONObject: ["models": models]),
              let json = String(data: data, encoding: .utf8) else {
            return "{\"models\":[]}"
        }
        return json
    }

    fileprivate func installModelJSON(_ ed: OpaquePointer, modelId: String, filePath: String) -> String {
        guard !modelId.isEmpty, !filePath.isEmpty else { return errJSON("模型 ID 或文件路径为空") }
        let modelRoot = modelRootURL().appendingPathComponent(modelId, isDirectory: true)
            .resolvingSymlinksInPath().standardizedFileURL
        let fileURL = URL(fileURLWithPath: filePath).resolvingSymlinksInPath().standardizedFileURL
        let requiredPrefix = modelRoot.path.hasSuffix("/") ? modelRoot.path : modelRoot.path + "/"
        guard fileURL.path.hasPrefix(requiredPrefix) else {
            return errJSON("模型文件必须位于对应 model_id 的应用私有目录中")
        }
        guard let data = try? Data(contentsOf: fileURL), !data.isEmpty else {
            return errJSON("模型文件不存在或为空")
        }
        let digest = SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
        var installed: Int32 = 0
        var message: UnsafeMutablePointer<CChar>?
        let rc = data.withUnsafeBytes { raw in
            modelId.withCString { idPtr in
                filePath.withCString { pathPtr in
                    digest.withCString { hashPtr in
                        nc_model_install(ed, idPtr, raw.bindMemory(to: UInt8.self).baseAddress,
                            Int64(data.count), pathPtr, hashPtr,
                            Int64(Date().timeIntervalSince1970), &installed, &message)
                    }
                }
            }
        }
        defer { if let message { nc_free_string(message) } }
        if rc != NC_OK { return errJSON("模型安装校验失败，错误码 \(rc)") }
        let note = message.map { String(cString: $0) } ?? ""
        return okJSON("{\"installed\":\(installed),\"message\":\"\(esc(note))\"}")
    }

    /// 扫描 Documents 下的 .nclip 草稿，返回 {"projects":[...]}
    fileprivate func projectsJSON() -> String {
        let fm = FileManager.default
        guard let dir = fm.urls(for: .documentDirectory, in: .userDomainMask).first else {
            return "{\"projects\":[]}"
        }
        var items: [String] = []
        if let files = try? fm.contentsOfDirectory(at: dir,
                                                   includingPropertiesForKeys: [.fileSizeKey]) {
            for f in files where f.pathExtension == "nclip" {
                let size = (try? f.resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? 0
                items.append("""
                {"name":"\(esc(f.deletingPathExtension().lastPathComponent))",\
                "file":"\(esc(f.lastPathComponent))",\
                "bytes":\(size)}
                """)
            }
        }
        return "{\"projects\":[\(items.joined(separator: ","))]}"
    }
}
