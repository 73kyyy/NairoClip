#include "nairoclip/core/ai_task.h"

#include <algorithm>
#include <string>

namespace nairoclip {
namespace core {

const char* aiFeatureName(AiFeatureType feature) {
    switch (feature) {
        case AiFeatureType::None: return "none";
        case AiFeatureType::Matting: return "matting";
        case AiFeatureType::FrameInterpolation: return "frame_interpolation";
        case AiFeatureType::SuperResolution: return "super_resolution";
        case AiFeatureType::StemSeparation: return "stem_separation";
        case AiFeatureType::SubtitleTranslate: return "subtitle_translate";
        case AiFeatureType::Tts: return "tts";
        case AiFeatureType::CameraTracking: return "camera_tracking";
        case AiFeatureType::DepthMap: return "depth_map";
        case AiFeatureType::ReferenceEdit: return "reference_edit";
        case AiFeatureType::SpeechToSubtitle: return "speech_to_subtitle";
        case AiFeatureType::AudioDenoise: return "audio_denoise";
        case AiFeatureType::Ocr: return "ocr";
        case AiFeatureType::ObjectSegmentation: return "object_segmentation";
        case AiFeatureType::PointTracking: return "point_tracking";
        case AiFeatureType::ObjectDetection: return "object_detection";
        case AiFeatureType::VideoSuperResolution: return "video_super_resolution";
        case AiFeatureType::AiColorGrading: return "ai_color_grading";
        case AiFeatureType::MotionCompensation: return "motion_compensation";
        case AiFeatureType::ImageDenoise: return "image_denoise";
        case AiFeatureType::VideoDenoise: return "video_denoise";
    }
    return "none";
}

const char* aiFeatureDisplayName(AiFeatureType feature) {
    switch (feature) {
        case AiFeatureType::None: return "无";
        case AiFeatureType::Matting: return "智能抠像";
        case AiFeatureType::FrameInterpolation: return "光流补帧";
        case AiFeatureType::SuperResolution: return "超分辨率";
        case AiFeatureType::StemSeparation: return "人声分离";
        case AiFeatureType::SubtitleTranslate: return "字幕翻译";
        case AiFeatureType::Tts: return "文本转语音";
        case AiFeatureType::CameraTracking: return "镜头追踪";
        case AiFeatureType::DepthMap: return "深度图";
        case AiFeatureType::ReferenceEdit: return "参考仿剪";
        case AiFeatureType::SpeechToSubtitle: return "识别字幕";
        case AiFeatureType::AudioDenoise: return "音频降噪";
        case AiFeatureType::Ocr: return "文字识别";
        case AiFeatureType::ObjectSegmentation: return "视频对象分割";
        case AiFeatureType::PointTracking: return "多点跟踪";
        case AiFeatureType::ObjectDetection: return "目标检测";
        case AiFeatureType::VideoSuperResolution: return "视频时序超分";
        case AiFeatureType::AiColorGrading: return "AI 智能调色";
        case AiFeatureType::MotionCompensation: return "AI 运动补偿";
        case AiFeatureType::ImageDenoise: return "图片降噪";
        case AiFeatureType::VideoDenoise: return "视频降噪";
    }
    return "无";
}

bool aiFeatureFromString(const char* text, AiFeatureType& out) {
    if (text == nullptr) {
        return false;
    }
    std::string s(text);
    for (auto& c : s) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    for (int i = 0; i <= 20; ++i) {
        const auto feature = static_cast<AiFeatureType>(i);
        if (s == aiFeatureName(feature)) {
            out = feature;
            return true;
        }
    }
    // 常见别名
    if (s == "interpolation") { out = AiFeatureType::FrameInterpolation; return true; }
    if (s == "superres" || s == "upscale") { out = AiFeatureType::SuperResolution; return true; }
    if (s == "vocal_separation" || s == "stem_sep") { out = AiFeatureType::StemSeparation; return true; }
    if (s == "translate") { out = AiFeatureType::SubtitleTranslate; return true; }
    if (s == "tracking") { out = AiFeatureType::CameraTracking; return true; }
    if (s == "depth") { out = AiFeatureType::DepthMap; return true; }
    if (s == "reference" || s == "smart_edit") { out = AiFeatureType::ReferenceEdit; return true; }
    if (s == "whisper" || s == "qwen3_asr" || s == "asr" || s == "subtitle") { out = AiFeatureType::SpeechToSubtitle; return true; }
    return false;
}

bool aiFeatureFromInt(int value, AiFeatureType& out) {
    if (value < 0 || value > 20) {
        return false;
    }
    out = static_cast<AiFeatureType>(value);
    return true;
}

bool aiFeatureCandidateModelIds(AiFeatureType feature,
                                std::vector<std::string>& outputModelIds) {
    outputModelIds.clear();
    switch (feature) {
        case AiFeatureType::SuperResolution:
        case AiFeatureType::VideoSuperResolution:
            outputModelIds.emplace_back("nerve_2x4x_fp16");
            return true;
        case AiFeatureType::ImageDenoise:
        case AiFeatureType::VideoDenoise:
            outputModelIds.emplace_back("gaterv3_restore_fp16");
            return true;
        case AiFeatureType::AudioDenoise:
            outputModelIds.emplace_back("bsrnn_urgent25_commercial_fp16");
            return true;
        case AiFeatureType::Ocr:
            outputModelIds.emplace_back("pp_ocrv6_small_fp16");
            return true;
        case AiFeatureType::Matting:
            outputModelIds.emplace_back("david_base_soft_foreground_fp16");
            return true;
        case AiFeatureType::DepthMap:
            outputModelIds.emplace_back("david_base_relative_depth_fp16");
            return true;
        case AiFeatureType::SpeechToSubtitle:
            outputModelIds.emplace_back("qwen3_asr_06b_q8_0");
            return true;
        // Classical KLT and ORB-SfM-PnP are implemented without model files.
        // Legacy/out-of-scope capabilities remain ABI-compatible but have no candidate.
        case AiFeatureType::FrameInterpolation:
        case AiFeatureType::StemSeparation:
        case AiFeatureType::SubtitleTranslate:
        case AiFeatureType::Tts:
        case AiFeatureType::CameraTracking:
        case AiFeatureType::ReferenceEdit:
        case AiFeatureType::ObjectSegmentation:
        case AiFeatureType::PointTracking:
        case AiFeatureType::ObjectDetection:
        case AiFeatureType::AiColorGrading:
        case AiFeatureType::MotionCompensation:
        case AiFeatureType::None:
            return false;
    }
    return false;
}

bool aiFeatureRequiresNetwork(AiFeatureType feature) {
    // This reports feature-specific cloud inference only. The app still requires
    // a live server-validated authorization session for all features, including local models.
    switch (feature) {
        case AiFeatureType::SubtitleTranslate:
        case AiFeatureType::Tts:
        case AiFeatureType::ReferenceEdit:
            return true;
        case AiFeatureType::Matting:
        case AiFeatureType::FrameInterpolation:
        case AiFeatureType::SuperResolution:
        case AiFeatureType::StemSeparation:
        case AiFeatureType::CameraTracking:
        case AiFeatureType::DepthMap:
        case AiFeatureType::SpeechToSubtitle:
        case AiFeatureType::AudioDenoise:
        case AiFeatureType::Ocr:
        case AiFeatureType::ObjectSegmentation:
        case AiFeatureType::PointTracking:
        case AiFeatureType::ObjectDetection:
        case AiFeatureType::VideoSuperResolution:
        case AiFeatureType::AiColorGrading:
        case AiFeatureType::MotionCompensation:
        case AiFeatureType::ImageDenoise:
        case AiFeatureType::VideoDenoise:
        case AiFeatureType::None:
            return false;
    }
    return false;
}

bool aiFeatureCountsTowardUndo(AiFeatureType feature) {
    // 文档 Part 6 第 43 节：AI 处理计入撤销栈；**参考仿剪除外**（备份草稿）。
    return feature != AiFeatureType::ReferenceEdit;
}

const char* aiTaskStateName(AiTaskState state) {
    switch (state) {
        case AiTaskState::Idle: return "idle";
        case AiTaskState::Running: return "running";
        case AiTaskState::Succeeded: return "succeeded";
        case AiTaskState::Failed: return "failed";
        case AiTaskState::Cancelled: return "cancelled";
    }
    return "idle";
}

bool AiTaskRunner::begin(AiFeatureType feature, std::uint64_t targetId,
                         std::string* outputFailure) {
    contract::TaskConfig config;  // 默认心跳 60s、总超时不限
    return beginEx(feature, targetId, config, 0, outputFailure);
}

bool AiTaskRunner::beginEx(AiFeatureType feature, std::uint64_t targetId,
                           const contract::TaskConfig& config, std::int64_t nowMs,
                           std::string* outputFailure) {
    if (feature == AiFeatureType::None) {
        if (outputFailure != nullptr) *outputFailure = "未指定 AI 功能类型";
        return false;
    }
    // 单活动任务约束（文档 Part 4 自查规则第 4 项）：
    // 以 Registry 中的运行态为准，而不是本类的私有字段。
    if (!taskId_.empty()) {
        const contract::TaskInfo* cur = registry_.find(taskId_);
        if (cur != nullptr && (cur->state == contract::TaskState::Running ||
                               cur->state == contract::TaskState::CancelRequested)) {
            if (outputFailure != nullptr) {
                *outputFailure = std::string(aiFeatureDisplayName(feature_)) + "处理中，请稍候";
            }
            return false;
        }
    }
    const std::string kind = std::string("ai.") + aiFeatureName(feature);
    const std::string id = registry_.createEx(kind, config, nowMs);
    if (id.empty()) {
        if (outputFailure != nullptr) *outputFailure = "任务类型非法";
        return false;
    }
    registry_.start(id, nowMs);
    taskId_ = id;
    feature_ = feature;
    targetId_ = targetId;
    return true;
}

bool AiTaskRunner::setProgress(double progress, const std::string& stageNote,
                               std::int64_t nowMs) {
    if (taskId_.empty()) return false;
    return registry_.heartbeat(taskId_, progress, stageNote, nowMs);
}

bool AiTaskRunner::succeed(const std::string& resultPayload) {
    if (taskId_.empty()) return false;
    const std::string kind = std::string("ai.") + aiFeatureName(feature_) + ".result";
    return registry_.completeWithResult(taskId_, kind, resultPayload, 0);
}

bool AiTaskRunner::fail(const std::string& reason, bool retryable) {
    if (taskId_.empty()) return false;
    // 文档第 30.3 节：禁止无提示卡死——原因必须非空
    const std::string text = reason.empty()
                                 ? std::string("处理过程中出现未知错误（")
                                       .append(aiFeatureDisplayName(feature_))
                                       .append("）")
                                 : reason;
    return registry_.fail(taskId_, text, retryable);
}

bool AiTaskRunner::cancel() {
    if (taskId_.empty()) return false;
    return registry_.cancel(taskId_);
}

bool AiTaskRunner::confirmCancel() {
    if (taskId_.empty()) return false;
    return registry_.acknowledgeCancel(taskId_);
}

void AiTaskRunner::reset() {
    if (!taskId_.empty()) registry_.remove(taskId_);
    taskId_.clear();
    feature_ = AiFeatureType::None;
    targetId_ = 0;
}

AiTask AiTaskRunner::task() const {
    AiTask view;
    if (taskId_.empty()) return view;
    const contract::TaskInfo* info = registry_.find(taskId_);
    if (info == nullptr) return view;
    view.feature = feature_;
    view.targetId = targetId_;
    view.progress = info->progress;
    view.stageNote = info->stageNote;
    view.resultPayload = info->resultPayload;
    view.retryable = info->retryable;
    view.failureReason = info->error;
    view.cancelRequested = info->cancelRequested;
    switch (info->state) {
        case contract::TaskState::Queued:
            view.state = AiTaskState::Idle;
            break;
        case contract::TaskState::Running:
            view.state = AiTaskState::Running;
            break;
        case contract::TaskState::Completed:
            view.state = AiTaskState::Succeeded;
            break;
        case contract::TaskState::Failed:
            view.state = AiTaskState::Failed;
            break;
        case contract::TaskState::Cancelled:
            view.state = AiTaskState::Cancelled;
            break;
        case contract::TaskState::CancelRequested:
            // 关键：取消请求 ≠ 已取消。底层可能仍在跑，对外仍是 Running。
            view.state = AiTaskState::Running;
            break;
    }
    return view;
}

bool AiTaskRunner::active() const {
    if (taskId_.empty()) return false;
    const contract::TaskInfo* info = registry_.find(taskId_);
    return info != nullptr && info->state == contract::TaskState::Running;
}

std::string AiTaskRunner::failureText() const {
    const AiTask t = task();
    const std::string name = aiFeatureDisplayName(t.feature);
    if (t.state == AiTaskState::Failed) {
        if (!t.failureReason.empty()) {
            return name + "处理失败：" + t.failureReason;
        }
        return name + "处理未能完成，请重试";
    }
    return std::string();
}

}  // namespace core
}  // namespace nairoclip
