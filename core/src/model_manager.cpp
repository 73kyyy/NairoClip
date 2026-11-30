#include "nairoclip/core/model_manager.h"

#include "nairoclip/core/json.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace nairoclip {
namespace core {

namespace {

bool equalsIgnoreCase(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        char ca = *a;
        char cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
        if (ca != cb) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

/// 内置容量单位换算（1024 进制）。
constexpr std::int64_t kKB = 1024;
constexpr std::int64_t kMB = 1024 * kKB;
constexpr std::int64_t kGB = 1024 * kMB;

/// 定点格式化（避免依赖 locale）。
std::string formatFixed(double value, int digits) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.*f", digits, value);
    return std::string(buffer);
}

/// 容量文本（整数单位 + 一位小数，与导出预估同风格）。
std::string bytesToText(std::int64_t bytes) {
    if (bytes < 0) {
        return "0 B";
    }
    if (bytes >= kGB) {
        return formatFixed(static_cast<double>(bytes) / static_cast<double>(kGB), 1) + " GB";
    }
    if (bytes >= kMB) {
        return formatFixed(static_cast<double>(bytes) / static_cast<double>(kMB), 0) + " MB";
    }
    if (bytes >= kKB) {
        return formatFixed(static_cast<double>(bytes) / static_cast<double>(kKB), 0) + " KB";
    }
    return std::to_string(bytes) + " B";
}

/// 版本比较（"1.2.3" 形式；返回 -1/0/1）。
/// 非法/空串按 0 处理（保守：不误判为「有更新」）。
int compareVersions(const std::string& a, const std::string& b) {
    auto parse = [](const std::string& text, std::vector<int>& parts) {
        std::string current;
        for (char c : text) {
            if (c >= '0' && c <= '9') {
                current.push_back(c);
            } else {
                if (!current.empty()) {
                    parts.push_back(std::atoi(current.c_str()));
                    current.clear();
                }
            }
        }
        if (!current.empty()) {
            parts.push_back(std::atoi(current.c_str()));
        }
    };
    std::vector<int> pa;
    std::vector<int> pb;
    parse(a, pa);
    parse(b, pb);
    const std::size_t count = std::max(pa.size(), pb.size());
    for (std::size_t i = 0; i < count; ++i) {
        const int va = i < pa.size() ? pa[i] : 0;
        const int vb = i < pb.size() ? pb[i] : 0;
        if (va != vb) {
            return va < vb ? -1 : 1;
        }
    }
    return 0;
}

}  // namespace

// =============================================================================
// 模型目录
// =============================================================================

namespace {

std::vector<ModelInfo> makeCatalog() {
    std::vector<ModelInfo> catalog;

    auto addPending = [&catalog](const char* id, const char* name, const char* description,
                                 ModelCapability capability, bool requiresPro) {
        ModelInfo info;
        info.id = id;
        info.name = name;
        info.description = description;
        // 0 表示模型产物尚未通过固定版本/FP16/许可/哈希验收。
        // 不用估算值伪装可下载体积；正式 manifest 生成后再填精确字节数。
        info.sizeBytes = 0;
        info.version = "pending-artifact-validation";
        info.capability = capability;
        info.requiresPro = requiresPro;
        info.sizeExact = false;
        catalog.push_back(std::move(info));
    };

    // 新模型目录只登记目标能力，不代表权重已下载或可推理。Rights-held checkpoints are explicitly blocked; sizeBytes=0 keeps every entry unavailable.
    // 所有旧模型 ID 从生产目录移除；待模型文件/签名 manifest 验收后再开放下载。
    addPending("real_esrgan_x4plus_fp16", "Real-ESRGAN x4plus", "BLOCKED: Real-ESRGAN checkpoint training-data/derived-weight commercial redistribution rights not cleared; replace with a clean-data retrain or fully cleared checkpoint",
               ModelCapability::SuperResolution, true);
    addPending("hat_s_x4_fp16", "HAT-S x4", "BLOCKED: HAT-S checkpoint training-data/derived-weight commercial redistribution rights not cleared; replace with a clean-data retrain or fully cleared checkpoint",
               ModelCapability::SuperResolution, true);
    addPending("nanovsr_644k_fp16", "NanoVSR 644k", "BLOCKED: NanoVSR-644k checkpoint Vimeo-90K training subset rights not cleared; retain 4x temporal video-SR capability and replace checkpoint after clean-data training/clearance",
               ModelCapability::VideoSuperResolution, false);
    addPending("practical_rife_426_fp16", "Practical-RIFE 4.26", "BLOCKED: Practical-RIFE 4.26 training-data/third-party asset provenance not cleared; retain frame interpolation and replace checkpoint after rights clearance",
               ModelCapability::FrameInterpolation, true);
    addPending("x_asr_zh_en_zipformer2", "X-ASR-zh-en Zipformer2", "BLOCKED: upstream issue #11 confirms approximately 1M hours of in-house speech data without a source/rightsholder commercial-rights ledger; GitHub/HF benchmark values also conflict and the technical report is unpublished; require written commercial training and derived-weight redistribution clearance, otherwise retrain on pinned cleared data; Chinese/English ASR only, no translation or forced alignment",
               ModelCapability::SpeechToText, false);
    addPending("mini_bs_roformer_v2_5_fp16", "Mini-BS-RoFormer V2.5", "BLOCKED: Mini-BS-RoFormer V2.5 MUSDB18-HQ training rights do not establish commercial derived-weight redistribution; replace with clean licensed-stem training",
               ModelCapability::StemSeparation, true);
    addPending("gtcrn_fp16", "GTCRN", "BLOCKED: GTCRN DNS3/VCTK-DEMAND training-data and derived-weight rights not cleared; preserve streaming denoise and retrain on commercially cleared speech/noise pairs",
               ModelCapability::AudioDenoise, false);
    addPending("pp_ocrv6_small_fp16", "PP-OCRv6 Small (Det+Rec)", "BLOCKED: PP-OCRv6 Small code/weight Apache declarations do not complete training-data, dictionary and sidecar rights review; keep Chinese/English OCR unavailable until the complete artifact chain is cleared",
               ModelCapability::Ocr, false);
    addPending("depth_anything_3_small_fp16", "Depth Anything 3 Small", "BLOCKED: Depth Anything 3 Small full training-data rights inventory missing; replace with a commercially cleared mobile depth checkpoint or clean retrain",
               ModelCapability::Depth, true);
    addPending("edgetam_fp16", "EdgeTAM", "BLOCKED: EdgeTAM SA-1B/MOSE training provenance is not cleared for commercial redistribution; do not treat object masks as alpha matting; replace with a clean-data model",
               ModelCapability::ObjectSegmentation, false);
    addPending("tapnextpp_512_fp16", "TAPNext++ 512", "BLOCKED: TAPNext++ PointOdyssey/Kubric-1024 training-data rights not cleared; Pro point-tracking capability must use a clean-data retrain or cleared checkpoint",
               ModelCapability::PointTracking, true);
    addPending("rf_detr_nano_fp16", "RF-DETR Nano", "BLOCKED: RF-DETR Nano is only a conditional Apache-variant candidate; exact checkpoint redistribution, COCO attribution/data provenance and mobile FP16 validation are not complete",
               ModelCapability::ObjectDetection, false);
    addPending("deeplpf_fp16", "DeepLPF", "BLOCKED upstream checkpoint: DeepLPF Pro smart grading may use only NairoClip-owned weights trained on commercially cleared image/edit data; FP16 ONNX and mobile validation pending",
               ModelCapability::ColorGrading, true);
    addPending("neuflow_v2_fp16", "NeuFlow v2", "BLOCKED upstream checkpoint: NeuFlow v2 Pro motion compensation may use only NairoClip-owned weights trained on commercially cleared optical-flow data; FP16 ONNX and mobile validation pending",
               ModelCapability::OpticalFlow, true);

    return catalog;
}

}  // namespace

const std::vector<ModelInfo>& builtinModelCatalog() {
    static const std::vector<ModelInfo> catalog = makeCatalog();
    return catalog;
}

const ModelInfo* findBuiltinModel(const std::string& modelId) {
    for (const auto& info : builtinModelCatalog()) {
        if (info.id == modelId) {
            return &info;
        }
    }
    return nullptr;
}

const char* modelCapabilityName(ModelCapability capability) {
    switch (capability) {
        case ModelCapability::None: return "none";
        case ModelCapability::MattingBasic: return "matting_basic";
        case ModelCapability::MattingHighPrecision: return "matting_hq";
        case ModelCapability::SpeechToText: return "speech_to_text";
        case ModelCapability::FrameInterpolation: return "frame_interpolation";
        case ModelCapability::SuperResolution: return "super_resolution";
        case ModelCapability::Tts: return "tts";
        case ModelCapability::StemSeparation: return "stem_separation";
        case ModelCapability::Translation: return "translation";
        case ModelCapability::Depth: return "depth";
        case ModelCapability::AudioDenoise: return "audio_denoise";
        case ModelCapability::Ocr: return "ocr";
        case ModelCapability::VideoSuperResolution: return "video_super_resolution";
        case ModelCapability::ObjectSegmentation: return "object_segmentation";
        case ModelCapability::PointTracking: return "point_tracking";
        case ModelCapability::ObjectDetection: return "object_detection";
        case ModelCapability::CameraTracking3D: return "camera_tracking_3d";
        case ModelCapability::ColorGrading: return "color_grading";
        case ModelCapability::OpticalFlow: return "optical_flow";
    }
    return "none";
}

bool modelCapabilityFromString(const char* text, ModelCapability& out) {
    const ModelCapability all[] = {
        ModelCapability::Depth,
        ModelCapability::None,         ModelCapability::MattingBasic,
        ModelCapability::MattingHighPrecision, ModelCapability::SpeechToText,
        ModelCapability::FrameInterpolation,   ModelCapability::SuperResolution,
        ModelCapability::Tts,                  ModelCapability::StemSeparation,
        ModelCapability::Translation, ModelCapability::AudioDenoise, ModelCapability::Ocr,
        ModelCapability::VideoSuperResolution, ModelCapability::ObjectSegmentation,
        ModelCapability::PointTracking, ModelCapability::ObjectDetection,
        ModelCapability::CameraTracking3D, ModelCapability::ColorGrading,
        ModelCapability::OpticalFlow};
    for (ModelCapability capability : all) {
        if (equalsIgnoreCase(text, modelCapabilityName(capability))) {
            out = capability;
            return true;
        }
    }
    return false;
}

bool modelAccessAllowed(const ModelInfo& info, const Entitlement& entitlement,
                        std::int64_t nowUnix) {
    /* **先看目录条目的 requiresPro，再看能力细分。**
       ------------------------------------------------------------------
       这里曾有个真实缺陷：函数只对 MattingHighPrecision /
       FrameInterpolation 两类做门控，其余走 default 放行。
       而 model_manager 的目录里 `requiresPro` 字段是**每条单独标**的 ——
       于是「标了 Pro 但不是那两类」的条目（如 1.9GB 的
       translate_zh_en_m2m、509MB 的 depth_midas）会被免费用户直接放行，
       等于门控形同虚设。

       现在按「字段优先」判断：requiresPro=true 就必须 Pro 有效。
       能力细分只用于「同一能力内还有额外条件」的场景。 */
    if (info.requiresPro && !entitlement.proActiveAt(nowUnix)) {
        return false;
    }
    switch (info.capability) {
        case ModelCapability::MattingHighPrecision:
            return entitlement.proActiveAt(nowUnix) && entitlement.highPrecisionMatting();
        case ModelCapability::FrameInterpolation:
            return entitlement.proActiveAt(nowUnix) && entitlement.frameInterpolation();
        default:
            // 其余能力：Pro 门槛已由上面的 requiresPro 处理，此处放行
            //（配额由服务端计数裁决，见文档 8.3）。
            return true;
    }
}

// =============================================================================
// 状态名称
// =============================================================================

const char* modelStatusName(ModelStatus status) {
    switch (status) {
        case ModelStatus::NotDownloaded: return "not_downloaded";
        case ModelStatus::Downloading: return "downloading";
        case ModelStatus::Installed: return "installed";
        case ModelStatus::Corrupt: return "corrupt";
        case ModelStatus::UpdateAvailable: return "update_available";
        case ModelStatus::Verifying: return "verifying";
    }
    return "not_downloaded";
}

bool modelStatusFromString(const char* text, ModelStatus& out) {
    const ModelStatus all[] = {
        ModelStatus::NotDownloaded, ModelStatus::Downloading, ModelStatus::Installed,
        ModelStatus::Corrupt,       ModelStatus::UpdateAvailable, ModelStatus::Verifying};
    for (ModelStatus status : all) {
        if (equalsIgnoreCase(text, modelStatusName(status))) {
            out = status;
            return true;
        }
    }
    return false;
}

const char* downloadPhaseName(DownloadPhase phase) {
    switch (phase) {
        case DownloadPhase::Idle: return "idle";
        case DownloadPhase::Downloading: return "downloading";
        case DownloadPhase::Paused: return "paused";
        case DownloadPhase::Verifying: return "verifying";
        case DownloadPhase::Completed: return "completed";
        case DownloadPhase::Failed: return "failed";
        case DownloadPhase::Cancelled: return "cancelled";
    }
    return "idle";
}

bool downloadPhaseFromString(const char* text, DownloadPhase& out) {
    const DownloadPhase all[] = {
        DownloadPhase::Idle,     DownloadPhase::Downloading, DownloadPhase::Paused,
        DownloadPhase::Verifying, DownloadPhase::Completed,  DownloadPhase::Failed,
        DownloadPhase::Cancelled};
    for (DownloadPhase phase : all) {
        if (equalsIgnoreCase(text, downloadPhaseName(phase))) {
            out = phase;
            return true;
        }
    }
    return false;
}

bool isDownloadTransitionValid(DownloadPhase from, DownloadPhase to) {
    // 自迁移始终允许（幂等回调）。
    if (from == to) {
        return true;
    }
    switch (from) {
        case DownloadPhase::Idle:
            // 未开始 → 开始/取消（下载中断弹窗的「取消」）。
            return to == DownloadPhase::Downloading || to == DownloadPhase::Cancelled;
        case DownloadPhase::Downloading:
            // 下载中 → 暂停/校验/失败/取消。
            return to == DownloadPhase::Paused || to == DownloadPhase::Verifying ||
                   to == DownloadPhase::Failed || to == DownloadPhase::Cancelled;
        case DownloadPhase::Paused:
            // 暂停 → 恢复/取消（断点保留）。
            return to == DownloadPhase::Downloading || to == DownloadPhase::Cancelled ||
                   to == DownloadPhase::Failed;
        case DownloadPhase::Verifying:
            // 校验 → 安装完成/失败/取消。
            return to == DownloadPhase::Completed || to == DownloadPhase::Failed ||
                   to == DownloadPhase::Cancelled;
        case DownloadPhase::Completed:
            // 完成 → 重新下载（更新）/失败（安装后校验失效）。
            return to == DownloadPhase::Downloading || to == DownloadPhase::Failed;
        case DownloadPhase::Failed:
            // 失败 → 重试/取消。
            return to == DownloadPhase::Downloading || to == DownloadPhase::Cancelled;
        case DownloadPhase::Cancelled:
            // 取消 → 「继续下载」/重新开始。
            return to == DownloadPhase::Downloading || to == DownloadPhase::Paused;
    }
    return false;
}

double DownloadState::progress() const {
    if (totalBytes <= 0) {
        return 0.0;
    }
    const double ratio = static_cast<double>(downloadedBytes) / static_cast<double>(totalBytes);
    return std::max(0.0, std::min(1.0, ratio));
}

std::int64_t DownloadState::remainingBytes() const {
    return std::max<std::int64_t>(0, totalBytes - downloadedBytes);
}

// =============================================================================
// 设备性能分级与量化版本（三端部署规格第五章）
// =============================================================================

const char* quantizationLevelName(QuantizationLevel level) {
    switch (level) {
        case QuantizationLevel::Fp32: return "fp32";
        case QuantizationLevel::Fp16: return "fp16";
        case QuantizationLevel::Int8: return "int8";
    }
    return "fp32";
}

bool quantizationLevelFromString(const char* text, QuantizationLevel& out) {
    if (text == nullptr) {
        return false;
    }
    std::string s(text);
    for (auto& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (s == "fp32" || s == "f32" || s == "float32") {
        out = QuantizationLevel::Fp32;
        return true;
    }
    if (s == "fp16" || s == "f16" || s == "float16" || s == "half") {
        out = QuantizationLevel::Fp16;
        return true;
    }
    if (s == "int8" || s == "i8" || s == "q8") {
        out = QuantizationLevel::Int8;
        return true;
    }
    return false;
}

double quantizationSizeRatio(QuantizationLevel level) {
    switch (level) {
        case QuantizationLevel::Fp32: return 1.0;
        case QuantizationLevel::Fp16: return 0.5;
        case QuantizationLevel::Int8: return 0.25;
    }
    return 1.0;
}

const char* deviceTierName(DeviceTier tier) {
    switch (tier) {
        case DeviceTier::High: return "high";
        case DeviceTier::Mid: return "mid";
        case DeviceTier::Low: return "low";
    }
    return "low";
}

bool deviceTierFromString(const char* text, DeviceTier& out) {
    if (text == nullptr) {
        return false;
    }
    std::string s(text);
    for (auto& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (s == "high" || s == "h") {
        out = DeviceTier::High;
        return true;
    }
    if (s == "mid" || s == "medium" || s == "m") {
        out = DeviceTier::Mid;
        return true;
    }
    if (s == "low" || s == "l") {
        out = DeviceTier::Low;
        return true;
    }
    return false;
}

DeviceTier classifyDeviceTier(const DeviceProfile& profile) {
    // 桌面：恒为 High（文档 5.2：桌面不做自动分级）
    if (profile.platform == DevicePlatform::Desktop) {
        return DeviceTier::High;
    }
    // 移动：按 RAM + 加速单元 + 基准耗时（文档 5.1 探测项）
    const bool hasAcceleration = profile.hasVectorExtensions || profile.hasNpuAccelerator;
    // 基准未测（<= 0）时不否决（避免"未测即降级"误伤）
    const bool benchmarkOk = profile.benchmarkMs <= 0.0 || profile.benchmarkMs <= 800.0;
    if (profile.totalRamMb >= 6144 && hasAcceleration && benchmarkOk) {
        return DeviceTier::High;
    }
    if (profile.totalRamMb >= 4096) {
        return DeviceTier::Mid;
    }
    return DeviceTier::Low;  // 数据缺失/低配：保守低档（仅影响体积/速度，不影响功能）
}

QuantizationLevel recommendedQuantization(const DeviceProfile& profile, DeviceTier tier) {
    // NairoClip 的模型交付精度统一为 FP16：不因设备档位或平台自动切换
    // INT8/FP32。低档设备通过 CPU fallback、分块/降并发、按需加载和任务
    // 能力门控控制资源占用；不得静默更换模型精度或权重文件。
    (void)profile;
    (void)tier;
    return QuantizationLevel::Fp16;
}

std::string ModelDownloadRequestParams::summary() const {
    std::string text = "模型 " + modelId + "：设备分级=" + deviceTierName(tier) +
                       "，量化版本=" + quantizationLevelName(quantization);
    if (userPerformanceMode) {
        text += "（用户性能模式）";
    }
    return text;
}

ModelDownloadRequestParams buildModelDownloadRequest(const std::string& modelId,
                                                     const DeviceProfile& profile) {
    ModelDownloadRequestParams params;
    params.modelId = modelId;
    params.tier = classifyDeviceTier(profile);
    params.quantization = recommendedQuantization(profile, params.tier);
    // 桌面「性能模式」由平台层置位（用户主动选择；文档 5.2）——此处保持默认。
    params.userPerformanceMode = false;
    return params;
}

// =============================================================================
// 断点续传坐标
// =============================================================================

void deriveModelCounter(const std::string& modelId, const std::string& version,
                        std::uint8_t outCounter[kAesCtrCounterSize]) {
    if (outCounter == nullptr) {
        return;
    }
    std::string seed = "nairoclip-model-ctr-v1|";
    seed += modelId;
    seed += "|";
    seed += version;
    std::uint8_t digest[kSha256DigestSize];
    sha256(seed.data(), seed.size(), digest);
    // 取前 16 字节作为初始计数器（确定性派生，客户端/服务器可独立复算）。
    for (std::size_t i = 0; i < kAesCtrCounterSize; ++i) {
        outCounter[i] = digest[i];
    }
}

DownloadResumePlan planDownloadResume(const std::string& modelId, const std::string& version,
                                      std::int64_t downloadedBytes) {
    DownloadResumePlan plan;
    if (modelId.empty() || version.empty() || downloadedBytes < 0) {
        plan.note = "模型标识/版本为空或偏移非法";
        return plan;
    }
    std::uint8_t counter[kAesCtrCounterSize];
    deriveModelCounter(modelId, version, counter);

    const auto offset = static_cast<std::uint64_t>(downloadedBytes);
    plan.offsetBytes = downloadedBytes;
    plan.intraBlockSkip = aesCtrIntraBlockOffset(offset);
    aesCtrCounterAtOffset(counter, offset, plan.counter);
    plan.valid = true;
    plan.note = "从 " + std::to_string(downloadedBytes) + " 字节处续传";
    return plan;
}

// =============================================================================
// 下载状态机
// =============================================================================

DownloadState& ModelDownloadManager::ensure(const std::string& modelId) {
    for (auto& state : states_) {
        if (state.modelId == modelId) {
            return state;
        }
    }
    DownloadState state;
    state.modelId = modelId;
    states_.push_back(std::move(state));
    return states_.back();
}

const DownloadState* ModelDownloadManager::find(const std::string& modelId) const {
    for (const auto& state : states_) {
        if (state.modelId == modelId) {
            return &state;
        }
    }
    return nullptr;
}

DownloadState* ModelDownloadManager::find(const std::string& modelId) {
    for (auto& state : states_) {
        if (state.modelId == modelId) {
            return &state;
        }
    }
    return nullptr;
}

namespace {

/// 尝试迁移；非法迁移不改动状态并返回错误。
Result tryTransit(DownloadState& state, DownloadPhase to, const char* action) {
    if (!isDownloadTransitionValid(state.phase, to)) {
        return Result::fail(ErrorCode::InvalidArgument,
                            std::string("状态不允许") + action + "（当前：" +
                                downloadPhaseName(state.phase) + "）");
    }
    state.phase = to;
    return Result::ok();
}

}  // namespace

Result ModelDownloadManager::begin(const std::string& modelId, std::int64_t totalBytes,
                                   std::int64_t nowUnix) {
    if (modelId.empty()) {
        return Result::fail(ErrorCode::InvalidArgument, "模型标识为空");
    }
    if (totalBytes <= 0) {
        return Result::fail(ErrorCode::InvalidArgument, "模型大小非法（需服务器返回 Content-Length）");
    }
    DownloadState& state = ensure(modelId);
    const Result transit = tryTransit(state, DownloadPhase::Downloading, "开始下载");
    if (!transit.isOk()) {
        return transit;
    }
    state.totalBytes = totalBytes;
    state.downloadedBytes = 0;  // 全量重新下载
    state.startedAtUnix = nowUnix;
    state.updatedAtUnix = nowUnix;
    state.message.clear();
    return Result::ok();
}

Result ModelDownloadManager::pause(const std::string& modelId, std::int64_t nowUnix) {
    DownloadState* state = find(modelId);
    if (state == nullptr) {
        return Result::fail(ErrorCode::NotFound, "没有该模型的下载任务");
    }
    const Result transit = tryTransit(*state, DownloadPhase::Paused, "暂停");
    if (!transit.isOk()) {
        return transit;
    }
    state->updatedAtUnix = nowUnix;
    state->message = "已暂停（已下载 " + formatBytesText(state->downloadedBytes) + "）";
    return Result::ok();
}

Result ModelDownloadManager::resume(const std::string& modelId, std::int64_t nowUnix) {
    DownloadState* state = find(modelId);
    if (state == nullptr) {
        return Result::fail(ErrorCode::NotFound, "没有该模型的下载任务");
    }
    const Result transit = tryTransit(*state, DownloadPhase::Downloading, "继续下载");
    if (!transit.isOk()) {
        return transit;
    }
    state->updatedAtUnix = nowUnix;
    // 断点保留（downloadedBytes 不变），平台层用 planDownloadResume 取续传坐标。
    state->message = "继续下载（从 " + formatBytesText(state->downloadedBytes) + " 处续传）";
    return Result::ok();
}

Result ModelDownloadManager::cancel(const std::string& modelId, std::int64_t nowUnix) {
    DownloadState* state = find(modelId);
    if (state == nullptr) {
        return Result::fail(ErrorCode::NotFound, "没有该模型的下载任务");
    }
    const Result transit = tryTransit(*state, DownloadPhase::Cancelled, "取消");
    if (!transit.isOk()) {
        return transit;
    }
    state->updatedAtUnix = nowUnix;
    state->message = "已取消";
    return Result::ok();
}

Result ModelDownloadManager::markProgress(const std::string& modelId, std::int64_t downloadedBytes,
                                          std::int64_t nowUnix) {
    DownloadState* state = find(modelId);
    if (state == nullptr) {
        return Result::fail(ErrorCode::NotFound, "没有该模型的下载任务");
    }
    if (state->phase != DownloadPhase::Downloading) {
        return Result::fail(ErrorCode::InvalidArgument, "当前不在下载中");
    }
    if (downloadedBytes < 0) {
        return Result::fail(ErrorCode::InvalidArgument, "进度字节数非法");
    }
    if (downloadedBytes < state->downloadedBytes) {
        return Result::fail(ErrorCode::InvalidArgument, "进度不得回退（断点已落盘）");
    }
    state->downloadedBytes = std::min(downloadedBytes, state->totalBytes);
    state->updatedAtUnix = nowUnix;
    return Result::ok();
}

Result ModelDownloadManager::finishDownload(const std::string& modelId, std::int64_t nowUnix) {
    DownloadState* state = find(modelId);
    if (state == nullptr) {
        return Result::fail(ErrorCode::NotFound, "没有该模型的下载任务");
    }
    const Result transit = tryTransit(*state, DownloadPhase::Verifying, "进入校验");
    if (!transit.isOk()) {
        return transit;
    }
    state->updatedAtUnix = nowUnix;
    state->message = "正在校验完整性";
    return Result::ok();
}

Result ModelDownloadManager::complete(const std::string& modelId, std::int64_t nowUnix) {
    DownloadState* state = find(modelId);
    if (state == nullptr) {
        return Result::fail(ErrorCode::NotFound, "没有该模型的下载任务");
    }
    const Result transit = tryTransit(*state, DownloadPhase::Completed, "完成安装");
    if (!transit.isOk()) {
        return transit;
    }
    state->updatedAtUnix = nowUnix;
    state->downloadedBytes = state->totalBytes;
    state->message = "已安装";
    return Result::ok();
}

Result ModelDownloadManager::fail(const std::string& modelId, const std::string& reason,
                                  std::int64_t nowUnix) {
    DownloadState* state = find(modelId);
    if (state == nullptr) {
        return Result::fail(ErrorCode::NotFound, "没有该模型的下载任务");
    }
    const Result transit = tryTransit(*state, DownloadPhase::Failed, "标记失败");
    if (!transit.isOk()) {
        return transit;
    }
    state->updatedAtUnix = nowUnix;
    state->message = reason;
    return Result::ok();
}

bool ModelDownloadManager::remove(const std::string& modelId) {
    for (auto it = states_.begin(); it != states_.end(); ++it) {
        if (it->modelId == modelId) {
            states_.erase(it);
            return true;
        }
    }
    return false;
}

std::size_t ModelDownloadManager::activeCount() const {
    std::size_t count = 0;
    for (const auto& state : states_) {
        if (state.isActive()) {
            ++count;
        }
    }
    return count;
}

void ModelDownloadManager::clear() { states_.clear(); }

// =============================================================================
// 签名 URL
// =============================================================================

bool SignedUrl::validAt(std::int64_t nowUnix, std::string* outReason) const {
    auto reject = [outReason](const char* reason) {
        if (outReason != nullptr) {
            *outReason = reason;
        }
        return false;
    };

    if (url.empty()) {
        return reject("下载地址为空");
    }
    if (url.compare(0, 7, "http://") != 0 && url.compare(0, 8, "https://") != 0) {
        return reject("下载地址协议不合法（仅允许 http/https）");
    }
    if (expiresAtUnix <= 0) {
        return reject("缺少有效期信息（拒绝无期限地址）");
    }
    if (nowUnix >= expiresAtUnix) {
        return reject("签名地址已过期，请重新获取");
    }
    return true;
}

std::int64_t signedUrlRemainingSeconds(const SignedUrl& url, std::int64_t nowUnix) {
    if (url.expiresAtUnix <= 0) {
        return 0;
    }
    if (nowUnix >= url.expiresAtUnix) {
        return 0;
    }
    return url.expiresAtUnix - nowUnix;
}

// =============================================================================
// 模型记录表
// =============================================================================

const ModelRecord* ModelStore::find(const std::string& modelId) const {
    for (const auto& record : records) {
        if (record.modelId == modelId) {
            return &record;
        }
    }
    return nullptr;
}

ModelRecord* ModelStore::find(const std::string& modelId) {
    for (auto& record : records) {
        if (record.modelId == modelId) {
            return &record;
        }
    }
    return nullptr;
}

void ModelStore::upsert(ModelRecord record) {
    for (auto& existing : records) {
        if (existing.modelId == record.modelId) {
            existing = std::move(record);
            return;
        }
    }
    records.push_back(std::move(record));
}

bool ModelStore::remove(const std::string& modelId) {
    for (auto it = records.begin(); it != records.end(); ++it) {
        if (it->modelId == modelId) {
            records.erase(it);
            return true;
        }
    }
    return false;
}

void ModelStore::clear() { records.clear(); }

int ModelStore::installedCount() const {
    int count = 0;
    for (const auto& record : records) {
        if (record.status == ModelStatus::Installed) {
            ++count;
        }
    }
    return count;
}

int ModelStore::corruptCount() const {
    int count = 0;
    for (const auto& record : records) {
        if (record.status == ModelStatus::Corrupt) {
            ++count;
        }
    }
    return count;
}

std::int64_t ModelStore::totalSizeBytes() const {
    std::int64_t total = 0;
    for (const auto& record : records) {
        if (record.status == ModelStatus::Installed) {
            total += record.sizeBytes;
        }
    }
    return total;
}

ModelStatus ModelStore::statusOf(const std::string& modelId) const {
    const ModelRecord* record = find(modelId);
    if (record == nullptr) {
        return ModelStatus::NotDownloaded;
    }
    // 已安装但清单版本更新 → UpdateAvailable（UI 显示「可更新」）。
    if (record->status == ModelStatus::Installed) {
        const ModelInfo* info = findBuiltinModel(modelId);
        if (info != nullptr && !info->version.empty() && !record->version.empty()) {
            if (compareVersions(record->version, info->version) < 0) {
                return ModelStatus::UpdateAvailable;
            }
        }
    }
    return record->status;
}

const ModelRecord* ModelStore::recordOf(const std::string& modelId) const { return find(modelId); }

// =============================================================================
// 完整性校验与加密存储
// =============================================================================

ModelVerifyResult verifyModelPayload(const ModelInfo& info,
                                     const std::vector<std::uint8_t>& ciphertext,
                                     const std::string& expectedSha256Hex) {
    ModelVerifyResult result;
    result.sizeBytes = static_cast<std::int64_t>(ciphertext.size());

    // 体积校验分两种语义（见 ModelInfo::sizeExact）：
    //  · sizeExact = true  → 服务端下发的精确值，逐字节比对；
    //  · sizeExact = false → 内置目录里的参考体积，仅做合理性下限校验。
    //    同一能力可换不同量化版本（fp32/int8），体积差异可达数倍，
    //    完整性由下方 SHA-256 保证。
    if (info.sizeBytes > 0) {
        result.sizeMatch = info.sizeExact
            ? result.sizeBytes == info.sizeBytes
            : result.sizeBytes > 0;
    } else {
        result.sizeMatch = result.sizeBytes > 0;
    }

    std::uint8_t digest[kSha256DigestSize];
    sha256(ciphertext.data(), ciphertext.size(), digest);
    const std::string actual = sha256Hex(digest);
    std::uint8_t expected[kSha256DigestSize];
    // 期望摘要缺失或非法 → fail-closed（不得视为通过）。
    if (!sha256FromHex(expectedSha256Hex.c_str(), expected)) {
        result.ok = false;
        result.digestMatch = false;
        result.message = "缺少有效的完整性校验值，已拒绝安装";
        return result;
    }
    result.digestMatch = constantTimeEquals(digest, expected, kSha256DigestSize);
    result.ok = result.digestMatch && result.sizeMatch;

    if (result.ok) {
        result.message = "完整性校验通过";
    } else if (!result.sizeMatch) {
        result.message = "文件大小异常（参考 " + formatBytesText(info.sizeBytes) + "，实际 " +
                         formatBytesText(result.sizeBytes) + "）";
    } else {
        result.message = "摘要校验失败，文件可能已损坏，请重新下载";
    }
    return result;
}

std::vector<std::uint8_t> encryptModelPayload(const std::uint8_t key[kAes256KeySize],
                                              const std::string& modelId,
                                              const std::string& version,
                                              const std::vector<std::uint8_t>& plaintext) {
    if (key == nullptr || modelId.empty() || version.empty()) {
        return {};
    }
    std::uint8_t counter[kAesCtrCounterSize];
    deriveModelCounter(modelId, version, counter);
    return aes256CtrCrypt(key, counter, plaintext);
}

std::vector<std::uint8_t> decryptModelPayload(const std::uint8_t key[kAes256KeySize],
                                              const std::string& modelId,
                                              const std::string& version,
                                              const std::vector<std::uint8_t>& ciphertext) {
    return encryptModelPayload(key, modelId, version, ciphertext);  // CTR 对称
}

std::vector<std::uint8_t> decryptModelPayloadAt(const std::uint8_t key[kAes256KeySize],
                                                const std::string& modelId,
                                                const std::string& version,
                                                std::uint64_t offset,
                                                const std::vector<std::uint8_t>& ciphertext) {
    if (key == nullptr || modelId.empty() || version.empty()) {
        return {};
    }
    std::uint8_t counter[kAesCtrCounterSize];
    deriveModelCounter(modelId, version, counter);
    return aes256CtrCryptAtOffset(key, counter, offset, ciphertext);
}

// =============================================================================
// 存储统计
// =============================================================================

bool ModelStorageStats::hasRoomFor(std::int64_t requiredBytes, double safetyFactor) const {
    if (requiredBytes <= 0) {
        return true;
    }
    const double factor = safetyFactor > 0.0 ? safetyFactor : 1.0;
    const double needed = static_cast<double>(requiredBytes) * factor;
    return static_cast<double>(deviceFreeBytes) >= needed;
}

std::string ModelStorageStats::usageText() const {
    return "可用 " + formatBytesText(deviceFreeBytes) + " / 总计 " +
           formatBytesText(deviceTotalBytes);
}

std::string ModelStorageStats::modelText() const {
    return "模型占用 " + formatBytesText(modelBytes);
}

ModelStorageStats computeModelStorage(const ModelStore& store, std::int64_t deviceTotalBytes,
                                      std::int64_t deviceFreeBytes) {
    ModelStorageStats stats;
    stats.deviceTotalBytes = std::max<std::int64_t>(0, deviceTotalBytes);
    stats.deviceFreeBytes = std::max<std::int64_t>(0, deviceFreeBytes);
    stats.modelBytes = store.totalSizeBytes();
    stats.installedCount = store.installedCount();
    stats.corruptCount = store.corruptCount();
    return stats;
}

std::string formatBytesText(std::int64_t bytes) { return bytesToText(bytes); }

// =============================================================================
// 持久化
// =============================================================================

std::string saveModelStoreToJson(const ModelStore& store) {
    JsonValue root = JsonValue::object();
    root.set("schema", JsonValue::integer(1));
    JsonValue records = JsonValue::array();
    for (const auto& record : store.records) {
        JsonValue item = JsonValue::object();
        item.set("id", JsonValue::string(record.modelId));
        if (!record.version.empty()) {
            item.set("version", JsonValue::string(record.version));
        }
        if (!record.path.empty()) {
            item.set("path", JsonValue::string(record.path));
        }
        item.set("size", JsonValue::integer(record.sizeBytes));
        if (!record.sha256.empty()) {
            item.set("sha256", JsonValue::string(record.sha256));
        }
        if (record.installedAtUnix > 0) {
            item.set("installedAt", JsonValue::integer(record.installedAtUnix));
        }
        item.set("status", JsonValue::string(modelStatusName(record.status)));
        if (!record.note.empty()) {
            item.set("note", JsonValue::string(record.note));
        }
        records.push(std::move(item));
    }
    root.set("records", std::move(records));
    return toJsonString(root, true);
}

bool loadModelStoreFromJson(const std::string& text, ModelStore& out, std::string* error) {
    out.clear();
    JsonValue root;
    JsonParseError parseError;
    if (!parseJson(text, root, parseError)) {
        if (error != nullptr) {
            *error = "JSON 解析失败：" + parseError.message;
        }
        return false;
    }
    if (!root.isObject()) {
        if (error != nullptr) {
            *error = "模型记录表根节点必须是对象";
        }
        return false;
    }
    const JsonValue& records = root.get("records");
    if (!records.isArray()) {
        // 空表是合法状态（首次使用）。
        return true;
    }
    int skipped = 0;
    for (std::size_t i = 0; i < records.size(); ++i) {
        const JsonValue& item = records.at(i);
        if (!item.isObject()) {
            ++skipped;
            continue;
        }
        ModelRecord record;
        record.modelId = item.get("id").asString();
        record.version = item.get("version").asString();
        record.path = item.get("path").asString();
        record.sizeBytes = item.get("size").asInteger();
        record.sha256 = item.get("sha256").asString();
        record.installedAtUnix = item.get("installedAt").asInteger();
        ModelStatus status = ModelStatus::Installed;
        const std::string statusText = item.get("status").asString();
        if (!modelStatusFromString(statusText.c_str(), status)) {
            status = ModelStatus::Installed;
        }
        // 运行态不算持久态：下载中/校验中恢复为「损坏/未下载」由平台层重判定。
        if (status == ModelStatus::Downloading || status == ModelStatus::Verifying) {
            status = ModelStatus::Corrupt;
        }
        record.status = status;
        record.note = item.get("note").asString();

        if (record.modelId.empty() || record.sizeBytes < 0) {
            ++skipped;  // 非法记录跳过（不阻断其余记录）
            continue;
        }
        out.upsert(std::move(record));
    }
    if (error != nullptr) {
        *error = skipped > 0 ? ("已跳过 " + std::to_string(skipped) + " 条非法记录") : "";
    }
    return true;
}

}  // namespace core
}  // namespace nairoclip
