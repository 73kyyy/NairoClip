import Foundation

struct NativeModelCatalogEntry: Decodable {
    let id: String
    let name: String
    let description: String
    let version: String
    let size_bytes: Int64
    let artifact_ready: Bool
    let requires_pro: Int
    let capability: Int
    let status: Int
    /// App heartbeat + membership entitlement gate; not model/runtime readiness.
    let allowed: Int

    var entitlementAllowed: Bool { allowed == 1 }
    /// Manifest metadata is verified and the current account may download this model.
    var canDownload: Bool { entitlementAllowed && artifact_ready }
    /// No feature-to-model resolver/provider/session readiness adapter is shipped yet.
    var runtimeReady: Bool { false }
}

struct NativeModelOperationResult {
    let ok: Bool
    let code: Int
    let message: String
    let result: [String: Any]
}

/**
 * UI-framework-neutral iOS model facade.
 * UIKit/SwiftUI screens and the WebView bridge share NativeEngineBridge's
 * Core C ABI operations. Network download, consent, atomic file promotion and
 * file cleanup are deliberately separate platform services.
 */
final class ModelRuntimeFacade {
    private let bridge: NativeEngineBridge

    init(bridge: NativeEngineBridge) {
        self.bridge = bridge
    }

    func catalog() -> [NativeModelCatalogEntry] {
        guard let data = bridge.modelCatalogJSON().data(using: .utf8),
              let root = try? JSONDecoder().decode(CatalogEnvelope.self, from: data) else {
            return []
        }
        return root.models
    }

    func beginDownload(modelId: String, totalBytes: Int64, nowUnix: Int64) -> NativeModelOperationResult {
        action("nc_model_download_begin", [
            "model_id": modelId, "total_bytes": totalBytes, "now_unix": nowUnix
        ])
    }

    func updateProgress(modelId: String, downloadedBytes: Int64, nowUnix: Int64) -> NativeModelOperationResult {
        action("nc_model_download_progress", [
            "model_id": modelId, "downloaded_bytes": downloadedBytes, "now_unix": nowUnix
        ])
    }

    func pause(modelId: String, nowUnix: Int64) -> NativeModelOperationResult {
        lifecycle("nc_model_download_pause", modelId: modelId, nowUnix: nowUnix)
    }

    func resume(modelId: String, nowUnix: Int64) -> NativeModelOperationResult {
        lifecycle("nc_model_download_resume", modelId: modelId, nowUnix: nowUnix)
    }

    func cancel(modelId: String, nowUnix: Int64) -> NativeModelOperationResult {
        lifecycle("nc_model_download_cancel", modelId: modelId, nowUnix: nowUnix)
    }

    func finish(modelId: String, nowUnix: Int64) -> NativeModelOperationResult {
        lifecycle("nc_model_download_finish", modelId: modelId, nowUnix: nowUnix)
    }

    func fail(modelId: String, reason: String, nowUnix: Int64) -> NativeModelOperationResult {
        action("nc_model_download_fail", [
            "model_id": modelId, "reason": reason, "now_unix": nowUnix
        ])
    }

    func downloadState(modelId: String) -> NativeModelOperationResult {
        action("nc_model_download_state", ["model_id": modelId])
    }

    func resumePlan(modelId: String, downloadedBytes: Int64) -> NativeModelOperationResult {
        action("nc_model_resume_plan", [
            "model_id": modelId, "downloaded_bytes": downloadedBytes
        ])
    }

    func storageStats(totalBytes: Int64, freeBytes: Int64) -> NativeModelOperationResult {
        action("nc_model_storage_stats", [
            "device_total_bytes": totalBytes, "device_free_bytes": freeBytes
        ])
    }

    func install(modelId: String, filePath: String) -> NativeModelOperationResult {
        parse(bridge.modelInstallJSON(modelId: modelId, filePath: filePath))
    }

    func remove(modelId: String) -> NativeModelOperationResult {
        parse(bridge.modelRemoveJSON(modelId: modelId))
    }

    func modelsDirectory() -> String {
        bridge.modelDirectoryPath()
    }

    /// Core task ledger only. Call only after model artifacts, hashes, provider and a real
    /// inference session have been validated/created. This method does not run inference.
    func aiTaskBegin(feature: Int, targetId: Int64 = 0) -> NativeModelOperationResult {
        NativeModelOperationResult(
            ok: false,
            code: 6, // NC_ERROR_UNSUPPORTED
            message: "AI 功能 \(feature)（目标 \(targetId)）的推理运行时尚未就绪：模型解析器、执行适配器或推理 Session 尚未验收",
            result: [:]
        )
    }

    func aiTaskProgress(progress: Double, stageNote: String) -> NativeModelOperationResult {
        action("nc_ai_task_progress", [
            "progress": min(1.0, max(0.0, progress)), "stage_note": stageNote
        ])
    }

    func aiTaskSucceed(resultPayload: String) -> NativeModelOperationResult {
        action("nc_ai_task_succeed", ["result_payload": resultPayload])
    }

    func aiTaskFail(reason: String, retryable: Bool) -> NativeModelOperationResult {
        action("nc_ai_task_fail", [
            "reason": reason, "retryable": retryable ? 1 : 0
        ])
    }

    func aiTaskCancel() -> NativeModelOperationResult {
        action("nc_ai_task_cancel", [:])
    }

    func aiTaskReset() -> NativeModelOperationResult {
        action("nc_ai_task_reset", [:])
    }

    func aiTaskStatus() -> NativeModelOperationResult {
        action("nc_ai_task_status", [:])
    }

    private func lifecycle(_ operation: String, modelId: String, nowUnix: Int64) -> NativeModelOperationResult {
        action(operation, ["model_id": modelId, "now_unix": nowUnix])
    }

    private func action(_ operation: String, _ arguments: [String: Any]) -> NativeModelOperationResult {
        guard JSONSerialization.isValidJSONObject(arguments),
              let data = try? JSONSerialization.data(withJSONObject: arguments),
              let json = String(data: data, encoding: .utf8) else {
            return NativeModelOperationResult(ok: false, code: -1, message: "模型操作参数无法编码", result: [:])
        }
        return parse(bridge.modelActionJSON(operation, argsJSON: json))
    }

    private func parse(_ raw: String) -> NativeModelOperationResult {
        guard let data = raw.data(using: .utf8),
              let root = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] else {
            return NativeModelOperationResult(ok: false, code: -1, message: "模型接口返回无效 JSON", result: [:])
        }
        return NativeModelOperationResult(
            ok: root["ok"] as? Bool ?? false,
            code: root["code"] as? Int ?? -1,
            message: root["message"] as? String ?? "",
            result: root["result"] as? [String: Any] ?? [:]
        )
    }

    private struct CatalogEnvelope: Decodable {
        let models: [NativeModelCatalogEntry]
    }
}
