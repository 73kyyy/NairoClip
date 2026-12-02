#include "nairoclip/core/capi.h"
#include "nairoclip/core/canvas.h"
#include "nairoclip/core/contract/dispatch.h"
#include "nairoclip/core/contract/event.h"
#include "nairoclip/core/crash_handler.h"
#include "nairoclip/core/xform.h"

#include "nairoclip/core/chapter.h"
#include "nairoclip/core/editor.h"
#include "nairoclip/core/effects.h"
#include "nairoclip/core/entitlement.h"
#include "nairoclip/core/frame_fit.h"
#include "nairoclip/core/ai_check.h"
#include "nairoclip/core/ai_marking.h"
#include "nairoclip/core/auto_edit.h"
#include "nairoclip/core/ref_style_analyzer.h"
#include "nairoclip/core/export_queue.h"
#include "nairoclip/core/heartbeat.h"
#include "nairoclip/core/invisible_watermark.h"
#include "nairoclip/core/media_offline.h"
#include "nairoclip/core/smart_movie.h"
#include "nairoclip/core/crypto.h"
#include "nairoclip/core/transition.h"
#include "nairoclip/core/track.h"
#include "nairoclip/core/json.h"
#include "nairoclip/core/export_preset.h"
#include "nairoclip/core/mask.h"
#include "nairoclip/core/chroma_key.h"
#include "nairoclip/core/lut.h"
#include "nairoclip/core/perf_probe.h"
#include "nairoclip/core/speech_cut.h"
#include "nairoclip/core/proxy.h"
#include "nairoclip/core/model_manager.h"
#include "nairoclip/core/serialization.h"
#include "nairoclip/core/preview.h"
#include "nairoclip/core/thumbnail.h"
#include "nairoclip/core/waveform.h"
#include "nairoclip/core/scene_detect.h"
#include "nairoclip/core/beat_detect.h"
#include "nairoclip/core/speed_curve.h"
#include "nairoclip/core/commands.h"
#include "nairoclip/core/filters.h"
#include "nairoclip/core/ai_task.h"
#include "nairoclip/core/ai_engine.h"
#include "nairoclip/core/background_fill.h"
#include "nairoclip/core/depth_ai.h"
#include "nairoclip/core/matting_ai.h"
#include "nairoclip/core/speech_ai.h"
#include "nairoclip/core/super_res_ai.h"
#include "nairoclip/core/stem_ai.h"
#include "nairoclip/core/interpolation_ai.h"
#include "nairoclip/core/translate_ai.h"
#include "nairoclip/core/person_effects.h"
#include "nairoclip/core/template_apply.h"
#include "nairoclip/core/export_plan.h"
#include "nairoclip/core/template_fill.h"

#ifdef NAIROCLIP_HAS_FFMPEG
/* 提取音频用裸 avformat 做 remux（流复制），而 media_ffmpeg.h 只对外暴露
   reader/writer 的封装、不导出 avformat 类型，所以这里单独包含。 */
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
}

#include "nairoclip/core/export_runner.h"
#include "nairoclip/core/media_ffmpeg.h"
#include "nairoclip/core/media_ffmpeg_writer.h"
#endif

#include <cstring>
#include <cstdio>   // std::remove（nc_extract_audio 清理半成品时用）
#include <cstdlib>
#include <ctime>
#include <algorithm>
#include <limits>
#include <cmath>
#include <fstream>
#include <new>
#include <vector>
#include <atomic>
#include <mutex>

#ifdef NAIROCLIP_HAS_FFMPEG
// POSIX 目录列举（自动扫描查找重链候选；仅 FFmpeg 构建下使用）
#include <dirent.h>
#endif
#include <string>

using namespace nairoclip::core;

// 独立于编辑器句柄的语音识别会话。取消标志/进度可由 UI 线程无锁读取。
struct NcSpeechSession {
    nairoclip::core::SpeechRecognizer recognizer;
    mutable std::mutex mutex;
    std::atomic<bool> busy{false};
    std::atomic<bool> cancelRequested{false};
    std::atomic<int32_t> state{0};
    std::atomic<double> progress{0.0};
    std::string lastError;
};

// 不透明句柄的真实定义。
struct NcEditor {
    Project project;
    TimelineEditor* editor;  // 堆分配（依赖 project 引用，必须在 project 之后构造）
    /// 会员权益快照（账号级状态；由平台层在服务端校验后经
    /// nc_set_entitlement 更新；默认 Free = fail-closed）。
    Entitlement entitlement;
    /// 代理设置（平台层持久化；默认自动 + 1/2 分辨率）。
    ProxySettings proxySettings;
    /// 章节检测缓存（nc_chapter_detect 结果；nc_chapter_apply 落盘消费）。
    /// 保持「检测 → 预览 → 落盘」两段式，UI 可先展示再决定是否应用。
    ChapterDetectResult chapterCache;
    /// 检测配置（与 chapterCache 配套；标题前缀等）。
    ChapterDetectConfig chapterConfig;
    /// 导出队列（文档第 6 部分「二、导出队列管理」；运行时状态）。
    ExportQueue exportQueue;
    /// 最近一次离线扫描报告（nc_media_apply_offline_flags 消费）。
    OfflineScanReport offlineReport;
    /// 隐形水印导出配置（nc_watermark_set_export 设置；nc_export_run 消费）。
    InvisibleWatermarkSpec invisibleWatermark;
    /// 契约层事件总线（P1）：命令成功后发布 timeline.changed。
    contract::EventBus eventBus;
    /// 契约层命令分发器（P1）：把 CommandRequest 信封翻译成真实编辑调用。
    /// 必须在 editor 之后构造（持有 editor 引用）。
    contract::CommandDispatcher* dispatcher = nullptr;
    /// 会员心跳状态机（文档第 8 部分五；平台层驱动）。
    HeartbeatState heartbeat;
    /// AI 任务状态机（文档 Part 4 各 AI 功能的统一任务契约）。
    AiTaskRunner aiTask;
    /// AI 真实推理会话（深度图 / 人像抠像 / 语音识别；按需加载）。
    std::unique_ptr<DepthEstimator> depthEstimator;
    std::unique_ptr<MattingEstimator> mattingEstimator;
    std::unique_ptr<SpeechRecognizer> speechRecognizer;
    std::unique_ptr<SuperResEstimator> superResEstimator;
    std::unique_ptr<Translator> translator;
    /* 人声分离 / 光流补帧（§AI 能力对齐）。
       之前这两个模块有完整实现（stem_ai.cpp / interpolation_ai.cpp）
       却没有 C ABI，也没有 editor 成员 —— 于是「有代码、能单测、
       产品里点不到」，等于不可用。 */
    std::unique_ptr<StemSeparator> stemSeparator;
    std::unique_ptr<InterpolationEngine> interpolationEngine;
    /// 预览渲染器缓存（nc_preview_render；编辑操作后失效重建）。
    std::unique_ptr<PreviewRenderer> previewRenderer;
    /* S1-1：平台层配置的预览缓存参数必须**跨渲染器重建**保持有效。
       背景：nc_project_load 会 previewRenderer.reset() 后由 prewarm 重建渲染器
       （修复换工程复用旧解码器的缺陷）。而 nc_preview_set_cache_budget /
       nc_preview_set_cache_scale 原本只把值写进 renderer 对象本身 ——
       Android 在 bindInstance 时按设备内存算好预算设置一次（MainActivity
       注释：「运行中不需要改」），渲染器一重建就会退回默认 96MB / 1.0，
       低端机预算被放大、高端机被缩小。
       因此把这两项**同时**记在 NcEditor 上，重建时重新应用。 */
    std::size_t previewCacheBudgetBytes = PreviewRenderer::kFrameCacheBudgetBytes;
    double previewCacheScale = 1.0;
    /// 预览缓存有效性签名（编辑历史数 + 载入代次 + 直接修改代次 + 画布）。
    /// 说明：所有片段级编辑经编辑栈（undoCount 变化）；画布/轨道标志等
    /// 直接修改经 directEditCount 记账；nc_project_load 递增 loadCount。
    std::uint64_t previewSignature = 0;
    std::uint64_t loadCount = 0;        ///< 工程载入代次
    std::uint64_t directEditCount = 0;  ///< 绕过编辑栈的直接修改代次
    /// 缩略图缓存尺寸（nc_thumbnail_generate 后可用）。
    int thumbnailWidth = 0;
    int thumbnailHeight = 0;
    /// 波形缓存（nc_waveform_generate 生成；逐桶读取）。
    Waveform waveformCache;
    /// 预览渲染器专用读取器工厂（仅 FFmpeg 构建下可用）。
    std::unique_ptr<MediaReaderFactory> previewFactory;
};

/// 播放快照独立拥有其 Project / ExportPlan，不持有 NcEditor、TimelineEditor
/// 或 EditorLifetime 资源；销毁编辑器不会使此句柄失效。
struct NcPlaybackSnapshot {
    PlaybackSnapshot value;
};

namespace {

class SpeechSourceReader final : public MediaReader {
public:
    Result open(const std::string& path) override {
        close();
        const Result pcm = wav_.open(path);
        if (pcm.isOk()) {
            useWav_ = true;
            return pcm;
        }
#ifdef NAIROCLIP_HAS_FFMPEG
        const Result systemMedia = ffmpeg_.open(path);
        if (systemMedia.isOk()) {
            if (!ffmpeg_.probe().hasAudioStream) {
                ffmpeg_.close();
                return Result::fail(ErrorCode::NotFound, "素材没有音频流。");
            }
            if (!ffmpeg_.probe().audioDecoderAvailable) {
                ffmpeg_.close();
                return Result::fail(
                    ErrorCode::Unsupported,
                    "当前平台没有可用的系统音频解码器；未使用应用自带软件解码回退。");
            }
            useWav_ = false;
            return systemMedia;
        }
        return systemMedia;
#else
        return pcm;
#endif
    }
    void close() override {
        wav_.close();
#ifdef NAIROCLIP_HAS_FFMPEG
        ffmpeg_.close();
#endif
        useWav_ = false;
    }
    bool isOpen() const override {
        if (useWav_) return wav_.isOpen();
#ifdef NAIROCLIP_HAS_FFMPEG
        return ffmpeg_.isOpen();
#else
        return false;
#endif
    }
    const MediaProbeResult& probe() const override {
        if (useWav_) return wav_.probe();
#ifdef NAIROCLIP_HAS_FFMPEG
        return ffmpeg_.probe();
#else
        return wav_.probe();
#endif
    }
    Result seek(const Time& time) override {
        if (useWav_) return wav_.seek(time);
#ifdef NAIROCLIP_HAS_FFMPEG
        return ffmpeg_.seek(time);
#else
        return Result::fail(ErrorCode::Unsupported, "当前构建没有系统压缩媒体 reader");
#endif
    }
    bool readVideoFrame(VideoFrame& out) override {
        if (useWav_) return wav_.readVideoFrame(out);
#ifdef NAIROCLIP_HAS_FFMPEG
        return ffmpeg_.readVideoFrame(out);
#else
        (void)out;
        return false;
#endif
    }
    bool readAudioBlock(AudioBlock& out) override {
        if (useWav_) return wav_.readAudioBlock(out);
#ifdef NAIROCLIP_HAS_FFMPEG
        return ffmpeg_.readAudioBlock(out);
#else
        (void)out;
        return false;
#endif
    }
    void suggestSequential(const SequentialHint& hint) override {
        if (useWav_) wav_.suggestSequential(hint);
#ifdef NAIROCLIP_HAS_FFMPEG
        else ffmpeg_.suggestSequential(hint);
#else
        (void)hint;
#endif
    }

private:
    WavPcmReader wav_;
#ifdef NAIROCLIP_HAS_FFMPEG
    FFmpegMediaReader ffmpeg_;
#endif
    bool useWav_ = false;
};

class SpeechSourceReaderFactory final : public MediaReaderFactory {
public:
    std::unique_ptr<MediaReader> create() override {
        return std::make_unique<SpeechSourceReader>();
    }
};

char* dupString(const std::string& text) {
    char* out = new (std::nothrow) char[text.size() + 1];
    if (out == nullptr) {
        return nullptr;
    }
    std::memcpy(out, text.c_str(), text.size() + 1);
    return out;
}

// =============================================================================
// 失败原因记录（B0-3）
// =============================================================================
// 为什么不给 286 个 `int32_t` 函数都加 `char** out_error`：
//   1. 会改变全部函数签名 → 破坏已发布的 NC_ABI_VERSION 1，所有平台层与
//      测试都要改；而其中 259 个返回点只是「句柄/参数为空」，为这类错误
//      强制每个 getter 多一个出参，调用方负担远大于收益；
//   2. 头文件已约定「单个 editor 句柄不允许多线程并发调用，由平台层串行化」，
//      因此一个**线程局部**的失败原因槽位在契约内是安全的。
//
// 用法：调用返回非 NC_OK 后，调 `nc_last_error()` 取原因（指针在下次失败或
// 线程结束前有效，**无需释放**，与 nc_free_string 的语义不同）。
//
// 覆盖范围：所有走 `fail(...)` 或 `failNc(...)` 的返回路径。
// 仍有少数函数直接 `return NC_ERROR_X;`，它们会保留上一次的原因——因此
// 每次进入失败路径都会覆写，不会读到更早的陈旧信息（见 failNc 的清空逻辑）。
thread_local std::string g_lastError;

int32_t failNc(int32_t code, const std::string& message) {
    g_lastError = message;
    return code;
}

int32_t failNc(int32_t code, const char* message) {
    g_lastError = (message != nullptr) ? message : "";
    return code;
}


int32_t toNcError(ErrorCode code) {
    switch (code) {
        case ErrorCode::Ok: return NC_OK;
        case ErrorCode::InvalidArgument: return NC_ERROR_INVALID_ARGUMENT;
        case ErrorCode::NotFound: return NC_ERROR_NOT_FOUND;
        case ErrorCode::Overlap: return NC_ERROR_OVERLAP;
        case ErrorCode::OutOfRange: return NC_ERROR_OUT_OF_RANGE;
        case ErrorCode::Locked: return NC_ERROR_LOCKED;
        case ErrorCode::Unsupported: return NC_ERROR_UNSUPPORTED;
        case ErrorCode::Internal: return NC_ERROR_INTERNAL;
        case ErrorCode::Cancelled: return NC_ERROR_CANCELLED;
        case ErrorCode::Conflict: return NC_ERROR_REVISION_CONFLICT;
    }
    return NC_ERROR_INTERNAL;
}

/// 转发 core::Result 并保留其 message（B0-3）。
/// 原 `toNcError(code)` 只取错误码，把 `Result::message` 丢了——上层只能看到
/// 一个整数，用户看到的是「操作失败」。
int32_t failResult(const Result& result) {
    return failNc(toNcError(result.code), result.message);
}

/// 转发 core::Result，但**成功时不覆盖 g_lastError**。
///
/// 为什么不能直接用 failResult：`failNc` 无条件写 g_lastError，
/// 于是 `failResult(Result::ok())` 会把上一次的失败原因清成空串。
/// 既有契约（test_capi_errors.cpp:SuccessDoesNotClearPreviousError）明确要求
/// 「成功调用不得清除上一次的失败原因」——调用方常写成
/// 「先调 A 拿结果，失败再调 B 取详情」，B 成功就清空会让 A 的原因丢失。
///
/// 因此凡是「以前直接 return NC_OK」的入口改走 Command 后，
/// 必须用本函数而不是 failResult。
int32_t applyResultKeepingLastError(const Result& result) {
    if (result.isOk()) {
        return NC_OK;
    }
    return failNc(toNcError(result.code), result.message);
}

void setDetail(char** detail, const std::string& message) {
    if (detail != nullptr) {
        *detail = dupString(message);
    }
}

}  // namespace

extern "C" {

int32_t nc_abi_version(void) { return NC_ABI_VERSION; }

NcEditor* nc_editor_create(void) {
    NcEditor* handle = new (std::nothrow) NcEditor();
    if (handle == nullptr) {
        return nullptr;
    }
    handle->editor = new (std::nothrow) TimelineEditor(handle->project);
    if (handle->editor == nullptr) {
        delete handle;
        return nullptr;
    }
    handle->dispatcher = new (std::nothrow)
        contract::CommandDispatcher(*handle->editor, handle->eventBus);
    if (handle->dispatcher == nullptr) {
        delete handle->editor;
        delete handle;
        return nullptr;
    }
    // 默认创建一条视频轨与主序列，保证开箱即可编辑。
    Sequence seq;
    seq.id = SequenceId{handle->project.ids.next()};
    handle->project.sequences.push_back(seq);
    /* 事件总线接线（B1 补充）：让 TimelineEditor::commit() 成为**唯一**事件源。
       以前只有 CommandDispatcher 发事件，旧 C ABI 入口不发 —— 同一变更
       因入口不同而行为不一致。
       同时给 Project 一个有效 id：EventEnvelope 要求 projectId 非 0，
       而 Project 默认 id 为 0（无效），会导致事件被 publish 静默拒绝。
       这里固定用 1 且**不消耗** IdAllocator，避免打乱既有内容 id 序列。 */
    handle->project.id = ProjectId{1};
    handle->editor->setEventBus(&handle->eventBus);
#ifdef NAIROCLIP_HAS_FFMPEG
    // 预览渲染器读取器工厂（FFmpeg 构建下启用真实解码预览）
    handle->previewFactory = std::make_unique<FFmpegReaderFactory>();
#endif
    return handle;
}

void nc_editor_destroy(NcEditor* editor) {
    if (editor == nullptr) {
        return;
    }
    delete editor->dispatcher;
    delete editor->editor;
    delete editor;
}

// ---------------------------------------------------------------------------
// 契约层统一命令入口（P1 纵向切片）
// ---------------------------------------------------------------------------
// 输入：CommandRequest 的 JSON 表示（07 §4 八字段）
// 输出：CommandResult 的 JSON 表示（需 nc_free_string）
//
// 为什么走 JSON 而不是新增一堆扁平参数：
//   信封是版本化对象（payload 可独立演进），扁平参数每次加字段都要改 ABI；
//   且所有语言侧（Kotlin/Swift/JS）都天然能构造 JSON。
// 失败语义：解析失败或 envelope 非法时**也返回 JSON**（status=rejected + error），
//   只有 out 指针分配失败才返回 NULL —— 调用方永远能读到结构化原因。
char* nc_apply_command(NcEditor* editor, const char* request_json) {
    if (editor == nullptr || request_json == nullptr || editor->dispatcher == nullptr) {
        return nullptr;
    }
    JsonValue parsed;
    JsonParseError parseError;
    if (!parseJson(request_json, parsed, parseError)) {
        contract::CommandResult bad;
        bad.status = contract::CommandStatus::Rejected;
        bad.error = contract::makeError(contract::ErrorDomain::Project, "INVALID_PAYLOAD",
                                        "命令 JSON 解析失败：" + parseError.message,
                                        std::string(), true);
        return dupString(toJsonString(contract::commandResultToJson(bad)));
    }
    contract::CommandRequest request;
    if (!contract::commandRequestFromJson(parsed, &request)) {
        contract::CommandResult bad;
        bad.status = contract::CommandStatus::Rejected;
        bad.error = contract::makeError(contract::ErrorDomain::Project, "INVALID_PAYLOAD",
                                        "命令信封字段缺失或类型错误", std::string(), true);
        return dupString(toJsonString(contract::commandResultToJson(bad)));
    }
    const contract::CommandResult result = editor->dispatcher->apply(request);
    return dupString(toJsonString(contract::commandResultToJson(result)));
}

/// 当前工程 revision（契约层可见；命令 expectedRevision 应取此值）。
uint64_t nc_contract_revision(const NcEditor* editor) {
    if (editor == nullptr || editor->dispatcher == nullptr) {
        return 0;
    }
    return editor->dispatcher->currentRevision();
}

char* nc_project_save(const NcEditor* editor) {
    if (editor == nullptr) {
        return nullptr;
    }
    return dupString(saveProjectToNclip(editor->project));
}

NcPlaybackSnapshot* nc_playback_snapshot_create(const NcEditor* editor) {
    if (editor == nullptr || editor->dispatcher == nullptr) {
        return nullptr;
    }
    try {
        const Sequence* sequence = editor->project.mainSequence();
        if (sequence == nullptr) {
            return nullptr;
        }
        std::unique_ptr<NcPlaybackSnapshot> snapshot(new (std::nothrow) NcPlaybackSnapshot());
        if (!snapshot) {
            return nullptr;
        }
        if (!compilePlaybackSnapshot(editor->project, sequence->id,
                                     editor->dispatcher->currentRevision(),
                                     &snapshot->value)) {
            return nullptr;
        }
        return snapshot.release();
    } catch (...) {
        // C ABI 不允许 C++ 异常越过语言边界。
        return nullptr;
    }
}

void nc_playback_snapshot_destroy(NcPlaybackSnapshot* snapshot) {
    delete snapshot;
}

uint64_t nc_playback_snapshot_revision(const NcPlaybackSnapshot* snapshot) {
    return snapshot != nullptr ? snapshot->value.sourceRevision : 0;
}

int64_t nc_playback_snapshot_duration_us(const NcPlaybackSnapshot* snapshot) {
    return snapshot != nullptr ? toMicroseconds(snapshot->value.plan.duration) : 0;
}

int32_t nc_playback_snapshot_canvas(const NcPlaybackSnapshot* snapshot,
                                    int32_t* out_width, int32_t* out_height) {
    if (snapshot == nullptr || out_width == nullptr || out_height == nullptr) {
        return NC_ERROR_INVALID_ARGUMENT;
    }
    *out_width = snapshot->value.plan.width;
    *out_height = snapshot->value.plan.height;
    return NC_OK;
}

int32_t nc_playback_snapshot_track_count(const NcPlaybackSnapshot* snapshot) {
    if (snapshot == nullptr) return 0;
    const std::size_t count = snapshot->value.plan.tracks.size();
    return count > static_cast<std::size_t>(std::numeric_limits<int32_t>::max())
               ? std::numeric_limits<int32_t>::max()
               : static_cast<int32_t>(count);
}

int32_t nc_playback_snapshot_clip_count(const NcPlaybackSnapshot* snapshot, int32_t track_index) {
    if (snapshot == nullptr || track_index < 0 ||
        static_cast<std::size_t>(track_index) >= snapshot->value.plan.tracks.size()) {
        return -1;
    }
    const std::size_t count =
        snapshot->value.plan.tracks[static_cast<std::size_t>(track_index)].clips.size();
    return count > static_cast<std::size_t>(std::numeric_limits<int32_t>::max())
               ? std::numeric_limits<int32_t>::max()
               : static_cast<int32_t>(count);
}

/* ============================================================================
   工程预热（P2「首次打开预热」）
   ============================================================================
   问题：工程刚打开时，所有帧缓存都是空的。用户第一件事通常是拖播放头
   或按播放 —— 那一刻要连续解码并合成前几帧，每帧都要 open 解码器 +
   seek + 解码 + 合成，体感是「刚打开时特别卡，过一会儿才顺」。

   做法：加载完成后**同步预渲染开头几帧**。代价是打开工程多花几百毫秒，
   换来首屏拖动立刻跟手。

   为什么放在 core 而不是平台层：预热要用 PreviewRenderer（含解码器与
   帧缓存），而它只有 core 能构造。平台层调一个 C ABI 就能触发。

   帧数取 6 而不是 30：预热只解决「首屏」，做太多会让打开变慢。
   6 帧足够覆盖首屏拖动的前几下（每帧缓存约 8MB@1080p，6 帧 ≈ 48MB，
   在 96MB 预算内）。
*/
// 前向声明：定义在文件下方（预览渲染器构造）。
PreviewRenderer* ensurePreviewRenderer(NcEditor* editor);

/// 设置帧缓存字节预算（P1 内存分级）。平台层按设备内存调用。
/// 设置缓存分辨率缩放（降采样缓存）。1.0 = 关闭。建议移动端 0.5。
int32_t nc_preview_set_cache_scale(NcEditor* editor, double scale) {
    if (editor == nullptr || scale <= 0.0 || scale > 1.0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "scale 需在 (0, 1]");
    }
    PreviewRenderer* renderer = ensurePreviewRenderer(editor);
    if (renderer == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "renderer 为空");
    }
    editor->previewCacheScale = scale;
    renderer->setCacheScale(scale);
    return NC_OK;
}

/// 读取缓存分辨率缩放（句柄为空返回 -1）。
double nc_preview_get_cache_scale(const NcEditor* editor) {
    if (editor == nullptr || editor->previewRenderer == nullptr) {
        return -1.0;
    }
    return editor->previewRenderer->cacheScale();
}

int32_t nc_preview_set_cache_budget(NcEditor* editor, int32_t bytes) {
    if (editor == nullptr || bytes <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    PreviewRenderer* renderer = ensurePreviewRenderer(editor);
    if (renderer == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "renderer 为空");
    }
    editor->previewCacheBudgetBytes = static_cast<std::size_t>(bytes);
    renderer->setFrameCacheBudgetBytes(static_cast<std::size_t>(bytes));
    /* 钳制后的实际值回写，保证重建时应用的是真正生效的值。 */
    editor->previewCacheBudgetBytes = renderer->frameCacheBudgetBytes();
    return NC_OK;
}

/// 读取当前帧缓存预算（字节；句柄为空返回 -1）。
int64_t nc_preview_get_cache_budget(const NcEditor* editor) {
    if (editor == nullptr || editor->previewRenderer == nullptr) {
        return -1;
    }
    return static_cast<int64_t>(editor->previewRenderer->frameCacheBudgetBytes());
}

int32_t nc_preview_prewarm(NcEditor* editor, int32_t frame_count) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "工程没有主序列");
    }
    PreviewRenderer* renderer = ensurePreviewRenderer(editor);
    if (renderer == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "renderer 为空");
    }
    int count = frame_count > 0 ? frame_count : 6;
    if (count > 30) {
        count = 30;   // 上限保护：别把打开工程变成转码
    }
    const double fps = seq->frameRate.toDouble() > 0 ? seq->frameRate.toDouble() : 30.0;
    const double totalSec = seq->duration().toDouble();
    int rendered = 0;
    for (int i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / fps;
        if (t >= totalSec) {
            break;   // 工程比预热的帧数还短
        }
        // 预热失败不视为错误：可能是某层素材缺失，正式渲染时会再报一次
        (void)renderer->renderAt(fromMicroseconds(static_cast<std::int64_t>(t * 1e6)));
        ++rendered;
    }
    return rendered;
}

int32_t nc_project_load(NcEditor* editor, const char* nclip_text, char** detail) {
    if (editor == nullptr || nclip_text == nullptr) {
        setDetail(detail, "参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数或状态非法");
    }
    Project loaded;
    const NclipLoadResult result = loadProjectFromNclip(nclip_text, loaded);
    if (!result.result.isOk()) {
        setDetail(detail, result.result.message);
        return failResult(result.result);
    }
    /* S1-1：安全替换工程（生命周期修复）。
       ------------------------------------------------------------------
       修复前存在三个连带缺陷（均在 load 成功后触发）：
         1) CommandDispatcher 持 `TimelineEditor& editor_`（dispatch.h:44）。
            旧代码 delete editor 后未重建 dispatcher → 悬垂引用，
            其后任何 nc_apply_command 都是 use-after-free。
         2) TimelineEditor::setEventBus(&eventBus) 仅在 nc_editor_create 做过。
            重建 editor 后 eventBus_ 为 nullptr → commit() 不再发布事件。
         3) project.id 在 create 时为 ProjectId{1}；load 用 move 整体替换后
            变回 0 → EventBus 对 projectId==0 的事件静默丢弃。
       修复策略（备份-恢复）：
         · 先把旧工程内容移入局部备份（editor->project 对象地址不变，
           因此旧 editor / dispatcher 持有的引用仍然有效）
         · 在 editor->project 上重建 editor + dispatcher
         · 任一步失败 → 把备份移回，旧状态完整复原（含旧 editor 一致性）
         · 全部成功 → 接线 eventBus、恢复 project id，再释放旧对象
       ------------------------------------------------------------------ */
    TimelineEditor* oldEditor = editor->editor;
    contract::CommandDispatcher* oldDispatcher = editor->dispatcher;

    Project backup = std::move(editor->project);   // 旧内容（同址对象，引用安全）
    editor->project = std::move(loaded);
    /* 与 nc_editor_create 一致：EventEnvelope 要求 projectId 非 0，
       否则 EventBus 会静默丢弃该工程的全部事件。 */
    editor->project.id = ProjectId{1};

    auto* newEditor = new (std::nothrow) TimelineEditor(editor->project);
    if (newEditor == nullptr) {
        editor->project = std::move(backup);       // 完整复原旧状态
        setDetail(detail, "内存分配失败");
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    auto* newDispatcher = new (std::nothrow)
        contract::CommandDispatcher(*newEditor, editor->eventBus);
    if (newDispatcher == nullptr) {
        delete newEditor;
        editor->project = std::move(backup);       // 完整复原旧状态
        setDetail(detail, "内存分配失败");
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    newEditor->setEventBus(&editor->eventBus);

    /* 提交：新指针接管，先断旧引用再释放（dispatcher 先删，顺序与原实现一致）。 */
    editor->editor = newEditor;
    editor->dispatcher = newDispatcher;
    delete oldDispatcher;
    delete oldEditor;

    /* S1-1：工程替换后必须**作废预览渲染器**（资源生命周期修复）。
       ------------------------------------------------------------------
       缺陷（本轮主动排查发现）：
         · `previewSignatureOf()` 的签名 = editRevision × A + loadCount × B
           + directEditCount × C + canvas —— **不含素材路径、也不含工程身份**。
         · 重建后的新 TimelineEditor 其 editRevision 从 0 开始；若新旧工程
           画布尺寸相同，签名可能与替换前**完全一致**。
         · 签名一致 ⇒ `ensurePreviewRenderer()` 不会调用 clearFrameCache()；
           而 `PreviewRenderer::clearFrameCache()` 本身也**只清帧缓存、不清
           `readers_`**（按 AssetId 缓存的解码器）。
         · 结果：换工程后同一 AssetId 若指向不同文件，`readerFor()` 仍返回
           **旧工程的解码器**，预览会渲染上一个工程的内容。
         · 根因还有一处：结构体注释（`loadCount` 处）写「nc_project_load 递增
           loadCount」，但**实现从未递增** —— 该代次机制实际未接线。
       修复：显式丢弃渲染器、推进 loadCount、清两个直接修改计数，
       使下一次 ensurePreviewRenderer() 必然重建（签名必变）。
       ------------------------------------------------------------------ */
    ++editor->loadCount;          // 接线此前只声明未实现的「载入代次」
    editor->directEditCount = 0;
    editor->previewRenderer.reset();   // 丢弃旧解码器 + 旧帧缓存
    editor->previewSignature = 0;      // 强制下次重建

    /* 加载后预热开头几帧（P2）。失败不影响加载结果。 */
    (void)nc_preview_prewarm(editor, 6);
    return NC_OK;
}

int64_t nc_project_duration_us(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return 0;
    }
    return toMicroseconds(main->duration());
}

// ---- 工程信息（文档 Part 5「草稿数据结构」）----

char* nc_project_name(const NcEditor* editor) {
    if (editor == nullptr) {
        return nullptr;
    }
    return dupString(editor->project.name);
}

int32_t nc_set_project_name(NcEditor* editor, const char* name) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (name == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "name 为空");
    }
    // B1-01：改走统一 Command（可撤销 / revision 递增 / 事件发布）。
    // 名称校验（空、纯空白、超长、控制字符）由命令与门面共同保证，
    // 这里不再重复实现一套规则。
    const std::string text(name);
    // 旧签名没有 revision 参数 → expectedRevision = 0（不校验），
    // 与 P1 契约「0 = 不校验」一致。需要并发控制的调用方走 _ex 变体。
    return applyResultKeepingLastError(editor->editor->renameProject(text, 0));
}

int32_t nc_set_project_name_ex(NcEditor* editor, const char* name, uint64_t expected_revision) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (name == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "name 为空");
    }
    return applyResultKeepingLastError(
        editor->editor->renameProject(std::string(name), expected_revision));
}

int32_t nc_project_canvas(const NcEditor* editor, int32_t* out_width, int32_t* out_height) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (out_width != nullptr) *out_width = main->width;
    if (out_height != nullptr) *out_height = main->height;
    return NC_OK;
}

int32_t nc_set_project_canvas(NcEditor* editor, int32_t width, int32_t height) {
    // B1-02：改走统一 Command（可撤销 / revision 递增 / 事件发布）。
    // 保留旧签名，语义不变：不改动素材布局（Preserve）。
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    return applyResultKeepingLastError(editor->editor->setCanvasSize(
        main->id, width, height, CanvasAdaptMode::Preserve));
}

int32_t nc_project_frame_rate(const NcEditor* editor, int64_t* out_num, int64_t* out_den) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (out_num != nullptr) *out_num = main->frameRate.value.num;
    if (out_den != nullptr) *out_den = main->frameRate.value.den;
    return NC_OK;
}

int32_t nc_set_project_frame_rate(NcEditor* editor, int64_t num, int64_t den) {
    if (editor == nullptr || num <= 0 || den <= 0 || num > 1000 || den > 1000) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    main->frameRate = FrameRate::of(num, den);
    return NC_OK;
}

// ---- 历史（撤销/重做；文档 Part 5(续) 第32节）----

int32_t nc_can_undo(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    return editor->editor->canUndo() ? 1 : 0;
}

int32_t nc_can_redo(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    return editor->editor->canRedo() ? 1 : 0;
}

int32_t nc_undo_count(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    return static_cast<int32_t>(editor->editor->undoCount());
}

int32_t nc_redo_count(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    return static_cast<int32_t>(editor->editor->redoCount());
}

char* nc_undo_history_name(const NcEditor* editor, int32_t index) {
    if (editor == nullptr || index < 0) {
        return nullptr;
    }
    const std::vector<std::string> names = editor->editor->undoHistoryNames();
    if (static_cast<std::size_t>(index) >= names.size()) {
        return nullptr;
    }
    return dupString(names[static_cast<std::size_t>(index)]);
}

int32_t nc_clear_undo_history(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    editor->editor->clearUndoHistory();
    return NC_OK;
}

int32_t nc_set_undo_depth_limit(NcEditor* editor, int32_t max_steps) {
    if (editor == nullptr || max_steps < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    editor->editor->setUndoDepthLimit(static_cast<std::size_t>(max_steps));
    return NC_OK;
}

// ---- 素材管理（文档 Part 5「轨道数据」/ Part 6 素材丢失）----

int32_t nc_asset_count(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    return static_cast<int32_t>(editor->project.assets.size());
}

int32_t nc_asset_get(const NcEditor* editor, int32_t index, uint64_t* out_asset_id,
                     char** out_name, char** out_path, int32_t* out_type,
                     int64_t* out_duration_us) {
    if (editor == nullptr || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (static_cast<std::size_t>(index) >= editor->project.assets.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "editor 为空");
    }
    const MediaAsset& asset = editor->project.assets[static_cast<std::size_t>(index)];
    if (out_asset_id != nullptr) *out_asset_id = asset.id.value;
    if (out_name != nullptr) *out_name = dupString(asset.name);
    if (out_path != nullptr) *out_path = dupString(asset.path);
    if (out_type != nullptr) {
        switch (asset.type) {
            case MediaType::Video: *out_type = 0; break;
            case MediaType::Audio: *out_type = 1; break;
            case MediaType::Image: *out_type = 2; break;
            default: *out_type = 3; break;
        }
    }
    if (out_duration_us != nullptr) *out_duration_us = toMicroseconds(asset.duration);
    return NC_OK;
}

int32_t nc_remove_asset(NcEditor* editor, uint64_t asset_id) {
    if (editor == nullptr || asset_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    return failResult(editor->editor->removeAsset(AssetId{asset_id}));
}

int32_t nc_asset_is_referenced(const NcEditor* editor, uint64_t asset_id) {
    if (editor == nullptr || asset_id == 0) {
        return -1;
    }
    return editor->editor->isAssetReferenced(AssetId{asset_id}) ? 1 : 0;
}

int32_t nc_asset_reorder(NcEditor* editor, int32_t from_index, int32_t to_index) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Result r = editor->editor->reorderAssets(from_index, to_index);
    if (!r.isOk()) {
        // code / message 是 Result 的公有成员变量，不是方法。
        return failNc(toNcError(r.code), r.message);
    }
    return NC_OK;
}

int32_t nc_track_count(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return 0;
    }
    return static_cast<int32_t>(main->tracks.size());
}

int32_t nc_clip_count(const NcEditor* editor, int32_t track_index) {
    if (editor == nullptr || track_index < 0) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return 0;
    }
    return static_cast<int32_t>(main->tracks[static_cast<std::size_t>(track_index)].clips.size());
}

uint64_t nc_import_asset(NcEditor* editor, const char* name, const char* path, int32_t type,
                         int64_t duration_us) {
    if (editor == nullptr || name == nullptr || path == nullptr || duration_us < 0) {
        return 0;
    }
    MediaAsset asset;
    asset.name = name;
    asset.path = path;
    switch (type) {
        case 0: asset.type = MediaType::Video; break;
        case 1: asset.type = MediaType::Audio; break;
        case 2: asset.type = MediaType::Image; break;
        default: asset.type = MediaType::Unknown; break;
    }
    asset.duration = fromMicroseconds(duration_us);
    const AssetId id = editor->editor->importAsset(std::move(asset));
    return id.value;
}

uint64_t nc_add_track(NcEditor* editor, const char* name, int32_t track_type) {
    if (editor == nullptr || name == nullptr) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return 0;
    }
    TrackType type = TrackType::Video;
    switch (track_type) {
        case 0: type = TrackType::Video; break;
        case 1: type = TrackType::Audio; break;
        case 2: type = TrackType::Subtitle; break;
        case 3: type = TrackType::Adjustment; break;
        case 4: type = TrackType::Text; break;   // §4.6 文本轨
        default: return 0;
    }
    TrackId id;
    const Result r = editor->editor->addTrack(main->id, type, name, &id);
    if (!r.isOk()) {
        return 0;
    }
    return id.value;
}

uint64_t nc_insert_clip(NcEditor* editor, int32_t track_index, uint64_t asset_id,
                        int64_t start_us, int64_t duration_us) {
    if (editor == nullptr || track_index < 0 || start_us < 0 || duration_us <= 0) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return 0;
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    Clip clip;
    clip.asset = AssetId{asset_id};
    clip.start = fromMicroseconds(start_us);
    clip.duration = fromMicroseconds(duration_us);
    ClipId outId;
    const Result r = editor->editor->insertClip(main->id, trackId, std::move(clip), &outId);
    if (!r.isOk()) {
        return 0;
    }
    return outId.value;
}

/* ---- 文本片段（§4.6 文本素材化）----
   ==========================================================================
   为什么需要这几个 C ABI：内核早就支持 TextContent 与 TrackType::Text，
   但一直没暴露给前端 —— 于是 editor.js 里「新建文本」按钮
   (`case 'newtext'`) 只能打开面板，点了什么都不会发生。
   这是「内核有能力、界面无入口」的典型缺口。

   设计取舍：用一次调用建好整条文本片段，而不是「建轨 → 建片段 →
   再逐字段设样式」三步。理由：
     · 文本片段的最小可用状态是「有文字」，没有文字的文本片段是无效数据；
     · 分步调用会产生中间态（空文本片段），需要额外的事务/校验逻辑；
     · 前端一次调用更好写，失败时也不会留下半成品。 */

uint64_t nc_add_text_clip(NcEditor* editor, const char* text, int64_t start_us,
                          int64_t duration_us, double font_size,
                          const char* color, int32_t alignment, double anchor_x,
                          double anchor_y) {
    if (editor == nullptr || text == nullptr || text[0] == '\0' || start_us < 0 ||
        duration_us <= 0) {
        failNc(NC_ERROR_INVALID_ARGUMENT,
               "参数非法：text 不能为空，start_us >= 0，duration_us > 0");
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        failNc(NC_ERROR_NOT_FOUND, "工程没有主序列");
        return 0;
    }

    // 1) 找或建一条文本轨
    /* 为什么不复用视频轨：文本轨的 trackAcceptsClipType 与视频轨不同，
       混用会让「拖视频到文本轨」这类操作静默失败。
       也不每条文本都新建轨（轨数会爆炸）—— 复用第一条文本轨。 */
    TrackId trackId;
    bool reused = false;
    for (const auto& track : main->tracks) {
        if (track.type == TrackType::Text) {
            trackId = track.id;
            reused = true;
            break;
        }
    }
    if (!reused) {
        const Result addResult = editor->editor->addTrack(main->id, TrackType::Text,
                                                          "文本", &trackId);
        if (!addResult.isOk()) {
            failNc(NC_ERROR_INTERNAL, addResult.message);
            return 0;
        }
    }

    // 2) 构造带 TextContent 的片段
    Clip clip;
    clip.start = fromMicroseconds(start_us);
    clip.duration = fromMicroseconds(duration_us);
    TextContent content;
    content.text = text;
    if (font_size > 0.0) {
        content.style.fontSize = font_size;
    }
    if (color != nullptr && color[0] != '\0') {
        content.style.color = color;
    }
    content.style.alignment = (alignment >= 0 && alignment <= 2) ? alignment : 1;
    content.style.anchorX = (anchor_x >= 0.0 && anchor_x <= 1.0) ? anchor_x : 0.5;
    content.style.anchorY = (anchor_y >= 0.0 && anchor_y <= 1.0) ? anchor_y : 0.9;
    clip.text = std::move(content);

    ClipId outId;
    const Result insertResult =
        editor->editor->insertClip(main->id, trackId, std::move(clip), &outId);
    if (!insertResult.isOk()) {
        failNc(NC_ERROR_INTERNAL, insertResult.message);
        return 0;
    }
    return outId.value;
}

int32_t nc_set_clip_text(NcEditor* editor, uint64_t clip_id, const char* text) {
    if (editor == nullptr || text == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    /* 按 clip_id 全局查找所属轨道：前端通常只知道 clip_id
       （从选中态拿到），要它先查轨道索引是多余的负担。
       内部仍走 editor->setClipText，保证进 undo 栈 ——
       直接改 project 会让「撤销」失效，是这类功能的常见坑。 */
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "工程没有主序列");
    }
    for (const auto& track : seq->tracks) {
        for (const auto& clip : track.clips) {
            if (clip.id.value != clip_id) {
                continue;
            }
            if (!clip.text.has_value()) {
                return failNc(NC_ERROR_INVALID_ARGUMENT,
                              "该片段不是文本片段（没有 text 内容）");
            }
            TextContent content = *clip.text;   // 保留样式
            content.text = text;
            return failResult(editor->editor->setClipText(seq->id, track.id,
                                                          ClipId{clip_id}, std::move(content)));
        }
    }
    return failNc(NC_ERROR_NOT_FOUND, "找不到该片段");
}

int32_t nc_get_clip_text(NcEditor* editor, uint64_t clip_id, char** out_text) {
    if (editor == nullptr || out_text == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "工程没有主序列");
    }
    for (const auto& track : seq->tracks) {
        for (const auto& clip : track.clips) {
            if (clip.id.value != clip_id) {
                continue;
            }
            if (!clip.text.has_value()) {
                return failNc(NC_ERROR_INVALID_ARGUMENT, "该片段不是文本片段");
            }
            *out_text = dupString(clip.text->text);
            return NC_OK;
        }
    }
    return failNc(NC_ERROR_NOT_FOUND, "找不到该片段");
}

int32_t nc_set_text_style(NcEditor* editor, uint64_t clip_id, double font_size,
                          const char* color, const char* outline_color,
                          double outline_width, int32_t alignment, double anchor_x,
                          double anchor_y) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "工程没有主序列");
    }
    for (const auto& track : seq->tracks) {
        for (const auto& clip : track.clips) {
            if (clip.id.value != clip_id) {
                continue;
            }
            if (!clip.text.has_value()) {
                return failNc(NC_ERROR_INVALID_ARGUMENT, "该片段不是文本片段");
            }
            TextContent content = *clip.text;   // 拷贝出来改，避免直接改工程
            /* 每个参数：<=0 / 空串 / 超出范围 表示「这一项不改」，
               而不是「改成 0」。这样平台层只调它关心的字段时
               不会把其它样式意外清零。 */
            if (font_size > 0.0) {
                content.style.fontSize = font_size;
            }
            if (color != nullptr && color[0] != '\0') {
                content.style.color = color;
            }
            if (outline_color != nullptr && outline_color[0] != '\0') {
                content.style.outlineColor = outline_color;
            }
            if (outline_width >= 0.0) {
                content.style.outlineWidth = outline_width;
            }
            if (alignment >= 0 && alignment <= 2) {
                content.style.alignment = alignment;
            }
            if (anchor_x >= 0.0 && anchor_x <= 1.0) {
                content.style.anchorX = anchor_x;
            }
            if (anchor_y >= 0.0 && anchor_y <= 1.0) {
                content.style.anchorY = anchor_y;
            }
            return failResult(editor->editor->setClipText(seq->id, track.id,
                                                          ClipId{clip_id}, std::move(content)));
        }
    }
    return failNc(NC_ERROR_NOT_FOUND, "找不到该片段");
}

int32_t nc_text_clip_count(NcEditor* editor) {
    if (editor == nullptr) {
        return -1;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return 0;
    }
    int count = 0;
    for (const auto& track : seq->tracks) {
        for (const auto& clip : track.clips) {
            if (clip.text.has_value()) {
                ++count;
            }
        }
    }
    return count;
}

int32_t nc_undo(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    return failResult(editor->editor->undo());
}

int32_t nc_redo(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    return failResult(editor->editor->redo());
}

// ---- 轨道管理（文档 Part 2-B 第8节「轨道控制列」+ 第28节「新增轨道」）----

int32_t nc_track_get(const NcEditor* editor, int32_t track_index, uint64_t* out_track_id,
                     char** out_name, int32_t* out_type, int32_t* out_locked,
                     int32_t* out_muted, int32_t* out_hidden, int32_t* out_solo,
                     double* out_gain_db) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (out_track_id != nullptr) *out_track_id = track.id.value;
    if (out_name != nullptr) *out_name = dupString(track.name);
    if (out_type != nullptr) {
        switch (track.type) {
            case TrackType::Video: *out_type = 0; break;
            case TrackType::Audio: *out_type = 1; break;
            case TrackType::Subtitle: *out_type = 2; break;
            case TrackType::Adjustment: *out_type = 3; break;
            case TrackType::Text: *out_type = 4; break;
        }
    }
    if (out_locked != nullptr) *out_locked = track.locked ? 1 : 0;
    if (out_muted != nullptr) *out_muted = track.muted ? 1 : 0;
    if (out_hidden != nullptr) *out_hidden = track.hidden ? 1 : 0;
    if (out_solo != nullptr) *out_solo = track.solo ? 1 : 0;
    if (out_gain_db != nullptr) *out_gain_db = track.gainDb;
    return NC_OK;
}

int32_t nc_track_get_view(const NcEditor* editor, int32_t track_index,
                          int32_t* out_height_px, int32_t* out_collapsed) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或索引为负");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (out_height_px != nullptr) *out_height_px = track.heightPx;
    if (out_collapsed != nullptr) *out_collapsed = track.collapsed ? 1 : 0;
    return NC_OK;
}

int32_t nc_set_track_view(NcEditor* editor, int32_t track_index, int32_t height_px,
                          int32_t collapsed) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或索引为负");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(
        editor->editor->setTrackHeight(main->id, trackId, height_px, collapsed != 0));
}

int32_t nc_remove_track(NcEditor* editor, int32_t track_index) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->removeTrack(main->id, trackId));
}

int32_t nc_move_track(NcEditor* editor, int32_t track_index, int32_t new_index) {
    if (editor == nullptr || track_index < 0 || new_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或索引为负");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    if (static_cast<std::size_t>(new_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "目标位置超出范围");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->moveTrack(main->id, trackId, new_index));
}

// ---- 轨道组（B2-7）----
namespace {

/// 取主序列并按 group_id 找组。失败时（若 outError 非空）写入原因并返回 nullptr。
const TrackGroup* findGroup(const NcEditor* editor, uint64_t group_id, const char** outError) {
    // outError 允许为空：本函数不该因为「调用方不关心原因」而解引用空指针
    const auto fail = [outError](const char* msg) -> const TrackGroup* {
        if (outError != nullptr) *outError = msg;
        return nullptr;
    };
    if (editor == nullptr || group_id == 0) {
        return fail("editor 为空或 group_id 为 0");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return fail("main 为空");
    }
    for (const auto& g : main->trackGroups) {
        if (g.id.value == group_id) {
            return &g;
        }
    }
    return fail("轨道组不存在");
}

}  // namespace

int32_t nc_create_track_group(NcEditor* editor, const int32_t* track_indices,
                              int32_t count, const char* name,
                              uint64_t* out_group_id) {
    if (editor == nullptr || track_indices == nullptr || count <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或轨道列表为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    /* 下标 → TrackId。越界只在这里判（下标是本层概念，core 只认 ID）；
       其余校验（成员是否存在、是否已属于别的组、组 ID 重复）
       全部交给 core 的 CreateTrackGroupCommand —— 那里是唯一判定源，
       这里再判一遍会出现两套错误码，前端无法可靠分流。 */
    std::vector<TrackId> ids;
    ids.reserve(static_cast<std::size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        const int32_t idx = track_indices[i];
        if (idx < 0 || static_cast<std::size_t>(idx) >= main->tracks.size()) {
            return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
        }
        const TrackId id = main->tracks[static_cast<std::size_t>(idx)].id;
        // 同一轨道重复出现时去重：否则 core 的「只能属于一个组」校验
        // 会把「自己和自己冲突」误报成「已在其它组」。
        bool dup = false;
        for (const auto& x : ids) {
            if (x.value == id.value) { dup = true; break; }
        }
        if (!dup) ids.push_back(id);
    }
    const std::string groupName = (name != nullptr && name[0] != '\0')
        ? std::string(name)
        : ("组 " + std::to_string(main->trackGroups.size() + 1));
    TrackGroupId gid;
    const Result r = editor->editor->createTrackGroup(main->id, ids, groupName, &gid);
    if (!r.isOk()) {
        return failResult(r);
    }
    if (out_group_id != nullptr) *out_group_id = gid.value;
    return NC_OK;
}

int32_t nc_remove_track_group(NcEditor* editor, uint64_t group_id) {
    const char* error = nullptr;
    if (editor == nullptr || group_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或 group_id 为 0");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    if (findGroup(editor, group_id, &error) == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, error);
    }
    return failResult(editor->editor->removeTrackGroup(main->id, TrackGroupId{group_id}));
}

int32_t nc_set_group_muted(NcEditor* editor, uint64_t group_id, int32_t muted) {
    if (editor == nullptr || group_id == 0 || (muted != 0 && muted != 1)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    const char* error = nullptr;
    if (findGroup(editor, group_id, &error) == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, error);
    }
    const Sequence* main = editor->project.mainSequence();
    return failResult(editor->editor->setGroupMuted(main->id, TrackGroupId{group_id}, muted != 0));
}

int32_t nc_set_group_hidden(NcEditor* editor, uint64_t group_id, int32_t hidden) {
    if (editor == nullptr || group_id == 0 || (hidden != 0 && hidden != 1)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    const char* error = nullptr;
    if (findGroup(editor, group_id, &error) == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, error);
    }
    const Sequence* main = editor->project.mainSequence();
    return failResult(editor->editor->setGroupHidden(main->id, TrackGroupId{group_id}, hidden != 0));
}

int32_t nc_set_group_locked(NcEditor* editor, uint64_t group_id, int32_t locked) {
    if (editor == nullptr || group_id == 0 || (locked != 0 && locked != 1)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    const char* error = nullptr;
    if (findGroup(editor, group_id, &error) == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, error);
    }
    const Sequence* main = editor->project.mainSequence();
    return failResult(editor->editor->setGroupLocked(main->id, TrackGroupId{group_id}, locked != 0));
}

int32_t nc_group_count(const NcEditor* editor) {
    if (editor == nullptr) return 0;
    const Sequence* main = editor->project.mainSequence();
    return main ? static_cast<int32_t>(main->trackGroups.size()) : 0;
}

int32_t nc_group_get(const NcEditor* editor, int32_t index, uint64_t* out_group_id,
                     char** out_name, int32_t* out_track_count) {
    if (editor == nullptr || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或索引为负");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    if (static_cast<std::size_t>(index) >= main->trackGroups.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "组索引超出范围");
    }
    const TrackGroup& g = main->trackGroups[static_cast<std::size_t>(index)];
    if (out_group_id != nullptr) *out_group_id = g.id.value;
    if (out_name != nullptr) *out_name = dupString(g.name);
    if (out_track_count != nullptr) {
        *out_track_count = static_cast<int32_t>(g.tracks.size());
    }
    return NC_OK;
}

uint64_t nc_track_group_of(const NcEditor* editor, int32_t track_index) {
    if (editor == nullptr || track_index < 0) return 0;
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return 0;
    }
    const TrackId tid = main->tracks[static_cast<std::size_t>(track_index)].id;
    const TrackGroup* g = main->groupOf(tid);
    return g ? g->id.value : 0;
}

int32_t nc_rename_track(NcEditor* editor, int32_t track_index, const char* new_name) {
    if (editor == nullptr || track_index < 0 || new_name == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、new_name 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->renameTrack(main->id, trackId, new_name));
}

int32_t nc_set_track_locked(NcEditor* editor, int32_t track_index, int32_t locked) {
    if (editor == nullptr || track_index < 0 || (locked != 0 && locked != 1)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->setTrackLocked(main->id, trackId, locked != 0));
}

int32_t nc_set_track_muted(NcEditor* editor, int32_t track_index, int32_t muted) {
    if (editor == nullptr || track_index < 0 || (muted != 0 && muted != 1)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->setTrackMuted(main->id, trackId, muted != 0));
}

int32_t nc_set_track_hidden(NcEditor* editor, int32_t track_index, int32_t hidden) {
    if (editor == nullptr || track_index < 0 || (hidden != 0 && hidden != 1)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->setTrackHidden(main->id, trackId, hidden != 0));
}

// ---- 片段编辑（文档 Part 3-A 第12节「剪辑」基础操作）----

namespace {

/// 解析主序列与轨道（片段编辑类接口共用；失败返回 false 并置 code）。
bool resolveTrack(const NcEditor* editor, int32_t track_index, SequenceId* outSequenceId,
                  TrackId* outTrackId, int32_t* code) {
    if (editor == nullptr || track_index < 0) {
        *code = NC_ERROR_INVALID_ARGUMENT;
        return false;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        *code = NC_ERROR_NOT_FOUND;
        return false;
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        *code = NC_ERROR_OUT_OF_RANGE;
        return false;
    }
    *outSequenceId = main->id;
    *outTrackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return true;
}

}  // namespace

int32_t nc_remove_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    if (clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    return failResult(editor->editor->removeClip(seqId, trackId, ClipId{clip_id}));
}

int32_t nc_split_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id, int64_t at_us) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    if (clip_id == 0 || at_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    return failResult(editor->editor->splitClip(seqId, trackId, ClipId{clip_id}, fromMicroseconds(at_us)));
}

int32_t nc_move_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                     int64_t new_start_us) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    if (clip_id == 0 || new_start_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    return failResult(editor->editor
                         ->moveClip(seqId, trackId, ClipId{clip_id},
                                    fromMicroseconds(new_start_us)));
}

int32_t nc_move_clip_to_track(NcEditor* editor, int32_t from_track, int32_t to_track,
                              uint64_t clip_id, int64_t new_start_us) {
    if (editor == nullptr || from_track < 0 || to_track < 0 || clip_id == 0 ||
        new_start_us < 0 || from_track == to_track) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(from_track) >= main->tracks.size() ||
        static_cast<std::size_t>(to_track) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "取值超出允许范围");
    }
    const TrackId fromId = main->tracks[static_cast<std::size_t>(from_track)].id;
    const TrackId toId = main->tracks[static_cast<std::size_t>(to_track)].id;
    return failResult(editor->editor
                         ->moveClipToTrack(main->id, fromId, toId, ClipId{clip_id},
                                           fromMicroseconds(new_start_us)));
}

int32_t nc_trim_clip_start(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int64_t new_start_us) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    if (clip_id == 0 || new_start_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    return failResult(editor->editor
                         ->trimClipStart(seqId, trackId, ClipId{clip_id},
                                         fromMicroseconds(new_start_us)));
}

int32_t nc_trim_clip_end(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                         int64_t new_end_us) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    if (clip_id == 0 || new_end_us <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    return failResult(editor->editor
                         ->trimClipEnd(seqId, trackId, ClipId{clip_id},
                                       fromMicroseconds(new_end_us)));
}

int32_t nc_set_clip_speed(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int64_t speed_num, int64_t speed_den) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    if (clip_id == 0 || speed_num <= 0 || speed_den <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    return failResult(editor->editor
                         ->setClipSpeed(seqId, trackId, ClipId{clip_id},
                                        Rational::make(speed_num, speed_den)));
}

int32_t nc_ripple_delete(NcEditor* editor, int32_t track_index, const uint64_t* clip_ids,
                         int32_t clip_count) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    if (clip_ids == nullptr || clip_count <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "clip_ids 为空");
    }
    std::vector<ClipId> ids;
    ids.reserve(static_cast<std::size_t>(clip_count));
    for (int32_t i = 0; i < clip_count; ++i) {
        ids.push_back(ClipId{clip_ids[i]});
    }
    return failResult(editor->editor->rippleDelete(seqId, trackId, std::move(ids)));
}

uint64_t nc_duplicate_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    // 文档「剪辑 → 复制」：复制当前片段并插入到原片段紧随其后的位置。
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return 0;
    }
    const Track* track = findTrack(editor->project, seqId, trackId);
    if (track == nullptr) {
        return 0;
    }
    const Clip* source = track->findClip(ClipId{clip_id});
    if (source == nullptr) {
        return 0;
    }
    if (track->locked) {
        return 0;
    }
    Clip copy = *source;
    copy.id = ClipId{};  // 由 insertClip 分配
    copy.start = source->end();
    // 相邻位置若已被占用则由 validateClipPlacement 拒绝（UI 应先腾出空间）
    ClipId outId;
    const Result r = editor->editor->insertClip(seqId, trackId, std::move(copy), &outId);
    if (!r.isOk()) {
        return 0;
    }
    return outId.value;
}

uint64_t nc_freeze_frame(NcEditor* editor, int32_t track_index, uint64_t clip_id, int64_t at_us,
                         int64_t duration_us) {
    // 文档「剪辑 → 定格」：在播放头位置生成一帧静止画面并插入时间轴（默认 2s）。
    //
    // 实现（B3-2 起）：Clip::freeze = true。
    // 旧实现用 speed = 1/1000000 骗取「几乎不动」——因为 Clip::valid() 要求
    // speed 为正，无法直接写 speed = 0。那个做法能跑，但语义是巧合：
    // 一旦速度下限放宽、或换成按帧取整的 reader，定格就会悄悄失效。
    // 现在语义显式（sourceTimeAt 直接返回 sourceIn），且导出/预览/C ABI
    // 三条路径共用同一判定。
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return 0;
    }
    if (duration_us <= 0) {
        duration_us = 2000000;  // 默认 2 秒（文档）
    }
    const Track* track = findTrack(editor->project, seqId, trackId);
    if (track == nullptr || track->locked) {
        return 0;
    }
    const Clip* source = track->findClip(ClipId{clip_id});
    if (source == nullptr) {
        return 0;
    }
    Clip frozen = *source;
    /* 必须显式分配 id：insertClip 会在 id 无效时补发，
       但 insertEdit 不会 —— 它直接用传入的 clip.id，
       留空就会落库成 id=0 的片段（后续无法按 id 定位）。 */
    frozen.id = ClipId{editor->project.ids.next()};
    // 定格帧的源时间：以 at_us（时间轴微秒）折算到源时间
    const Time at = fromMicroseconds(at_us);
    const Time local = at - source->start;
    const Time sourceAt = source->sourceTimeAt(local.isNegative() ? Time{} : local);
    frozen.sourceIn = sourceAt;
    frozen.start = at;
    frozen.duration = fromMicroseconds(duration_us);
    // 定格：源时间恒为 sourceIn（显式语义，见 Clip::freeze 注释）
    frozen.freeze = true;
    frozen.speed = Rational::make(1);  // 保持 1：sourceOut 不会越过素材范围
    frozen.reversed = false;
    frozen.speedCurve.clear();
    /* 用「插入编辑」而不是普通插入：
       nc_freeze_frame 的语义是「在播放头处定格，原素材后续内容顺移」。
       普通 insertClip 走 validateClipPlacement，at_us 处若还有片段就会
       因重叠被拒（这正是本函数长期返回 0 的原因）。
       InsertEditCommand 会自动：① 分割跨越 at 的片段 ② 把 start>=at 的
       片段整体后移 clip.duration ③ 在 at 处落位。 */
    const Time atTime = fromMicroseconds(at_us);
    const Result r = editor->editor->insertEdit(seqId, trackId, std::move(frozen), atTime);
    if (!r.isOk()) {
        return 0;
    }
    /* insertEdit 不返回新片段 id，按「起点 == at 且为冻结片段」回查。
       同一 track 上不可能有两个起点相同且都标 freeze 的片段。 */
    const Track* after = findTrack(editor->project, seqId, trackId);
    if (after == nullptr) {
        return 0;
    }
    for (const Clip& c : after->clips) {
        if (c.freeze && c.start == atTime) {
            return c.id.value;
        }
    }
    return 0;
}

int32_t nc_reverse_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    // 文档「剪辑 → 倒放」：画面播放顺序反转。
    // 实现：设置 Clip::reversed（源时间映射反转），时间轴时长与源区间不变。
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    return failResult(editor->editor->setClipReversed(seqId, trackId, ClipId{clip_id}, true));
}

namespace {
/// 按 id 找片段（供 is_reversed / is_frozen 共用）。
const Clip* findClipById(const NcEditor* editor, int32_t track_index, std::uint64_t clip_id) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return nullptr;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return nullptr;
    }
    return main->tracks[static_cast<std::size_t>(track_index)].findClip(ClipId{clip_id});
}
}  // namespace

int32_t nc_clip_is_reversed(const NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    const Clip* c = findClipById(editor, track_index, clip_id);
    return c == nullptr ? -1 : (c->reversed ? 1 : 0);
}

int32_t nc_clip_is_frozen(const NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    const Clip* c = findClipById(editor, track_index, clip_id);
    return c == nullptr ? -1 : (c->freeze ? 1 : 0);
}

int32_t nc_clip_info(const NcEditor* editor, int32_t track_index, uint32_t clip_index,
                     uint64_t* out_clip_id, int64_t* out_start_us, int64_t* out_duration_us,
                     uint64_t* out_asset_id, int64_t* out_speed_num, int64_t* out_speed_den,
                     int32_t* out_enabled) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (static_cast<std::size_t>(clip_index) >= track.clips.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "取值超出允许范围");
    }
    const Clip& clip = track.clips[static_cast<std::size_t>(clip_index)];
    if (out_clip_id != nullptr) *out_clip_id = clip.id.value;
    if (out_start_us != nullptr) *out_start_us = toMicroseconds(clip.start);
    if (out_duration_us != nullptr) *out_duration_us = toMicroseconds(clip.duration);
    if (out_asset_id != nullptr) *out_asset_id = clip.asset.value;
    if (out_speed_num != nullptr) *out_speed_num = clip.speed.num;
    if (out_speed_den != nullptr) *out_speed_den = clip.speed.den;
    if (out_enabled != nullptr) *out_enabled = clip.enabled ? 1 : 0;
    return NC_OK;
}

int32_t nc_clip_source_info(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int64_t* out_source_in_us, int64_t* out_source_out_us,
                            int32_t* out_reversed, int32_t* out_frozen,
                            int32_t* out_has_speed_curve) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "片段源区间参数无效");
    }
    const Clip* clip = findClipById(editor, track_index, clip_id);
    if (clip == nullptr) return failNc(NC_ERROR_NOT_FOUND, "片段不存在");
    const bool hasSpeedCurve = !clip->speedCurve.empty();
    const bool sourceRangeIsLinear = !clip->freeze && !hasSpeedCurve;
    if (out_source_in_us != nullptr) *out_source_in_us = toMicroseconds(clip->sourceIn);
    if (out_source_out_us != nullptr) {
        *out_source_out_us = sourceRangeIsLinear
            ? toMicroseconds(clip->sourceOut())
            : toMicroseconds(clip->sourceIn);
    }
    if (out_reversed != nullptr) *out_reversed = clip->reversed ? 1 : 0;
    if (out_frozen != nullptr) *out_frozen = clip->freeze ? 1 : 0;
    if (out_has_speed_curve != nullptr) *out_has_speed_curve = hasSpeedCurve ? 1 : 0;
    return NC_OK;
}

int32_t nc_set_clip_enabled(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t enabled) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    if (clip_id == 0 || (enabled != 0 && enabled != 1)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    return failResult(editor->editor
                         ->setClipEnabled(seqId, trackId, ClipId{clip_id}, enabled != 0));
}

int32_t nc_get_clip_opacity(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            double* out_opacity) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "clip 为空");
    }
    if (out_opacity != nullptr) {
        *out_opacity = clip->animation.sample(ClipProperty::Opacity, Time{});
    }
    return NC_OK;
}

int32_t nc_set_clip_opacity(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            double opacity) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    if (clip_id == 0 || opacity < 0.0 || opacity > 1.0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    return failResult(editor->editor
                         ->setClipOpacity(seqId, trackId, ClipId{clip_id}, opacity));
}

// ---- 滤镜（文档 Part 4-B 第 7 节「滤镜」）----

int32_t nc_set_clip_filter(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t style, double intensity) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    FilterStyle filterStyle;
    if (clip_id == 0 || !filterStyleFromInt(style, filterStyle)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    if (intensity < 0.0 || intensity > 100.0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    return failResult(editor->editor
                         ->setClipFilter(seqId, trackId, ClipId{clip_id}, filterStyle, intensity));
}

int32_t nc_get_clip_filter(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t* out_style, double* out_intensity) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return -1;
    }
    if (out_style != nullptr) *out_style = static_cast<int32_t>(clip->filterStyle);
    if (out_intensity != nullptr) *out_intensity = clip->filterIntensity;
    return clip->hasFilter() ? 1 : 0;
}

const char* nc_filter_display_name(int32_t style) {
    FilterStyle filterStyle;
    if (!filterStyleFromInt(style, filterStyle)) {
        return "无";
    }
    return filterStyleDisplayName(filterStyle);
}

// ---- 背景填充（文档 Part 4-C 第 11 节「背景」）----

int32_t nc_set_clip_shake(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t trajectory, double amplitude, double frequency,
                          double phase, double decay_seconds, uint32_t seed) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (trajectory < 0 || trajectory > 3) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "摇晃轨迹超出范围（0..3）");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;

    ShakeParams params;
    params.trajectory = static_cast<ShakeTrajectory>(trajectory);
    params.amplitude = amplitude;
    params.frequency = frequency;
    params.phase = phase;
    params.decaySeconds = decay_seconds;
    params.seed = seed;
    // 具体范围（振幅 0..0.2 等）交给命令层的 shakeParamsValid，
    // 这里不重复写一遍上下限。
    return failResult(editor->editor->setClipShake(main->id, trackId, ClipId{clip_id}, params));
}

int32_t nc_get_clip_shake(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t* out_trajectory, double* out_amplitude,
                          double* out_frequency, double* out_phase,
                          double* out_decay_seconds, uint32_t* out_seed) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    ShakeParams params;
    const Result r =
        editor->editor->getClipShake(main->id, trackId, ClipId{clip_id}, &params);
    if (!r.isOk()) {
        return failResult(r);
    }
    if (out_trajectory != nullptr) *out_trajectory = static_cast<int32_t>(params.trajectory);
    if (out_amplitude != nullptr) *out_amplitude = params.amplitude;
    if (out_frequency != nullptr) *out_frequency = params.frequency;
    if (out_phase != nullptr) *out_phase = params.phase;
    if (out_decay_seconds != nullptr) *out_decay_seconds = params.decaySeconds;
    if (out_seed != nullptr) *out_seed = params.seed;
    return NC_OK;
}

int32_t nc_set_clip_xform(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t kind, const double* args) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || args == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (kind < 0 || kind >= static_cast<int32_t>(XformKind::Count)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "几何变换 kind 超出范围（0..7）");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;

    // 数组解包顺序必须与 capi.h 的注释一致（13 项）。
    XformParams p;
    p.enabled = true;   // 用户调参数即视为启用
    p.value = args[0];
    p.angle = args[1];
    p.freq = args[2];
    p.phase = args[3];
    p.axis = static_cast<int>(args[4]);
    p.cols = static_cast<int>(args[5]);
    p.rows = static_cast<int>(args[6]);
    p.gap = args[7];
    p.anchor = static_cast<int>(args[8]);
    p.edge = static_cast<int>(args[9]);
    p.period = args[10];
    p.trajectory = static_cast<int>(args[11]);
    p.seed = static_cast<int>(args[12]);
    // clamp 交由命令层执行，这里不重复写上下限。
    return failResult(editor->editor->setClipXform(main->id, trackId, ClipId{clip_id},
                                                   static_cast<XformKind>(kind), p));
}

int32_t nc_get_clip_xform(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t kind, double* out_args, int32_t* out_enabled,
                          int32_t* out_edge) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (kind < 0 || kind >= static_cast<int32_t>(XformKind::Count)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "几何变换 kind 超出范围（0..7）");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;

    XformParams p;
    const Result r = editor->editor->getClipXform(main->id, trackId, ClipId{clip_id},
                                                  static_cast<XformKind>(kind), &p);
    if (!r.isOk()) {
        return failResult(r);
    }
    if (out_args != nullptr) {
        out_args[0] = p.value;
        out_args[1] = p.angle;
        out_args[2] = p.freq;
        out_args[3] = p.phase;
        out_args[4] = static_cast<double>(p.axis);
        out_args[5] = static_cast<double>(p.cols);
        out_args[6] = static_cast<double>(p.rows);
        out_args[7] = p.gap;
        out_args[8] = static_cast<double>(p.anchor);
        out_args[9] = static_cast<double>(p.edge);
        out_args[10] = p.period;
        out_args[11] = static_cast<double>(p.trajectory);
        out_args[12] = static_cast<double>(p.seed);
    }
    if (out_enabled != nullptr) *out_enabled = p.enabled ? 1 : 0;
    if (out_edge != nullptr) *out_edge = p.edge;
    return NC_OK;
}

int32_t nc_clear_clip_xform(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t kind) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (kind < 0 || kind >= static_cast<int32_t>(XformKind::Count)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "几何变换 kind 超出范围（0..7）");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;

    // 保留参数、仅关闭（用户再次启用时不用重调所有滑块）
    XformParams p;
    const Result got = editor->editor->getClipXform(main->id, trackId, ClipId{clip_id},
                                                    static_cast<XformKind>(kind), &p);
    if (!got.isOk()) {
        return failResult(got);
    }
    p.enabled = false;
    return failResult(editor->editor->setClipXform(main->id, trackId, ClipId{clip_id},
                                                   static_cast<XformKind>(kind), p));
}

int32_t nc_set_clip_background(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               int32_t mode, uint32_t rgba, double intensity) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    BackgroundMode backgroundMode;
    if (clip_id == 0 || !backgroundModeFromInt(mode, backgroundMode)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    return failResult(editor->editor
                         ->setClipBackground(seqId, trackId, ClipId{clip_id}, backgroundMode,
                                             rgba, intensity));
}

int32_t nc_get_clip_background(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               int32_t* out_mode, uint32_t* out_rgba, double* out_intensity) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return -1;
    }
    if (out_mode != nullptr) *out_mode = static_cast<int32_t>(clip->backgroundMode);
    if (out_rgba != nullptr) *out_rgba = clip->backgroundColorRgba;
    if (out_intensity != nullptr) *out_intensity = clip->backgroundIntensity;
    return clip->hasBackground() ? 1 : 0;
}

// ---- 变速曲线预设（文档 Part 4-A 1.1）----

const char* nc_speed_curve_preset_name(int32_t preset) {
    SpeedCurvePreset value;
    if (!speedCurvePresetFromInt(preset, value)) {
        return "custom";
    }
    return speedCurvePresetName(value);
}

const char* nc_speed_curve_preset_display_name(int32_t preset) {
    SpeedCurvePreset value;
    if (!speedCurvePresetFromInt(preset, value)) {
        return "自定义";
    }
    return speedCurvePresetDisplayName(value);
}

int32_t nc_apply_speed_curve_preset(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                    int32_t preset, int64_t source_duration_us) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    SpeedCurvePreset presetValue;
    if (clip_id == 0 || !speedCurvePresetFromInt(preset, presetValue)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    // 源区间：调用方指定或按片段实际（sourceIn..sourceOut）
    Time sourceDuration = fromMicroseconds(source_duration_us > 0 ? source_duration_us : 0);
    if (!sourceDuration.isPositive()) {
        const Track* track = findTrack(editor->project, seqId, trackId);
        const Clip* clip = track != nullptr ? track->findClip(ClipId{clip_id}) : nullptr;
        if (clip == nullptr) {
            return failNc(NC_ERROR_NOT_FOUND, "clip 为空");
        }
        sourceDuration = clip->sourceOut() - clip->sourceIn;
    }
    SpeedCurve curve = buildSpeedCurvePreset(presetValue, sourceDuration);
    return failResult(editor->editor->setClipSpeedCurve(seqId, trackId, ClipId{clip_id}, std::move(curve)));
}

// ---- 镜头追踪（文档 Part 4-A 3.3）----

namespace {

/// 查找字幕（按 ID；跨主序列）。
SubtitleCue* findSubtitleCue(NcEditor* editor, uint64_t subtitle_id) {
    Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return nullptr;
    }
    return main->subtitles.findCue(SubtitleId{subtitle_id});
}

const SubtitleCue* findSubtitleCueConst(const NcEditor* editor, uint64_t subtitle_id) {
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return nullptr;
    }
    return main->subtitles.findCue(SubtitleId{subtitle_id});
}

}  // namespace

int32_t nc_set_camera_tracking(NcEditor* editor, uint64_t subtitle_id, const double* times_us,
                               const double* center_x, const double* center_y,
                               int32_t point_count, int32_t apply_mode) {
    if (editor == nullptr || subtitle_id == 0 || point_count <= 0 || point_count > 4096 ||
        times_us == nullptr || center_x == nullptr || center_y == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、times_us、center_x、center_y 为空");
    }
    SubtitleCue* cue = findSubtitleCue(editor, subtitle_id);
    if (cue == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "cue 为空");
    }
    std::vector<SubtitleCue::TrackingPoint> points;
    points.reserve(static_cast<std::size_t>(point_count));
    for (int32_t i = 0; i < point_count; ++i) {
        if (times_us[i] < 0.0) {
            return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
        }
        SubtitleCue::TrackingPoint point;
        point.time = fromMicroseconds(static_cast<std::int64_t>(times_us[i] + 0.5));
        point.centerX = std::clamp(center_x[i], 0.0, 1.0);
        point.centerY = std::clamp(center_y[i], 0.0, 1.0);
        points.push_back(point);
    }
    // 时间升序（追踪采样天然有序；防御性排序）
    std::sort(points.begin(), points.end(),
              [](const SubtitleCue::TrackingPoint& a, const SubtitleCue::TrackingPoint& b) {
                  return a.time < b.time;
              });
    cue->tracking = std::move(points);
    cue->trackingMode = (apply_mode == 1) ? 1 : 0;
    return NC_OK;
}

int32_t nc_set_camera_tracking_scaled(NcEditor* editor, uint64_t subtitle_id,
                                      const double* times_us, const double* center_x,
                                      const double* center_y, const double* scales,
                                      int32_t point_count, int32_t apply_mode) {
    if (editor == nullptr || subtitle_id == 0 || point_count <= 0 || point_count > 4096 ||
        times_us == nullptr || center_x == nullptr || center_y == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、times_us、center_x、center_y 为空");
    }
    SubtitleCue* cue = findSubtitleCue(editor, subtitle_id);
    if (cue == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "cue 为空");
    }
    std::vector<SubtitleCue::TrackingPoint> points;
    points.reserve(static_cast<std::size_t>(point_count));
    for (int32_t i = 0; i < point_count; ++i) {
        if (times_us[i] < 0.0) {
            return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
        }
        SubtitleCue::TrackingPoint point;
        point.time = fromMicroseconds(static_cast<std::int64_t>(times_us[i] + 0.5));
        point.centerX = std::clamp(center_x[i], 0.0, 1.0);
        point.centerY = std::clamp(center_y[i], 0.0, 1.0);
        // 缩放范围防御（0.1x ~ 10x；文档未给定上限，按合理工程范围钳制）
        point.scale = scales != nullptr ? std::clamp(scales[i], 0.1, 10.0) : 1.0;
        points.push_back(point);
    }
    std::sort(points.begin(), points.end(),
              [](const SubtitleCue::TrackingPoint& a, const SubtitleCue::TrackingPoint& b) {
                  return a.time < b.time;
              });
    cue->tracking = std::move(points);
    cue->trackingMode = (apply_mode == 1) ? 1 : 0;
    return NC_OK;
}

int32_t nc_tracking_point_get_scaled(const NcEditor* editor, uint64_t subtitle_id, int32_t index,
                                     double* out_time_us, double* out_center_x,
                                     double* out_center_y, double* out_scale) {
    if (editor == nullptr || subtitle_id == 0 || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const SubtitleCue* cue = findSubtitleCueConst(editor, subtitle_id);
    if (cue == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "cue 为空");
    }
    if (static_cast<std::size_t>(index) >= cue->tracking.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "cue 为空");
    }
    const auto& point = cue->tracking[static_cast<std::size_t>(index)];
    if (out_time_us != nullptr) *out_time_us = static_cast<double>(toMicroseconds(point.time));
    if (out_center_x != nullptr) *out_center_x = point.centerX;
    if (out_center_y != nullptr) *out_center_y = point.centerY;
    if (out_scale != nullptr) *out_scale = point.scale;
    return NC_OK;
}

int32_t nc_tracking_point_count(const NcEditor* editor, uint64_t subtitle_id) {
    if (editor == nullptr || subtitle_id == 0) {
        return -1;
    }
    const SubtitleCue* cue = findSubtitleCueConst(editor, subtitle_id);
    if (cue == nullptr) {
        return -1;
    }
    return static_cast<int32_t>(cue->tracking.size());
}

int32_t nc_tracking_point_get(const NcEditor* editor, uint64_t subtitle_id, int32_t index,
                              double* out_time_us, double* out_center_x, double* out_center_y) {
    if (editor == nullptr || subtitle_id == 0 || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const SubtitleCue* cue = findSubtitleCueConst(editor, subtitle_id);
    if (cue == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "cue 为空");
    }
    if (static_cast<std::size_t>(index) >= cue->tracking.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "cue 为空");
    }
    const auto& point = cue->tracking[static_cast<std::size_t>(index)];
    if (out_time_us != nullptr) *out_time_us = static_cast<double>(toMicroseconds(point.time));
    if (out_center_x != nullptr) *out_center_x = point.centerX;
    if (out_center_y != nullptr) *out_center_y = point.centerY;
    return NC_OK;
}

int32_t nc_clear_camera_tracking(NcEditor* editor, uint64_t subtitle_id) {
    if (editor == nullptr || subtitle_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    SubtitleCue* cue = findSubtitleCue(editor, subtitle_id);
    if (cue == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "cue 为空");
    }
    cue->tracking.clear();
    cue->trackingMode = 0;
    return NC_OK;
}

// ---- 深度图效果（文档 Part 4-C 13.2）----

int32_t nc_set_depth_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t mode, double focus_distance, double aperture,
                            double intensity, uint32_t color_rgba) {
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    DepthEffectMode depthMode;
    if (clip_id == 0 || !depthEffectModeFromInt(mode, depthMode)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    // 参数范围校验（文档 13.2）
    if (focus_distance < 0.0 || focus_distance > 1.0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    if (aperture < 1.0 || aperture > 22.0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    if (intensity < 0.0 || intensity > 100.0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    const Track* track = findTrack(editor->project, seqId, trackId);
    if (track == nullptr || track->locked) {
        return failNc(NC_ERROR_LOCKED, "track 为空");
    }
    Clip* clip = findClip(editor->project, seqId, trackId, ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "clip 为空");
    }
    clip->depthEffect = depthMode;
    clip->depthFocusDistance = focus_distance;
    clip->depthAperture = aperture;
    clip->depthIntensity = intensity;
    clip->depthColorRgba = color_rgba;
    return NC_OK;
}

int32_t nc_get_depth_effect(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t* out_mode, double* out_focus_distance,
                            double* out_aperture, double* out_intensity,
                            uint32_t* out_color_rgba) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return -1;
    }
    if (out_mode != nullptr) *out_mode = static_cast<int32_t>(clip->depthEffect);
    if (out_focus_distance != nullptr) *out_focus_distance = clip->depthFocusDistance;
    if (out_aperture != nullptr) *out_aperture = clip->depthAperture;
    if (out_intensity != nullptr) *out_intensity = clip->depthIntensity;
    if (out_color_rgba != nullptr) *out_color_rgba = clip->depthColorRgba;
    return clip->hasDepthEffect() ? 1 : 0;
}

// ---- 自定义关键帧转场（文档附录二）----

namespace {

/// 查找转场（跨主序列轨道）。
const Transition* findTransitionInTrack(const NcEditor* editor, int32_t track_index,
                                        uint64_t transition_id) {
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return nullptr;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    for (const auto& tr : track.transitions) {
        if (tr.id.value == transition_id) {
            return &tr;
        }
    }
    return nullptr;
}

}  // namespace

int64_t nc_transition_duration_us(const NcEditor* editor, int32_t track_index,
                                  uint64_t transition_id) {
    if (editor == nullptr || track_index < 0 || transition_id == 0) {
        return -1;
    }
    const Transition* tr = findTransitionInTrack(editor, track_index, transition_id);
    if (tr == nullptr) {
        return -1;
    }
    return toMicroseconds(tr->duration);
}

int32_t nc_add_transition_keyframe(NcEditor* editor, int32_t track_index,
                                   uint64_t transition_id, int32_t property, int64_t offset_us,
                                   double value, int32_t easing) {
    if (editor == nullptr || track_index < 0 || transition_id == 0 || property < 0 ||
        property > 5 || offset_us < 0 || easing < 0 || easing > 4) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Transition* tr = findTransitionInTrack(editor, track_index, transition_id);
    if (tr == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "tr 为空");
    }
    if (offset_us > toMicroseconds(tr->duration)) {
        return NC_ERROR_OUT_OF_RANGE;  // 超出转场区间（文档附录二：仅区间内）
    }
    // 位置 → from 片段的本地时间：转场起点在 from 片段尾部
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* fromClip = track.findClip(tr->fromClip);
    if (fromClip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "fromClip 为空");
    }
    // 转场区间起点 = from 片段终点（与导出计划编译一致：compiled.start = from->end()）
    const Time transitionStart = fromClip->end();
    const Time keyframeTime = transitionStart + fromMicroseconds(offset_us);
    const Time localTime = keyframeTime - fromClip->start;
    if (localTime.isNegative()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "调用失败");
    }
    Keyframe keyframe;
    keyframe.time = localTime;
    keyframe.value = value;
    // 缓动映射（0 线性 / 1 缓入 / 2 缓出 / 3 缓入缓出 / 4 阶梯）
    switch (easing) {
        case 1: keyframe.easing = Easing::easeIn(); break;
        case 2: keyframe.easing = Easing::easeOut(); break;
        case 3: keyframe.easing = Easing::easeInOut(); break;
        case 4: keyframe.easing = Easing::stepped(); break;
        default: keyframe.easing = Easing::linear(); break;
    }
    return failResult(editor->editor
                         ->insertKeyframe(main->id, track.id, fromClip->id,
                                          static_cast<ClipProperty>(property), keyframe));
}

int32_t nc_transition_keyframe_count(const NcEditor* editor, int32_t track_index,
                                     uint64_t transition_id, int32_t property) {
    if (editor == nullptr || track_index < 0 || transition_id == 0 || property < 0 ||
        property > 5) {
        return -1;
    }
    const Transition* tr = findTransitionInTrack(editor, track_index, transition_id);
    if (tr == nullptr) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* fromClip = track.findClip(tr->fromClip);
    if (fromClip == nullptr) {
        return -1;
    }
    const KeyframeTrack* curve =
        fromClip->animation.findCurve(static_cast<ClipProperty>(property));
    if (curve == nullptr) {
        return 0;
    }
    // 仅统计落在转场区间内的关键帧（相对 from 片段本地时间）
    const Time rangeStart = fromClip->end() - fromClip->start;  // = from 片段时长
    const Time rangeEnd = rangeStart + tr->duration;
    int32_t count = 0;
    for (const auto& keyframe : curve->keyframes()) {
        if (!(keyframe.time < rangeStart) && keyframe.time <= rangeEnd) {
            ++count;
        }
    }
    return count;
}

int32_t nc_transition_keyframe_get(const NcEditor* editor, int32_t track_index,
                                   uint64_t transition_id, int32_t property, int32_t index,
                                   double* out_offset_us, double* out_value,
                                   int32_t* out_easing) {
    if (editor == nullptr || track_index < 0 || transition_id == 0 || property < 0 ||
        property > 5 || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Transition* tr = findTransitionInTrack(editor, track_index, transition_id);
    if (tr == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "tr 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* fromClip = track.findClip(tr->fromClip);
    if (fromClip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "fromClip 为空");
    }
    const KeyframeTrack* curve =
        fromClip->animation.findCurve(static_cast<ClipProperty>(property));
    if (curve == nullptr) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "curve 为空");
    }
    const Time rangeStart = fromClip->end() - fromClip->start;  // = from 片段时长
    const Time rangeEnd = rangeStart + tr->duration;
    int32_t seen = 0;
    for (const auto& keyframe : curve->keyframes()) {
        if (!(keyframe.time < rangeStart) && keyframe.time <= rangeEnd) {
            if (seen == index) {
                if (out_offset_us != nullptr) {
                    *out_offset_us = static_cast<double>(
                        toMicroseconds(keyframe.time - rangeStart));
                }
                if (out_value != nullptr) *out_value = keyframe.value;
                if (out_easing != nullptr) {
                    switch (keyframe.easing.type) {
                        case EasingType::EaseIn: *out_easing = 1; break;
                        case EasingType::EaseOut: *out_easing = 2; break;
                        case EasingType::EaseInOut: *out_easing = 3; break;
                        case EasingType::Stepped: *out_easing = 4; break;
                        default: *out_easing = 0; break;
                    }
                }
                return NC_OK;
            }
            ++seen;
        }
    }
    return failNc(NC_ERROR_OUT_OF_RANGE, "调用失败");
}

int32_t nc_remove_transition_keyframe(NcEditor* editor, int32_t track_index,
                                      uint64_t transition_id, int32_t property,
                                      int64_t offset_us) {
    if (editor == nullptr || track_index < 0 || transition_id == 0 || property < 0 ||
        property > 5 || offset_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Transition* tr = findTransitionInTrack(editor, track_index, transition_id);
    if (tr == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "tr 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* fromClip = track.findClip(tr->fromClip);
    if (fromClip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "fromClip 为空");
    }
    const Time keyframeLocal =
        (fromClip->end() - fromClip->start) + fromMicroseconds(offset_us);
    return failResult(editor->editor
                         ->removeKeyframe(main->id, track.id, fromClip->id,
                                          static_cast<ClipProperty>(property), keyframeLocal));
}

int32_t nc_upsert_subtitles_batch(NcEditor* editor, const NcSubtitleCueInput* cues,
                                  int32_t count, uint64_t* out_subtitle_ids) {
    if (editor == nullptr || cues == nullptr || out_subtitle_ids == nullptr ||
        count <= 0 || count > 10000) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "批量字幕参数无效");
    }
    // Failure is atomic for both project state and output IDs: never expose a
    // partially populated ID array when a later cue rejects the batch.
    for (int32_t i = 0; i < count; ++i) out_subtitle_ids[i] = 0;
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) return failNc(NC_ERROR_NOT_FOUND, "主序列不存在");
    if (editor->editor->inTransaction()) {
        return failNc(NC_ERROR_LOCKED, "编辑器已有事务，不能嵌套自动字幕批量写入");
    }

    std::vector<SubtitleCue> prepared;
    prepared.reserve(static_cast<std::size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        if (cues[i].text == nullptr || cues[i].start_us < 0 || cues[i].duration_us <= 0 ||
            cues[i].start_us > std::numeric_limits<int64_t>::max() - cues[i].duration_us) {
            return failNc(NC_ERROR_INVALID_ARGUMENT, "批量字幕包含非法文本或时间范围");
        }
        const std::string text(cues[i].text);
        if (text.empty() || text.size() > 16 * 1024) {
            return failNc(NC_ERROR_INVALID_ARGUMENT, "字幕文本不能为空且不得超过 16 KiB");
        }
        SubtitleCue cue;
        cue.id = SubtitleId{editor->project.ids.next()};
        cue.start = fromMicroseconds(cues[i].start_us);
        cue.duration = fromMicroseconds(cues[i].duration_us);
        cue.text = text;
        if (!cue.valid()) {
            return failNc(NC_ERROR_INVALID_ARGUMENT, "批量字幕时间参数校验失败");
        }
        prepared.push_back(std::move(cue));
    }

    std::vector<uint64_t> insertedIds;
    insertedIds.reserve(prepared.size());
    editor->editor->beginTransaction("自动字幕");
    for (std::size_t i = 0; i < prepared.size(); ++i) {
        const uint64_t id = prepared[i].id.value;
        const Result result = editor->editor->upsertSubtitle(main->id, std::move(prepared[i]));
        if (!result.isOk()) {
            const bool grouped = editor->editor->endTransaction();
            if (grouped) (void)editor->editor->undo();
            return failResult(result);
        }
        insertedIds.push_back(id);
    }
    if (!editor->editor->endTransaction()) {
        return failNc(NC_ERROR_INTERNAL, "自动字幕事务未形成历史记录");
    }
    // Publish identifiers only after the entire transaction is committed.
    for (std::size_t i = 0; i < insertedIds.size(); ++i) {
        out_subtitle_ids[i] = insertedIds[i];
    }
    return NC_OK;
}

uint64_t nc_upsert_subtitle(NcEditor* editor, int64_t start_us, int64_t duration_us,
                            const char* text) {
    if (editor == nullptr || text == nullptr || start_us < 0 || duration_us <= 0) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return 0;
    }
    SubtitleCue cue;
    cue.id = SubtitleId{editor->project.ids.next()};
    const uint64_t cueId = cue.id.value;
    cue.start = fromMicroseconds(start_us);
    cue.duration = fromMicroseconds(duration_us);
    cue.text = text;
    const Result r = editor->editor->upsertSubtitle(main->id, std::move(cue));
    if (!r.isOk()) {
        return 0;
    }
    // Return the exact ID allocated for this operation. Searching by time/text
    // is ambiguous when two identical cues are inserted at the same timestamp.
    return cueId;
}

int32_t nc_remove_subtitle(NcEditor* editor, uint64_t subtitle_id) {
    if (editor == nullptr || subtitle_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    return failResult(editor->editor->removeSubtitle(main->id, SubtitleId{subtitle_id}));
}

int32_t nc_subtitle_count(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    return main == nullptr ? 0 : static_cast<int32_t>(main->subtitles.size());
}

int32_t nc_subtitle_get(const NcEditor* editor, int32_t index, int64_t* start_us,
                        int64_t* duration_us, char** out_text) {
    if (editor == nullptr || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(index) >= main->subtitles.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const SubtitleCue& cue = main->subtitles.cues()[static_cast<std::size_t>(index)];
    if (start_us != nullptr) *start_us = toMicroseconds(cue.start);
    if (duration_us != nullptr) *duration_us = toMicroseconds(cue.duration);
    if (out_text != nullptr) *out_text = dupString(cue.text);
    return NC_OK;
}

int32_t nc_subtitle_get_id(const NcEditor* editor, int32_t index, uint64_t* out_subtitle_id) {
    if (editor == nullptr || index < 0 || out_subtitle_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "字幕 ID 查询参数无效");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(index) >= main->subtitles.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "字幕索引超出范围");
    }
    *out_subtitle_id = main->subtitles.cues()[static_cast<std::size_t>(index)].id.value;
    return NC_OK;
}

uint64_t nc_add_transition(NcEditor* editor, int32_t track_index, int32_t transition_type,
                           int64_t duration_us, uint64_t from_clip_id, uint64_t to_clip_id) {
    if (editor == nullptr || track_index < 0 || duration_us <= 0) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return 0;
    }
    // 类型边界：按 TransitionType 枚举最大值（新增转场时无需改此处；
    // 修复——此前硬编码 7，文档新增的 26 种转场无法经 C ABI 添加）。
    if (transition_type < 0 ||
        transition_type > static_cast<int32_t>(TransitionType::OldFilmScratch)) {
        return 0;
    }
    Transition tr;
    tr.id = TransitionId{editor->project.ids.next()};
    tr.type = static_cast<TransitionType>(transition_type);
    tr.duration = fromMicroseconds(duration_us);
    tr.fromClip = ClipId{from_clip_id};
    tr.toClip = ClipId{to_clip_id};
    tr.name = transitionName(tr.type);
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    const Result r = editor->editor->addTransition(main->id, trackId, std::move(tr));
    return r.isOk() ? editor->project.ids.peek() : 0;
}

int32_t nc_remove_transition(NcEditor* editor, int32_t track_index, uint64_t transition_id) {
    if (editor == nullptr || track_index < 0 || transition_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->removeTransition(main->id, trackId, TransitionId{transition_id}));
}

int32_t nc_transition_count(const NcEditor* editor, int32_t track_index) {
    if (editor == nullptr || track_index < 0) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return 0;
    }
    return static_cast<int32_t>(
        main->tracks[static_cast<std::size_t>(track_index)].transitions.size());
}

int32_t nc_transition_get(const NcEditor* editor, int32_t track_index, int32_t index,
                          int32_t* out_type, int64_t* out_duration_us, uint64_t* out_from_clip,
                          uint64_t* out_to_clip, char** out_name) {
    if (editor == nullptr || track_index < 0 || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (static_cast<std::size_t>(index) >= track.transitions.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "取值超出允许范围");
    }
    const Transition& tr = track.transitions[static_cast<std::size_t>(index)];
    if (out_type != nullptr) *out_type = static_cast<int32_t>(tr.type);
    if (out_duration_us != nullptr) *out_duration_us = toMicroseconds(tr.duration);
    if (out_from_clip != nullptr) *out_from_clip = tr.fromClip.value;
    if (out_to_clip != nullptr) *out_to_clip = tr.toClip.value;
    if (out_name != nullptr) *out_name = dupString(tr.name);
    return NC_OK;
}

int32_t nc_transition_get_id(const NcEditor* editor, int32_t track_index, int32_t index,
                             uint64_t* out_id) {
    if (editor == nullptr || track_index < 0 || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或索引为负");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (static_cast<std::size_t>(index) >= track.transitions.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "转场序号超出范围");
    }
    if (out_id != nullptr) *out_id = track.transitions[static_cast<std::size_t>(index)].id.value;
    return NC_OK;
}

// ---- 转场库（文档 Part 4-B 第 6 节「转场」9 分类）----

int32_t nc_transition_type_count(void) {
    return static_cast<int32_t>(TransitionType::OldFilmScratch) + 1;
}

const char* nc_transition_type_name(int32_t type) {
    if (type < 0 || type > static_cast<int32_t>(TransitionType::OldFilmScratch)) {
        return "未知转场";
    }
    return transitionName(static_cast<TransitionType>(type));
}

const char* nc_transition_category(int32_t type) {
    if (type < 0 || type > static_cast<int32_t>(TransitionType::OldFilmScratch)) {
        return "";
    }
    return transitionCategory(static_cast<TransitionType>(type));
}

int32_t nc_transition_supports_direction(int32_t type) {
    if (type < 0 || type > static_cast<int32_t>(TransitionType::OldFilmScratch)) {
        return 0;
    }
    return transitionSupportsDirection(static_cast<TransitionType>(type)) ? 1 : 0;
}

int32_t nc_clip_get(const NcEditor* editor, int32_t track_index, int32_t clip_index,
                    int64_t* out_start_us, int64_t* out_duration_us, uint64_t* out_asset_id) {
    if (editor == nullptr || track_index < 0 || clip_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (static_cast<std::size_t>(clip_index) >= track.clips.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "取值超出允许范围");
    }
    const Clip& clip = track.clips[static_cast<std::size_t>(clip_index)];
    if (out_start_us != nullptr) *out_start_us = toMicroseconds(clip.start);
    if (out_duration_us != nullptr) *out_duration_us = toMicroseconds(clip.duration);
    if (out_asset_id != nullptr) *out_asset_id = clip.asset.value;
    return NC_OK;
}

uint64_t nc_add_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id, int32_t type,
                       double value) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return 0;
    }
    /* 上限取枚举最后一项（Shake=36），不再写死 35 ——
       先前写死会让震动特效永远加不进去。与 serialization.cpp 的
       反序列化校验保持同一来源，避免两边各自维护一个数。 */
    if (type <= 0 || type > static_cast<int32_t>(EffectType::LensFlare)) {
        return 0;  // 0 = None 无效
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return 0;
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    Effect e;
    e.id = EffectId{editor->project.ids.next()};
    e.type = static_cast<EffectType>(type);
    e.value = value;
    const Result r = editor->editor->addEffect(main->id, trackId, ClipId{clip_id}, e);
    return r.isOk() ? e.id.value : 0;
}

int32_t nc_update_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                         uint64_t effect_id, int32_t type, double value) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || effect_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (type <= 0 || type > static_cast<int32_t>(EffectType::LensFlare)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "特效类型超出范围");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道下标越界");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "片段不存在");
    }
    // 必须确认这条 effect 真的在这个片段上，否则会把 ID 写到别处
    const Effect* existing = clip->effects.find(EffectId{effect_id});
    if (existing == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "该片段上没有这个特效");
    }
    Effect e;
    e.id = EffectId{effect_id};
    e.type = static_cast<EffectType>(type);
    e.value = value;
    e.enabled = existing->enabled;   // 保留隐藏状态，改参数不该顺手把它显示出来
    // 复用 AddEffectCommand：同 ID 命中 replace 分支并记录 previous_，
    // 撤销能正确恢复到改之前的数值。
    const Result r = editor->editor->addEffect(main->id, track.id, ClipId{clip_id}, e);
    return r.isOk() ? NC_OK : failResult(r);
}

int32_t nc_set_effect_enabled(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                              uint64_t effect_id, int32_t enabled) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || effect_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道下标越界");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "片段不存在");
    }
    const Effect* existing = clip->effects.find(EffectId{effect_id});
    if (existing == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "该片段上没有这个特效");
    }
    Effect e = *existing;              // 复制，保留 type/value
    e.enabled = (enabled != 0);
    const Result r = editor->editor->addEffect(main->id, track.id, ClipId{clip_id}, e);
    return r.isOk() ? NC_OK : failResult(r);
}

int32_t nc_move_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                       uint64_t effect_id, int32_t direction) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || effect_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道下标越界");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    // 顺序调整也走编辑栈（可撤销）。EffectStack 的 moveUp/moveDown
    // 是幂等实现：已在端点时返回 false 但不改变内容，这里视为成功。
    const Result r = editor->editor->moveEffect(main->id, trackId, ClipId{clip_id},
                                                EffectId{effect_id}, direction);
    if (!r.isOk()) {
        return failResult(r);
    }
    return NC_OK;
}

namespace {

/// 取调整图层轨（校验存在 + 类型）。失败时写 *outError 并返回 nullptr。
/// outSequenceId 回传所属主序列 ID —— Track 本身不记序列，命令需要它定位。
Track* adjustmentTrackAt(NcEditor* editor, int32_t track_index, SequenceId* outSequenceId,
                         const char** outError) {
    if (editor == nullptr || track_index < 0) {
        *outError = "editor 为空或索引为负";
        return nullptr;
    }
    Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        *outError = "main 为空";
        return nullptr;
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        *outError = "轨道索引超出范围";
        return nullptr;
    }
    Track* track = &main->tracks[static_cast<std::size_t>(track_index)];
    if (track->type != TrackType::Adjustment) {
        *outError = "该轨道不是调整图层";
        return nullptr;
    }
    *outSequenceId = main->id;
    return track;
}

}  // namespace

uint64_t nc_adjustment_add_effect(NcEditor* editor, int32_t track_index, int32_t type,
                                  double value) {
    const char* error = nullptr;
    SequenceId sequenceId;
    Track* track = adjustmentTrackAt(editor, track_index, &sequenceId, &error);
    if (track == nullptr) {
        return 0;
    }
    if (type <= 0 || type > static_cast<int32_t>(EffectType::LensFlare)) {
        return 0;  // 与 nc_add_effect 同源（枚举末项）
    }
    Effect e;
    e.id = EffectId{editor->project.ids.next()};
    e.type = static_cast<EffectType>(type);
    e.value = value;
    if (!e.valid()) {
        return 0;  // 参数越界：不写入，避免非法值进入渲染
    }
    EffectStack stack = track->adjustmentEffects;
    if (!stack.add(e).isOk()) {
        return 0;
    }
    const Result r = editor->editor->setAdjustment(sequenceId, track->id, std::move(stack),
                                                   track->adjustmentLutPath,
                                                   track->adjustmentLutStrength);
    return r.isOk() ? e.id.value : 0;
}

int32_t nc_adjustment_remove_effect(NcEditor* editor, int32_t track_index,
                                   uint64_t effect_id) {
    const char* error = nullptr;
    SequenceId sequenceId;
    Track* track = adjustmentTrackAt(editor, track_index, &sequenceId, &error);
    if (track == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, error);
    }
    if (effect_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "effect_id 为 0");
    }
    EffectStack stack = track->adjustmentEffects;
    if (!stack.remove(EffectId{effect_id})) {
        return failNc(NC_ERROR_NOT_FOUND, "调整图层上没有该效果");
    }
    return failResult(editor->editor->setAdjustment(sequenceId, track->id, std::move(stack),
                                                    track->adjustmentLutPath,
                                                    track->adjustmentLutStrength));
}

int32_t nc_adjustment_set_lut(NcEditor* editor, int32_t track_index, const char* path,
                             double strength) {
    const char* error = nullptr;
    SequenceId sequenceId;
    Track* track = adjustmentTrackAt(editor, track_index, &sequenceId, &error);
    if (track == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, error);
    }
    if (strength < 0.0 || strength > 1.0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "LUT 强度必须在 0..1");
    }
    const std::string lutPath = (path != nullptr) ? std::string(path) : std::string();
    return failResult(editor->editor->setAdjustment(sequenceId, track->id,
                                                    track->adjustmentEffects, lutPath, strength));
}

int32_t nc_adjustment_effect_get(const NcEditor* editor, int32_t track_index, int32_t index,
                                uint64_t* out_effect_id, int32_t* out_type,
                                double* out_value, int32_t* out_enabled) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或索引为负");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (track.type != TrackType::Adjustment) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "该轨道不是调整图层");
    }
    if (index < 0 || static_cast<std::size_t>(index) >= track.adjustmentEffects.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "效果序号超出范围");
    }
    const Effect& e = track.adjustmentEffects.effects()[static_cast<std::size_t>(index)];
    if (out_effect_id != nullptr) *out_effect_id = e.id.value;
    if (out_type != nullptr) *out_type = static_cast<int32_t>(e.type);
    if (out_value != nullptr) *out_value = e.value;
    if (out_enabled != nullptr) *out_enabled = e.enabled ? 1 : 0;
    return NC_OK;
}

int32_t nc_adjustment_get(const NcEditor* editor, int32_t track_index,
                          int32_t* out_effect_count, int32_t* out_has_lut,
                          double* out_lut_strength, char** out_lut_path) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或索引为负");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引超出范围");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (track.type != TrackType::Adjustment) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "该轨道不是调整图层");
    }
    if (out_effect_count != nullptr) {
        *out_effect_count = static_cast<int32_t>(track.adjustmentEffects.size());
    }
    const bool hasLut = !track.adjustmentLutPath.empty();
    if (out_has_lut != nullptr) *out_has_lut = hasLut ? 1 : 0;
    if (out_lut_strength != nullptr) {
        *out_lut_strength = hasLut ? track.adjustmentLutStrength : 0.0;
    }
    if (out_lut_path != nullptr) *out_lut_path = dupString(track.adjustmentLutPath);
    return NC_OK;
}

int32_t nc_remove_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                         uint64_t effect_id) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || effect_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->removeEffect(main->id, trackId, ClipId{clip_id}, EffectId{effect_id}));
}

/* 特效语义化规格（UI_BACKLOG P-10）。
   ----------------------------------------------------------------------------
   问题：35+ 个特效全用同一个 0..1 滑块，用户不知道 0.5 意味着什么 ——
   「高斯模糊 0.5」和「暗角 0.5」在界面上长得一样，实际一个是 50 像素、
   一个是半强度。

   本函数把 name / unit / hint / 取值范围一次给全，UI 据此：
     · 显示真实单位（px / Hz / s / % / °）；
     · 在滑杆下方展示一句人话说明。

   为什么一次性给全而不是分 4 个函数：这些都是同一份静态描述的字段，
   分成 4 次跨 JNI 调用纯属浪费（每个特效在面板里都要查一次）。 */
int32_t nc_effect_spec(int32_t type, char** out_name, char** out_unit, char** out_hint,
                       double* out_min, double* out_max, double* out_def) {
    if (type < 0 || type > static_cast<int32_t>(EffectType::LensFlare)) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "特效类型越界");
    }
    const EffectSpec spec = effectSpec(static_cast<EffectType>(type));
    if (out_name != nullptr) *out_name = dupString(spec.name != nullptr ? spec.name : "");
    if (out_unit != nullptr) *out_unit = dupString(spec.unit != nullptr ? spec.unit : "");
    if (out_hint != nullptr) *out_hint = dupString(spec.hint != nullptr ? spec.hint : "");
    if (out_min != nullptr) *out_min = spec.minValue;
    if (out_max != nullptr) *out_max = spec.maxValue;
    if (out_def != nullptr) *out_def = spec.defaultValue;
    return NC_OK;
}

/* ============================================================================
   超燃预设（UI_BACKLOG P-08 / B3-3）
   ============================================================================
   一键组合：把一组特效 + 强度总控合成一次操作。

   ## 三个关键设计

   ① **强度缩放必须区分参数类型**
      对比度/饱和度的中性值是 1.0，直接乘 intensity 会把 1.4 变成 0.28
      （画面变灰）；正确做法是以 1.0 为中心缩放：v' = 1 + (v-1) * k。
      而闪光/RGB分离这类中性值是 0 的，直接 v' = v * k。

   ② **展开可见**（文档要求「透明，不黑箱」）
      `nc_surge_preset_describe()` 返回「具体会加什么」的文本，
      UI 在应用前展示。用户点「应用」前就知道会发生什么。

   ③ **一次撤销**
      用 SetClipEffectsCommand 整栈替换，而不是循环 addEffect ——
      后者会在撤销栈里留 5 条记录，按一次撤销只退掉最后一个特效。
*/

namespace {

struct SurgeItem {
    EffectType type;
    double value;
    /// true = 中性值是 1.0（乘性参数，如对比度）；false = 中性值 0
    bool multiplicative;
};

struct SurgePreset {
    const char* name;
    const SurgeItem* items;
    int count;
};

const SurgeItem kAnimeItems[] = {
    {EffectType::Flash, 0.65, false},
    {EffectType::RgbSplit, 0.50, false},
    {EffectType::ZoomPunch, 0.80, false},
    {EffectType::Contrast, 1.40, true},
    {EffectType::Saturation, 1.30, true},
    {EffectType::Vignette, 0.35, false},
};

const SurgeItem kSportsItems[] = {
    {EffectType::Sharpen, 2.20, false},
    {EffectType::Contrast, 1.30, true},
    {EffectType::Saturation, 1.20, true},
    {EffectType::Flash, 0.30, false},
    {EffectType::MotionBlur, 0.45, false},
};

const SurgeItem kGameItems[] = {
    {EffectType::Glitch, 0.40, false},
    {EffectType::ZoomPunch, 0.60, false},
    {EffectType::Saturation, 1.35, true},
    {EffectType::Scanlines, 0.30, false},
    {EffectType::Bloom, 0.60, false},
};

const SurgePreset kSurgePresets[] = {
    {"动漫超燃", kAnimeItems, static_cast<int>(sizeof(kAnimeItems) / sizeof(kAnimeItems[0]))},
    {"体育集锦", kSportsItems, static_cast<int>(sizeof(kSportsItems) / sizeof(kSportsItems[0]))},
    {"游戏高光", kGameItems, static_cast<int>(sizeof(kGameItems) / sizeof(kGameItems[0]))},
};

constexpr int kSurgeCount = static_cast<int>(sizeof(kSurgePresets) / sizeof(kSurgePresets[0]));

double scaleSurgeValue(const SurgeItem& it, double intensity) {
    // 夹到 [0,1]，避免 UI 传越界值把效果推到离谱
    const double k = intensity < 0.0 ? 0.0 : (intensity > 1.0 ? 1.0 : intensity);
    if (it.multiplicative) {
        return 1.0 + (it.value - 1.0) * k;   // 以 1.0 为中心缩放
    }
    return it.value * k;
}

/// 拼一句「会加什么」的描述（供 UI 在应用前展示）。
std::string describeSurgePreset(int index) {
    const SurgePreset& p = kSurgePresets[index];
    std::string out = "包含：";
    for (int i = 0; i < p.count; ++i) {
        if (i > 0) out += " · ";
        out += effectName(p.items[i].type);
    }
    return out;
}

}  // namespace

int32_t nc_surge_preset_count(void) { return kSurgeCount; }

const char* nc_surge_preset_name(int32_t index) {
    if (index < 0 || index >= kSurgeCount) return "";
    return kSurgePresets[index].name;
}

int32_t nc_surge_preset_describe(int32_t index, char** out_summary, char** out_error) {
    if (index < 0 || index >= kSurgeCount) {
        setDetail(out_error, "预设下标越界");
        return failNc(NC_ERROR_OUT_OF_RANGE, "预设不存在");
    }
    if (out_summary != nullptr) *out_summary = dupString(describeSurgePreset(index));
    return NC_OK;
}

int32_t nc_surge_preset_apply(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                              int32_t preset_index, double intensity, char** out_summary,
                              char** out_error) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        setDetail(out_error, "参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (preset_index < 0 || preset_index >= kSurgeCount) {
        setDetail(out_error, "预设下标越界");
        return failNc(NC_ERROR_OUT_OF_RANGE, "预设不存在");
    }
    if (!(intensity > 0.0 && intensity <= 1.0)) {
        setDetail(out_error, "强度需在 (0, 1]");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "强度越界");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        setDetail(out_error, "轨道下标越界");
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道不存在");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = nullptr;
    for (const auto& c : track.clips) {
        if (c.id.value == clip_id) { clip = &c; break; }
    }
    if (clip == nullptr) {
        setDetail(out_error, "片段不存在");
        return failNc(NC_ERROR_NOT_FOUND, "片段不存在");
    }

    // 在现有栈基础上追加（不覆盖用户已加的特效）
    EffectStack next = clip->effects;
    const SurgePreset& preset = kSurgePresets[preset_index];
    for (int i = 0; i < preset.count; ++i) {
        Effect e;
        /* ID 必须唯一分配。
           EffectStack::add 对**同 ID**做替换而不是追加（这是「改已有特效」的
           设计），如果这里不给 e.id 分配值，默认 0 会让整组预设互相覆盖，
           最终只剩最后一条 —— 用户点「超燃」只多出一个特效。 */
        e.id = EffectId{editor->project.ids.next()};
        e.type = preset.items[i].type;
        e.value = scaleSurgeValue(preset.items[i], intensity);
        e.enabled = true;
        // 参数越界时跳过该条，不影响其余（不整体失败）
        (void)next.add(e);
    }

    const Result r = editor->editor->setClipEffects(
        main->id, track.id, ClipId{clip_id}, std::move(next));
    if (!r.isOk()) {
        setDetail(out_error, r.message);
        return failResult(r);
    }
    if (out_summary != nullptr) *out_summary = dupString(describeSurgePreset(preset_index));
    return NC_OK;
}

int32_t nc_effect_count(const NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return 0;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    return clip == nullptr ? 0 : static_cast<int32_t>(clip->effects.size());
}

int32_t nc_effect_get(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                      int32_t index, uint64_t* out_effect_id, int32_t* out_type,
                      double* out_value, int32_t* out_enabled) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "clip 为空");
    }
    if (static_cast<std::size_t>(index) >= clip->effects.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "clip 为空");
    }
    const Effect& e = clip->effects.effects()[static_cast<std::size_t>(index)];
    if (out_effect_id != nullptr) *out_effect_id = e.id.value;
    if (out_type != nullptr) *out_type = static_cast<int32_t>(e.type);
    if (out_value != nullptr) *out_value = e.value;
    if (out_enabled != nullptr) *out_enabled = e.enabled ? 1 : 0;
    return NC_OK;
}

int32_t nc_insert_keyframe(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t property, int64_t time_us, double value) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || time_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (property < 0 || property > 5) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    Keyframe k;
    k.time = fromMicroseconds(time_us);
    k.value = value;
    return failResult(editor->editor
                         ->insertKeyframe(main->id, trackId, ClipId{clip_id},
                                          static_cast<ClipProperty>(property), k));
}

int32_t nc_remove_keyframe(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t property, int64_t time_us) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || time_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (property < 0 || property > 5) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor
                         ->removeKeyframe(main->id, trackId, ClipId{clip_id},
                                          static_cast<ClipProperty>(property),
                                          fromMicroseconds(time_us)));
}

int32_t nc_set_clip_audio(NcEditor* editor, int32_t track_index, uint64_t clip_id, double gain_db,
                          int64_t fade_in_us, int64_t fade_out_us) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || fade_in_us < 0 ||
        fade_out_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor
                         ->setClipAudio(main->id, trackId, ClipId{clip_id}, gain_db,
                                        fromMicroseconds(fade_in_us),
                                        fromMicroseconds(fade_out_us)));
}

int32_t nc_get_clip_audio(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          double* out_gain_db, int64_t* out_fade_in_us,
                          int64_t* out_fade_out_us) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) return failNc(NC_ERROR_NOT_FOUND, "clip 不存在");
    if (out_gain_db != nullptr) *out_gain_db = clip->audioGainDb;
    if (out_fade_in_us != nullptr) *out_fade_in_us = toMicroseconds(clip->audioFadeIn);
    if (out_fade_out_us != nullptr) *out_fade_out_us = toMicroseconds(clip->audioFadeOut);
    return NC_OK;
}

int32_t nc_set_clip_denoise(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t strength) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    DenoiseStrength denoiseStrength;
    if (!denoiseStrengthFromInt(strength, denoiseStrength)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->setClipDenoise(main->id, trackId, ClipId{clip_id}, denoiseStrength));
}

int32_t nc_get_clip_denoise(const NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return -1;
    }
    return static_cast<int32_t>(clip->denoise);
}

int32_t nc_set_frame_fit(NcEditor* editor, int32_t mode) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    FrameFit fit;
    if (!frameFitFromInt(mode, fit)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    main->frameFit = fit;
    return NC_OK;
}

int32_t nc_get_frame_fit(const NcEditor* editor) {
    if (editor == nullptr) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return -1;
    }
    return static_cast<int32_t>(main->frameFit);
}

int32_t nc_set_background_color(NcEditor* editor, uint32_t rgba) {
    // B1-03：改走统一 Command（可撤销 / revision 递增 / 事件发布）。
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    return applyResultKeepingLastError(editor->editor->setCanvasBackground(
        main->id, CanvasBackground::fromRgba32(rgba)));
}

int32_t nc_get_background_color(const NcEditor* editor, uint32_t* out_rgba) {
    if (editor == nullptr || out_rgba == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    *out_rgba = main->backgroundRgba;
    return NC_OK;
}

// ---- 画布能力（B1-02）----------------------------------------------------

int32_t nc_canvas_preset_count(void) {
    return static_cast<int32_t>(canvasPresets().size());
}

int32_t nc_canvas_preset_get(int32_t index, char** out_id, char** out_label, int32_t* out_width,
                             int32_t* out_height) {
    const auto& presets = canvasPresets();
    if (index < 0 || static_cast<std::size_t>(index) >= presets.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "预设下标越界");
    }
    const CanvasPreset& p = presets[static_cast<std::size_t>(index)];
    if (out_id != nullptr) *out_id = dupString(p.id);
    if (out_label != nullptr) *out_label = dupString(p.label);
    if (out_width != nullptr) *out_width = p.width;
    if (out_height != nullptr) *out_height = p.height;
    return NC_OK;
}

int32_t nc_canvas_validate(int32_t width, int32_t height, char** out_reason) {
    const CanvasValidation v = validateCanvasSize(width, height);
    if (out_reason != nullptr) *out_reason = dupString(v.reason);
    return v.ok ? NC_OK : NC_ERROR_INVALID_ARGUMENT;
}

int32_t nc_canvas_set_ex(NcEditor* editor, int32_t width, int32_t height, int32_t adapt_mode,
                         uint64_t expected_revision) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    CanvasAdaptMode mode = CanvasAdaptMode::Preserve;
    switch (adapt_mode) {
        case 1: mode = CanvasAdaptMode::Fit; break;
        case 2: mode = CanvasAdaptMode::Fill; break;
        default: mode = CanvasAdaptMode::Preserve; break;
    }
    return applyResultKeepingLastError(
        editor->editor->setCanvasSize(main->id, width, height, mode, expected_revision));
}

int32_t nc_canvas_swap_orientation(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    int w = main->width;
    int h = main->height;
    if (!swapCanvasOrientation(&w, &h)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "交换宽高后画布非法");
    }
    // 横竖切换不改变素材布局（Preserve），由用户显式再选适配策略。
    return applyResultKeepingLastError(
        editor->editor->setCanvasSize(main->id, w, h, CanvasAdaptMode::Preserve));
}

int32_t nc_canvas_solve_height(int32_t width, int64_t ratio_num, int64_t ratio_den,
                               int32_t* out_height, int32_t* out_exact) {
    if (ratio_num <= 0 || ratio_den <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "比例非法");
    }
    const AspectSolve s = solveHeightForWidth(width, Rational::make(ratio_num, ratio_den));
    if (out_height != nullptr) *out_height = s.height;
    if (out_exact != nullptr) *out_exact = s.exact ? 1 : 0;
    return NC_OK;
}

int32_t nc_canvas_solve_width(int32_t height, int64_t ratio_num, int64_t ratio_den,
                              int32_t* out_width, int32_t* out_exact) {
    if (ratio_num <= 0 || ratio_den <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "比例非法");
    }
    const AspectSolve s = solveWidthForHeight(height, Rational::make(ratio_num, ratio_den));
    if (out_width != nullptr) *out_width = s.width;
    if (out_exact != nullptr) *out_exact = s.exact ? 1 : 0;
    return NC_OK;
}

int32_t nc_canvas_aspect_ratio(const NcEditor* editor, int64_t* out_num, int64_t* out_den) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    const Rational r = canvasAspectRatio(main->width, main->height);
    if (out_num != nullptr) *out_num = r.num;
    if (out_den != nullptr) *out_den = r.den;
    return NC_OK;
}

int32_t nc_set_background_color_ex(NcEditor* editor, uint32_t rgba, uint64_t expected_revision) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    return applyResultKeepingLastError(editor->editor->setCanvasBackground(
        main->id, CanvasBackground::fromRgba32(rgba), expected_revision));
}

int32_t nc_set_track_auto_duck(NcEditor* editor, int32_t track_index, int32_t enabled,
                               double sensitivity, double duck_amount_db, int64_t attack_us,
                               int64_t release_us, int64_t hold_us) {
    if (editor == nullptr || track_index < 0 || attack_us < 0 || release_us < 0 ||
        hold_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    AutoDuckSettings settings;
    settings.enabled = enabled != 0;
    settings.sensitivity = sensitivity;
    settings.duckAmountDb = duck_amount_db;
    settings.attackSeconds = static_cast<double>(attack_us) / 1000000.0;
    settings.releaseSeconds = static_cast<double>(release_us) / 1000000.0;
    settings.holdSeconds = static_cast<double>(hold_us) / 1000000.0;
    return failResult(editor->editor->setTrackAutoDuck(main->id, trackId, settings));
}

int32_t nc_get_track_auto_duck(const NcEditor* editor, int32_t track_index, int32_t* out_enabled,
                               double* out_sensitivity, double* out_duck_amount_db) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (out_enabled != nullptr) *out_enabled = track.autoDuck.enabled ? 1 : 0;
    if (out_sensitivity != nullptr) *out_sensitivity = track.autoDuck.sensitivity;
    if (out_duck_amount_db != nullptr) *out_duck_amount_db = track.autoDuck.duckAmountDb;
    return NC_OK;
}

int32_t nc_create_compound_clip(NcEditor* editor, int32_t track_index, const uint64_t* clip_ids,
                                int32_t count, const char* name, uint64_t* out_sequence_id,
                                uint64_t* out_clip_id) {
    if (editor == nullptr || clip_ids == nullptr || count <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、clip_ids 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    std::vector<ClipId> ids;
    ids.reserve(static_cast<std::size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        ids.push_back(ClipId{clip_ids[i]});
    }
    const std::string compoundName = (name != nullptr && name[0] != '\0')
                                         ? std::string(name)
                                         : std::string("复合片段");
    SequenceId outSeq;
    ClipId outClip;
    const Result r =
        editor->editor->createCompoundClip(main->id, trackId, std::move(ids), compoundName,
                                           &outSeq, &outClip);
    if (!r.isOk()) {
        return failResult(r);
    }
    if (out_sequence_id != nullptr) *out_sequence_id = outSeq.value;
    if (out_clip_id != nullptr) *out_clip_id = outClip.value;
    return NC_OK;
}

int32_t nc_unwrap_compound_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->unwrapCompoundClip(main->id, trackId, ClipId{clip_id}));
}

int32_t nc_clip_is_compound(const NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return -1;
    }
    return clip->isCompound() ? 1 : 0;
}

int32_t nc_set_track_solo(NcEditor* editor, int32_t track_index, int32_t solo) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->setTrackSolo(main->id, trackId, solo != 0));
}

int32_t nc_set_track_gain(NcEditor* editor, int32_t track_index, double gain_db) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->setTrackGain(main->id, trackId, gain_db));
}

int32_t nc_get_track_mixer(const NcEditor* editor, int32_t track_index, int32_t* out_muted,
                           int32_t* out_solo, double* out_gain_db) {
    if (editor == nullptr || track_index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (out_muted != nullptr) *out_muted = track.muted ? 1 : 0;
    if (out_solo != nullptr) *out_solo = track.solo ? 1 : 0;
    if (out_gain_db != nullptr) *out_gain_db = track.gainDb;
    return NC_OK;
}

int32_t nc_set_master_gain(NcEditor* editor, double gain_db) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    return failResult(editor->editor->setMasterGain(main->id, gain_db));
}

int32_t nc_get_master_gain(const NcEditor* editor, double* out_gain_db) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (out_gain_db != nullptr) *out_gain_db = main->masterGainDb;
    return NC_OK;
}

int32_t nc_set_entitlement(NcEditor* editor, int32_t tier, int32_t lifetime,
                           int64_t expires_at_unix) {
    if (editor == nullptr || (tier != 0 && tier != 1)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    editor->entitlement.tier =
        tier == 1 ? MembershipTier::Pro : MembershipTier::Free;
    editor->entitlement.lifetime = lifetime != 0;
    editor->entitlement.expiresAtUnix = expires_at_unix < 0 ? 0 : expires_at_unix;
    return NC_OK;
}

int32_t nc_get_entitlement(const NcEditor* editor) {
    if (editor == nullptr) {
        return -1;
    }
    return editor->entitlement.tier == MembershipTier::Pro ? 1 : 0;
}

int32_t nc_can_add_track(const NcEditor* editor) {
    if (editor == nullptr) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    const int trackCount = main == nullptr ? 0 : static_cast<int>(main->tracks.size());
    return editor->entitlement.canAddTrack(trackCount) ? 1 : 0;
}

int32_t nc_would_clamp_export(const NcEditor* editor, int32_t width, int32_t height) {
    if (editor == nullptr || width <= 0 || height <= 0) {
        return -1;
    }
    const ExportPolicy policy = makeExportPolicy(
        editor->entitlement, static_cast<std::int64_t>(std::time(nullptr)));
    if (policy.maxExportShortSide <= 0) {
        return 0;
    }
    int outW = width;
    int outH = height;
    return clampSizeToShortSide(width, height, policy.maxExportShortSide, outW, outH) ? 1 : 0;
}

// ---- AI 检查（文档 4.5）----

namespace {

/// 把检查报告序列化为 JSON（供 UI 列表渲染；时间用微秒整数避免浮点误差）。
std::string aiCheckReportToJson(const AiCheckReport& report) {
    JsonValue root = JsonValue::object();
    root.set("issueCount", JsonValue::integer(static_cast<std::int64_t>(report.issues.size())));
    root.set("scannedDurationUs",
             JsonValue::integer(toMicroseconds(report.scannedDuration)));
    root.set("summary", JsonValue::string(report.summary()));
    JsonValue issues = JsonValue::array();
    for (const auto& issue : report.issues) {
        JsonValue item = JsonValue::object();
        item.set("type", JsonValue::integer(static_cast<std::int64_t>(issue.type)));
        item.set("typeName", JsonValue::string(aiCheckIssueName(issue.type)));
        item.set("severity", JsonValue::integer(static_cast<std::int64_t>(issue.severity)));
        item.set("timeUs", JsonValue::integer(toMicroseconds(issue.time)));
        item.set("entityId", JsonValue::integer(static_cast<std::int64_t>(issue.entityId)));
        item.set("trackId", JsonValue::integer(static_cast<std::int64_t>(issue.trackId.value)));
        item.set("message", JsonValue::string(issue.message));
        item.set("autoFixable", JsonValue::boolean(issue.autoFixable));
        item.set("measuredValue", JsonValue::number(issue.measuredValue));
        issues.push(std::move(item));
    }
    root.set("issues", std::move(issues));
    JsonValue notes = JsonValue::array();
    for (const auto& note : report.notes) {
        notes.push(JsonValue::string(note));
    }
    root.set("notes", std::move(notes));
    return toJsonString(root);
}

}  // namespace

int32_t nc_ai_check(NcEditor* editor, char** out_report_json, char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return -1;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return -1;
    }
    // 音频类检查需要真实解码器（含 FFmpeg 构建时可用）
    AiCheckReport report;
#ifdef NAIROCLIP_HAS_FFMPEG
    FFmpegReaderFactory readerFactory;
    report = checkSequence(editor->project, seq->id, &readerFactory);
#else
    report = checkSequence(editor->project, seq->id, nullptr);
#endif
    if (out_report_json != nullptr) {
        *out_report_json = dupString(aiCheckReportToJson(report));
    }
    if (out_error != nullptr) *out_error = nullptr;
    return static_cast<int32_t>(report.issues.size());
}

int32_t nc_ai_check_fix_all(NcEditor* editor, char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return -1;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return -1;
    }
    // 固定输入：对当前工程重新检查后修复（避免调用方传入过期问题列表）
    AiCheckReport report;
#ifdef NAIROCLIP_HAS_FFMPEG
    FFmpegReaderFactory readerFactory;
    report = checkSequence(editor->project, seq->id, &readerFactory);
#else
    report = checkSequence(editor->project, seq->id, nullptr);
#endif
    const AiCheckFixResult fixResult =
        fixAllIssues(*editor->editor, editor->project, seq->id, report.issues);
    if (out_error != nullptr) *out_error = nullptr;
    return static_cast<int32_t>(fixResult.fixed);
}

// ---- 代理剪辑（文档第 3 部分）----

int32_t nc_proxy_check_import(NcEditor* editor, uint64_t asset_id, int32_t* out_proxy_width,
                              int32_t* out_proxy_height, double* out_estimated_seconds,
                              int64_t* out_estimated_bytes, char** out_reason,
                              char** out_error) {
    if (editor == nullptr || asset_id == 0) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return -1;
    }
    const MediaAsset* asset = editor->project.findAsset(AssetId{asset_id});
    if (asset == nullptr) {
        if (out_error != nullptr) *out_error = dupString("素材不存在");
        return -1;
    }
    const ProxyImportCheck check =
        checkProxyOnImport(*asset, editor->proxySettings, &editor->project.proxies);
    if (out_proxy_width != nullptr) *out_proxy_width = check.proxyWidth;
    if (out_proxy_height != nullptr) *out_proxy_height = check.proxyHeight;
    if (out_estimated_seconds != nullptr) *out_estimated_seconds = check.estimatedSeconds;
    if (out_estimated_bytes != nullptr) *out_estimated_bytes = check.estimatedBytes;
    if (out_reason != nullptr) *out_reason = dupString(check.reason);
    if (out_error != nullptr) *out_error = nullptr;
    return check.suggestProxy ? 1 : 0;
}

int32_t nc_proxy_set_record(NcEditor* editor, uint64_t asset_id, const char* path,
                            int32_t status, int32_t width, int32_t height,
                            int64_t size_bytes, const char* note) {
    if (editor == nullptr || asset_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    ProxyStatus proxyStatus;
    if (status < 0 || status > 3) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    proxyStatus = static_cast<ProxyStatus>(status);
    if (editor->project.findAsset(AssetId{asset_id}) == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "参数 为空");
    }
    ProxyRecord record;
    record.asset = AssetId{asset_id};
    if (path != nullptr) {
        record.path = path;
    }
    record.status = proxyStatus;
    record.width = width < 0 ? 0 : width;
    record.height = height < 0 ? 0 : height;
    record.sizeBytes = size_bytes < 0 ? 0 : size_bytes;
    if (note != nullptr) {
        record.note = note;
    }
    record.quality = editor->proxySettings.quality;
    editor->project.proxies.upsert(std::move(record));
    return NC_OK;
}

int32_t nc_proxy_get_record(const NcEditor* editor, uint64_t asset_id, int32_t* out_status,
                            int32_t* out_width, int32_t* out_height, int64_t* out_size_bytes,
                            char** out_path, char** out_note) {
    if (editor == nullptr || asset_id == 0) {
        return -1;
    }
    const ProxyRecord* record = editor->project.proxies.find(AssetId{asset_id});
    if (record == nullptr) {
        return 0;
    }
    if (out_status != nullptr) *out_status = static_cast<int32_t>(record->status);
    if (out_width != nullptr) *out_width = record->width;
    if (out_height != nullptr) *out_height = record->height;
    if (out_size_bytes != nullptr) *out_size_bytes = record->sizeBytes;
    if (out_path != nullptr) *out_path = dupString(record->path);
    if (out_note != nullptr) *out_note = dupString(record->note);
    return 1;
}

int32_t nc_proxy_usage(const NcEditor* editor, int32_t* out_ready_count,
                       int32_t* out_generating_count, int64_t* out_total_bytes) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (out_ready_count != nullptr) {
        *out_ready_count =
            static_cast<int32_t>(editor->project.proxies.readyCount());
    }
    if (out_generating_count != nullptr) {
        *out_generating_count =
            static_cast<int32_t>(editor->project.proxies.generatingCount());
    }
    if (out_total_bytes != nullptr) {
        *out_total_bytes = editor->project.proxies.totalSizeBytes();
    }
    return NC_OK;
}

/* ============================================================================
   代理文件生成（P2 代理模式）—— 补齐 C ABI
   ============================================================================
   `generateProxyFrames()` 早就实现了（读原片 → 双线性缩放 → 写代理），
   26 个单测也都在，但**没有 C ABI** —— 于是平台层没法真正生成代理，
   「代理模式」在产品里只有登记表和开关，没有文件。

   设计取舍：**由 core 直接驱动转码**，而不是把 MediaReader/MediaWriter
   交给平台层自己拼。理由：
     · 平台层拿不到 MediaReader 的实现（FFmpeg 编解码器在 core 里）；
     · 逐帧缩放逻辑（双线性 + 边界）在 core 里已经写好且被测试覆盖；
     · 平台层只需要「给我一个路径，我告诉你进度」这种简单契约。

   代理文件本体仍由平台层管理（路径由参数传入，core 不碰文件系统）——
   这与既有的 proxy 模块约定一致。
*/
int32_t nc_proxy_generate(NcEditor* editor, uint64_t asset_id, const char* out_path,
                          int32_t quality, int32_t crf, int32_t max_frames,
                          int32_t (*progress_cb)(double), int32_t* out_frames,
                          int32_t* out_width, int32_t* out_height, char** out_error) {
    if (out_frames != nullptr) *out_frames = 0;
    if (out_width != nullptr) *out_width = 0;
    if (out_height != nullptr) *out_height = 0;
    if (out_error != nullptr) *out_error = nullptr;
    if (editor == nullptr || out_path == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
#ifdef NAIROCLIP_HAS_FFMPEG
    // 1) 找素材
    const MediaAsset* asset = nullptr;
    for (const auto& a : editor->project.assets) {
        if (a.id.value == asset_id) {
            asset = &a;
            break;
        }
    }
    if (asset == nullptr) {
        setDetail(out_error, "找不到该素材");
        return failNc(NC_ERROR_NOT_FOUND, "素材不存在");
    }
    if (asset->type != MediaType::Video) {
        setDetail(out_error, "代理只对视频素材有意义（音频解码开销本来就低）");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "素材类型不支持");
    }

    // 2) 算代理尺寸
    const ProxyQuality q = (quality == 1) ? ProxyQuality::Quarter : ProxyQuality::Half;
    int tw = 0;
    int th = 0;
    proxyTargetSize(asset->width, asset->height, q, tw, th);
    if (tw <= 0 || th <= 0) {
        setDetail(out_error, "无法计算代理尺寸（素材尺寸未知）");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "素材尺寸非法");
    }

    // 3) 打开原片与代理写入器
    FFmpegMediaReader reader;
    const Result openResult = reader.open(asset->path);
    if (!openResult.isOk()) {
        setDetail(out_error, openResult.message);
        return failResult(openResult);
    }
    FFmpegMediaWriter writer;
    WriterConfig config;
    config.width = tw;
    config.height = th;
    config.frameRate = asset->frameRate;
    config.crf = crf > 0 ? crf : 28;
    config.includeAudio = false;   // 代理为纯视频（约定见 proxy.h）
    /* 编码格式：**默认 h264，但发布构建里只走系统硬件编码器**。
       无硬件编码器时这里会失败并返回明确错误 —— 平台层应提示
       「本设备不支持生成代理」，而不是静默失败。 */
    const Result writerOpen = writer.open(out_path, config);
    if (!writerOpen.isOk()) {
        setDetail(out_error, writerOpen.message);
        return failResult(writerOpen);
    }

    // 4) 逐帧转码
    /* 三元不能混 lambda 与 nullptr_t（类型不同）。
       先构造 std::function，再传 —— 空 function 与「不传」等价。 */
    std::function<bool(double)> progress;
    if (progress_cb != nullptr) {
        progress = [progress_cb](double p) { return progress_cb(p) != 0; };
    }
    const ProxyGenerateResult gen =
        generateProxyFrames(reader, writer, tw, th, max_frames, progress);
    reader.close();
    if (!gen.result.isOk()) {
        writer.abort();
        setDetail(out_error, gen.result.message);
        // 用户取消 → 用 CANCELLED 语义返回，平台层据此不提示「失败」
        return gen.cancelled ? failNc(NC_ERROR_CANCELLED, "已取消")
                             : failResult(gen.result);
    }
    const Result finishResult = writer.finish();
    if (!finishResult.isOk()) {
        setDetail(out_error, finishResult.message);
        return failResult(finishResult);
    }

    if (out_frames != nullptr) *out_frames = static_cast<int32_t>(gen.framesWritten);
    if (out_width != nullptr) *out_width = gen.proxyWidth;
    if (out_height != nullptr) *out_height = gen.proxyHeight;

    // 5) 登记为「已就绪」
    ProxyRecord record;
    record.asset = AssetId{asset_id};
    record.path = out_path;
    record.width = gen.proxyWidth;
    record.height = gen.proxyHeight;
    record.quality = q;
    record.status = ProxyStatus::Ready;
    editor->project.proxies.upsert(std::move(record));
    return NC_OK;
#else
    setDetail(out_error, "此构建未包含 FFmpeg");
    return failNc(NC_ERROR_UNSUPPORTED, "不支持");
#endif
}

int32_t nc_proxy_clear_records(NcEditor* editor) {
    if (editor == nullptr) {
        return -1;
    }
    const int32_t count = static_cast<int32_t>(editor->project.proxies.records.size());
    editor->project.proxies.clear();
    return count;
}

// ---- 导出预设 / 资源预估 ----

int32_t nc_export_presets(int32_t* out_ids, int32_t capacity, int32_t* out_count) {
    const auto& presets = builtinExportPresets();
    if (out_count != nullptr) {
        *out_count = static_cast<int32_t>(presets.size());
    }
    if (out_ids != nullptr) {
        const int32_t limit = capacity < static_cast<int32_t>(presets.size())
                                  ? capacity
                                  : static_cast<int32_t>(presets.size());
        for (int32_t i = 0; i < limit; ++i) {
            out_ids[i] = static_cast<int32_t>(presets[static_cast<std::size_t>(i)].id);
        }
    }
    return NC_OK;
}

int32_t nc_export_preset_info(int32_t preset_id, int32_t* out_width, int32_t* out_height,
                              int32_t* out_fps, int32_t* out_requires_pro, char** out_label) {
    if (preset_id < 0 || preset_id > 5) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    const ExportPreset& preset = exportPreset(static_cast<ExportPresetId>(preset_id));
    if (out_width != nullptr) *out_width = preset.width;
    if (out_height != nullptr) *out_height = preset.height;
    if (out_fps != nullptr) *out_fps = preset.fps;
    if (out_requires_pro != nullptr) *out_requires_pro = preset.requiresPro ? 1 : 0;
    if (out_label != nullptr) *out_label = dupString(preset.label);
    return NC_OK;
}

int32_t nc_export_estimate(int32_t width, int32_t height, int32_t fps, int64_t duration_us,
                           double video_bitrate_mbps, int32_t include_audio,
                           int64_t* out_file_size_bytes, double* out_render_seconds,
                           char** out_size_text, char** out_time_text) {
    const double durationSeconds = static_cast<double>(duration_us) / 1000000.0;
    const ExportEstimate estimate = estimateExport(width, height, fps, durationSeconds,
                                                   video_bitrate_mbps, include_audio != 0);
    if (out_file_size_bytes != nullptr) *out_file_size_bytes = estimate.fileSizeBytes;
    if (out_render_seconds != nullptr) *out_render_seconds = estimate.renderSeconds;
    if (out_size_text != nullptr) *out_size_text = dupString(estimate.fileSizeText());
    if (out_time_text != nullptr) *out_time_text = dupString(estimate.renderTimeText());
    return NC_OK;
}

int32_t nc_export_setup_preset(NcEditor* editor, int32_t preset_id,
                               int32_t crf, int32_t* out_width,
                               int32_t* out_height, int32_t* out_fps, int32_t* out_downgraded,
                               char** out_preset_name, char** out_warning) {
    if (editor == nullptr || preset_id < 0 || preset_id > 5) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const PresetExportSetup setup = setupPresetExport(
        static_cast<ExportPresetId>(preset_id), editor->entitlement,
        static_cast<std::int64_t>(std::time(nullptr)),
        crf > 0 ? crf : 23);
    if (out_width != nullptr) *out_width = setup.width;
    if (out_height != nullptr) *out_height = setup.height;
    if (out_fps != nullptr) *out_fps = setup.fps;
    if (out_downgraded != nullptr) *out_downgraded = setup.downgradedForFree ? 1 : 0;
    if (out_preset_name != nullptr) *out_preset_name = dupString(setup.writer.preset);
    if (out_warning != nullptr) {
        *out_warning =
            dupString(setup.warnings.empty() ? std::string() : setup.warnings.front());
    }
    return NC_OK;
}

// ---- 口播精剪 ----

int32_t nc_speech_analyze(NcEditor* editor, uint64_t asset_id, int64_t* out_speech_us,
                          int64_t* out_silence_us, double* out_keep_ratio,
                          int32_t* out_segment_count, char** out_note, char** out_error) {
    if (editor == nullptr || asset_id == 0) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return -1;
    }
    const MediaAsset* asset = editor->project.findAsset(AssetId{asset_id});
    if (asset == nullptr) {
        if (out_error != nullptr) *out_error = dupString("素材不存在");
        return -1;
    }
    SpeechActivityResult result;
SpeechSourceReaderFactory readerFactory;
    result = analyzeAssetSpeech(*asset, &readerFactory);
    if (out_speech_us != nullptr) *out_speech_us = toMicroseconds(result.speechDuration);
    if (out_silence_us != nullptr) *out_silence_us = toMicroseconds(result.silenceDuration);
    if (out_keep_ratio != nullptr) *out_keep_ratio = result.keepRatio;
    if (out_segment_count != nullptr) {
        *out_segment_count = static_cast<int32_t>(result.keepSegments.size());
    }
    if (out_note != nullptr) *out_note = dupString(result.note);
    if (out_error != nullptr) *out_error = nullptr;
    if (!result.valid()) {
        return 0;  // 无有效语音：返回 0（由 note 说明）
    }
    return static_cast<int32_t>(result.keepSegments.size());
}

int32_t nc_speech_cut_apply(NcEditor* editor, int32_t track_index, char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return -1;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return -1;
    }
    // 选择目标轨道（默认首个音频轨）
    int32_t index = track_index;
    if (index < 0) {
        index = -1;
        for (std::size_t i = 0; i < seq->tracks.size(); ++i) {
            if (seq->tracks[i].type == TrackType::Audio) {
                index = static_cast<int32_t>(i);
                break;
            }
        }
        if (index < 0) {
            if (out_error != nullptr) *out_error = dupString("工程没有音频轨");
            return -1;
        }
    }
    if (static_cast<std::size_t>(index) >= seq->tracks.size()) {
        if (out_error != nullptr) *out_error = dupString("轨道下标越界");
        return -1;
    }
    const Track& track = seq->tracks[static_cast<std::size_t>(index)];
    if (track.type != TrackType::Audio) {
        if (out_error != nullptr) *out_error = dupString("口播精剪仅支持音频轨");
        return -1;
    }
    if (track.clips.empty()) {
        if (out_error != nullptr) *out_error = dupString("轨道无片段");
        return -1;
    }
    // 以首个片段的素材做语音分析（多素材场景由平台层分段调用）
    const MediaAsset* asset = editor->project.findAsset(track.clips.front().asset);
    if (asset == nullptr) {
        if (out_error != nullptr) *out_error = dupString("片段引用的素材不存在");
        return -1;
    }
    SpeechActivityResult activity;
SpeechSourceReaderFactory readerFactory;
    activity = analyzeAssetSpeech(*asset, &readerFactory);
    if (!activity.valid()) {
        if (out_error != nullptr) {
            *out_error = dupString(activity.note.empty() ? "语音分析无效" : activity.note);
        }
        return -1;
    }
    // 收集该轨道全部片段 ID
    std::vector<ClipId> clipIds;
    clipIds.reserve(track.clips.size());
    for (const auto& clip : track.clips) {
        clipIds.push_back(clip.id);
    }
    const SpeechCutApplyResult applyResult = applySpeechCut(
        *editor->editor, editor->project, seq->id, track.id, clipIds, activity);
    if (!applyResult.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(applyResult.result.message);
        return -1;
    }
    if (out_error != nullptr) *out_error = nullptr;
    return static_cast<int32_t>(applyResult.clipsInserted);
}

// ---- 蒙版 ----

int32_t nc_set_clip_mask(NcEditor* editor, int32_t track_index, uint64_t clip_id, int32_t shape,
                         double center_x, double center_y, double rotation_degrees, double width,
                         double height, double feather, double corner_radius, int32_t invert) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    MaskShape maskShape;
    if (!maskShapeFromInt(shape, maskShape)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    Mask mask;
    mask.shape = maskShape;
    mask.centerX = center_x;
    mask.centerY = center_y;
    mask.rotationDegrees = rotation_degrees;
    mask.width = width;
    mask.height = height;
    mask.feather = feather;
    mask.cornerRadius = corner_radius;
    mask.invert = invert != 0;
    return failResult(editor->editor->setClipMask(main->id, trackId, ClipId{clip_id}, mask));
}

int32_t nc_get_clip_mask(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                         int32_t* out_shape, double* out_center_x, double* out_center_y,
                         double* out_rotation_degrees, double* out_width, double* out_height,
                         double* out_feather, double* out_corner_radius, int32_t* out_invert) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return -1;
    }
    if (!clip->hasMask) {
        if (out_shape != nullptr) *out_shape = 0;
        return 0;
    }
    if (out_shape != nullptr) *out_shape = static_cast<int32_t>(clip->mask.shape);
    if (out_center_x != nullptr) *out_center_x = clip->mask.centerX;
    if (out_center_y != nullptr) *out_center_y = clip->mask.centerY;
    if (out_rotation_degrees != nullptr) *out_rotation_degrees = clip->mask.rotationDegrees;
    if (out_width != nullptr) *out_width = clip->mask.width;
    if (out_height != nullptr) *out_height = clip->mask.height;
    if (out_feather != nullptr) *out_feather = clip->mask.feather;
    if (out_corner_radius != nullptr) *out_corner_radius = clip->mask.cornerRadius;
    if (out_invert != nullptr) *out_invert = clip->mask.invert ? 1 : 0;
    return 1;
}

// ---- 智能抠像 / 色度抠像 ----

int32_t nc_matting_access(const NcEditor* editor, int32_t quality, int32_t* out_quality,
                          char** out_reason) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    MattingQuality requested;
    if (!mattingQualityFromInt(quality, requested)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    const bool proActive = editor->entitlement.proActiveAt(
        static_cast<std::int64_t>(std::time(nullptr)));
    const MattingAccess access = mattingAccessFor(proActive, requested);
    if (out_quality != nullptr) *out_quality = static_cast<int32_t>(access.quality);
    if (out_reason != nullptr) *out_reason = dupString(access.reason);
    return access.allowed ? 1 : 0;
}

int32_t nc_set_clip_chroma_key(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               const char* key_color, double inner_threshold,
                               double outer_threshold, double spill_suppression,
                               int32_t quality, int32_t enabled) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    MattingQuality requested;
    if (!mattingQualityFromInt(quality, requested)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    if (enabled == 0) {
        return failResult(editor->editor->setClipChromaKey(main->id, trackId, ClipId{clip_id}, ChromaKey{},
                                             false));
    }
    // Pro 门控（fail-closed：非 Pro 不允许色度抠像；文档权益矩阵 Pro 专属）
    const bool proActive = editor->entitlement.proActiveAt(
        static_cast<std::int64_t>(std::time(nullptr)));
    const MattingAccess access = mattingAccessFor(proActive, requested);
    if (!access.allowed) {
        return failNc(NC_ERROR_UNSUPPORTED, "调用失败");
    }
    ChromaKey key;
    key.keyColorRgb = 0x00FF00;
    if (key_color != nullptr && key_color[0] != '\0') {
        const std::uint32_t parsed = chromaKeyColorFromString(key_color);
        if (parsed == 0xFFFFFFFFu) {
            return NC_ERROR_INVALID_ARGUMENT;  // 键控色非法
        }
        key.keyColorRgb = parsed;
    }
    key.innerThreshold = inner_threshold > 0.0 ? inner_threshold : key.innerThreshold;
    key.outerThreshold = outer_threshold > 0.0 ? outer_threshold : key.outerThreshold;
    key.spillSuppression =
        spill_suppression >= 0.0 ? spill_suppression : key.spillSuppression;
    if (!key.valid()) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "取值超出允许范围");
    }
    key = chromaKeyForQuality(key, access.quality);
    return failResult(editor->editor->setClipChromaKey(main->id, trackId, ClipId{clip_id}, key, true));
}

int32_t nc_get_clip_chroma_key(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               uint32_t* out_key_color_rgb, double* out_inner,
                               double* out_outer, double* out_spill) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return -1;
    }
    if (!clip->hasChromaKey) {
        return 0;
    }
    if (out_key_color_rgb != nullptr) *out_key_color_rgb = clip->chromaKey.keyColorRgb;
    if (out_inner != nullptr) *out_inner = clip->chromaKey.innerThreshold;
    if (out_outer != nullptr) *out_outer = clip->chromaKey.outerThreshold;
    if (out_spill != nullptr) *out_spill = clip->chromaKey.spillSuppression;
    return 1;
}

double nc_chroma_key_estimate(const uint8_t* rgba, int32_t width, int32_t height,
                              const char* key_color, double inner_threshold,
                              double outer_threshold, double spill_suppression,
                              int32_t quality) {
    if (rgba == nullptr || width <= 0 || height <= 0) {
        return -1.0;
    }
    MattingQuality requested;
    if (!mattingQualityFromInt(quality, requested)) {
        return -1.0;
    }
    ChromaKey key;
    if (key_color != nullptr && key_color[0] != '\0') {
        const std::uint32_t parsed = chromaKeyColorFromString(key_color);
        if (parsed == 0xFFFFFFFFu) {
            return -1.0;
        }
        key.keyColorRgb = parsed;
    }
    key.innerThreshold = inner_threshold > 0.0 ? inner_threshold : key.innerThreshold;
    key.outerThreshold = outer_threshold > 0.0 ? outer_threshold : key.outerThreshold;
    key.spillSuppression =
        spill_suppression >= 0.0 ? spill_suppression : key.spillSuppression;
    if (!key.valid()) {
        return -1.0;
    }
    key = chromaKeyForQuality(key, requested);
    return chromaKeyCoverageRatio(rgba, width, height, key, 2);
}

// ---- 画中画混合模式（文档第二段 5.9）----

int32_t nc_set_clip_blend_mode(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               int32_t mode) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    BlendMode blendMode;
    if (!blendModeFromInt(mode, blendMode)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    return failResult(editor->editor->setClipBlendMode(main->id, trackId, ClipId{clip_id}, blendMode));
}

int32_t nc_blend_mode_count(void) {
    return kBlendModeCount;
}

const char* nc_blend_mode_name(int32_t mode) {
    BlendMode bm;
    if (!blendModeFromInt(mode, bm)) {
        return "";
    }
    return blendModeName(bm);
}

int32_t nc_get_clip_blend_mode(const NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return -1;
    }
    return static_cast<int32_t>(clip->blendMode);
}

// ---------------------------------------------------------------------------
// 画面变换（画中画的位置/大小/旋转；PIP_GESTURE_PLAN.md G2）
// ---------------------------------------------------------------------------

int32_t nc_set_clip_transform(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                              int32_t enabled, double scale,
                              double pos_x, double pos_y,
                              double rotation_degrees, int32_t anchor) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;

    ClipTransform tf;
    tf.enabled = enabled != 0;
    tf.scale = scale;
    tf.posX = pos_x;
    tf.posY = pos_y;
    tf.rotation = rotation_degrees;
    tf.anchor = anchor;
    tf.clamp();   // 越界钳制不报错（与 XformParams::clamp 一致）
    return failResult(editor->editor->setClipTransform(main->id, trackId, ClipId{clip_id}, tf));
}

int32_t nc_get_clip_transform(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                              int32_t* out_enabled, double* out_scale,
                              double* out_pos_x, double* out_pos_y,
                              double* out_rotation_degrees, int32_t* out_anchor) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    ClipTransform tf;
    if (!editor->editor->getClipTransform(editor->project, main->id, trackId,
                                          ClipId{clip_id}, tf)) {
        return failNc(NC_ERROR_NOT_FOUND, "片段不存在");
    }
    if (out_enabled != nullptr) *out_enabled = tf.enabled ? 1 : 0;
    if (out_scale != nullptr) *out_scale = tf.scale;
    if (out_pos_x != nullptr) *out_pos_x = tf.posX;
    if (out_pos_y != nullptr) *out_pos_y = tf.posY;
    if (out_rotation_degrees != nullptr) *out_rotation_degrees = tf.rotation;
    if (out_anchor != nullptr) *out_anchor = tf.anchor;
    return NC_OK;
}

int32_t nc_clear_clip_transform(NcEditor* editor, int32_t track_index, uint64_t clip_id) {
    // 与 set(enabled=0) 等价，但作为独立入口存在：
    // UI 的「重置」应是单独撤销步，而不是混进「设置画面变换」。
    return nc_set_clip_transform(editor, track_index, clip_id, 0, 1.0, 0.0, 0.0, 0.0, 4);
}

// ---------------------------------------------------------------------------
// LUT 调色（文档 Part 4-B 第 7 节；UI_BACKLOG P-01）
// ---------------------------------------------------------------------------

int32_t nc_set_clip_lut(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                        const char* path, double strength) {
    if (editor == nullptr || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    // NaN 会穿过所有比较（NaN < 0 与 NaN > 1 都是 false），
    // 必须先显式拦掉，否则一个 NaN 强度会写进工程且永远校验通过。
    if (!(strength >= 0.0 && strength <= 1.0)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "LUT 强度必须在 0..1");
    }
    SequenceId seqId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &seqId, &trackId, &code)) {
        return code;
    }
    const std::string lutPath = (path != nullptr) ? std::string(path) : std::string();
    return failResult(editor->editor->setClipLut(seqId, trackId, ClipId{clip_id}, lutPath,
                                                 strength));
}

int32_t nc_get_clip_lut(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                        char** out_path, double* out_strength) {
    if (editor == nullptr || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (track_index < 0 ||
        static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "track_index 越界");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "片段不存在");
    }
    // 未设置时输出空串而不是 NULL：UI 侧统一按字符串处理，不用到处判空。
    if (out_path != nullptr) *out_path = dupString(clip->lutPath);
    if (out_strength != nullptr) *out_strength = clip->lutStrength;
    return NC_OK;
}


int32_t nc_set_clip_color_grade(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                const double* master_xy, int32_t master_count,
                                const double* red_xy, int32_t red_count,
                                const double* green_xy, int32_t green_count,
                                const double* blue_xy, int32_t blue_count) {
    if (editor == nullptr || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 或片段 ID 无效");
    }
    const auto readCurve = [](const double* values, int32_t count, ColorCurve& out) {
        if (values == nullptr || count < static_cast<int32_t>(ColorCurve::kMinPoints) ||
            count > static_cast<int32_t>(ColorCurve::kMaxPoints)) return false;
        out.points.clear();
        out.points.reserve(static_cast<std::size_t>(count));
        for (int32_t i = 0; i < count; ++i) {
            out.points.push_back({values[i * 2], values[i * 2 + 1]});
        }
        return out.valid();
    };
    ColorGrade grade;
    if (!readCurve(master_xy, master_count, grade.master) ||
        !readCurve(red_xy, red_count, grade.red) ||
        !readCurve(green_xy, green_count, grade.green) ||
        !readCurve(blue_xy, blue_count, grade.blue)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "RGB 曲线必须为 2–32 个合法控制点");
    }
    SequenceId sequenceId;
    TrackId trackId;
    int32_t code = NC_OK;
    if (!resolveTrack(editor, track_index, &sequenceId, &trackId, &code)) return code;
    return failResult(editor->editor->setClipColorGrade(
        sequenceId, trackId, ClipId{clip_id}, grade));
}

int32_t nc_get_clip_color_grade(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                double* master_xy, int32_t master_capacity, int32_t* master_count,
                                double* red_xy, int32_t red_capacity, int32_t* red_count,
                                double* green_xy, int32_t green_capacity, int32_t* green_count,
                                double* blue_xy, int32_t blue_capacity, int32_t* blue_count) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 或片段目标无效");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) return failNc(NC_ERROR_NOT_FOUND, "主序列不存在");
    if (static_cast<std::size_t>(track_index) >= main->tracks.size())
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道索引越界");
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) return failNc(NC_ERROR_NOT_FOUND, "片段不存在");
    const auto writeCurve = [](const ColorCurve& curve, double* values,
                               int32_t capacity, int32_t* count) {
        if (count != nullptr) *count = static_cast<int32_t>(curve.points.size());
        if (values == nullptr) return true;
        if (capacity < static_cast<int32_t>(curve.points.size() * 2)) return false;
        for (std::size_t i = 0; i < curve.points.size(); ++i) {
            values[i * 2] = curve.points[i].input;
            values[i * 2 + 1] = curve.points[i].output;
        }
        return true;
    };
    const ColorGrade& grade = clip->colorGrade;
    if (!writeCurve(grade.master, master_xy, master_capacity, master_count) ||
        !writeCurve(grade.red, red_xy, red_capacity, red_count) ||
        !writeCurve(grade.green, green_xy, green_capacity, green_count) ||
        !writeCurve(grade.blue, blue_xy, blue_capacity, blue_count)) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "RGB 曲线输出缓冲区容量不足");
    }
    return NC_OK;
}

int32_t nc_lut_validate_file(const char* path, int32_t* out_size, char** out_title,
                             char** out_message) {
    if (path == nullptr || path[0] == '\0') {
        if (out_message != nullptr) *out_message = dupString("路径为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "路径为空");
    }
    Lut3D lut;
    std::string error;
    if (!loadCubeLutFile(std::string(path), lut, error)) {
        // 明确把原因回给 UI：导入失败最常见的是 1D LUT 与 LUT_3D_SIZE 缺失，
        // 「调用失败」四个字对用户毫无用处。
        if (out_message != nullptr) *out_message = dupString(error);
        if (out_size != nullptr) *out_size = 0;
        if (out_title != nullptr) *out_title = dupString(std::string());
        return failNc(NC_ERROR_INVALID_ARGUMENT, error);
    }
    if (out_size != nullptr) *out_size = lut.size;
    if (out_title != nullptr) *out_title = dupString(lut.title);
    if (out_message != nullptr) *out_message = dupString(std::string());
    return NC_OK;
}

int32_t nc_lut_preset_count(void) { return lutPresetCount(); }

const char* nc_lut_preset_name(int32_t index) { return lutPresetName(index); }

int32_t nc_lut_preset_apply(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t preset_index, double strength, char** out_error) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        setDetail(out_error, "参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (preset_index < 0 || preset_index >= lutPresetCount()) {
        setDetail(out_error, "预设下标越界");
        return failNc(NC_ERROR_OUT_OF_RANGE, "预设不存在");
    }
    if (strength < 0.0 || strength > 1.0) {
        setDetail(out_error, "强度需在 0..1");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "强度越界");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        setDetail(out_error, "轨道下标越界");
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道不存在");
    }
    /* 应用方式：把预设写成一个**内存内 LUT 文件**再走既有管线？
       不 —— 那要落盘。这里直接构造 Lut3D 并交给 setClipLut 的
       内存版重载。若没有该重载，退化为「导出为临时 .cube」太重。
       见下方说明：我们改用 clip 的 lutPath 存一个**预设标识**
       （"preset:3"），渲染时识别前缀直接取内存表。 */
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    char marker[32];
    std::snprintf(marker, sizeof(marker), "preset:%d", preset_index);
    return failResult(editor->editor->setClipLut(main->id, trackId, ClipId{clip_id},
                                                 std::string(marker), strength));
}

int32_t nc_auto_edit(NcEditor* editor, int32_t track_index, const double* profile_shots,
                     int32_t shot_count, double avg_r, double avg_g, double avg_b,
                     double avg_saturation, double avg_contrast, const uint64_t* asset_ids,
                     const double* usable_seconds, int32_t material_count, int32_t apply_color,
                     char** out_error) {
    if (editor == nullptr || profile_shots == nullptr || shot_count <= 0 ||
        asset_ids == nullptr || usable_seconds == nullptr || material_count <= 0) {
        if (out_error != nullptr) *out_error = dupString("参数为空或数量非法");
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        if (out_error != nullptr) *out_error = dupString("轨道下标越界");
        return -1;
    }

    // 构造风格画像（只含节奏与色调）
    StyleProfile profile;
    std::vector<ShotBoundary> shots;
    shots.reserve(static_cast<std::size_t>(shot_count));
    for (int32_t i = 0; i < shot_count; ++i) {
        ShotBoundary b;
        b.start = Rational::make(static_cast<std::int64_t>(profile_shots[i * 4] * 1000.0), 1000);
        b.end = Rational::make(static_cast<std::int64_t>(profile_shots[i * 4 + 1] * 1000.0), 1000);
        shots.push_back(std::move(b));
    }
    profile.rhythm = analyzeRhythm(shots);
    profile.color = analyzeColor(avg_r, avg_g, avg_b, avg_saturation, avg_contrast);

    // 用户素材列表
    std::vector<MaterialSegment> material;
    material.reserve(static_cast<std::size_t>(material_count));
    for (int32_t i = 0; i < material_count; ++i) {
        MaterialSegment m;
        m.asset = AssetId{asset_ids[i]};
        m.usableDuration = Rational::make(
            static_cast<std::int64_t>(usable_seconds[i] * 1000.0 + 0.5), 1000);
        material.push_back(std::move(m));
    }

    AutoEditOptions options;
    options.applyColor = apply_color != 0;

    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    const AutoEditResult result = applyAutoEdit(*editor->editor, editor->project, main->id,
                                                trackId, profile, material, options);
    if (!result.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(result.result.message);
        return -1;
    }
    if (out_error != nullptr) *out_error = nullptr;
    return static_cast<int32_t>(result.clipsInserted);
}

#ifdef NAIROCLIP_HAS_FFMPEG
/* 导出实现的公共内核：额外接受视频编码格式。
   ------------------------------------------------------------------------
   拆出这一层的原因：`nc_export_run` 原先硬编码默认编码格式（h264），
   调用方无法指定。而在「H.264 只走系统硬件编码器」的策略下，
   无硬件编码器的设备会 fail-closed —— 此时用户需要能改用 VP9/AV1。
   没有这个参数，产品就没有任何退路。

   保留原 `nc_export_run` 签名（转发到这里，video_codec=nullptr → 默认 h264），
   避免破坏既有调用方与已发布的 ABI。 */
static int64_t ncExportRunImpl(NcEditor* editor, const char* out_path, int32_t crf,
                               int32_t include_audio, int32_t attach_ai_label,
                               const char* ai_label_text, const char* video_codec,
                               int32_t (*progress_cb)(double), char** out_error) {
    if (editor == nullptr || out_path == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return -1;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return -1;
    }
    const ExportPlan plan = compileExportPlan(editor->project, *seq);
    FFmpegReaderFactory readerFactory;
    class FFWriterFactory : public MediaWriterFactory {
    public:
        std::unique_ptr<MediaWriter> create() override {
            return std::make_unique<FFmpegMediaWriter>();
        }
    };
    FFWriterFactory writerFactory;
    ExportRunConfig config;
    config.outputPath = out_path;
    config.writer.width = plan.width;
    config.writer.height = plan.height;
    config.writer.frameRate = plan.frameRate;
    config.writer.crf = crf > 0 ? crf : 23;
    /* 编码格式：nullptr / 空串 → 保持 WriterConfig 默认（h264，兼容性优先）。
       合法值："h264" / "vp9" / "av1"。其它值按默认处理（不报错，
       因为这是「格式偏好」而非「必须成功」——真正不可用时编码器
       选择阶段会 fail-closed 并给出明确错误）。 */
    if (video_codec != nullptr && video_codec[0] != '\0') {
        config.writer.videoCodec = video_codec;
    }
    config.writer.includeAudio = include_audio != 0;
    // 必须同步 executor 侧：ExportExecutorOptions::outputAudio 默认是 true，
    // 不跟着 include_audio 走的话，include_audio=0 时会出现
    // 「executor 照样解码并混合整条音轨 → 回调 writeAudioBlock →
    //    writer 因 audioCodec==nullptr 静默丢弃」。
    // 结果是对的（输出无音轨），但白做一遍全音频解码 + 重采样，
    // 导出耗时和内存都翻倍；也让「按需关音频」这个参数形同虚设。
    config.executor.outputAudio = include_audio != 0;
    config.executor.attachAiLabel = attach_ai_label != 0;
    if (ai_label_text != nullptr && ai_label_text[0] != '\0') {
        config.executor.aiLabelText = ai_label_text;
    }
    // AI 隐式标识元数据（《人工智能生成合成内容标识办法》要求）：
    // 附加 AI 标识的导出自动写入容器元数据（显式标识 + 隐式标识成对出现）。
    if (attach_ai_label != 0) {
        const std::string feature =
            ai_label_text != nullptr && ai_label_text[0] != '\0' ? ai_label_text
                                                                 : "AI 生成";
        const std::vector<AiMetadataEntry> entries = buildAiMetadata("NairoClip", feature);
        for (const auto& entry : entries) {
            config.writer.aiMetadata.emplace_back(entry.key, entry.value);
        }
    }
    // 隐形水印（Pro 内容溯源；由 nc_watermark_set_export 配置）
    config.executor.invisibleWatermark = editor->invisibleWatermark;
    // 会员门控：免费/过期会员 → 输出降级 1080p + 附加水印（文档 3.10）。
    // 使用系统时钟做到期判定；tier 由平台层经服务端心跳维护（文档第 8 部分）。
    config.policy = makeExportPolicy(editor->entitlement,
                                     static_cast<std::int64_t>(std::time(nullptr)));
    // ---------------------------------------------------------------------
    // 线程安全：导出使用 Project **快照**，不直接读 editor->project。
    // ---------------------------------------------------------------------
    // 背景：runExport 会对 project 做只读访问（subtitlesAt + AudioMixer::prepare），
    // 但它在调用线程中持续整个导出过程（可能数分钟）。期间若用户在 UI 线程
    // 继续编辑（移动/删除片段），会与导出线程的遍历并发 —— 迭代器失效、
    // 读到已释放内存，表现为随机崩溃。
    //
    // 方案：在**调用线程**（此处）做一次深拷贝，导出全程只读快照。
    // 语义清晰：用户点下「导出」那一刻的画面状态即最终成片，
    // 之后的编辑不影响本次导出（与专业软件一致）。
    //
    // 代价：一次 Project 深拷贝（含 assets/sequences/tracks/clips 的 vector），
    // 典型工程 < 1MB，耗时远小于导出本身。
    const Project exportSnapshot = editor->project;
    const ExportRunResult result = runExport(
        plan, readerFactory, writerFactory, config,
        [progress_cb](double p) {
            if (progress_cb == nullptr) return true;
            return progress_cb(p) != 0;
        },
        &exportSnapshot);
    if (!result.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(result.result.message);
        return -1;
    }
    if (out_error != nullptr) *out_error = nullptr;
    return static_cast<int64_t>(result.stats.framesWritten);
}

int64_t nc_export_run(NcEditor* editor, const char* out_path, int32_t crf, int32_t include_audio,
                      int32_t attach_ai_label, const char* ai_label_text,
                      int32_t (*progress_cb)(double), char** out_error) {
    // 兼容入口：不指定编码格式 → 用默认（h264，走系统硬件编码器）
    return ncExportRunImpl(editor, out_path, crf, include_audio, attach_ai_label,
                           ai_label_text, nullptr, progress_cb, out_error);
}

int64_t nc_export_run_ex(NcEditor* editor, const char* out_path, int32_t crf,
                         int32_t include_audio, int32_t attach_ai_label,
                         const char* ai_label_text, const char* video_codec,
                         int32_t (*progress_cb)(double), char** out_error) {
    return ncExportRunImpl(editor, out_path, crf, include_audio, attach_ai_label,
                           ai_label_text, video_codec, progress_cb, out_error);
}

#else

int64_t nc_export_run(NcEditor*, const char*, int32_t, int32_t, int32_t, const char*,
                      int32_t (*)(double), char** out_error) {
    if (out_error != nullptr) *out_error = dupString("此构建未包含 FFmpeg");
    return -1;
}

int64_t nc_export_run_ex(NcEditor*, const char*, int32_t, int32_t, int32_t, const char*,
                         const char*, int32_t (*)(double), char** out_error) {
    if (out_error != nullptr) *out_error = dupString("此构建未包含 FFmpeg");
    return -1;
}

#endif

// ---- AI 模型管理（文档第 5 部分 + 第 8 部分）----

namespace {

/// 模型记录表 + 下载状态机的进程级存储（设备级资产；一个进程一份）。
ModelStore& modelStore() {
    static ModelStore store;
    return store;
}

ModelDownloadManager& modelDownloads() {
    static ModelDownloadManager manager;
    return manager;
}

}  // namespace

int32_t nc_model_catalog(char*** out_ids, int32_t capacity, int32_t* out_count) {
    const auto& catalog = builtinModelCatalog();
    if (out_count != nullptr) {
        *out_count = static_cast<int32_t>(catalog.size());
    }
    if (out_ids == nullptr) {
        return NC_OK;
    }
    if (capacity <= 0) {
        *out_ids = nullptr;
        return NC_OK;
    }
    const int32_t count = static_cast<int32_t>(
        std::min<std::size_t>(static_cast<std::size_t>(capacity), catalog.size()));
    char** items = new (std::nothrow) char*[static_cast<std::size_t>(count)];
    if (items == nullptr) {
        *out_ids = nullptr;
        return failNc(NC_ERROR_INTERNAL, "items 为空");
    }
    for (int32_t i = 0; i < count; ++i) {
        items[i] = dupString(catalog[static_cast<std::size_t>(i)].id);
    }
    *out_ids = items;
    return NC_OK;
}

int32_t nc_model_info(const char* model_id, char** out_name, char** out_description,
                      int32_t* out_size_bytes, char** out_version, int32_t* out_requires_pro,
                      int32_t* out_capability) {
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    const ModelInfo* info = findBuiltinModel(model_id);
    if (info == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "info 为空");
    }
    if (out_name != nullptr) *out_name = dupString(info->name);
    if (out_description != nullptr) *out_description = dupString(info->description);
    if (out_size_bytes != nullptr) {
        *out_size_bytes = static_cast<int32_t>(info->sizeBytes);
    }
    if (out_version != nullptr) *out_version = dupString(info->version);
    if (out_requires_pro != nullptr) *out_requires_pro = info->requiresPro ? 1 : 0;
    if (out_capability != nullptr) {
        *out_capability = static_cast<int32_t>(info->capability);
    }
    return NC_OK;
}

int32_t nc_model_status(const NcEditor* editor, const char* model_id) {
    if (editor == nullptr || model_id == nullptr) {
        return -1;
    }
    // 运行态优先（下载中/校验中）。
    const DownloadState* state = modelDownloads().find(model_id);
    if (state != nullptr) {
        if (state->phase == DownloadPhase::Downloading) return static_cast<int32_t>(ModelStatus::Downloading);
        if (state->phase == DownloadPhase::Verifying) return static_cast<int32_t>(ModelStatus::Verifying);
    }
    return static_cast<int32_t>(modelStore().statusOf(model_id));
}

int32_t nc_model_access_allowed(const NcEditor* editor, const char* model_id) {
    if (editor == nullptr || model_id == nullptr) {
        return -1;
    }
    const ModelInfo* info = findBuiltinModel(model_id);
    if (info == nullptr) {
        return -1;
    }
    return modelAccessAllowed(*info, editor->entitlement,
                              static_cast<std::int64_t>(std::time(nullptr)))
               ? 1
               : 0;
}

int32_t nc_model_download_begin(NcEditor* editor, const char* model_id, int64_t total_bytes,
                                int64_t now_unix) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    if (findBuiltinModel(model_id) == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "editor、model_id 为空");
    }
    return failResult(modelDownloads().begin(model_id, total_bytes, now_unix));
}

int32_t nc_model_download_progress(NcEditor* editor, const char* model_id,
                                   int64_t downloaded_bytes, int64_t now_unix) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    return failResult(modelDownloads().markProgress(model_id, downloaded_bytes, now_unix));
}

int32_t nc_model_download_pause(NcEditor* editor, const char* model_id, int64_t now_unix) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    return failResult(modelDownloads().pause(model_id, now_unix));
}

int32_t nc_model_download_resume(NcEditor* editor, const char* model_id, int64_t now_unix) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    return failResult(modelDownloads().resume(model_id, now_unix));
}

int32_t nc_model_download_cancel(NcEditor* editor, const char* model_id, int64_t now_unix) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    return failResult(modelDownloads().cancel(model_id, now_unix));
}

int32_t nc_model_download_finish(NcEditor* editor, const char* model_id, int64_t now_unix) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    return failResult(modelDownloads().finishDownload(model_id, now_unix));
}

int32_t nc_model_download_fail(NcEditor* editor, const char* model_id, const char* reason,
                               int64_t now_unix) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    const std::string text = reason != nullptr ? reason : "下载失败";
    return failResult(modelDownloads().fail(model_id, text, now_unix));
}

int32_t nc_model_download_state(const NcEditor* editor, const char* model_id, int32_t* out_phase,
                                int64_t* out_total_bytes, int64_t* out_downloaded_bytes,
                                char** out_message) {
    if (editor == nullptr || model_id == nullptr) {
        return -1;
    }
    const DownloadState* state = modelDownloads().find(model_id);
    if (state == nullptr) {
        return 0;
    }
    if (out_phase != nullptr) *out_phase = static_cast<int32_t>(state->phase);
    if (out_total_bytes != nullptr) *out_total_bytes = state->totalBytes;
    if (out_downloaded_bytes != nullptr) *out_downloaded_bytes = state->downloadedBytes;
    if (out_message != nullptr) *out_message = dupString(state->message);
    return 1;
}

int32_t nc_model_resume_plan(const NcEditor* editor, const char* model_id,
                             int64_t downloaded_bytes, int64_t* out_offset_bytes,
                             uint8_t* out_counter, int32_t* out_intra_block_skip) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    const ModelInfo* info = findBuiltinModel(model_id);
    if (info == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "info 为空");
    }
    const DownloadResumePlan plan =
        planDownloadResume(info->id, info->version, downloaded_bytes);
    if (!plan.valid) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    if (out_offset_bytes != nullptr) *out_offset_bytes = plan.offsetBytes;
    if (out_counter != nullptr) {
        std::memcpy(out_counter, plan.counter, kAesCtrCounterSize);
    }
    if (out_intra_block_skip != nullptr) {
        *out_intra_block_skip = static_cast<int32_t>(plan.intraBlockSkip);
    }
    return NC_OK;
}

int32_t nc_model_install(NcEditor* editor, const char* model_id, const uint8_t* ciphertext,
                         int64_t size, const char* path, const char* expected_sha256_hex,
                         int64_t now_unix, int32_t* out_installed, char** out_message) {
    if (editor == nullptr || model_id == nullptr || size < 0 ||
        (size > 0 && ciphertext == nullptr)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、model_id、ciphertext 为空");
    }
    const ModelInfo* info = findBuiltinModel(model_id);
    if (info == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "info 为空");
    }
    std::vector<std::uint8_t> payload;
    if (size > 0) {
        payload.assign(ciphertext, ciphertext + size);
    }
    const std::string digest = expected_sha256_hex != nullptr ? expected_sha256_hex : "";
    const ModelVerifyResult verified = verifyModelPayload(*info, payload, digest);

    if (out_installed != nullptr) *out_installed = verified.ok ? 1 : 0;
    if (out_message != nullptr) *out_message = dupString(verified.message);

    ModelRecord record;
    record.modelId = info->id;
    record.version = info->version;
    record.path = path != nullptr ? path : "";
    record.sizeBytes = verified.sizeBytes;
    record.sha256 = digest;
    record.installedAtUnix = now_unix;
    if (verified.ok) {
        record.status = ModelStatus::Installed;
        // 安装成功：结束下载状态机（若存在）。
        DownloadState* state = modelDownloads().find(info->id);
        if (state != nullptr && state->phase == DownloadPhase::Verifying) {
            modelDownloads().complete(info->id, now_unix);
        }
    } else {
        record.status = ModelStatus::Corrupt;
        record.note = verified.message;
        DownloadState* state = modelDownloads().find(info->id);
        if (state != nullptr) {
            modelDownloads().fail(info->id, verified.message, now_unix);
        }
    }
    modelStore().upsert(std::move(record));
    return NC_OK;
}

int32_t nc_model_remove(NcEditor* editor, const char* model_id) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id 为空");
    }
    modelStore().remove(model_id);
    modelDownloads().remove(model_id);
    return NC_OK;
}

int32_t nc_model_storage_stats(const NcEditor* editor, int64_t device_total_bytes,
                               int64_t device_free_bytes, int64_t* out_model_bytes,
                               int32_t* out_installed_count, int32_t* out_corrupt_count,
                               char** out_usage_text, char** out_model_text) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const ModelStorageStats stats =
        computeModelStorage(modelStore(), device_total_bytes, device_free_bytes);
    if (out_model_bytes != nullptr) *out_model_bytes = stats.modelBytes;
    if (out_installed_count != nullptr) *out_installed_count = stats.installedCount;
    if (out_corrupt_count != nullptr) *out_corrupt_count = stats.corruptCount;
    if (out_usage_text != nullptr) *out_usage_text = dupString(stats.usageText());
    if (out_model_text != nullptr) *out_model_text = dupString(stats.modelText());
    return NC_OK;
}

int32_t nc_model_decrypt(const char* model_id, const char* version, const uint8_t* key,
                         const uint8_t* ciphertext, int64_t size, int64_t offset,
                         uint8_t** out_plaintext, int64_t* out_size) {
    if (model_id == nullptr || version == nullptr || key == nullptr || size < 0 || offset < 0 ||
        (size > 0 && ciphertext == nullptr)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_id、version、key、ciphertext 为空");
    }
    std::vector<std::uint8_t> payload;
    if (size > 0) {
        payload.assign(ciphertext, ciphertext + size);
    }
    std::vector<std::uint8_t> plain = decryptModelPayloadAt(
        key, model_id, version, static_cast<std::uint64_t>(offset), payload);
    if (plain.size() != payload.size()) {
        return failNc(NC_ERROR_INTERNAL, "调用失败");
    }
    if (out_size != nullptr) *out_size = static_cast<int64_t>(plain.size());
    if (out_plaintext != nullptr) {
        if (plain.empty()) {
            *out_plaintext = nullptr;
        } else {
            std::uint8_t* buffer = new (std::nothrow) std::uint8_t[plain.size()];
            if (buffer == nullptr) {
                return failNc(NC_ERROR_INTERNAL, "buffer 为空");
            }
            std::memcpy(buffer, plain.data(), plain.size());
            *out_plaintext = buffer;
        }
    }
    return NC_OK;
}

void nc_free_buffer(uint8_t* buffer) { delete[] buffer; }

// ===========================================================================
// 第 2 批：预览渲染 / 缩略图 / 波形 / 场景检测 / 节拍检测 / 速度曲线 /
//          关键帧查询 / 标记 / 音画分离
// ===========================================================================

namespace {

/// 预览缓存签名。
///
/// 为什么不能只用 undoCount + redoCount（原来的写法有问题）：
///   undoCount() == cursor_，redoCount() == commands_.size() - cursor_，
///   两者之和恒等于 commands_.size()。于是「编辑 + 撤销」一减一加，
///   和不变 → 签名不变 → 缓存不失效，用户会看到撤销前的画面。
///
/// 现在的做法：签名里混入「编辑栈版本号」，由 Editor 在每次
/// 入栈/撤销/重做/清空时单调递增，撤销也一定变。
std::uint64_t previewSignatureOf(const NcEditor* editor) {
    const std::uint64_t edits = editor->editor->editRevision();
    const Sequence* seq = editor->project.mainSequence();
    std::uint64_t canvas = 0;
    if (seq != nullptr) {
        canvas = static_cast<std::uint64_t>(seq->width) * 1000003u +
                 static_cast<std::uint64_t>(seq->height);
    }
    return edits * 1000000007ull + editor->loadCount * 7919ull +
           editor->directEditCount * 104729ull + canvas;
}

/// 取（必要时重建）预览渲染器。
///
/// 重建代价说明：重建会丢掉解码器缓存与帧缓存，所以只在
/// 工程结构真的变了（签名变化）时重建。签名没变时直接复用，
/// 这是「播放/拖动不反复 open 解码器」的关键。
PreviewRenderer* ensurePreviewRenderer(NcEditor* editor) {
    if (editor == nullptr || editor->project.mainSequence() == nullptr) {
        return nullptr;
    }
    /* 非 FFmpeg 构建下 previewFactory 为空（只在 NAIROCLIP_HAS_FFMPEG 里创建）。
       继续往下会解引用空指针 —— 这里提前返回 nullptr，让调用方按
       「没有渲染器」降级（nc_preview_render 返回错误码、统计返回全 0），
       而不是把进程打崩。 */
    if (editor->previewFactory == nullptr) {
        return nullptr;
    }
    const std::uint64_t signature = previewSignatureOf(editor);
    if (editor->previewRenderer == nullptr) {
        editor->previewRenderer.reset(new (std::nothrow)
                                          PreviewRenderer(editor->project,
                                                          *editor->previewFactory));
        /* S1-1：重建后重新应用平台配置，避免工程切换丢掉设备调优的预算/缩放。 */
        if (editor->previewRenderer != nullptr) {
            editor->previewRenderer->setFrameCacheBudgetBytes(
                editor->previewCacheBudgetBytes);
            editor->previewRenderer->setCacheScale(editor->previewCacheScale);
        }
        editor->previewSignature = signature;
        editor->directEditCount = 0;  // 已并入签名（后续直接修改重新计数）
        editor->loadCount = 0;
    } else if (editor->previewSignature != signature) {
        // 结构变化：解码器可能仍有效（素材路径未变），但帧缓存必须作废。
        // 这里选择保留渲染器对象、只清帧缓存，避免重新 open 所有解码器。
        editor->previewRenderer->clearFrameCache();
        editor->previewSignature = signature;
        editor->directEditCount = 0;
        editor->loadCount = 0;
    }
    return editor->previewRenderer.get();
}

}  // namespace

int32_t nc_preview_render(NcEditor* editor, int64_t time_us, int32_t* out_width,
                          int32_t* out_height, uint8_t** out_rgba, uint64_t* out_clip_id,
                          double* out_opacity, double* out_scale, double* out_pos_x,
                          double* out_pos_y, double* out_rotation,
                          int32_t* out_transition_type, double* out_transition_progress) {
    // Initialize every optional output before validating arguments so callers
    // never observe stale pointers/metadata after an error.
    if (out_width != nullptr) *out_width = 0;
    if (out_height != nullptr) *out_height = 0;
    if (out_rgba != nullptr) *out_rgba = nullptr;
    if (out_clip_id != nullptr) *out_clip_id = 0;
    if (out_opacity != nullptr) *out_opacity = 0.0;
    if (out_scale != nullptr) *out_scale = 1.0;
    if (out_pos_x != nullptr) *out_pos_x = 0.0;
    if (out_pos_y != nullptr) *out_pos_y = 0.0;
    if (out_rotation != nullptr) *out_rotation = 0.0;
    if (out_transition_type != nullptr) *out_transition_type = -1;
    if (out_transition_progress != nullptr) *out_transition_progress = 0.0;
    if (editor == nullptr || time_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空或时间为负");
    }
#ifdef NAIROCLIP_HAS_FFMPEG
    PreviewRenderer* renderer = ensurePreviewRenderer(editor);
    if (renderer == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "renderer 为空");
    }
    const Time timelineTime = fromMicroseconds(time_us);
    const PreviewFrame frame = renderer->renderAt(timelineTime);
    // A timeline gap is a valid empty frame; an active video clip that produced
    // no pixels means its media backend/decoder failed. Do not report NC_OK
    // with a blank preview, which would hide unsupported system codecs.
    if (frame.rgba.empty() && frame.clipId == 0) {
        const Sequence* sequence = editor->project.mainSequence();
        bool hasActiveVideoClip = false;
        if (sequence != nullptr) {
            for (const auto& track : sequence->tracks) {
                if (track.type != TrackType::Video || track.hidden) continue;
                for (const auto& clip : track.clips) {
                    if (clip.enabled && clip.contains(timelineTime)) {
                        hasActiveVideoClip = true;
                        break;
                    }
                }
                if (hasActiveVideoClip) break;
            }
        }
        if (hasActiveVideoClip) {
            return failNc(NC_ERROR_UNSUPPORTED,
                          "当前片段无法通过已接入的系统媒体解码后端生成预览帧；"
                          "未回退到应用自带的软件解码器。");
        }
    }
    if (out_width != nullptr) *out_width = frame.width;
    if (out_height != nullptr) *out_height = frame.height;
    if (out_clip_id != nullptr) *out_clip_id = frame.clipId;
    if (out_opacity != nullptr) *out_opacity = frame.opacity;
    if (out_scale != nullptr) *out_scale = frame.scale;
    if (out_pos_x != nullptr) *out_pos_x = frame.posX;
    if (out_pos_y != nullptr) *out_pos_y = frame.posY;
    if (out_rotation != nullptr) *out_rotation = frame.rotation;
    if (out_transition_type != nullptr) *out_transition_type = frame.transitionType;
    if (out_transition_progress != nullptr) *out_transition_progress = frame.transitionProgress;
    if (out_rgba != nullptr) {
        const std::size_t bytes = frame.rgba.size();
        if (bytes == 0) {
            *out_rgba = nullptr;
        } else {
            // 无画面时刻：返回画布尺寸的纯黑帧（UI 显示黑场更直观）
            std::uint8_t* buffer = new (std::nothrow) std::uint8_t[bytes];
            if (buffer == nullptr) {
                return failNc(NC_ERROR_INTERNAL, "buffer 为空");
            }
            std::memcpy(buffer, frame.rgba.data(), bytes);
            *out_rgba = buffer;
        }
    }
    return NC_OK;
#else
    // 无 FFmpeg：预览无解码能力（明确失败，不伪造）
    (void)out_width; (void)out_height; (void)out_rgba; (void)out_clip_id;
    (void)out_opacity; (void)out_scale; (void)out_pos_x; (void)out_pos_y;
    (void)out_rotation; (void)out_transition_type; (void)out_transition_progress;
    return failNc(NC_ERROR_UNSUPPORTED, "调用失败");
#endif
}

char* nc_preview_subtitles(const NcEditor* editor, int64_t time_us) {
    if (editor == nullptr || time_us < 0) {
        return nullptr;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return nullptr;
    }
    std::vector<std::string> lines;
    for (const auto& cue : seq->subtitles.cues()) {
        if (cue.start <= fromMicroseconds(time_us) && fromMicroseconds(time_us) < cue.end()) {
            lines.push_back(cue.text);
        }
    }
    std::string joined;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) joined.push_back('\n');
        joined += lines[i];
    }
    return dupString(joined);
}

void nc_preview_invalidate(NcEditor* editor) {
    if (editor == nullptr) {
        return;
    }
    editor->previewRenderer.reset();
    ++editor->directEditCount;
}

int32_t nc_preview_cache_stats(const NcEditor* editor, int64_t* out_frame_hits,
                                int64_t* out_frame_misses, int64_t* out_reader_opens,
                                int32_t* out_cached_frames, int32_t* out_capacity) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    /* 必须先过 ensurePreviewRenderer：它负责「签名变了就清帧缓存」。
       直接读 editor->previewRenderer 会绕过这一步 —— 撤销之后缓存里仍是
       撤销前的帧，cached 会报成 1（过期数据）。这不是只为测试：
       用户撤销后打开性能面板，会看到假的缓存命中。 */
    ensurePreviewRenderer(const_cast<NcEditor*>(editor));
    // 渲染器还没建立 = 还没渲染过任何帧，统计全 0（不是错误）
    if (editor->previewRenderer == nullptr) {
        if (out_frame_hits != nullptr) *out_frame_hits = 0;
        if (out_frame_misses != nullptr) *out_frame_misses = 0;
        if (out_reader_opens != nullptr) *out_reader_opens = 0;
        if (out_cached_frames != nullptr) *out_cached_frames = 0;
        if (out_capacity != nullptr) *out_capacity = 0;
        return NC_OK;
    }
    const PreviewRenderer::CacheStats st = editor->previewRenderer->cacheStats();
    if (out_frame_hits != nullptr) *out_frame_hits = static_cast<int64_t>(st.frameHits);
    if (out_frame_misses != nullptr) *out_frame_misses = static_cast<int64_t>(st.frameMisses);
    if (out_reader_opens != nullptr) *out_reader_opens = static_cast<int64_t>(st.readerOpens);
    if (out_cached_frames != nullptr) *out_cached_frames = static_cast<int32_t>(st.cachedFrames);
    if (out_capacity != nullptr) {
        *out_capacity = static_cast<int32_t>(editor->previewRenderer->cacheCapacity());
    }
    return NC_OK;
}

/// 降采样缓存的专用统计（P2 之外的增量能力）。
///
/// 为什么不塞进 nc_preview_cache_stats：那是个已发布的 ABI，
/// 加参数会破坏二进制兼容。这里单独一个函数，只输出新增的量。
int32_t nc_preview_cache_stats_ex(NcEditor* editor, int64_t* out_invalidated_by_edit,
                                  int64_t* out_upscaled_from_cache, double* out_cache_scale) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    PreviewRenderer* renderer = ensurePreviewRenderer(editor);
    if (renderer == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "renderer 为空");
    }
    const PreviewRenderer::CacheStats st = renderer->cacheStats();
    if (out_invalidated_by_edit != nullptr) {
        *out_invalidated_by_edit = static_cast<int64_t>(st.invalidatedByEdit);
    }
    if (out_upscaled_from_cache != nullptr) {
        *out_upscaled_from_cache = static_cast<int64_t>(st.upscaledFromCache);
    }
    if (out_cache_scale != nullptr) {
        *out_cache_scale = renderer->cacheScale();
    }
    return NC_OK;
}

// ---- 缩略图 ----

int32_t nc_thumbnail_generate(NcEditor* editor, uint64_t asset_id, int32_t count,
                              int32_t max_width, int32_t max_height,
                              uint8_t** out_images, int64_t* out_times_us,
                              int32_t* out_count) {
    if (out_images != nullptr) *out_images = nullptr;
    if (out_count != nullptr) *out_count = 0;
    if (out_times_us != nullptr) {
        for (int32_t i = 0; i < count && i < 64; ++i) out_times_us[i] = 0;
    }
    if (editor == nullptr || asset_id == 0 || count < 0 || count > 64) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
#ifdef NAIROCLIP_HAS_FFMPEG
    const MediaAsset* asset = editor->project.findAsset(AssetId{asset_id});
    if (asset == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "asset 为空");
    }
    // Distinguish an absent file from an unavailable system decoder.
    // Never report success with an empty thumbnail list when decoding is unsupported.
    FFmpegMediaReader capabilityProbe;
    const Result readerOpen = capabilityProbe.open(asset->path);
    if (!readerOpen.isOk()) {
        return failResult(readerOpen);
    }
    capabilityProbe.close();

    ThumbnailConfig config;
    config.count = count > 0 ? count : 8;
    if (max_width > 0) config.maxWidth = max_width;
    if (max_height > 0) config.maxHeight = max_height;
    FFmpegMediaReader reader;
    const std::vector<Thumbnail> thumbs =
        generateThumbnails(reader, asset->path, asset->duration, config);
    if (thumbs.size() != static_cast<std::size_t>(config.count)) {
        return failNc(NC_ERROR_UNSUPPORTED,
                      "系统视频解码后端未能生成全部请求的缩略图；未使用软件解码回退。");
    }
    if (out_count != nullptr) *out_count = static_cast<int32_t>(thumbs.size());
    if (!thumbs.empty()) {
        editor->thumbnailWidth = thumbs.front().width;
        editor->thumbnailHeight = thumbs.front().height;
    }
    if (out_images != nullptr) {
        if (thumbs.empty()) {
            *out_images = nullptr;
        } else {
            // 输出为「拼接缓冲」：所有缩略图依次排列（每张 width×height×4）。
            // UI 按 stride = width*height*4 逐张切分。
            const std::size_t perImage = static_cast<std::size_t>(thumbs.front().width) *
                                         static_cast<std::size_t>(thumbs.front().height) * 4;
            std::uint8_t* buffer = new (std::nothrow) std::uint8_t[perImage * thumbs.size()];
            if (buffer == nullptr) {
                return failNc(NC_ERROR_INTERNAL, "buffer 为空");
            }
            for (std::size_t i = 0; i < thumbs.size(); ++i) {
                std::memcpy(buffer + perImage * i, thumbs[i].rgba.data(),
                            std::min(perImage, thumbs[i].rgba.size()));
            }
            *out_images = buffer;
        }
    }
    if (out_times_us != nullptr) {
        for (std::size_t i = 0; i < thumbs.size(); ++i) {
            out_times_us[i] = toMicroseconds(thumbs[i].sourceTime);
        }
    }
    return NC_OK;
#else
    (void)max_width; (void)max_height; (void)out_images; (void)out_times_us; (void)out_count;
    return failNc(NC_ERROR_UNSUPPORTED, "调用失败");
#endif
}

int32_t nc_thumbnail_size(const NcEditor* editor, int32_t* out_width, int32_t* out_height) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (out_width != nullptr) *out_width = editor->thumbnailWidth;
    if (out_height != nullptr) *out_height = editor->thumbnailHeight;
    return NC_OK;
}

// ---- 波形 ----

int32_t nc_waveform_generate(NcEditor* editor, uint64_t asset_id, int32_t bucket_count,
                             double* out_peak, int32_t* out_sample_rate,
                             int32_t* out_channels) {
    if (out_peak != nullptr) *out_peak = 0.0;
    if (out_sample_rate != nullptr) *out_sample_rate = 0;
    if (out_channels != nullptr) *out_channels = 0;
    if (editor == nullptr || asset_id == 0 || bucket_count < 0 || bucket_count > 100000) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    editor->waveformCache = Waveform{};
#ifdef NAIROCLIP_HAS_FFMPEG
    const MediaAsset* asset = editor->project.findAsset(AssetId{asset_id});
    if (asset == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "asset 为空");
    }
    FFmpegMediaReader reader;
    const Result readerOpen = reader.open(asset->path);
    if (!readerOpen.isOk()) {
        return failResult(readerOpen);
    }
    if (!reader.probe().hasAudioStream) {
        return failNc(NC_ERROR_NOT_FOUND, "素材没有音频流");
    }
    if (!reader.probe().audioDecoderAvailable) {
        return failNc(NC_ERROR_UNSUPPORTED,
                      "当前平台没有可用的系统音频解码器；未使用软件解码回退。");
    }
    // 上限保护：只解码前 120s 音频（波形显示无需全片；避免长素材 OOM/耗时）
    constexpr double kMaxSeconds = 120.0;
    const double durationSeconds =
        std::min(asset->duration.toDouble(), kMaxSeconds);
    std::vector<AudioBlock> blocks;
    AudioBlock block;
    while (reader.readAudioBlock(block)) {
        if (block.start.toDouble() >= durationSeconds) {
            break;
        }
        blocks.push_back(std::move(block));
    }
    reader.close();
    if (blocks.empty()) {
        return failNc(NC_ERROR_UNSUPPORTED,
                      "系统音频解码后端未输出采样数据；未使用软件解码回退。");
    }
    editor->waveformCache = buildWaveform(blocks, bucket_count > 0 ? bucket_count : 512);
    if (out_peak != nullptr) *out_peak = editor->waveformCache.peak();
    if (out_sample_rate != nullptr) *out_sample_rate = editor->waveformCache.sampleRate;
    if (out_channels != nullptr) *out_channels = editor->waveformCache.channels;
    return NC_OK;
#else
    (void)bucket_count; (void)out_peak; (void)out_sample_rate; (void)out_channels;
    return failNc(NC_ERROR_UNSUPPORTED, "调用失败");
#endif
}

int32_t nc_waveform_bucket_count(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    return static_cast<int32_t>(editor->waveformCache.buckets.size());
}

int32_t nc_waveform_bucket_get(const NcEditor* editor, int32_t index, double* out_min,
                               double* out_max, double* out_rms) {
    if (editor == nullptr || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const auto& buckets = editor->waveformCache.buckets;
    if (static_cast<std::size_t>(index) >= buckets.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "取值超出允许范围");
    }
    const WaveformBucket& bucket = buckets[static_cast<std::size_t>(index)];
    if (out_min != nullptr) *out_min = bucket.minValue;
    if (out_max != nullptr) *out_max = bucket.maxValue;
    if (out_rms != nullptr) *out_rms = bucket.rms;
    return NC_OK;
}

// ---- 场景检测 ----

int32_t nc_extract_audio(NcEditor* editor, uint64_t asset_id, const char* out_path,
                         char** out_error) {
    if (editor == nullptr || asset_id == 0 || out_path == nullptr || out_path[0] == '\0') {
        setDetail(out_error, "参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    const MediaAsset* asset = editor->project.findAsset(AssetId{asset_id});
    if (asset == nullptr) {
        setDetail(out_error, "素材不存在");
        return failNc(NC_ERROR_NOT_FOUND, "素材不存在");
    }
#ifndef NAIROCLIP_HAS_FFMPEG
    setDetail(out_error, "本构建未启用 FFmpeg，无法提取音频");
    return failNc(NC_ERROR_UNSUPPORTED, "未启用 FFmpeg");
#else
    /* 用「流复制」而不是解码再编码：
       提取音频只是把视频里的声音单独拿出来用，重编码既慢又有损。
       remux 保留原始音质，几秒的素材毫秒级完成。

       容器由 out_path 的**扩展名**决定（avformat_alloc_output_context2 自己推断）；
       容器装不下源编码时（例如把 Vorbis 塞进 .m4a）在建流阶段就会被拒，
       我们返回 UNSUPPORTED 并删掉半成品，不留坏文件。 */
    AVFormatContext* in = nullptr;
    if (avformat_open_input(&in, asset->path.c_str(), nullptr, nullptr) < 0) {
        setDetail(out_error, "打不开源文件：" + asset->path);
        return failNc(NC_ERROR_INTERNAL, "打不开源文件");
    }
    if (avformat_find_stream_info(in, nullptr) < 0) {
        avformat_close_input(&in);
        setDetail(out_error, "读不到流信息");
        return failNc(NC_ERROR_INTERNAL, "读不到流信息");
    }
    const int audioIdx = av_find_best_stream(in, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audioIdx < 0) {
        avformat_close_input(&in);
        setDetail(out_error, "该素材没有音频轨");
        return failNc(NC_ERROR_NOT_FOUND, "没有音频轨");
    }
    AVStream* inStream = in->streams[audioIdx];

    AVFormatContext* out = nullptr;
    if (avformat_alloc_output_context2(&out, nullptr, nullptr, out_path) < 0 || out == nullptr) {
        avformat_close_input(&in);
        setDetail(out_error, "无法识别输出格式（看文件扩展名）");
        return failNc(NC_ERROR_UNSUPPORTED, "无法识别输出格式");
    }
    AVStream* outStream = avformat_new_stream(out, nullptr);
    if (outStream == nullptr ||
        avcodec_parameters_copy(outStream->codecpar, inStream->codecpar) < 0) {
        avformat_free_context(out);
        avformat_close_input(&in);
        setDetail(out_error, "建输出流失败");
        return failNc(NC_ERROR_INTERNAL, "建输出流失败");
    }
    outStream->codecpar->codec_tag = 0;
    outStream->time_base = inStream->time_base;

    int ret = 0;
    if (!(out->oformat->flags & AVFMT_NOFILE)) {
        ret = avio_open(&out->pb, out_path, AVIO_FLAG_WRITE);
    }
    if (ret >= 0) ret = avformat_write_header(out, nullptr);
    if (ret < 0) {
        avformat_free_context(out);
        avformat_close_input(&in);
        std::remove(out_path);
        setDetail(out_error, "容器不支持该音频编码，请换 .m4a/.mp3");
        return failNc(NC_ERROR_UNSUPPORTED, "容器不支持该音频编码");
    }

    AVPacket* pkt = av_packet_alloc();
    while (pkt != nullptr && av_read_frame(in, pkt) >= 0) {
        if (pkt->stream_index == audioIdx) {
            av_packet_rescale_ts(pkt, inStream->time_base, outStream->time_base);
            pkt->stream_index = outStream->index;
            pkt->pos = -1;
            if (av_interleaved_write_frame(out, pkt) < 0) {
                break;
            }
        }
        av_packet_unref(pkt);
    }
    if (pkt != nullptr) {
        av_packet_free(&pkt);
    }
    av_write_trailer(out);
    if (!(out->oformat->flags & AVFMT_NOFILE) && out->pb != nullptr) {
        avio_closep(&out->pb);
    }
    avformat_free_context(out);
    avformat_close_input(&in);
    return NC_OK;
#endif
}

int32_t nc_ref_analyze(NcEditor* editor, uint64_t asset_id, char** out_json,
                       char** out_error) {
    if (editor == nullptr || asset_id == 0) {
        setDetail(out_error, "参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    const MediaAsset* asset = editor->project.findAsset(AssetId{asset_id});
    if (asset == nullptr) {
        setDetail(out_error, "素材不存在");
        return failNc(NC_ERROR_NOT_FOUND, "素材不存在");
    }
    RefStyleProfile profile;
    std::string err;
    if (!analyzeReferenceVideo(asset->path, profile, err)) {
        setDetail(out_error, err);
        return failNc(NC_ERROR_INTERNAL, err);
    }
    if (out_json != nullptr) *out_json = dupString(profile.toJson());
    return NC_OK;
}

namespace {
/// 参考转场类型 → 我们转场库的类型。
/// 说明：这是**物理类型到最近似功能**的映射，不是「复刻对方那个转场」。
/// 硬切映射为 Cut（占位，不产生过渡动画）。
int32_t mapTransitionKind(int32_t kind) {
    switch (kind) {
        case 1: return static_cast<int32_t>(TransitionType::Cut);            // 硬切
        case 2: return static_cast<int32_t>(TransitionType::CrossDissolve);  // 溶解
        case 3: return static_cast<int32_t>(TransitionType::SlideUp);        // 滑动
        case 4: return static_cast<int32_t>(TransitionType::WhipPan);        // 甩镜
        case 5: return static_cast<int32_t>(TransitionType::ZoomPunch);      // 缩放
        case 6: return static_cast<int32_t>(TransitionType::Rotate);         // 旋转
        case 7: return static_cast<int32_t>(TransitionType::FlashWhite);     // 闪光
        case 8: return static_cast<int32_t>(TransitionType::GlitchWarp);     // 故障
        case 9: return static_cast<int32_t>(TransitionType::WipeLeft);       // 擦除
        default: return -1;
    }
}
}  // namespace

int32_t nc_ref_apply(NcEditor* editor, int32_t track_index, const uint64_t* asset_ids,
                     const double* start_seconds, const double* durations, int32_t shot_count,
                     const int32_t* transition_kinds, double contrast, double saturation,
                     double shake_amplitude, double shake_frequency, double speed_amount,
                     const int32_t* effect_kinds, double effect_amount, int32_t lut_preset,
                     double lut_strength, char** out_error) {
    /* 计数类 API 的约定（与 nc_auto_edit 一致）：成功返回片段数，失败返回 -1。
       不能直接 return failNc(...) —— 它返回的是**正值**错误码（1..7），
       调用方按 n < 0 判断时会把失败当成「成功 1 个」。 */
    const auto failCount = [&](char** err, const char* msg) -> int32_t {
        setDetail(err, msg);
        return -1;
    };
    if (editor == nullptr || track_index < 0 || asset_ids == nullptr || start_seconds == nullptr ||
        durations == nullptr || shot_count <= 0) {
        return failCount(out_error, "参数为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failCount(out_error, "轨道不存在");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    if (!track.clips.empty()) {
        // 与 auto_edit 一致：只在空轨道上生成，避免破坏用户已有剪辑
        return failCount(out_error, "目标轨道不是空的，请先新建一条轨道");
    }

    /* 整段包在一个事务里 —— 用户按一次撤销就能把整个 AI 成片退掉。
       这是「AI 剪辑不黑箱」的底线：它产出的东西必须是可整体回滚的。 */
    editor->editor->beginTransaction("AI 剪辑");

    std::vector<uint64_t> clipIds;
    clipIds.reserve(static_cast<std::size_t>(shot_count));
    int64_t timelineUs = 0;
    for (int32_t i = 0; i < shot_count; ++i) {
        const int64_t startUs = static_cast<int64_t>(start_seconds[i] * 1e6);
        (void)startUs;   // 只作参数校验用途；时间轴位置由 timelineUs 决定
        /* 时长必须按**素材实际余量**钳制。
           参考镜头 3 秒、用户素材只有 2 秒时，如果直接按 3 秒插就会
           插入失败 —— 而且以前是整段失败，用户看到「生成失败」却不知道
           只是因为某一条短了半秒。现在按素材余量截短并继续。
           图片（isImage）没有固有时长，可以任意拉长，不钳制。 */
        double want = durations[i];
        const MediaAsset* asset = editor->project.findAsset(AssetId{asset_ids[i]});
        if (asset != nullptr && !asset->isImage()) {
            const double avail = asset->duration.toDouble() - start_seconds[i];
            if (avail > 0.05 && want > avail) want = avail;
        }
        const int64_t durUs = static_cast<int64_t>(want * 1e6);
        if (durUs <= 0) continue;
        /* 时间轴位置累计排（否则片段互相重叠）；
           start_seconds 是**源素材入点** —— AI 把长镜头切成多段时，
           每段从素材的不同位置取画面，不会重复同一帧。
           这两件事以前被我混成了一个参数，是 bug。 */
        Clip clip;
        clip.asset = AssetId{asset_ids[i]};
        clip.start = fromMicroseconds(timelineUs);
        clip.duration = fromMicroseconds(durUs);
        const int64_t srcIn = static_cast<int64_t>(start_seconds[i] * 1e6);
        clip.sourceIn = fromMicroseconds(srcIn < 0 ? 0 : srcIn);
        ClipId newId;
        const Result ins = editor->editor->insertClip(main->id, track.id, std::move(clip), &newId);
        const uint64_t clipId = ins.isOk() ? newId.value : 0;
        if (clipId != 0) timelineUs += durUs;
        if (clipId != 0) clipIds.push_back(clipId);
    }
    if (clipIds.empty()) {
        editor->editor->endTransaction();
        return failCount(out_error, "没有可用的素材片段");
    }

    // 转场：接到相邻片段之间（数量 = 片段数 - 1）
    if (transition_kinds != nullptr) {
        for (std::size_t i = 0; i + 1 < clipIds.size(); ++i) {
            const int32_t type = mapTransitionKind(transition_kinds[i]);
            if (type < 0 || type == static_cast<int32_t>(TransitionType::Cut)) continue;
            // 0.3s，但不超过任一相邻片段的一半
            const double limit = std::min(durations[i], durations[i + 1]) * 0.5;
            const int64_t durUs = static_cast<int64_t>(std::min(0.3, limit) * 1e6);
            if (durUs < 100000) continue;   // 太短没意义
            (void)nc_add_transition(editor, track_index, type, durUs, clipIds[i], clipIds[i + 1]);
        }
    }

    // 调色：把参考片的对比/饱和倾向落到每个片段上（1.0 表示不变，不加特效）
    const double c = contrast < 0.2 ? 0.2 : (contrast > 3.0 ? 3.0 : contrast);
    const double sat = saturation < 0.0 ? 0.0 : (saturation > 3.0 ? 3.0 : saturation);
    for (std::size_t i = 0; i < clipIds.size(); ++i) {
        if (std::fabs(c - 1.0) > 0.02) {
            (void)nc_add_effect(editor, track_index, clipIds[i],
                                static_cast<int32_t>(EffectType::Contrast), c);
        }
        if (std::fabs(sat - 1.0) > 0.02) {
            (void)nc_add_effect(editor, track_index, clipIds[i],
                                static_cast<int32_t>(EffectType::Saturation), sat);
        }
        /* 抖动：只有「分析置信度足够 + 幅度频率在合法区间」才加。
           注意这里用的是**测出来的**振幅与频率，不是随手给的 0.03。 */
        /* AI 自主特效：位置与类型由调度层决定（不是参考片反推）。
           effect_amount 只缩放幅度，不改变「加不加」——加不加是节奏判断。 */
        if (effect_kinds != nullptr && i < static_cast<std::size_t>(shot_count)) {
            const double amt = std::min(1.0, std::max(0.0, effect_amount));
            switch (effect_kinds[i]) {
                case 1:
                    (void)nc_add_effect(editor, track_index, clipIds[i],
                                        static_cast<int32_t>(EffectType::ZoomPunch),
                                        0.35 + 0.45 * amt);
                    break;
                case 2:
                    (void)nc_add_effect(editor, track_index, clipIds[i],
                                        static_cast<int32_t>(EffectType::RgbSplit),
                                        0.20 + 0.35 * amt);
                    break;
                case 3:
                    (void)nc_add_effect(editor, track_index, clipIds[i],
                                        static_cast<int32_t>(EffectType::Vignette),
                                        0.20 + 0.30 * amt);
                    break;
                case 4:
                    (void)nc_add_effect(editor, track_index, clipIds[i],
                                        static_cast<int32_t>(EffectType::Sharpen),
                                        1.2 + 1.6 * amt);
                    break;
                case 5:
                    (void)nc_add_effect(editor, track_index, clipIds[i],
                                        static_cast<int32_t>(EffectType::Flash),
                                        0.20 + 0.40 * amt);
                    break;
                default: break;
            }
        }
        /* B4-3 色调自动匹配：给每个片段套一个内置 LUT 预设。
           预设由调度层按参考片的色调统计挑选（暖/冷/低饱和/高对比），
           这里只负责落盘 —— 和 effect_kinds 一样的分工。 */
        if (lut_preset >= 0) {
            const int32_t lutCount = nc_lut_preset_count();
            if (lut_preset < lutCount) {
                const double s2 = lut_strength < 0.0 ? 0.0
                                 : (lut_strength > 1.0 ? 1.0 : lut_strength);
                (void)nc_lut_preset_apply(editor, track_index, clipIds[i], lut_preset, s2,
                                          nullptr);
            }
        }
        if (shake_amplitude > 0.001 && shake_frequency > 0.05) {
            const double amp = std::min(0.2, shake_amplitude);
            const double freq = std::min(20.0, shake_frequency);
            (void)nc_set_clip_shake(editor, track_index, clipIds[i], 0 /* 水平正弦 */, amp,
                                    freq, 0.0, 0.0, 0);
        }
    }

    /* 丝滑变速：对称正弦曲线（0 → +a → 0 → -a → 0）。
       关键点是**时长必须不变**：SpeedCurve 的时间轴时长是 ∫(1/speed)ds，
       不是 ∫speed ds。所以不能只让速度均值为 1 —— 要按积分归一化：
       求出 I = ∫(1/s)ds，再把所有速度乘以 I，此时 ∫(1/(s·I))ds = 1，
       时长精确保持原值，卡点切点不会错位。 */
    if (speed_amount > 0.001) {
        const double a = std::min(0.30, std::max(0.02, speed_amount));
        for (std::size_t i = 0; i < clipIds.size(); ++i) {
            const double srcSec = durations[i];
            if (srcSec <= 0.0) continue;
            double sp[5] = {1.0, 1.0 + a, 1.0, 1.0 - a, 1.0};
            double inv[5];
            for (int k = 0; k < 5; ++k) inv[k] = 1.0 / sp[k];
            // 等分 4 段的梯形积分
            const double integral = 0.125 * (inv[0] + 2 * inv[1] + 2 * inv[2] + 2 * inv[3] + inv[4]);
            if (integral <= 0.0) continue;
            for (int k = 0; k < 5; ++k) sp[k] *= integral;

            SpeedCurve curve;
            for (int k = 0; k < 5; ++k) {
                SpeedPoint pt;
                pt.sourceTime = fromMicroseconds(
                    static_cast<std::int64_t>(srcSec * 1e6 * (k / 4.0)));
                pt.speed = Rational::make(static_cast<std::int64_t>(sp[k] * 1000.0 + 0.5), 1000);
                pt.easing = Easing::easeInOut();
                (void)curve.addPoint(pt);
            }
            if (curve.invariantsHold()) {
                (void)editor->editor->setClipSpeedCurve(main->id, track.id, ClipId{clipIds[i]},
                                                        curve);
            }
        }
    }

    editor->editor->endTransaction();
    if (out_error != nullptr) *out_error = nullptr;
    return static_cast<int32_t>(clipIds.size());
}

int32_t nc_scene_detect(NcEditor* editor, double step_seconds, int32_t max_samples,
                        int32_t* out_boundary_count, double** out_boundaries) {
    if (out_boundary_count != nullptr) *out_boundary_count = 0;
    if (out_boundaries != nullptr) *out_boundaries = nullptr;
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
#ifdef NAIROCLIP_HAS_FFMPEG
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "seq 为空");
    }
    // 采集帧特征（真实解码；复用章节检测的采样约定）
    std::vector<FrameFeature> features;
    bool hasVideoAsset = false;
    int sampleCap = max_samples > 0 ? max_samples : 600;
    // 上一采样点状态（直方图差异 + 颜色差）
    std::vector<std::uint8_t> prevLuma;
    double prevR = 0.0;
    double prevG = 0.0;
    double prevB = 0.0;
    for (const auto& track : seq->tracks) {
        if (track.type != TrackType::Video || track.hidden) {
            continue;
        }
        for (const auto& clip : track.clips) {
            const MediaAsset* asset = editor->project.findAsset(clip.asset);
            if (asset == nullptr || asset->isImage()) {
                continue;
            }
            hasVideoAsset = true;
            FFmpegMediaReader reader;
            const Result readerOpen = reader.open(asset->path);
            if (!readerOpen.isOk()) {
                return failResult(readerOpen);
            }
            // 步长自适应：短片段细采样（0.25s），长片段粗采样（至 1s）
            const double clipSeconds = clip.duration.toDouble();
            double step = step_seconds > 0.0 ? step_seconds : clipSeconds / 24.0;
            if (step_seconds <= 0.0) {
                step = std::max(0.25, std::min(1.0, step));
            }
            if (step <= 0.0) step = 0.5;
            for (double local = 0.0; local < clipSeconds; local += step) {
                if (static_cast<int>(features.size()) >= sampleCap) {
                    break;
                }
                const Time localTime =
                    Rational::make(static_cast<std::int64_t>(local * 1000.0), 1000);
                const Time sourceTime =
                    clip.sourceTimeAt(localTime.isNegative() ? Time{} : localTime);
                if (!reader.seek(sourceTime).isOk()) {
                    break;
                }
                VideoFrame frame;
                if (!reader.readVideoFrame(frame)) {
                    break;
                }
                // 4x4 亮度网格 + 直方图差异（与章节检测采样约定一致：
                // 均值差对镜头切换敏感度不足，直方图差异是主信号）
                std::vector<std::uint8_t> lumaGrid;
                std::vector<int> hist(8, 0);
                const int stride = frame.stride > 0 ? frame.stride : frame.width * 4;
                for (int gy = 0; gy < 4; ++gy) {
                    for (int gx = 0; gx < 4; ++gx) {
                        const int sx = frame.width > 0 ? gx * frame.width / 4 : 0;
                        const int sy = frame.height > 0 ? gy * frame.height / 4 : 0;
                        const std::uint8_t* px =
                            frame.pixels.data() +
                            static_cast<std::size_t>(sy) * static_cast<std::size_t>(stride) +
                            static_cast<std::size_t>(sx) * 4;
                        const int lumaValue =
                            (px[0] * 299 + px[1] * 587 + px[2] * 114) / 1000;
                        lumaGrid.push_back(static_cast<std::uint8_t>(std::min(255, lumaValue)));
                        hist[std::min(7, lumaValue / 32)]++;
                    }
                }
                // 整帧均值（供颜色差）
                double sumR2 = 0.0;
                double sumG2 = 0.0;
                double sumB2 = 0.0;
                std::size_t count2 = 0;
                for (int y = 0; y < frame.height; y += 4) {
                    const std::uint8_t* row =
                        frame.pixels.data() +
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(stride);
                    for (int x = 0; x < frame.width; x += 4) {
                        const std::uint8_t* px = row + static_cast<std::size_t>(x) * 4;
                        sumR2 += px[0];
                        sumG2 += px[1];
                        sumB2 += px[2];
                        ++count2;
                    }
                }
                FrameFeature feature;
                feature.timestamp = clip.start + localTime;
                if (count2 > 0) {
                    feature.avgR = sumR2 / static_cast<double>(count2) / 255.0;
                    feature.avgG = sumG2 / static_cast<double>(count2) / 255.0;
                    feature.avgB = sumB2 / static_cast<double>(count2) / 255.0;
                }
                double diff = 0.0;
                if (!prevLuma.empty()) {
                    std::vector<int> prevHist(8, 0);
                    for (const auto v : prevLuma) {
                        prevHist[v / 32]++;
                    }
                    int sumAbs = 0;
                    int total = 0;
                    for (int i = 0; i < 8; ++i) {
                        sumAbs += std::abs(hist[static_cast<std::size_t>(i)] -
                                           prevHist[static_cast<std::size_t>(i)]);
                        total += std::max(hist[static_cast<std::size_t>(i)],
                                          prevHist[static_cast<std::size_t>(i)]);
                    }
                    diff = total > 0 ? static_cast<double>(sumAbs) / (2.0 * total) : 0.0;
                    const double colorDelta =
                        (std::abs(feature.avgR - prevR) + std::abs(feature.avgG - prevG) +
                         std::abs(feature.avgB - prevB)) /
                        3.0;
                    diff = std::max(diff, colorDelta * 3.0);  // 颜色差放大（与章节检测一致）
                }
                prevR = feature.avgR;
                prevG = feature.avgG;
                prevB = feature.avgB;
                prevLuma = std::move(lumaGrid);
                feature.histogramDiff = std::min(1.0, diff);
                features.push_back(feature);
            }
            reader.close();
        }
    }
    if (features.empty()) {
        return hasVideoAsset
                   ? failNc(NC_ERROR_UNSUPPORTED,
                            "系统视频解码后端未能输出场景检测帧；未使用软件解码回退。")
                   : failNc(NC_ERROR_NOT_FOUND, "没有可检测的视频片段");
    }
    const std::vector<ShotBoundary> shots =
        detectShots(features, seq->duration(), SceneDetectConfig{});
    if (out_boundary_count != nullptr) *out_boundary_count = static_cast<int32_t>(shots.size());
    if (out_boundaries != nullptr) {
        if (shots.empty()) {
            *out_boundaries = nullptr;
        } else {
            double* buffer = new (std::nothrow) double[shots.size() * 2];
            if (buffer == nullptr) {
                return failNc(NC_ERROR_INTERNAL, "buffer 为空");
            }
            for (std::size_t i = 0; i < shots.size(); ++i) {
                buffer[i * 2] = shots[i].start.toDouble();
                buffer[i * 2 + 1] = shots[i].end.toDouble();
            }
            *out_boundaries = buffer;
        }
    }
    return NC_OK;
#else
    (void)step_seconds; (void)max_samples; (void)out_boundary_count; (void)out_boundaries;
    return failNc(NC_ERROR_UNSUPPORTED, "调用失败");
#endif
}

// ---- 节拍检测 ----

/* 这两个辅助函数都直接使用 FFmpegMediaReader 解码音频，
   必须整体包在 NAIROCLIP_HAS_FFMPEG 里 —— 它们在原来的
   nc_beat_detect 内部时本来就在 #ifdef 范围内，
   抽成独立函数后若不重新加守卫，非 FFmpeg 构建会报
   "unknown type name 'FFmpegMediaReader'"。 */
#ifdef NAIROCLIP_HAS_FFMPEG

namespace {

/// 选择目标音频轨：track_index < 0 时取首个音频轨。失败返回 nullptr 并写 outError。
/* pickAudioTrack 的失败原因用错误码区分，而不是只靠一句文案。
   ------------------------------------------------------------------------
   为什么必须区分：调用方要返回**语义正确的错误码**。
   测试断言 track_index=9（越界）应得 OUT_OF_RANGE，
   而原来所有失败都返回 NOT_FOUND —— 调用方无法区分
   「你给的索引不存在」和「那条轨不是音频轨」，
   这两者对用户的提示完全不同。 */
enum class PickAudioError {
    None,
    NoSequence,
    IndexOutOfRange,
    NotAudioTrack,
};

const Track* pickAudioTrack(const NcEditor* editor, int32_t track_index,
                            PickAudioError* outErr, const char** outError) {
    if (outErr != nullptr) *outErr = PickAudioError::None;
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        *outError = "seq 为空";
        if (outErr != nullptr) *outErr = PickAudioError::NoSequence;
        return nullptr;
    }
    if (track_index >= 0) {
        if (static_cast<std::size_t>(track_index) >= seq->tracks.size()) {
            *outError = "轨道索引超出范围";
            if (outErr != nullptr) *outErr = PickAudioError::IndexOutOfRange;
            return nullptr;
        }
        const Track* t = &seq->tracks[static_cast<std::size_t>(track_index)];
        if (t->type != TrackType::Audio) {
            *outError = "目标轨道不是音频轨";
            if (outErr != nullptr) *outErr = PickAudioError::NotAudioTrack;
            return nullptr;
        }
        return t;
    }
    for (const auto& track : seq->tracks) {
        if (track.type == TrackType::Audio) {
            return &track;
        }
    }
    *outError = "工程里没有音频轨";
    return nullptr;
}

/// 采集目标音频轨的全部音频块，并映射到时间轴坐标。
/// 抽出来给 nc_beat_detect 与 nc_beat_sync_apply 共用 ——
/// 两边各抄一遍这段循环，迟早会改漏一处。
Result collectAudioBlocks(const NcEditor* editor, const Track& target,
                          std::vector<AudioBlock>* outBlocks) {
    if (outBlocks == nullptr) {
        return Result::fail(ErrorCode::InvalidArgument, "音频块输出为空");
    }
    for (const auto& clip : target.clips) {
        const MediaAsset* asset = editor->project.findAsset(clip.asset);
        if (asset == nullptr) {
            continue;
        }
        FFmpegMediaReader reader;
        const Result openResult = reader.open(asset->path);
        if (!openResult.isOk()) {
            return openResult;
        }
        if (!reader.probe().hasAudioStream) {
            return Result::fail(ErrorCode::NotFound, "素材没有音频流。");
        }
        if (!reader.probe().audioDecoderAvailable) {
            return Result::fail(ErrorCode::Unsupported,
                                "系统媒体后端没有可用的音频解码器；未使用软件解码回退。");
        }
        const Result seekResult = reader.seek(clip.sourceIn);
        if (!seekResult.isOk()) {
            return seekResult;
        }
        const Time sourceEnd = clip.sourceIn + clip.duration * clip.speed;
        AudioBlock block;
        std::size_t guard = 0;
        while (guard < 20000 && reader.readAudioBlock(block)) {
            ++guard;
            if (block.start >= sourceEnd) {
                break;
            }
            AudioBlock mapped = block;
            const Rational local =
                (block.start - clip.sourceIn) /
                (clip.speed.isPositive() ? clip.speed : Rational::make(1));
            mapped.start = clip.start + (local.isNegative() ? Time{} : local);
            outBlocks->push_back(std::move(mapped));
        }
        reader.close();
    }
    if (outBlocks->empty()) {
        return Result::fail(ErrorCode::Unsupported,
                            "系统音频解码后端未输出采样数据；未使用软件解码回退。");
    }
    return Result::ok();
}

}  // namespace

#endif  // NAIROCLIP_HAS_FFMPEG

int32_t nc_beat_detect(NcEditor* editor, int32_t track_index, double* out_bpm,
                       double* out_confidence, int32_t* out_beat_count, double** out_beats) {
    if (out_bpm != nullptr) *out_bpm = 0.0;
    if (out_confidence != nullptr) *out_confidence = 0.0;
    if (out_beat_count != nullptr) *out_beat_count = 0;
    if (out_beats != nullptr) *out_beats = nullptr;
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
#ifdef NAIROCLIP_HAS_FFMPEG
    const char* trackError = nullptr;
    PickAudioError pickErr = PickAudioError::None;
    const Track* target = pickAudioTrack(editor, track_index, &pickErr, &trackError);
    if (target == nullptr) {
        /* 索引越界 → OUT_OF_RANGE（参数问题）
           不是音频轨 / 无序列 → NOT_FOUND（内容问题） */
        const int32_t code = (pickErr == PickAudioError::IndexOutOfRange)
                                 ? NC_ERROR_OUT_OF_RANGE
                                 : NC_ERROR_NOT_FOUND;
        return failNc(code, trackError);
    }
    std::vector<AudioBlock> blocks;
    const Result collectResult = collectAudioBlocks(editor, *target, &blocks);
    if (!collectResult.isOk()) {
        return failResult(collectResult);
    }
    const BeatAnalysis analysis = analyzeBeats(blocks, BeatDetectConfig{});
    if (out_bpm != nullptr) *out_bpm = analysis.bpm;
    if (out_confidence != nullptr) *out_confidence = analysis.confidence;
    if (out_beat_count != nullptr) *out_beat_count = static_cast<int32_t>(analysis.beats.size());
    if (out_beats != nullptr) {
        if (analysis.beats.empty()) {
            *out_beats = nullptr;
        } else {
            double* buffer = new (std::nothrow) double[analysis.beats.size()];
            if (buffer == nullptr) {
                return failNc(NC_ERROR_INTERNAL, "buffer 为空");
            }
            for (std::size_t i = 0; i < analysis.beats.size(); ++i) {
                buffer[i] = analysis.beats[i].time.toDouble();
            }
            *out_beats = buffer;
        }
    }
    return NC_OK;
#else
    (void)track_index; (void)out_bpm; (void)out_confidence; (void)out_beat_count; (void)out_beats;
    return failNc(NC_ERROR_UNSUPPORTED, "调用失败");
#endif
}

int32_t nc_beat_sync_apply(NcEditor* editor, int32_t target_track, int32_t audio_track,
                           const uint64_t* asset_ids, const double* usable_seconds,
                           int32_t material_count, double min_shot_seconds,
                           int32_t prefer_transitions, int32_t* out_clips,
                           double* out_bpm, char** out_warning, char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("editor 为空");
        return NC_ERROR_INVALID_ARGUMENT;
    }
#ifdef NAIROCLIP_HAS_FFMPEG
    const auto failWith = [out_error](int32_t code, const std::string& msg) {
        if (out_error != nullptr) *out_error = dupString(msg);
        return code;
    };

    if (asset_ids == nullptr || usable_seconds == nullptr || material_count <= 0) {
        return failWith(NC_ERROR_INVALID_ARGUMENT, "没有可用素材");
    }
    Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return failWith(NC_ERROR_NOT_FOUND, "工程没有主序列");
    }
    if (target_track < 0 || static_cast<std::size_t>(target_track) >= seq->tracks.size()) {
        return failWith(NC_ERROR_OUT_OF_RANGE, "目标轨道下标超出范围");
    }
    Track& dst = seq->tracks[static_cast<std::size_t>(target_track)];
    if (!dst.clips.empty()) {
        // 与 applyAutoEdit 一致：只在空轨上落盘，避免覆盖用户已有剪辑
        return failWith(NC_ERROR_INVALID_ARGUMENT,
                        "目标轨道不是空轨；卡点落盘只写空轨，请新建一条视频轨");
    }

    // 1) 采集音频并分析节拍
    const char* trackError = nullptr;
    PickAudioError pickErr2 = PickAudioError::None;
    const Track* src = pickAudioTrack(editor, audio_track, &pickErr2, &trackError);
    if (src == nullptr) {
        return failWith(NC_ERROR_NOT_FOUND, trackError ? trackError : "找不到音频轨");
    }
    std::vector<AudioBlock> blocks;
    if (!collectAudioBlocks(editor, *src, &blocks)) {
        return failWith(NC_ERROR_NOT_FOUND, "没有可用的音频数据");
    }
    const BeatAnalysis analysis = analyzeBeats(blocks, BeatDetectConfig{});
    if (!analysis.valid()) {
        /* analysis.note 由检测器给出具体原因（音频过短 / 无可分析音频），
           直接转达，不用「检测失败」这种无信息的话。 */
        return failWith(NC_ERROR_INVALID_ARGUMENT,
                        analysis.note.empty() ? "未能从音频中检测出节拍"
                                              : ("节拍检测失败：" + analysis.note));
    }

    // 2) 组装素材列表（跳过不存在的素材）
    std::vector<MaterialSegment> material;
    material.reserve(static_cast<std::size_t>(material_count));
    for (int32_t i = 0; i < material_count; ++i) {
        if (asset_ids[i] == 0) continue;
        if (editor->project.findAsset(AssetId{asset_ids[i]}) == nullptr) continue;
        MaterialSegment seg;
        seg.asset = AssetId{asset_ids[i]};
        /* usable_seconds 是小数秒（double），fromSeconds 只收整数，
           走微秒换算避免 0.9 → 0 这种截断。 */
        seg.usableDuration = fromMicroseconds(
            static_cast<std::int64_t>(usable_seconds[i] * 1e6 + 0.5));
        material.push_back(seg);
    }
    if (material.empty()) {
        return failWith(NC_ERROR_NOT_FOUND, "素材 ID 全部无效或已被移除");
    }

    // 3) 按节拍落盘
    BeatSyncOptions opts;
    opts.minShotSeconds = (min_shot_seconds > 0.0) ? min_shot_seconds : 0.25;
    opts.markTransitions = (prefer_transitions != 0);
    const AutoEditResult result = applyBeatSync(*editor->editor, editor->project, seq->id,
                                                dst.id, analysis, material, opts, "音乐卡点");
    if (!result.result.isOk()) {
        return failWith(NC_ERROR_INTERNAL, result.result.message);
    }

    if (out_clips != nullptr) *out_clips = static_cast<int32_t>(result.clipsInserted);
    if (out_bpm != nullptr) *out_bpm = analysis.bpm;
    if (out_warning != nullptr) {
        if (result.warnings.empty()) {
            *out_warning = nullptr;
        } else {
            std::string joined;
            for (std::size_t i = 0; i < result.warnings.size(); ++i) {
                if (i) joined += "；";
                joined += result.warnings[i];
            }
            *out_warning = dupString(joined);
        }
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
#else
    (void)target_track; (void)audio_track; (void)asset_ids; (void)usable_seconds;
    (void)material_count; (void)min_shot_seconds; (void)prefer_transitions;
    (void)out_clips; (void)out_bpm; (void)out_warning;
    if (out_error != nullptr) *out_error = dupString("本构建未启用 FFmpeg，无法分析音频");
    return NC_ERROR_UNSUPPORTED;
#endif
}

// ---- 速度曲线 ----

namespace {

Easing easingFromInt(int value) {
    switch (value) {
        case 1: return Easing::easeIn();
        case 2: return Easing::easeOut();
        case 3: return Easing::easeInOut();
        case 4: return Easing::stepped();
        default: return Easing::linear();
    }
}

int easingToInt(const Easing& easing) {
    switch (easing.type) {
        case EasingType::EaseIn: return 1;
        case EasingType::EaseOut: return 2;
        case EasingType::EaseInOut: return 3;
        case EasingType::Stepped: return 4;
        default: return 0;
    }
}

}  // namespace

int32_t nc_set_clip_speed_curve(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                const double* source_times, const double* speeds,
                                const int32_t* easings, int32_t point_count) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || point_count < 0 ||
        point_count > 256) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (point_count > 0 && (source_times == nullptr || speeds == nullptr)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "source_times、speeds 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const TrackId trackId = main->tracks[static_cast<std::size_t>(track_index)].id;
    // 构造曲线（点按源时间升序；同时刻后者替换）
    SpeedCurve curve;
    for (int32_t i = 0; i < point_count; ++i) {
        const Time sourceTime = Rational::make(
            static_cast<std::int64_t>(source_times[i] * 1000000.0 + 0.5), 1000000);
        const Rational speed = Rational::make(
            static_cast<std::int64_t>(speeds[i] * 1000.0 + 0.5), 1000);
        SpeedPoint point;
        point.sourceTime = sourceTime;
        point.speed = speed;
        point.easing = easings != nullptr ? easingFromInt(easings[i]) : Easing::linear();
        const Result added = curve.addPoint(point);
        if (!added.isOk()) {
            return failResult(added);
        }
    }
    return failResult(editor->editor->setClipSpeedCurve(main->id, trackId, ClipId{clip_id}, std::move(curve)));
}

int32_t nc_clip_speed_curve_count(const NcEditor* editor, int32_t track_index,
                                  uint64_t clip_id) {
    if (editor == nullptr || track_index < 0 || clip_id == 0) {
        return -1;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return -1;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return -1;
    }
    return static_cast<int32_t>(clip->speedCurve.size());
}

int32_t nc_clip_speed_curve_get(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                int32_t index, double* out_source_seconds, double* out_speed,
                                int32_t* out_easing) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "clip 为空");
    }
    if (static_cast<std::size_t>(index) >= clip->speedCurve.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "clip 为空");
    }
    const SpeedPoint& point = clip->speedCurve.points()[static_cast<std::size_t>(index)];
    if (out_source_seconds != nullptr) *out_source_seconds = point.sourceTime.toDouble();
    if (out_speed != nullptr) *out_speed = point.speed.toDouble();
    if (out_easing != nullptr) *out_easing = easingToInt(point.easing);
    return NC_OK;
}

// ---- 关键帧查询 ----

namespace {

constexpr int kClipPropertyCount = 6;

ClipProperty clipPropertyFromInt(int value) {
    switch (value) {
        case 0: return ClipProperty::Opacity;
        case 1: return ClipProperty::Scale;
        case 2: return ClipProperty::PositionX;
        case 3: return ClipProperty::PositionY;
        case 4: return ClipProperty::Rotation;
        case 5: return ClipProperty::Volume;
        default: return ClipProperty::Opacity;
    }
}

int easingIndexOf(const Keyframe& keyframe) {
    switch (keyframe.easing.type) {
        case EasingType::EaseIn: return 1;
        case EasingType::EaseOut: return 2;
        case EasingType::EaseInOut: return 3;
        case EasingType::Stepped: return 4;
        /* Bezier 原来落到 default 返回 0（线性）—— 用户设了贝塞尔曲线，
           面板读回来显示「线性」，再保存一次就被真正改成线性。
           这是数据损坏，不是显示问题。 */
        case EasingType::Bezier: return 5;
        default: return 0;
    }
}

/// 由 UI 的枚举值构造缓动。贝塞尔的 x 控制点钳到 [0,1] 保证单调，
/// y 允许超出 [0,1]（过冲回弹是刻意支持的用法）。
Easing easingFromIndex(int index, double c1x, double c1y, double c2x, double c2y) {
    switch (index) {
        case 1: return Easing::easeIn();
        case 2: return Easing::easeOut();
        case 3: return Easing::easeInOut();
        case 4: return Easing::stepped();
        case 5: {
            const auto clamp01 = [](double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); };
            return Easing::bezier(clamp01(c1x), c1y, clamp01(c2x), c2y);
        }
        default: return Easing::linear();
    }
}

}  // namespace

int32_t nc_set_keyframe_easing(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               int32_t property, int64_t time_us, int32_t easing,
                               double c1x, double c1y, double c2x, double c2y) {
    /* 为什么需要这个函数：`nc_insert_keyframe` 只写值、没有缓动参数，
       结果是「关键帧能加，但曲线永远只能是线性」—— 用户要的自定义曲线
       根本没有入口。底层 KeyframeTrack 一直支持 Bézier，只是没暴露。

       实现走「同值重插」：KeyframeTrack::insert 对同一时刻是替换语义，
       所以取出原值、换个 easing 再插回去，天然复用 InsertKeyframeCommand，
       撤销栈行为与普通插帧一致，不需要新增命令类。 */
    if (editor == nullptr || track_index < 0 || clip_id == 0 || time_us < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (property < 0 || property >= kClipPropertyCount) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "通道越界");
    }
    if (easing < 0 || easing > 5) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "缓动类型越界");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道不存在");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "片段不存在");
    }
    const ClipProperty prop = clipPropertyFromInt(property);
    const KeyframeTrack* curve = clip->animation.findCurve(prop);
    if (curve == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "该通道还没有关键帧");
    }
    // 按微秒比对找同一时刻，避免浮点误差
    const std::int64_t want = toMicroseconds(fromMicroseconds(time_us));
    const Keyframe* hit = nullptr;
    for (const auto& k : curve->keyframes()) {
        if (toMicroseconds(k.time) == want) { hit = &k; break; }
    }
    if (hit == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "该时刻没有关键帧");
    }
    Keyframe repl = *hit;
    repl.easing = easingFromIndex(easing, c1x, c1y, c2x, c2y);
    return failResult(editor->editor->insertKeyframe(main->id, track.id, ClipId{clip_id}, prop,
                                                     repl));
}

int32_t nc_keyframe_get_ex(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t property, int32_t index, int64_t* out_time_us,
                           double* out_value, int32_t* out_easing, double* out_c1x,
                           double* out_c1y, double* out_c2x, double* out_c2y) {
    /* 曲线编辑器必须知道控制点，否则打了贝塞尔也画不出那条曲线。
       nc_keyframe_get 只有 easing 整数，贝塞尔控制点全丢。 */
    if (editor == nullptr || track_index < 0 || clip_id == 0 || property < 0 ||
        property >= kClipPropertyCount || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "轨道不存在");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "片段不存在");
    }
    const KeyframeTrack* curve = clip->animation.findCurve(clipPropertyFromInt(property));
    if (curve == nullptr || static_cast<std::size_t>(index) >= curve->size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "关键帧不存在");
    }
    const Keyframe& k = curve->keyframes()[static_cast<std::size_t>(index)];
    if (out_time_us != nullptr) *out_time_us = toMicroseconds(k.time);
    if (out_value != nullptr) *out_value = k.value;
    if (out_easing != nullptr) *out_easing = easingIndexOf(k);
    if (out_c1x != nullptr) *out_c1x = k.easing.c1x;
    if (out_c1y != nullptr) *out_c1y = k.easing.c1y;
    if (out_c2x != nullptr) *out_c2x = k.easing.c2x;
    if (out_c2y != nullptr) *out_c2y = k.easing.c2y;
    return NC_OK;
}

int32_t nc_keyframe_count(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t property) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || property < 0 ||
        property >= kClipPropertyCount) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return 0;
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return 0;
    }
    const KeyframeTrack* curve = clip->animation.findCurve(clipPropertyFromInt(property));
    return curve != nullptr ? static_cast<int32_t>(curve->size()) : 0;
}

int32_t nc_keyframe_get(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                        int32_t property, int32_t index, int64_t* out_time_us,
                        double* out_value, int32_t* out_easing) {
    if (editor == nullptr || track_index < 0 || clip_id == 0 || property < 0 ||
        property >= kClipPropertyCount || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr || static_cast<std::size_t>(track_index) >= main->tracks.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Track& track = main->tracks[static_cast<std::size_t>(track_index)];
    const Clip* clip = track.findClip(ClipId{clip_id});
    if (clip == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "clip 为空");
    }
    const KeyframeTrack* curve = clip->animation.findCurve(clipPropertyFromInt(property));
    if (curve == nullptr || static_cast<std::size_t>(index) >= curve->size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "curve 为空");
    }
    const Keyframe& keyframe = curve->keyframes()[static_cast<std::size_t>(index)];
    if (out_time_us != nullptr) *out_time_us = toMicroseconds(keyframe.time);
    if (out_value != nullptr) *out_value = keyframe.value;
    if (out_easing != nullptr) *out_easing = easingIndexOf(keyframe);
    return NC_OK;
}

// ---- 标记 ----

uint64_t nc_add_marker(NcEditor* editor, int64_t time_us, const char* name, const char* color) {
    if (editor == nullptr || time_us < 0) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return 0;
    }
    Marker marker;
    marker.id = MarkerId{editor->project.ids.next()};
    marker.time = fromMicroseconds(time_us);
    marker.name = name != nullptr ? name : "标记";
    marker.color = color != nullptr ? color : "#2D8CFF";
    if (marker.name.size() > 200) {
        return 0;
    }
    const Result r = editor->editor->upsertMarker(main->id, marker);
    if (!r.isOk()) {
        return 0;
    }
    return marker.id.value;
}

int32_t nc_remove_marker(NcEditor* editor, uint64_t marker_id) {
    if (editor == nullptr || marker_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    return failResult(editor->editor->removeMarker(main->id, MarkerId{marker_id}));
}

int32_t nc_marker_count(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return 0;
    }
    return static_cast<int32_t>(main->markers.size());
}

int32_t nc_marker_get(const NcEditor* editor, int32_t index, uint64_t* out_marker_id,
                      int64_t* out_time_us, char** out_name, char** out_color) {
    if (editor == nullptr || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "main 为空");
    }
    if (static_cast<std::size_t>(index) >= main->markers.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "main 为空");
    }
    const Marker& marker = main->markers[static_cast<std::size_t>(index)];
    if (out_marker_id != nullptr) *out_marker_id = marker.id.value;
    if (out_time_us != nullptr) *out_time_us = toMicroseconds(marker.time);
    if (out_name != nullptr) *out_name = dupString(marker.name);
    if (out_color != nullptr) *out_color = dupString(marker.color);
    return NC_OK;
}

// ---- 音画分离 ----

uint64_t nc_detach_audio(NcEditor* editor, int32_t video_track_index, uint64_t video_clip_id,
                         int32_t audio_track_index) {
    if (editor == nullptr || video_track_index < 0 || audio_track_index < 0 ||
        video_clip_id == 0) {
        return 0;
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        return 0;
    }
    if (static_cast<std::size_t>(video_track_index) >= main->tracks.size() ||
        static_cast<std::size_t>(audio_track_index) >= main->tracks.size()) {
        return 0;
    }
    const TrackId videoTrackId =
        main->tracks[static_cast<std::size_t>(video_track_index)].id;
    const TrackId audioTrackId =
        main->tracks[static_cast<std::size_t>(audio_track_index)].id;
    // 记录分离前的音频片段集合，用于定位新片段 ID
    std::vector<ClipId> before;
    for (const auto& clip : main->tracks[static_cast<std::size_t>(audio_track_index)].clips) {
        before.push_back(clip.id);
    }
    const Result r = editor->editor->detachAudio(
        main->id, videoTrackId, ClipId{video_clip_id}, audioTrackId);
    if (!r.isOk()) {
        return 0;
    }
    const Sequence* after = editor->project.mainSequence();
    if (after == nullptr) {
        return 0;
    }
    for (const auto& clip : after->tracks[static_cast<std::size_t>(audio_track_index)].clips) {
        bool existed = false;
        for (const ClipId id : before) {
            if (id == clip.id) {
                existed = true;
                break;
            }
        }
        if (!existed) {
            return clip.id.value;
        }
    }
    return 0;
}

// ===========================================================================
// AI 任务（文档 Part 4 统一任务契约 + 第 30.3 节失败提示）
// ===========================================================================

int32_t nc_ai_feature_access(const NcEditor* editor, int32_t feature, int32_t logged_in,
                             int32_t* out_requires_network, int32_t* out_requires_pro,
                             char** out_reason) {
    if (editor == nullptr) {
        return -1;
    }
    AiFeatureType featureType;
    if (!aiFeatureFromInt(feature, featureType) || featureType == AiFeatureType::None) {
        return -1;
    }
    const bool requiresNetwork = aiFeatureRequiresNetwork(featureType);
    // Pro 门控：抠像/补帧/超分/人声分离/深度图属 Pro（文档权益矩阵；
    // 与既有 mattingAccessFor 等保持一致；此处供 UI 提前判断展示）。
    bool requiresPro = false;
    switch (featureType) {
        case AiFeatureType::Matting:
        case AiFeatureType::FrameInterpolation:
        case AiFeatureType::StemSeparation:
        case AiFeatureType::DepthMap:
        case AiFeatureType::SuperResolution:
            requiresPro = true;
            break;
        default:
            requiresPro = false;
            break;
    }
    if (out_requires_network != nullptr) *out_requires_network = requiresNetwork ? 1 : 0;
    if (out_requires_pro != nullptr) *out_requires_pro = requiresPro ? 1 : 0;
    // 可用性判定（文档 Part 5 第 26.1 节 + Part 6 第 41 节）
    if (requiresNetwork && logged_in == 0) {
        if (out_reason != nullptr) {
            *out_reason = dupString("该功能需要联网AI算力支持，登录账号后即可使用");
        }
        return 0;  // 不可用（弹登录拦截弹窗）
    }
    if (out_reason != nullptr) {
        *out_reason = dupString(std::string(aiFeatureDisplayName(featureType)) + "可用");
    }
    return 1;
}

int32_t nc_ai_task_status(const NcEditor* editor, int32_t* out_feature, int32_t* out_state,
                          double* out_progress, char** out_stage_note,
                          char** out_failure_reason, int32_t* out_retryable,
                          char** out_result_payload) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const AiTask& task = editor->aiTask.task();
    if (out_feature != nullptr) *out_feature = static_cast<int32_t>(task.feature);
    if (out_state != nullptr) *out_state = static_cast<int32_t>(task.state);
    if (out_progress != nullptr) *out_progress = task.progress;
    if (out_stage_note != nullptr) *out_stage_note = dupString(task.stageNote);
    if (out_failure_reason != nullptr) *out_failure_reason = dupString(task.failureReason);
    if (out_retryable != nullptr) *out_retryable = task.retryable ? 1 : 0;
    if (out_result_payload != nullptr) *out_result_payload = dupString(task.resultPayload);
    return NC_OK;
}

int32_t nc_ai_task_begin(NcEditor* editor, int32_t feature, uint64_t target_id,
                         char** out_error) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    AiFeatureType featureType;
    if (!aiFeatureFromInt(feature, featureType) || featureType == AiFeatureType::None) {
        if (out_error != nullptr) *out_error = dupString("未指定 AI 功能类型");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    std::string failure;
    if (!editor->aiTask.begin(featureType, target_id, &failure)) {
        if (out_error != nullptr) *out_error = dupString(failure);
        return NC_ERROR_UNSUPPORTED;  // 已有任务运行中
    }
    return NC_OK;
}

int32_t nc_ai_task_progress(NcEditor* editor, double progress, const char* stage_note) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const std::string note = stage_note != nullptr ? stage_note : std::string();
    if (!editor->aiTask.setProgress(progress, note)) {
        return NC_ERROR_UNSUPPORTED;  // 无运行中任务
    }
    return NC_OK;
}

int32_t nc_ai_task_succeed(NcEditor* editor, const char* result_payload) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const std::string payload = result_payload != nullptr ? result_payload : std::string();
    if (!editor->aiTask.succeed(payload)) {
        return failNc(NC_ERROR_UNSUPPORTED, "调用失败");
    }
    return NC_OK;
}

int32_t nc_ai_task_fail(NcEditor* editor, const char* reason, int32_t retryable) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const std::string text = reason != nullptr ? reason : std::string();
    if (!editor->aiTask.fail(text, retryable != 0)) {
        return failNc(NC_ERROR_UNSUPPORTED, "调用失败");
    }
    return NC_OK;
}

int32_t nc_ai_task_cancel(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (!editor->aiTask.cancel()) {
        return failNc(NC_ERROR_UNSUPPORTED, "editor 为空");
    }
    return NC_OK;
}

int32_t nc_ai_task_reset(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    editor->aiTask.reset();
    return NC_OK;
}

// ---------------------------------------------------------------------------
// 通用任务契约（T2.2）
// ---------------------------------------------------------------------------
namespace {

std::string taskInfoJson(const contract::TaskInfo& t) {
    JsonValue o = JsonValue::object();
    o.set("taskId", JsonValue::string(t.taskId));
    o.set("type", JsonValue::string(t.type));
    o.set("state", JsonValue::string(contract::taskStateName(t.state)));
    o.set("progress", JsonValue::number(t.progress));
    o.set("stageNote", JsonValue::string(t.stageNote));
    o.set("error", JsonValue::string(t.error));
    o.set("resultType", JsonValue::string(t.resultType));
    o.set("resultPayload", JsonValue::string(t.resultPayload));
    o.set("cancelRequested", JsonValue::boolean(t.cancelRequested));
    o.set("timedOut", JsonValue::boolean(t.timedOut));
    o.set("retryable", JsonValue::boolean(t.retryable));
    o.set("createdAtMs", JsonValue::integer(t.createdAtMs));
    o.set("startedAtMs", JsonValue::integer(t.startedAtMs));
    o.set("lastHeartbeatMs", JsonValue::integer(t.lastHeartbeatMs));
    o.set("heartbeatTimeoutMs", JsonValue::integer(t.config.heartbeatTimeoutMs));
    o.set("totalTimeoutMs", JsonValue::integer(t.config.totalTimeoutMs));
    return toJsonString(o);
}

int32_t taskError(int32_t code, const char* what, char** outError) {
    if (outError != nullptr) *outError = dupString(what);
    return failNc(code, what);
}

}  // namespace

int32_t nc_task_begin(NcEditor* editor, const char* type, uint64_t target_id,
                      int32_t heartbeat_timeout_ms, int64_t total_timeout_ms,
                      int64_t now_ms, char** out_task_id, char** out_error) {
    if (editor == nullptr) return taskError(NC_ERROR_INVALID_ARGUMENT, "editor 为空", out_error);
    if (type == nullptr) return taskError(NC_ERROR_INVALID_ARGUMENT, "type 为空", out_error);
    contract::TaskConfig config;
    if (heartbeat_timeout_ms > 0) config.heartbeatTimeoutMs = heartbeat_timeout_ms;
    config.totalTimeoutMs = total_timeout_ms;
    contract::TaskRegistry& reg = editor->aiTask.registry();
    const std::string id = reg.createEx(type, config, now_ms);
    if (id.empty()) {
        return taskError(NC_ERROR_INVALID_ARGUMENT, "任务类型非法（小写字母/数字/_. 且 <=32）",
                         out_error);
    }
    reg.start(id, now_ms);
    if (out_task_id != nullptr) *out_task_id = dupString(id);
    return NC_OK;
}

int32_t nc_task_heartbeat(NcEditor* editor, const char* task_id, double progress,
                          const char* stage_note, int64_t now_ms) {
    if (editor == nullptr || task_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    const std::string note = stage_note != nullptr ? stage_note : std::string();
    if (!editor->aiTask.registry().heartbeat(task_id, progress, note, now_ms)) {
        return failNc(NC_ERROR_NOT_FOUND, "任务不存在或已结束");
    }
    return NC_OK;
}

int32_t nc_task_complete(NcEditor* editor, const char* task_id, const char* result_type,
                         const char* result_json, int64_t now_ms) {
    if (editor == nullptr || task_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    const std::string rtype = result_type != nullptr ? result_type : std::string();
    const std::string payload = result_json != nullptr ? result_json : std::string();
    if (!editor->aiTask.registry().completeWithResult(task_id, rtype, payload, now_ms)) {
        return failNc(NC_ERROR_UNSUPPORTED, "任务不存在、已结束或结果超限");
    }
    return NC_OK;
}

int32_t nc_task_fail(NcEditor* editor, const char* task_id, const char* error,
                     int32_t retryable) {
    if (editor == nullptr || task_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    const std::string text = error != nullptr ? error : std::string();
    if (!editor->aiTask.registry().fail(task_id, text, retryable != 0)) {
        return failNc(NC_ERROR_NOT_FOUND, "任务不存在或已结束");
    }
    return NC_OK;
}

int32_t nc_task_cancel(NcEditor* editor, const char* task_id) {
    if (editor == nullptr || task_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    if (!editor->aiTask.registry().cancel(task_id)) {
        return failNc(NC_ERROR_NOT_FOUND, "任务不存在或已结束");
    }
    return NC_OK;
}

int32_t nc_task_cancel_ack(NcEditor* editor, const char* task_id) {
    if (editor == nullptr || task_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    if (!editor->aiTask.registry().acknowledgeCancel(task_id)) {
        return failNc(NC_ERROR_UNSUPPORTED, "任务不在取消请求状态");
    }
    return NC_OK;
}

int32_t nc_task_clear_result(NcEditor* editor, const char* task_id) {
    if (editor == nullptr || task_id == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    if (!editor->aiTask.registry().clearResult(task_id)) {
        return failNc(NC_ERROR_NOT_FOUND, "任务不存在");
    }
    return NC_OK;
}

int32_t nc_ai_task_cancel_ack(NcEditor* editor) {
    if (editor == nullptr) return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    if (!editor->aiTask.confirmCancel()) {
        return failNc(NC_ERROR_UNSUPPORTED, "当前没有待确认的取消请求");
    }
    return NC_OK;
}

char* nc_task_query(const NcEditor* editor, const char* task_id) {
    if (editor == nullptr || task_id == nullptr) return nullptr;
    const contract::TaskInfo* info = editor->aiTask.registry().find(task_id);
    if (info == nullptr) return nullptr;
    return dupString(taskInfoJson(*info));
}

int32_t nc_task_tick(NcEditor* editor, int64_t now_ms) {
    if (editor == nullptr) return NC_ERROR_INVALID_ARGUMENT;
    const std::size_t n = editor->aiTask.tick(now_ms);
    return static_cast<int32_t>(n);
}

int32_t nc_ai_task_begin_ex(NcEditor* editor, int32_t feature, uint64_t target_id,
                            int32_t heartbeat_timeout_ms, int64_t total_timeout_ms,
                            int64_t now_ms, char** out_task_id, char** out_error) {
    if (editor == nullptr) return taskError(NC_ERROR_INVALID_ARGUMENT, "editor 为空", out_error);
    AiFeatureType featureType;
    if (!aiFeatureFromInt(feature, featureType) || featureType == AiFeatureType::None) {
        return taskError(NC_ERROR_INVALID_ARGUMENT, "未指定 AI 功能类型", out_error);
    }
    contract::TaskConfig config;
    if (heartbeat_timeout_ms > 0) config.heartbeatTimeoutMs = heartbeat_timeout_ms;
    config.totalTimeoutMs = total_timeout_ms;
    std::string failure;
    if (!editor->aiTask.beginEx(featureType, target_id, config, now_ms, &failure)) {
        return taskError(NC_ERROR_UNSUPPORTED, failure.empty() ? "任务开始失败" : failure.c_str(),
                         out_error);
    }
    if (out_task_id != nullptr) *out_task_id = dupString(editor->aiTask.taskId());
    return NC_OK;
}

char* nc_ai_task_failure_text(const NcEditor* editor) {
    if (editor == nullptr) {
        return nullptr;
    }
    return dupString(editor->aiTask.failureText());
}

int32_t nc_ai_engine_info(const NcEditor* editor, int32_t* out_available, char** out_version,
                          char** out_note) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const AiEngineInfo info = aiEngineInfo();
    if (out_available != nullptr) *out_available = info.available ? 1 : 0;
    if (out_version != nullptr) *out_version = dupString(info.version);
    if (out_note != nullptr) *out_note = dupString(info.note);
    return NC_OK;
}

// ===========================================================================
// AI 真实推理（深度图 / 人像抠像 / 语音转字幕）
// ===========================================================================

// =============================================================================
// 超分辨率（真实推理）
// =============================================================================

int32_t nc_superres_load(NcEditor* editor, const char* model_path, char** out_error) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_path == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_path 为空");
    }
    std::string failure;
    if (editor->superResEstimator == nullptr) {
        editor->superResEstimator.reset(new (std::nothrow) SuperResEstimator());
    }
    if (editor->superResEstimator == nullptr) {
        setDetail(out_error, "内存分配失败");
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    if (!editor->superResEstimator->load(model_path, &failure)) {
        setDetail(out_error, failure);
        editor->superResEstimator.reset();
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    return NC_OK;
}

int32_t nc_superres_unload(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (editor->superResEstimator != nullptr) {
        editor->superResEstimator->unload();
        editor->superResEstimator.reset();
    }
    return NC_OK;
}

int32_t nc_superres_loaded(const NcEditor* editor) {
    if (editor == nullptr || editor->superResEstimator == nullptr) {
        return 0;
    }
    return editor->superResEstimator->loaded() ? 1 : 0;
}

/* ============================================================================
   人声分离（UVR-MDX）—— 补齐 C ABI
   ============================================================================
   stem_ai.cpp 早就有完整实现与单测，但一直没暴露给前端：
   于是「人声分离」这个功能在 App 里点不到，模型 51MB 白放着。

   与超分/抠像不同，人声分离的产物是**音频**，不是像素：
   返回两条 PCM 轨（人声 / 伴奏），由平台层决定怎么用
   （替换原音轨 / 新增一条音轨 / 只导出伴奏）。
   内核不替调用方决定，因为「分离后要不要替换原音轨」是产品决策。
*/

int32_t nc_stem_load(NcEditor* editor, const char* model_path, char** out_error) {
    if (editor == nullptr || model_path == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    if (editor->stemSeparator == nullptr) {
        editor->stemSeparator.reset(new (std::nothrow) StemSeparator());
    }
    if (editor->stemSeparator == nullptr) {
        return failNc(NC_ERROR_INTERNAL, "内存分配失败");
    }
    std::string failure;
    if (!editor->stemSeparator->load(model_path, &failure)) {
        setDetail(out_error, failure);
        return failNc(NC_ERROR_UNSUPPORTED, "人声分离模型加载失败");
    }
    return NC_OK;
}

int32_t nc_stem_unload(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (editor->stemSeparator != nullptr) {
        editor->stemSeparator->unload();
    }
    return NC_OK;
}

int32_t nc_stem_loaded(const NcEditor* editor) {
    if (editor == nullptr || editor->stemSeparator == nullptr) {
        return 0;
    }
    return editor->stemSeparator->loaded() ? 1 : 0;
}

/// 分离音频。
/// - samples: 交错 PCM，[-1,1]，frameCount × channels 个 float；
/// - mode: 0=人声+伴奏 1=只要人声 2=只要伴奏；
/// - intensity: 0..100（掩码软硬）。
/// 输出 out_vocals / out_instrumental 为**新分配的 float 缓冲**，
/// 长度为 out_frames × out_channels（由调用方 nc_free_buffer 释放）。
int32_t nc_stem_separate(NcEditor* editor, const float* samples, int64_t frame_count,
                         int32_t channels, int32_t sample_rate, int32_t mode,
                         double intensity, float** out_vocals, int64_t* out_vocal_frames,
                         float** out_instrumental, int64_t* out_instrumental_frames,
                         int32_t* out_sample_rate, int32_t* out_channels, char** out_error) {
    if (editor == nullptr || samples == nullptr || frame_count <= 0 || channels <= 0 ||
        sample_rate <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (editor->stemSeparator == nullptr || !editor->stemSeparator->loaded()) {
        setDetail(out_error, "人声分离模型未加载（先调用 nc_stem_load）");
        return failNc(NC_ERROR_UNSUPPORTED, "状态非法");
    }
    /* 与 stemModeName/StemMode 枚举一致：0=人声 1=伴奏 2=两者。
       顺序照枚举定义写，不要按「直觉」重排 —— 前端传的是枚举值。 */
    StemMode stemMode = StemMode::Both;
    if (mode == 0) {
        stemMode = StemMode::VocalsOnly;
    } else if (mode == 1) {
        stemMode = StemMode::InstrumentalOnly;
    } else if (mode == 2) {
        stemMode = StemMode::Both;
    }
    StemResult result;
    std::string failure;
    if (!editor->stemSeparator->separate(samples, static_cast<std::size_t>(frame_count), channels,
                                        sample_rate, stemMode,
                                        std::max(0.0, std::min(100.0, intensity)), result,
                                        nullptr, &failure)) {
        setDetail(out_error, failure);
        return failNc(NC_ERROR_INTERNAL, "分离失败");
    }
    /* 拷贝出参。为什么用 new[] 而不是 malloc：
       nc_free_buffer 的实现就是 delete[]，必须配对。 */
    const auto copyOut = [](const std::vector<float>& src, float** out,
                            int64_t* outFrames, int32_t ch) {
        if (out == nullptr) {
            return;
        }
        *out = nullptr;
        if (outFrames != nullptr) {
            *outFrames = 0;
        }
        if (src.empty()) {
            return;
        }
        float* buffer = new (std::nothrow) float[src.size()];
        if (buffer == nullptr) {
            return;
        }
        std::copy(src.begin(), src.end(), buffer);
        *out = buffer;
        if (outFrames != nullptr) {
            *outFrames = static_cast<int64_t>(src.size() / static_cast<std::size_t>(ch));
        }
    };
    copyOut(result.vocals, out_vocals, out_vocal_frames, result.channels);
    copyOut(result.instrumental, out_instrumental, out_instrumental_frames, result.channels);
    if (out_sample_rate != nullptr) *out_sample_rate = result.sampleRate;
    if (out_channels != nullptr) *out_channels = result.channels;
    return NC_OK;
}

/* ============================================================================
   光流补帧（RIFE）—— 补齐 C ABI
   ============================================================================
   interpolation_ai.cpp 同样有完整实现但无 ABI。
   补帧与其它 AI 能力不同：它**一次只处理两帧**，真正的「补帧到 60fps」
   需要调用方逐对调用。这样设计的原因：
     · 内核不该知道「目标帧率」这种时间轴语义（那是 editor 层的事）；
     · 逐对调用让平台层可以按进度更新 UI、随时取消；
     · 顺序调用对显存友好（不缓存整段视频的帧）。

   典型用法（平台层）：
     for 每对相邻帧 (f0, f1):
        interpolate(f0, f1, 0.5, ...) → mid
        输出顺序：f0, mid, f1
*/

int32_t nc_interpolation_load(NcEditor* editor, const char* model_path, char** out_error) {
    if (editor == nullptr || model_path == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数为空");
    }
    if (editor->interpolationEngine == nullptr) {
        editor->interpolationEngine.reset(new (std::nothrow) InterpolationEngine());
    }
    if (editor->interpolationEngine == nullptr) {
        return failNc(NC_ERROR_INTERNAL, "内存分配失败");
    }
    std::string failure;
    if (!editor->interpolationEngine->load(model_path, &failure)) {
        setDetail(out_error, failure);
        return failNc(NC_ERROR_UNSUPPORTED, "补帧模型加载失败");
    }
    return NC_OK;
}

int32_t nc_interpolation_unload(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (editor->interpolationEngine != nullptr) {
        editor->interpolationEngine->unload();
    }
    return NC_OK;
}

int32_t nc_interpolation_loaded(const NcEditor* editor) {
    if (editor == nullptr || editor->interpolationEngine == nullptr) {
        return 0;
    }
    return editor->interpolationEngine->loaded() ? 1 : 0;
}

/// 两帧之间插一帧。frame0/frame1 为 RGBA8，尺寸必须相同。
/// out_rgba 为新分配缓冲（width × height × 4；调用方 nc_free_buffer 释放）。
int32_t nc_interpolation_frame(NcEditor* editor, const uint8_t* frame0, const uint8_t* frame1,
                               int32_t width, int32_t height, double timestep, int32_t mode,
                               uint8_t** out_rgba, int32_t* out_width, int32_t* out_height,
                               char** out_error) {
    if (editor == nullptr || frame0 == nullptr || frame1 == nullptr || width <= 0 || height <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数非法");
    }
    if (editor->interpolationEngine == nullptr || !editor->interpolationEngine->loaded()) {
        setDetail(out_error, "补帧模型未加载（先调用 nc_interpolation_load）");
        return failNc(NC_ERROR_UNSUPPORTED, "状态非法");
    }
    const InterpolationMode interpMode =
        (mode == 1) ? InterpolationMode::HighPrecision : InterpolationMode::Standard;
    std::vector<std::uint8_t> out;
    std::string failure;
    if (!editor->interpolationEngine->interpolate(frame0, frame1, width, height,
                                                  std::max(0.0, std::min(1.0, timestep)),
                                                  interpMode, out, &failure)) {
        setDetail(out_error, failure);
        return failNc(NC_ERROR_INTERNAL, "补帧失败");
    }
    if (out_rgba != nullptr) {
        std::uint8_t* buffer = new (std::nothrow) std::uint8_t[out.size()];
        if (buffer == nullptr) {
            return failNc(NC_ERROR_INTERNAL, "内存分配失败");
        }
        std::copy(out.begin(), out.end(), buffer);
        *out_rgba = buffer;
    }
    if (out_width != nullptr) *out_width = width;
    if (out_height != nullptr) *out_height = height;
    return NC_OK;
}

int32_t nc_superres_upscale(NcEditor* editor, const uint8_t* rgba, int32_t width, int32_t height,
                            int32_t scale, uint8_t** out_rgba, int32_t* out_width,
                            int32_t* out_height, int32_t* out_tiles, int32_t* out_fallbacks,
                            char** out_error) {
    if (editor == nullptr || rgba == nullptr || width <= 0 || height <= 0 ||
        (scale != 2 && scale != 4)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、rgba 为空");
    }
    if (editor->superResEstimator == nullptr || !editor->superResEstimator->loaded()) {
        setDetail(out_error, "超分模型未加载（先调用 nc_superres_load）");
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    std::vector<std::uint8_t> out;
    SuperResStats stats;
    std::string failure;
    const SuperResScale sc = (scale == 2) ? SuperResScale::X2 : SuperResScale::X4;
    SuperResTiling tiling;  // 默认：自动分块 + 羽化拼接
    if (!editor->superResEstimator->upscale(rgba, width, height, sc, tiling, out, &stats,
                                            &failure)) {
        setDetail(out_error, failure);
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    if (out_rgba != nullptr) {
        std::uint8_t* buffer = new (std::nothrow) std::uint8_t[out.size()];
        if (buffer == nullptr) {
            return failNc(NC_ERROR_INTERNAL, "buffer 为空");
        }
        std::memcpy(buffer, out.data(), out.size());
        *out_rgba = buffer;
    }
    if (out_width != nullptr) *out_width = stats.outputWidth;
    if (out_height != nullptr) *out_height = stats.outputHeight;
    if (out_tiles != nullptr) *out_tiles = stats.tilesTotal;
    if (out_fallbacks != nullptr) *out_fallbacks = stats.tilesFallback;
    return NC_OK;
}

// =============================================================================
// 字幕翻译（真实推理）
// =============================================================================

int32_t nc_translate_load(NcEditor* editor, const char* encoder_path, const char* decoder_path,
                          const char* decoder_with_past_path, const char* tokenizer_json_path,
                          char** out_error) {
    if (editor == nullptr || encoder_path == nullptr || decoder_path == nullptr ||
        decoder_with_past_path == nullptr || tokenizer_json_path == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、encoder_path、decoder_path、decoder_with_past_path、tokenizer_json_path 为空");
    }
    std::string failure;
    if (editor->translator == nullptr) {
        editor->translator.reset(new (std::nothrow) Translator());
    }
    if (editor->translator == nullptr) {
        setDetail(out_error, "内存分配失败");
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    if (!editor->translator->load(encoder_path, decoder_path, decoder_with_past_path,
                                  tokenizer_json_path, &failure)) {
        setDetail(out_error, failure);
        editor->translator.reset();
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    return NC_OK;
}

int32_t nc_translate_unload(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (editor->translator != nullptr) {
        editor->translator->unload();
        editor->translator.reset();
    }
    return NC_OK;
}

int32_t nc_translate_loaded(const NcEditor* editor) {
    if (editor == nullptr || editor->translator == nullptr) {
        return 0;
    }
    return editor->translator->loaded() ? 1 : 0;
}

int32_t nc_translate_text(NcEditor* editor, const char* text, char** out_text, char** out_error) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (text == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "text 为空");
    }
    if (editor->translator == nullptr || !editor->translator->loaded()) {
        setDetail(out_error, "翻译模型未加载（先调用 nc_translate_load）");
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    std::string translated;
    std::string failure;
    if (!editor->translator->translate(text, translated, 0, &failure)) {
        setDetail(out_error, failure);
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    if (out_text != nullptr) {
        *out_text = dupString(translated);
    }
    return NC_OK;
}

int32_t nc_translate_subtitles(NcEditor* editor, char** out_json, char** out_error) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (editor->translator == nullptr || !editor->translator->loaded()) {
        setDetail(out_error, "翻译模型未加载（先调用 nc_translate_load）");
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    const auto& project = editor->project;
    if (project.sequences.empty()) {
        setDetail(out_error, "工程无序列");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "参数或状态非法");
    }
    const Sequence& seq = project.sequences.front();
    const auto& cues = seq.subtitles.cues();

    JsonValue root = JsonValue::object();
    root.set("ok", JsonValue::boolean(true));
    root.set("total", JsonValue::integer(static_cast<std::int64_t>(cues.size())));
    JsonValue lines = JsonValue::array();
    int translatedCount = 0;
    int failedCount = 0;
    for (const auto& cue : cues) {
        JsonValue item = JsonValue::object();
        item.set("src", JsonValue::string(cue.text));
        std::string out;
        std::string failure;
        if (editor->translator->translate(cue.text, out, 0, &failure) && !out.empty()) {
            item.set("dst", JsonValue::string(out));
            item.set("error", JsonValue::string(""));
            // 真正落盘：经编辑器命令改写字幕文本（可撤销；不改时间与样式）
            SubtitleCue updated = cue;
            updated.text = out;
            editor->editor->upsertSubtitle(seq.id, updated);
            ++translatedCount;
        } else {
            item.set("dst", JsonValue::string(""));
            item.set("error", JsonValue::string(failure.empty() ? "翻译失败" : failure));
            ++failedCount;
        }
        lines.push(item);
    }
    root.set("translated", JsonValue::integer(translatedCount));
    root.set("failed", JsonValue::integer(failedCount));
    root.set("lines", lines);
    root.set("ok", JsonValue::boolean(failedCount == 0));
    if (out_json != nullptr) {
        *out_json = dupString(toJsonString(root));
    }
    return (failedCount == 0) ? NC_OK : NC_ERROR_INTERNAL;
}

int32_t nc_depth_load(NcEditor* editor, const char* model_path, char** out_error) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_path == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_path 为空");
    }
    std::string failure;
    // 复用 editor 上的推理器（会话复用；避免每帧重建）
    if (editor->depthEstimator == nullptr) {
        editor->depthEstimator.reset(new (std::nothrow) DepthEstimator());
    }
    if (editor->depthEstimator == nullptr) {
        setDetail(out_error, "内存分配失败");
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    if (!editor->depthEstimator->load(model_path, &failure)) {
        setDetail(out_error, failure);
        editor->depthEstimator.reset();
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    return NC_OK;
}

int32_t nc_depth_unload(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (editor->depthEstimator != nullptr) {
        editor->depthEstimator->unload();
        editor->depthEstimator.reset();
    }
    return NC_OK;
}

int32_t nc_depth_loaded(const NcEditor* editor) {
    if (editor == nullptr || editor->depthEstimator == nullptr) {
        return 0;
    }
    return editor->depthEstimator->loaded() ? 1 : 0;
}

int32_t nc_depth_estimate(NcEditor* editor, const uint8_t* rgba, int32_t width, int32_t height,
                          uint8_t** out_depth, int32_t* out_width, int32_t* out_height,
                          char** out_error) {
    if (editor == nullptr || rgba == nullptr || width <= 0 || height <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、rgba 为空");
    }
    if (editor->depthEstimator == nullptr || !editor->depthEstimator->loaded()) {
        setDetail(out_error, "深度模型未加载（先调用 nc_depth_load）");
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    std::vector<std::uint8_t> depth;
    std::string failure;
    if (!editor->depthEstimator->estimate(rgba, width, height, depth, &failure)) {
        setDetail(out_error, failure);
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    if (out_depth != nullptr) {
        std::uint8_t* buffer = new (std::nothrow) std::uint8_t[depth.size()];
        if (buffer == nullptr) {
            return failNc(NC_ERROR_INTERNAL, "buffer 为空");
        }
        std::memcpy(buffer, depth.data(), depth.size());
        *out_depth = buffer;
    }
    if (out_width != nullptr) *out_width = width;
    if (out_height != nullptr) *out_height = height;
    return NC_OK;
}

int32_t nc_depth_apply_effect(uint8_t* rgba, const uint8_t* depth, int32_t width, int32_t height,
                              int32_t mode, double focus_distance, double aperture,
                              double intensity, uint32_t color_rgba, double frame_time) {
    if (rgba == nullptr || depth == nullptr || width <= 0 || height <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "rgba、depth 为空");
    }
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::vector<std::uint8_t> depthVec(depth, depth + count);
    bool ok = false;
    switch (mode) {
        case 1: {  // 景深虚化
            BokehParams params;
            params.focusDistance = focus_distance;
            params.aperture = aperture;
            params.intensity = intensity;
            ok = applyBokehEffect(rgba, width, height, depthVec, params);
            break;
        }
        case 2: {  // 雾化
            FogParams params;
            params.intensity = intensity;
            params.colorRgba = color_rgba;
            params.startDistance = focus_distance;
            ok = applyFogEffect(rgba, width, height, depthVec, params);
            break;
        }
        case 3: {  // 色彩分层
            ColorBandsParams params;
            params.nearRgba = color_rgba;
            params.smoothness = intensity;
            ok = applyColorBandsEffect(rgba, width, height, depthVec, params);
            break;
        }
        case 4: {  // 视差3D
            ParallaxParams params;
            params.intensity = intensity;
            params.trajectory = static_cast<int>(focus_distance);
            params.speed = static_cast<int>(aperture);
            ok = applyParallaxEffect(rgba, width, height, depthVec, params, frame_time);
            break;
        }
        default:
            return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    return ok ? NC_OK : NC_ERROR_INTERNAL;
}

int32_t nc_matting_load(NcEditor* editor, const char* model_path, char** out_error) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (model_path == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "model_path 为空");
    }
    std::string failure;
    if (editor->mattingEstimator == nullptr) {
        editor->mattingEstimator.reset(new (std::nothrow) MattingEstimator());
    }
    if (editor->mattingEstimator == nullptr) {
        setDetail(out_error, "内存分配失败");
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    if (!editor->mattingEstimator->load(model_path, &failure)) {
        setDetail(out_error, failure);
        editor->mattingEstimator.reset();
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    return NC_OK;
}

int32_t nc_matting_unload(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (editor->mattingEstimator != nullptr) {
        editor->mattingEstimator->unload();
        editor->mattingEstimator.reset();
    }
    return NC_OK;
}

int32_t nc_matting_loaded(const NcEditor* editor) {
    if (editor == nullptr || editor->mattingEstimator == nullptr) {
        return 0;
    }
    return editor->mattingEstimator->loaded() ? 1 : 0;
}

int32_t nc_matting_estimate(NcEditor* editor, const uint8_t* rgba, int32_t width, int32_t height,
                            int32_t quality, double feather, uint8_t** out_alpha,
                            char** out_error) {
    if (editor == nullptr || rgba == nullptr || width <= 0 || height <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、rgba 为空");
    }
    if (editor->mattingEstimator == nullptr || !editor->mattingEstimator->loaded()) {
        setDetail(out_error, "抠像模型未加载（先调用 nc_matting_load）");
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    MattingQuality mattingQuality;
    if (!mattingQualityFromInt(quality, mattingQuality)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    std::vector<std::uint8_t> alpha;
    std::string failure;
    if (!editor->mattingEstimator->estimate(rgba, width, height, mattingQuality, feather, alpha,
                                            &failure)) {
        setDetail(out_error, failure);
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    if (out_alpha != nullptr) {
        std::uint8_t* buffer = new (std::nothrow) std::uint8_t[alpha.size()];
        if (buffer == nullptr) {
            return failNc(NC_ERROR_INTERNAL, "buffer 为空");
        }
        std::memcpy(buffer, alpha.data(), alpha.size());
        *out_alpha = buffer;
    }
    return NC_OK;
}

int32_t nc_person_effect_apply(uint8_t* rgba, const uint8_t* alpha, int32_t width, int32_t height,
                               int32_t effect, double intensity) {
    if (rgba == nullptr || width <= 0 || height <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "rgba 为空");
    }
    const bool ok = applyPersonEffectToRgba(rgba, width, height, effect, intensity, 0.0, alpha,
                                            RenderQuality::exportQuality());
    return ok ? NC_OK : NC_ERROR_INTERNAL;
}

int32_t nc_speech_load(NcEditor* editor, const char* encoder_path, const char* decoder_path,
                       const char* tokenizer_path, char** out_error) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (encoder_path == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "encoder_path 为空");
    }
    if (decoder_path == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "decoder_path 为空");
    }
    if (tokenizer_path == nullptr || tokenizer_path[0] == '\0') {
        setDetail(out_error, "Whisper tokenizer_path 必须提供，不能在缺少 BPE 词表时标记模型已加载");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "tokenizer_path 为空");
    }
    std::string failure;
    if (editor->speechRecognizer == nullptr) {
        editor->speechRecognizer.reset(new (std::nothrow) SpeechRecognizer());
    }
    if (editor->speechRecognizer == nullptr) {
        setDetail(out_error, "内存分配失败");
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    if (!editor->speechRecognizer->load(encoder_path, decoder_path, &failure)) {
        setDetail(out_error, failure);
        editor->speechRecognizer.reset();
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    std::string tokenizerFailure;
    if (!editor->speechRecognizer->loadTokenizer(tokenizer_path, &tokenizerFailure)) {
        setDetail(out_error, "Whisper tokenizer 加载失败：" + tokenizerFailure);
        editor->speechRecognizer.reset();
        return failNc(NC_ERROR_UNSUPPORTED, "Whisper tokenizer 加载失败");
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_speech_unload(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (editor->speechRecognizer != nullptr) {
        editor->speechRecognizer->unload();
        editor->speechRecognizer.reset();
    }
    return NC_OK;
}

int32_t nc_speech_loaded(const NcEditor* editor) {
    if (editor == nullptr || editor->speechRecognizer == nullptr) {
        return 0;
    }
    return editor->speechRecognizer->loaded() ? 1 : 0;
}

int32_t nc_speech_transcribe(NcEditor* editor, const float* samples, int64_t frame_count,
                             int32_t sample_rate, int32_t language, char** out_segments_json,
                             char** out_error) {
    if (editor == nullptr || samples == nullptr || frame_count <= 0 || sample_rate <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、samples 为空");
    }
    if (editor->speechRecognizer == nullptr || !editor->speechRecognizer->loaded()) {
        setDetail(out_error, "语音识别模型未加载（先调用 nc_speech_load）");
        return failNc(NC_ERROR_UNSUPPORTED, "参数或状态非法");
    }
    SpeechLanguage speechLanguage;
    if (!speechLanguageFromInt(language, speechLanguage)) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    std::vector<SpeechSegment> segments;
    std::string failure;
    if (!editor->speechRecognizer->transcribe(samples, static_cast<std::size_t>(frame_count),
                                              sample_rate, speechLanguage, segments, nullptr,
                                              &failure)) {
        setDetail(out_error, failure);
        return failNc(NC_ERROR_INTERNAL, "参数或状态非法");
    }
    // 分段 JSON 序列化
    JsonValue array = JsonValue::array();
    for (const auto& segment : segments) {
        JsonValue item = JsonValue::object();
        item.set("start", JsonValue::number(segment.startSeconds));
        item.set("end", JsonValue::number(segment.endSeconds));
        item.set("text", JsonValue::string(segment.text));
        array.push(std::move(item));
    }
    if (out_segments_json != nullptr) {
        *out_segments_json = dupString(toJsonString(array));
    }
    return NC_OK;
}

NcSpeechSession* nc_speech_session_create(void) {
    return new (std::nothrow) NcSpeechSession();
}

void nc_speech_session_destroy(NcSpeechSession* session) {
    // Contract: caller joins the worker before destroying the opaque handle.
    delete session;
}

int32_t nc_speech_session_load_memory(NcSpeechSession* session,
    const uint8_t* encoder, int64_t encoder_size,
    const uint8_t* decoder, int64_t decoder_size,
    const char* tokenizer_json, int64_t tokenizer_size, char** out_error) {
    if (session == nullptr || encoder == nullptr || decoder == nullptr ||
        encoder_size <= 0 || decoder_size <= 0 ||
        tokenizer_json == nullptr || tokenizer_size <= 0 ||
        tokenizer_size > 32 * 1024 * 1024) {
        setDetail(out_error, "语音模型内存参数非法（tokenizer 必须提供且不超过 32 MiB）");
        return NC_ERROR_INVALID_ARGUMENT;
    }
    bool expected = false;
    if (!session->busy.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        setDetail(out_error, "语音识别会话正忙，不能重新加载模型");
        return NC_ERROR_LOCKED;
    }
    struct LoadBusyReset {
        NcSpeechSession* value;
        ~LoadBusyReset() { value->busy.store(false, std::memory_order_release); }
    } busyReset{session};
    std::lock_guard<std::mutex> lock(session->mutex);
    std::string failure;
    if (!session->recognizer.loadFromMemory(encoder, static_cast<std::size_t>(encoder_size),
            decoder, static_cast<std::size_t>(decoder_size), &failure)) {
        session->lastError = failure.empty() ? "Whisper 模型加载失败" : failure;
        session->state.store(4, std::memory_order_release);
        setDetail(out_error, session->lastError);
        return NC_ERROR_UNSUPPORTED;
    }
    if (!session->recognizer.loadTokenizerJson(
            std::string(tokenizer_json, static_cast<std::size_t>(tokenizer_size)), &failure)) {
        session->recognizer.unload();
        session->lastError = failure.empty() ? "Whisper tokenizer 加载失败" : failure;
        session->state.store(4, std::memory_order_release);
        setDetail(out_error, session->lastError);
        return NC_ERROR_UNSUPPORTED;
    }
    session->lastError.clear();
    session->cancelRequested.store(false, std::memory_order_release);
    session->progress.store(0.0, std::memory_order_release);
    session->state.store(1, std::memory_order_release);
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_speech_session_transcribe(NcSpeechSession* session,
    const float* samples, int64_t frame_count, int32_t sample_rate, int32_t language,
    char** out_segments_json, char** out_error) {
    if (out_segments_json != nullptr) *out_segments_json = nullptr;
    if (session == nullptr || samples == nullptr || out_segments_json == nullptr ||
        frame_count <= 0 || sample_rate < 8000 || sample_rate > 192000 ||
        frame_count > static_cast<int64_t>(sample_rate) * 600LL) {
        setDetail(out_error, "PCM 参数非法（采样率须为 8–192 kHz，时长不得超过 10 分钟，结果指针必需）");
        return NC_ERROR_INVALID_ARGUMENT;
    }
    for (int64_t i = 0; i < frame_count; ++i) {
        if (!std::isfinite(samples[i]) || samples[i] < -1.0f || samples[i] > 1.0f) {
            setDetail(out_error, "PCM 必须是有限值且位于 [-1,1]");
            return NC_ERROR_INVALID_ARGUMENT;
        }
    }
    bool expected = false;
    if (!session->busy.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        setDetail(out_error, "当前语音识别会话正在运行");
        return NC_ERROR_LOCKED;
    }
    struct BusyReset {
        NcSpeechSession* value;
        ~BusyReset() { value->busy.store(false, std::memory_order_release); }
    } busyReset{session};
    SpeechLanguage speechLanguage;
    if (!speechLanguageFromInt(language, speechLanguage)) {
        setDetail(out_error, "识别语言不受支持");
        return NC_ERROR_INVALID_ARGUMENT;
    }
    std::unique_lock<std::mutex> lock(session->mutex);
    if (!session->recognizer.loaded() || !session->recognizer.tokenizerLoaded()) {
        session->lastError = "语音识别模型或 tokenizer 尚未完整加载";
        session->state.store(4, std::memory_order_release);
        setDetail(out_error, session->lastError);
        return NC_ERROR_UNSUPPORTED;
    }
    session->cancelRequested.store(false, std::memory_order_release);
    session->progress.store(0.0, std::memory_order_release);
    session->lastError.clear();
    session->state.store(2, std::memory_order_release);
    std::vector<SpeechSegment> segments;
    std::string failure;
    const bool ok = session->recognizer.transcribe(samples,
        static_cast<std::size_t>(frame_count), sample_rate, speechLanguage, segments,
        [session](double value) {
            session->progress.store(std::max(0.0, std::min(1.0, value)), std::memory_order_release);
            return !session->cancelRequested.load(std::memory_order_acquire);
        }, &failure);
    if (!ok) {
        const bool cancelled = session->cancelRequested.load(std::memory_order_acquire);
        session->lastError = cancelled ? "用户已取消语音识别" :
            (failure.empty() ? "语音识别失败" : failure);
        session->state.store(cancelled ? 5 : 4, std::memory_order_release);
        setDetail(out_error, session->lastError);
        return cancelled ? NC_ERROR_CANCELLED : NC_ERROR_INTERNAL;
    }
    JsonValue array = JsonValue::array();
    for (const auto& segment : segments) {
        JsonValue item = JsonValue::object();
        item.set("start", JsonValue::number(segment.startSeconds));
        item.set("end", JsonValue::number(segment.endSeconds));
        item.set("text", JsonValue::string(segment.text));
        array.push(std::move(item));
    }
    if (out_segments_json != nullptr) *out_segments_json = dupString(toJsonString(array));
    session->progress.store(1.0, std::memory_order_release);
    session->state.store(3, std::memory_order_release);
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_speech_session_cancel(NcSpeechSession* session) {
    if (session == nullptr) return NC_ERROR_INVALID_ARGUMENT;
    if (!session->busy.load(std::memory_order_acquire) ||
        session->state.load(std::memory_order_acquire) != 2) return NC_ERROR_NOT_FOUND;
    session->cancelRequested.store(true, std::memory_order_release);
    return NC_OK;
}

int32_t nc_speech_session_status(const NcSpeechSession* session,
    int32_t* out_state, double* out_progress, char** out_error) {
    if (session == nullptr) return NC_ERROR_INVALID_ARGUMENT;
    if (out_state != nullptr) *out_state = session->state.load(std::memory_order_acquire);
    if (out_progress != nullptr) *out_progress = session->progress.load(std::memory_order_acquire);
    if (out_error != nullptr) {
        // Never wait for the long-running inference mutex just to poll progress.
        if (session->busy.load(std::memory_order_acquire)) {
            *out_error = dupString(std::string());
        } else {
            std::lock_guard<std::mutex> lock(session->mutex);
            *out_error = dupString(session->lastError);
        }
    }
    return NC_OK;
}

int32_t nc_speech_mel(const float* samples, int64_t frame_count, int32_t sample_rate,
                      int32_t frames, float** out_mel) {
    if (samples == nullptr || frame_count <= 0 || sample_rate <= 0 || frames <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "samples 为空");
    }
    std::vector<float> mel;
    if (!SpeechRecognizer::computeMelSpectrogram(samples, static_cast<std::size_t>(frame_count),
                                                 sample_rate, frames, mel)) {
        return failNc(NC_ERROR_INTERNAL, "调用失败");
    }
    if (out_mel != nullptr) {
        float* buffer = new (std::nothrow) float[mel.size()];
        if (buffer == nullptr) {
            return failNc(NC_ERROR_INTERNAL, "buffer 为空");
        }
        std::memcpy(buffer, mel.data(), mel.size() * sizeof(float));
        *out_mel = buffer;
    }
    return NC_OK;
}

// ---- 章节自动生成（文档第 7 部分「🧪AI工具 → 章节自动生成」）----

int32_t nc_chapter_detect(NcEditor* editor, double min_chapter_seconds,
                          double max_chapter_seconds, double silence_boundary_seconds,
                          int32_t use_scene_detect, int32_t use_silence_detect,
                          int32_t max_chapters, char** out_summary, char** out_note,
                          char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return -1;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return -1;
    }
    ChapterDetectConfig config;
    if (min_chapter_seconds > 0.0) {
        config.minChapterSeconds = min_chapter_seconds;
    }
    if (max_chapter_seconds >= 0.0) {
        config.maxChapterSeconds = max_chapter_seconds;
    }
    if (silence_boundary_seconds > 0.0) {
        config.silenceBoundarySeconds = silence_boundary_seconds;
    }
    // -1 = 默认（启用）；0 = 禁用；其余视为启用
    config.useSceneDetect = use_scene_detect != 0;
    config.useSilenceDetect = use_silence_detect != 0;
    if (max_chapters > 0) {
        config.maxChapters = static_cast<std::size_t>(max_chapters);
    }
    if (!config.valid()) {
        if (out_error != nullptr) *out_error = dupString("章节检测参数非法");
        return -1;
    }
    // 真实采样（FFmpeg 可用时；否则给出说明性 note）
    SequenceChapterSamples samples;
#ifdef NAIROCLIP_HAS_FFMPEG
    {
        FFmpegReaderFactory factory;
        samples = sampleSequenceForChapters(editor->project, seq->id, &factory);
    }
#else
    samples = sampleSequenceForChapters(editor->project, seq->id, nullptr);
#endif
    ChapterDetectResult result;
    if (samples.usable()) {
        result = detectChaptersFromFeatures(samples.features, samples.audio,
                                            samples.timelineDuration, config);
        for (const auto& w : samples.warnings) {
            result.warnings.push_back(w);
        }
    } else {
        // 无采样数据：退化为时长约束（场景/静音均无输入）
        result = detectChapters({}, {}, seq->duration(), config);
        if (!samples.note.empty()) {
            result.note = samples.note;
        }
    }
    editor->chapterCache = result;
    editor->chapterConfig = config;
    if (out_summary != nullptr) *out_summary = dupString(result.summary);
    if (out_note != nullptr) *out_note = dupString(result.note);
    if (out_error != nullptr) *out_error = nullptr;
    if (!result.valid()) {
        return 0;  // 未检测到章节（note 说明原因）
    }
    return static_cast<int32_t>(result.chapters.size());
}

int32_t nc_chapter_apply(NcEditor* editor, char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return -1;
    }
    if (editor->chapterCache.chapters.empty()) {
        if (out_error != nullptr) {
            *out_error = dupString("没有可落盘的检测结果，请先调用 nc_chapter_detect");
        }
        return -1;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return -1;
    }
    const ChapterApplyResult applied =
        applyChapters(*editor->editor, editor->project, seq->id, editor->chapterCache);
    if (!applied.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(applied.result.message);
        return -1;
    }
    if (out_error != nullptr) *out_error = nullptr;
    return static_cast<int32_t>(applied.markersAdded + applied.markersUpdated);
}

int32_t nc_chapter_count(const NcEditor* editor) {
    if (editor == nullptr) {
        return 0;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return 0;
    }
    return static_cast<int32_t>(readChaptersFromSequence(*seq).size());
}

int32_t nc_chapter_get(const NcEditor* editor, int32_t index, int64_t* out_start_us,
                       int64_t* out_end_us, char** out_title) {
    if (editor == nullptr || index < 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "seq 为空");
    }
    const std::vector<Chapter> chapters = readChaptersFromSequence(*seq);
    if (static_cast<std::size_t>(index) >= chapters.size()) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "取值超出允许范围");
    }
    const Chapter& chapter = chapters[static_cast<std::size_t>(index)];
    if (out_start_us != nullptr) *out_start_us = toMicroseconds(chapter.start);
    if (out_end_us != nullptr) *out_end_us = toMicroseconds(chapter.end);
    if (out_title != nullptr) *out_title = dupString(chapter.title);
    return NC_OK;
}

int32_t nc_chapter_rename(NcEditor* editor, int32_t index, const char* new_title,
                          char** out_error) {
    if (editor == nullptr || new_title == nullptr || index < 0) {
        if (out_error != nullptr) *out_error = dupString("参数非法");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、new_title 为空");
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return failNc(NC_ERROR_NOT_FOUND, "seq 为空");
    }
    const std::vector<Chapter> chapters = readChaptersFromSequence(*seq);
    if (static_cast<std::size_t>(index) >= chapters.size()) {
        if (out_error != nullptr) *out_error = dupString("章节下标越界");
        return failNc(NC_ERROR_OUT_OF_RANGE, "取值超出允许范围");
    }
    std::string title = new_title;
    const std::size_t begin = title.find_first_not_of(" \t\r\n");
    const std::size_t end = title.find_last_not_of(" \t\r\n");
    if (begin == std::string::npos) {
        if (out_error != nullptr) *out_error = dupString("标题不能为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    title = title.substr(begin, end - begin + 1);
    const Chapter& chapter = chapters[static_cast<std::size_t>(index)];
    Marker marker;
    marker.id = chapter.markerId;
    marker.time = chapter.start;
    marker.name = title;
    marker.color = chapterMarkerColor();
    const Result r = editor->editor->upsertMarker(seq->id, std::move(marker));
    if (!r.isOk()) {
        if (out_error != nullptr) *out_error = dupString(r.message);
        return failResult(r);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_chapter_clear(NcEditor* editor, char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return -1;
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return -1;
    }
    const std::vector<Chapter> chapters = readChaptersFromSequence(*seq);
    if (chapters.empty()) {
        if (out_error != nullptr) *out_error = nullptr;
        return 0;  // 无章节视为已清空
    }
    editor->editor->beginTransaction("清除章节");
    int32_t removed = 0;
    for (const auto& chapter : chapters) {
        if (chapter.markerId.isValid() &&
            editor->editor->removeMarker(seq->id, chapter.markerId).isOk()) {
            ++removed;
        }
    }
    editor->editor->endTransaction();
    editor->chapterCache = ChapterDetectResult{};  // 缓存失效（避免落盘已删除的结果）
    if (out_error != nullptr) *out_error = nullptr;
    return removed;
}

// ---- 导出队列（文档第 6 部分「二、导出队列管理」+ 第 4 部分「后台导出」）----

int32_t nc_export_enqueue(NcEditor* editor, const char* name, const char* out_path,
                          int32_t preset_id, int32_t include_audio,
                          int32_t attach_ai_label, const char* ai_label_text,
                          uint64_t* out_job_id, char** out_error) {
    if (editor == nullptr || name == nullptr || out_path == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、name、out_path 为空");
    }
    ExportPresetId preset = ExportPresetId::Custom;
    if (preset_id > 0) {
        preset = static_cast<ExportPresetId>(preset_id);
        // 越界防御：非内置预设回退 Custom
        const auto& presets = builtinExportPresets();
        bool found = false;
        for (const auto& p : presets) {
            if (p.id == preset) {
                found = true;
                break;
            }
        }
        if (!found) {
            preset = ExportPresetId::Custom;
        }
    }
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    const ExportQueueResult r = editor->exportQueue.enqueue(
        name, out_path, preset, editor->entitlement, now,
        include_audio != 0, attach_ai_label != 0,
        ai_label_text != nullptr ? ai_label_text : "AI 生成");
    if (out_job_id != nullptr) {
        *out_job_id = r.result.isOk() ? r.jobId : 0;
    }
    if (!r.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(r.result.message);
        return failResult(r.result);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_export_poll_next(NcEditor* editor, uint64_t* out_job_id, char** out_out_path,
                            int32_t* out_preset,
                            int32_t* out_include_audio, int32_t* out_attach_ai_label,
                            char** out_ai_label_text) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    // 调度策略按设备并行度推导
    const ExportQueuePolicy policy = exportQueuePolicy(4);
    const std::uint64_t jobId = editor->exportQueue.pollNext(policy);
    if (jobId == 0) {
        return 0;
    }
    const ExportJob* job = editor->exportQueue.find(jobId);
    if (job == nullptr) {
        return 0;
    }
    if (out_job_id != nullptr) *out_job_id = job->id;
    if (out_out_path != nullptr) *out_out_path = dupString(job->outputPath);
    if (out_preset != nullptr) *out_preset = static_cast<int32_t>(job->preset);
    if (out_include_audio != nullptr) *out_include_audio = job->includeAudio ? 1 : 0;
    if (out_attach_ai_label != nullptr) *out_attach_ai_label = job->attachAiLabel ? 1 : 0;
    if (out_ai_label_text != nullptr) *out_ai_label_text = dupString(job->aiLabelText);
    return 1;
}

int32_t nc_export_job_state(const NcEditor* editor, uint64_t job_id, int32_t* out_state,
                            double* out_progress, int64_t* out_frames_written, char** out_note) {
    if (editor == nullptr || job_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const ExportJob* job = editor->exportQueue.find(job_id);
    if (job == nullptr) {
        return 0;
    }
    if (out_state != nullptr) *out_state = static_cast<int32_t>(job->state);
    if (out_progress != nullptr) *out_progress = job->progress;
    if (out_frames_written != nullptr) *out_frames_written = job->framesWritten;
    if (out_note != nullptr) *out_note = dupString(job->note);
    return 1;
}

int32_t nc_export_job_progress(NcEditor* editor, uint64_t job_id, double progress) {
    if (editor == nullptr || job_id == 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const ExportQueueResult r = editor->exportQueue.updateProgress(job_id, progress);
    return failResult(r.result);
}

int32_t nc_export_job_update(NcEditor* editor, uint64_t job_id, int32_t action,
                             int64_t frames_written, const char* reason, int64_t now_unix,
                             char** out_error) {
    if (editor == nullptr || job_id == 0) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    ExportQueueResult r;
    switch (action) {
        case 0:  // 开始
            r = editor->exportQueue.markStarted(job_id, now_unix);
            break;
        case 1:  // 完成
            r = editor->exportQueue.markCompleted(job_id, frames_written, now_unix,
                                                  reason != nullptr ? reason : "");
            break;
        case 2:  // 失败
            r = editor->exportQueue.markFailed(job_id, reason != nullptr ? reason : "", now_unix);
            break;
        case 3:  // 暂停
            r = editor->exportQueue.pause(job_id, now_unix);
            break;
        case 4:  // 继续
            r = editor->exportQueue.resume(job_id, now_unix);
            break;
        case 5:  // 移除
            r = editor->exportQueue.remove(job_id, now_unix);
            break;
        default:
            if (out_error != nullptr) *out_error = dupString("未知动作（0-5）");
            return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    if (!r.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(r.result.message);
        return failResult(r.result);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_export_queue_summary(const NcEditor* editor, int32_t* out_queued,
                                int32_t* out_running, int32_t* out_active) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (out_queued != nullptr) {
        *out_queued = static_cast<int32_t>(editor->exportQueue.queuedCount());
    }
    if (out_running != nullptr) {
        *out_running = static_cast<int32_t>(editor->exportQueue.runningCount());
    }
    if (out_active != nullptr) {
        *out_active = static_cast<int32_t>(editor->exportQueue.activeCount());
    }
    return NC_OK;
}

void nc_export_queue_cancel_all(NcEditor* editor, int64_t now_unix) {
    if (editor == nullptr) {
        return;
    }
    editor->exportQueue.cancelAll(now_unix);
}

// ---- 媒体离线检测与重新链接（文档第 3 部分「四、媒体离线检测与重新链接」）----

namespace {

#ifdef NAIROCLIP_HAS_FFMPEG
/// FFmpeg 探测器：文件存在性用 avformat_open_input 探测；
/// 摘要用流式读文件 + SHA-256（crypto 模块）。
class FFmpegOfflineProbe : public OfflineProbe {
public:
    bool fileExists(const std::string& path) override {
        std::ifstream f(path, std::ios::binary);
        return f.good();
    }
    std::string fileDigest(const std::string& path) override {
        std::ifstream f(path, std::ios::binary);
        if (!f.good()) {
            return std::string();
        }
        Sha256 hasher;
        std::vector<char> buffer(64 * 1024);
        while (f.read(buffer.data(), static_cast<std::streamsize>(buffer.size())) ||
               f.gcount() > 0) {
            hasher.update(buffer.data(), static_cast<std::size_t>(f.gcount()));
            if (f.eof()) {
                break;
            }
        }
        std::uint8_t digest[kSha256DigestSize];
        hasher.finalize(digest);
        return sha256Hex(digest);
    }
    std::vector<std::string> listDirectory(const std::string& dir) override {
        std::vector<std::string> names;
        DIR* handle = opendir(dir.c_str());
        if (handle == nullptr) {
            return names;
        }
        while (struct dirent* entry = readdir(handle)) {
            const std::string name = entry->d_name;
            if (name == "." || name == "..") {
                continue;
            }
            names.push_back(name);
        }
        closedir(handle);
        return names;
    }
};
#endif

/// JSON 转义（与项目 JSON 约定一致的最小子集：引号/反斜杠/控制字符）。
std::string jsonEscape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

}  // namespace

int32_t nc_media_scan_offline(NcEditor* editor, int32_t probe_kind, char** out_report_json,
                              char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    OfflineProbe* probe = nullptr;
#ifdef NAIROCLIP_HAS_FFMPEG
    static FFmpegOfflineProbe ffmpegProbe;
    if (probe_kind == 1) {
        probe = &ffmpegProbe;
    }
#else
    if (probe_kind == 1) {
        if (out_error != nullptr) *out_error = dupString("此构建未包含 FFmpeg，无法使用探测器");
        return failNc(NC_ERROR_UNSUPPORTED, "调用失败");
    }
#endif
    (void)probe_kind;
    editor->offlineReport = scanOfflineAssets(editor->project, probe);
    if (out_report_json != nullptr) {
        std::string json = "{\"offline\":" + std::to_string(editor->offlineReport.offlineCount()) +
                           ",\"online\":" + std::to_string(editor->offlineReport.onlineCount()) +
                           ",\"items\":[";
        for (std::size_t i = 0; i < editor->offlineReport.checks.size(); ++i) {
            const AssetOfflineCheck& check = editor->offlineReport.checks[i];
            if (i > 0) json += ",";
            json += "{\"id\":" + std::to_string(check.asset.value) +
                    ",\"name\":\"" + jsonEscape(check.name) +
                    "\",\"path\":\"" + jsonEscape(check.path) +
                    "\",\"status\":\"" + offlineStatusName(check.status) +
                    "\",\"message\":\"" + jsonEscape(check.message) + "\"}";
        }
        json += "],\"notes\":[";
        for (std::size_t i = 0; i < editor->offlineReport.notes.size(); ++i) {
            if (i > 0) json += ",";
            json += "\"" + jsonEscape(editor->offlineReport.notes[i]) + "\"";
        }
        json += "]}";
        *out_report_json = dupString(json);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_media_apply_offline_flags(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    return static_cast<int32_t>(applyOfflineFlags(editor->project, editor->offlineReport));
}

int32_t nc_media_relink(NcEditor* editor, uint64_t asset_id, const char* new_path,
                        int32_t verify_digest, char** out_warning, char** out_error) {
    if (editor == nullptr || new_path == nullptr || asset_id == 0) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、new_path 为空");
    }
    OfflineProbe* probe = nullptr;
#ifdef NAIROCLIP_HAS_FFMPEG
    static FFmpegOfflineProbe relinkProbe;
    probe = &relinkProbe;
#endif
    const MediaAsset* asset = editor->project.findAsset(AssetId{asset_id});
    if (asset == nullptr) {
        if (out_error != nullptr) *out_error = dupString("素材不存在");
        return failNc(NC_ERROR_NOT_FOUND, "asset 为空");
    }
    const std::string expectedDigest = verify_digest != 0 ? asset->contentSha256 : std::string();
    const RelinkResult r = relinkAsset(*editor->editor, editor->project, AssetId{asset_id},
                                       new_path, probe, expectedDigest);
    if (out_warning != nullptr) {
        *out_warning = r.digestWarnings.empty() ? nullptr
                                                : dupString(r.digestWarnings.front());
    }
    if (!r.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(r.result.message);
        return failResult(r.result);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_media_find_relink_candidates(NcEditor* editor, const char* search_dirs_json,
                                        char** out_candidates_json, char** out_error) {
    if (editor == nullptr || search_dirs_json == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、search_dirs_json 为空");
    }
    // 极简 JSON 数组解析（["a","b"]；容忍空白）
    std::vector<std::string> dirs;
    {
        const char* p = search_dirs_json;
        std::string current;
        bool inString = false;
        bool escape = false;
        for (; *p != '\0'; ++p) {
            const char c = *p;
            if (inString) {
                if (escape) {
                    current += c;
                    escape = false;
                } else if (c == '\\') {
                    escape = true;
                } else if (c == '"') {
                    dirs.push_back(current);
                    current.clear();
                    inString = false;
                } else {
                    current += c;
                }
            } else if (c == '"') {
                inString = true;
            }
        }
    }
    if (dirs.empty()) {
        if (out_error != nullptr) *out_error = dupString("目录列表为空或格式非法");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    OfflineProbe* probe = nullptr;
#ifdef NAIROCLIP_HAS_FFMPEG
    static FFmpegOfflineProbe candidateProbe;
    probe = &candidateProbe;
#endif
    // 仅对离线素材查找（在线素材无需重链）
    std::vector<MediaAsset> offlineAssets;
    for (const auto& asset : editor->project.assets) {
        if (asset.offline || !asset.path.empty()) {
            offlineAssets.push_back(asset);
        }
    }
    const std::vector<RelinkCandidate> candidates =
        findRelinkCandidates(offlineAssets, dirs, probe);
    if (out_candidates_json != nullptr) {
        std::string json = "[";
        for (std::size_t i = 0; i < candidates.size(); ++i) {
            const RelinkCandidate& c = candidates[i];
            if (i > 0) json += ",";
            json += "{\"asset\":" + std::to_string(c.asset.value) +
                    ",\"fileName\":\"" + jsonEscape(c.fileName) +
                    "\",\"path\":\"" + jsonEscape(c.candidatePath) +
                    "\",\"digestMatches\":" + (c.digestMatches ? "true" : "false") + "}";
        }
        json += "]";
        *out_candidates_json = dupString(json);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_media_relink_batch(NcEditor* editor, const char* mappings_json,
                              int32_t* out_relinked, char** out_report_json, char** out_error) {
    if (editor == nullptr || mappings_json == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、mappings_json 为空");
    }
    // 极简解析：[{"asset":1,"path":"..."},...]（容忍键序与空白）
    std::vector<std::pair<AssetId, std::string>> mappings;
    {
        const char* p = mappings_json;
        while (*p != '\0') {
            const char* assetPos = std::strstr(p, "\"asset\"");
            if (assetPos == nullptr) {
                break;
            }
            const char* colon = std::strchr(assetPos, ':');
            if (colon == nullptr) {
                break;
            }
            const std::uint64_t id = std::strtoull(colon + 1, nullptr, 10);
            const char* pathPos = std::strstr(colon, "\"path\"");
            if (pathPos == nullptr) {
                break;
            }
            const char* pathColon = std::strchr(pathPos, ':');
            if (pathColon == nullptr) {
                break;
            }
            const char* open = std::strchr(pathColon, '"');
            if (open == nullptr) {
                break;
            }
            std::string path;
            bool escape = false;
            for (const char* q = open + 1; *q != '\0'; ++q) {
                if (escape) {
                    path += *q;
                    escape = false;
                } else if (*q == '\\') {
                    escape = true;
                } else if (*q == '"') {
                    break;
                } else {
                    path += *q;
                }
            }
            if (id != 0 && !path.empty()) {
                mappings.emplace_back(AssetId{id}, path);
            }
            p = pathColon + 1;
        }
    }
    if (mappings.empty()) {
        if (out_error != nullptr) *out_error = dupString("重链列表为空或格式非法");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    OfflineProbe* probe = nullptr;
#ifdef NAIROCLIP_HAS_FFMPEG
    static FFmpegOfflineProbe batchProbe;
    probe = &batchProbe;
#endif
    const RelinkResult r = relinkAssets(*editor->editor, editor->project, mappings, probe);
    if (out_relinked != nullptr) *out_relinked = static_cast<int32_t>(r.relinked);
    if (out_report_json != nullptr) {
        std::string json = "{\"relinked\":" + std::to_string(r.relinked) + ",\"messages\":[";
        for (std::size_t i = 0; i < r.digestWarnings.size(); ++i) {
            if (i > 0) json += ",";
            json += "\"" + jsonEscape(r.digestWarnings[i]) + "\"";
        }
        json += "]}";
        *out_report_json = dupString(json);
    }
    if (!r.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(r.result.message);
        return failResult(r.result);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_media_set_digest(NcEditor* editor, uint64_t asset_id, const char* sha256_hex,
                            char** out_error) {
    if (editor == nullptr || asset_id == 0) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Result r = setAssetDigest(editor->project, AssetId{asset_id},
                                    sha256_hex != nullptr ? sha256_hex : "");
    if (!r.isOk()) {
        if (out_error != nullptr) *out_error = dupString(r.message);
        return failResult(r);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

// ---- 智能成片（多版本）+ 重新生成影响分析（文档第 7 部分 4.1 / 4.4 / 六 / 七）----
namespace {

/// 从扁平 JSON 恢复 StyleProfile（字段见 capi.h 注释；缺省字段使用中性值）。
StyleProfile styleProfileFromJson(const char* style_json, bool* outOk) {
    StyleProfile profile;
    if (outOk != nullptr) *outOk = false;
    if (style_json == nullptr) {
        return profile;
    }
    JsonValue root;
    JsonParseError error;
    if (!parseJson(style_json, root, error) || !root.isObject()) {
        return profile;
    }
    auto num = [&](const char* key, double fallback) {
        return root.has(key) ? root.get(key).asNumber(fallback) : fallback;
    };
    auto timeOf = [&](const char* key) {
        return Rational::make(static_cast<std::int64_t>(num(key, 0.0) * 1000.0), 1000);
    };
    profile.rhythm.shotCount =
        static_cast<std::size_t>(std::max<double>(0.0, num("shotCount", 0.0)));
    profile.rhythm.totalDuration = timeOf("totalSeconds");
    profile.rhythm.averageShotDuration = timeOf("average");
    profile.rhythm.median = timeOf("median");
    profile.rhythm.p25 = timeOf("p25");
    profile.rhythm.p75 = timeOf("p75");
    profile.rhythm.shortestShot = timeOf("shortest");
    profile.rhythm.longestShot = timeOf("longest");
    profile.color.avgR = num("avgR", 0.5);
    profile.color.avgG = num("avgG", 0.5);
    profile.color.avgB = num("avgB", 0.5);
    profile.color.avgSaturation = num("saturation", 0.5);
    profile.color.avgContrast = num("contrast", 0.5);
    if (outOk != nullptr) *outOk = profile.valid();
    return profile;
}

/// 缓存的成片计划（两段式：nc_smart_movie_plan → nc_smart_movie_apply）。
SmartMoviePlan& smartMovieCache() {
    static SmartMoviePlan plan;
    return plan;
}

SmartMovieConfig& smartMovieConfigCache() {
    static SmartMovieConfig config;
    return config;
}

/// 缓存的重新生成报告（nc_regeneration_clear 消费）。
RegenerationImpactReport& regenerationCache() {
    static RegenerationImpactReport report;
    return report;
}

}  // namespace

int32_t nc_reference_style_access(const NcEditor* editor, char** out_reason) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const ReferenceStyleAccess access = referenceStyleAccess(
        editor->entitlement, static_cast<std::int64_t>(std::time(nullptr)));
    if (out_reason != nullptr) *out_reason = dupString(access.reason);
    return access.allowed ? 1 : 0;
}

int32_t nc_movie_version_access(const NcEditor* editor, int32_t requested,
                                int32_t* out_allowed_count, char** out_reason) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const VersionCountAccess access = versionCountAccess(
        editor->entitlement, static_cast<std::int64_t>(std::time(nullptr)), requested);
    if (out_allowed_count != nullptr) *out_allowed_count = access.allowedCount;
    if (out_reason != nullptr) *out_reason = dupString(access.reason);
    return access.allowed ? 1 : 0;
}

int32_t nc_smart_movie_plan(NcEditor* editor, int32_t version_count, double pace_factor,
                            double target_seconds, const char* style_json,
                            const uint64_t* material_ids, const double* material_seconds,
                            int32_t material_count, char** out_summary) {
    if (editor == nullptr || material_count <= 0 || material_ids == nullptr ||
        material_seconds == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor、material_ids、material_seconds 为空");
    }
    bool styleOk = false;
    const StyleProfile profile = styleProfileFromJson(style_json, &styleOk);
    if (!styleOk) {
        return NC_ERROR_INVALID_ARGUMENT;  // 风格画像无效（无有效镜头）
    }
    // 版本数门控（fail-closed：超限自动降级到允许值）
    const VersionCountAccess access = versionCountAccess(
        editor->entitlement, static_cast<std::int64_t>(std::time(nullptr)), version_count);
    SmartMovieConfig config;
    config.versionCount = access.allowedCount > 0 ? access.allowedCount : 1;
    config.paceFactor = pace_factor < 0.0 ? 0.0 : (pace_factor > 1.0 ? 1.0 : pace_factor);
    config.targetSeconds = target_seconds < 0.0 ? 0.0 : target_seconds;
    config.applyColor = true;
    config.applyTransitions = true;
    config.color = profile.color;
    for (int32_t i = 0; i < material_count; ++i) {
        MaterialSegment segment;
        segment.asset = AssetId{material_ids[i]};
        segment.usableDuration =
            Rational::make(static_cast<std::int64_t>(material_seconds[i] * 1000.0), 1000);
        config.material.push_back(segment);
    }
    smartMovieCache() = planSmartMovie(profile, config);
    smartMovieConfigCache() = config;
    if (out_summary != nullptr) {
        std::string summary = smartMovieCache().summary;
        if (!access.allowed) {
            summary += "（注意：" + access.reason + "）";
        }
        *out_summary = dupString(summary);
    }
    return static_cast<int32_t>(smartMovieCache().okCount());
}

int32_t nc_smart_movie_apply(NcEditor* editor, const int32_t* track_indexes, int32_t track_count,
                             int32_t* out_applied, char** out_failed_json, char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const SmartMoviePlan& plan = smartMovieCache();
    if (plan.versions.empty()) {
        if (out_error != nullptr) {
            *out_error = dupString("没有已计划的版本，请先调用 nc_smart_movie_plan");
        }
        return failNc(NC_ERROR_INVALID_ARGUMENT, "调用失败");
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return failNc(NC_ERROR_NOT_FOUND, "seq 为空");
    }
    std::vector<TrackId> trackIds;
    std::vector<std::string> preFailures;
    for (int32_t i = 0; i < track_count; ++i) {
        const int32_t index = track_indexes != nullptr ? track_indexes[i] : -1;
        if (index < 0 || static_cast<std::size_t>(index) >= seq->tracks.size()) {
            preFailures.push_back("轨道下标越界：" + std::to_string(index));
            trackIds.push_back(TrackId{});  // 占位（batch 落盘会因轨道不存在而记失败）
            continue;
        }
        trackIds.push_back(seq->tracks[static_cast<std::size_t>(index)].id);
    }
    const SmartMovieBatchResult batch = applySmartMovieVersions(
        *editor->editor, editor->project, seq->id, trackIds, plan, smartMovieConfigCache());
    if (out_applied != nullptr) *out_applied = static_cast<int32_t>(batch.versionsApplied);
    if (out_failed_json != nullptr) {
        std::string json = "{\"failed\":[";
        for (std::size_t i = 0; i < batch.failedVersionIndexes.size(); ++i) {
            if (i > 0) json += ",";
            json += std::to_string(batch.failedVersionIndexes[i]);
        }
        json += "],\"messages\":[";
        bool first = true;
        for (const auto& message : batch.failures) {
            if (!first) json += ",";
            first = false;
            json += "\"" + jsonEscape(message) + "\"";
        }
        for (const auto& message : preFailures) {
            if (!first) json += ",";
            first = false;
            json += "\"" + jsonEscape(message) + "\"";
        }
        json += "]}";
        *out_failed_json = dupString(json);
    }
    if (!batch.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(batch.result.message);
        return failResult(batch.result);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

int32_t nc_regeneration_impact(const NcEditor* editor, int32_t scope, char** out_report_json) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        return failNc(NC_ERROR_NOT_FOUND, "seq 为空");
    }
    const RegenerationScope regenScope =
        scope == 1 ? RegenerationScope::Sequence : RegenerationScope::WholeProject;
    regenerationCache() = analyzeRegenerationImpact(editor->project, seq->id, regenScope);
    if (out_report_json != nullptr) {
        const RegenerationImpactReport& report = regenerationCache();
        std::string json = "{\"scope\":" + std::to_string(scope) +
                           ",\"affectedTracks\":" + std::to_string(report.affectedTracks) +
                           ",\"protectedTracks\":" + std::to_string(report.protectedTracks) +
                           ",\"willLose\":[";
        for (std::size_t i = 0; i < report.willLose.size(); ++i) {
            if (i > 0) json += ",";
            json += "{\"code\":\"" + jsonEscape(report.willLose[i].code) + "\",\"label\":\"" +
                    jsonEscape(report.willLose[i].label) +
                    "\",\"count\":" + std::to_string(report.willLose[i].count) + "}";
        }
        json += "],\"willKeep\":[";
        for (std::size_t i = 0; i < report.willKeep.size(); ++i) {
            if (i > 0) json += ",";
            json += "{\"code\":\"" + jsonEscape(report.willKeep[i].code) + "\",\"label\":\"" +
                    jsonEscape(report.willKeep[i].label) +
                    "\",\"count\":" + std::to_string(report.willKeep[i].count) + "}";
        }
        json += "],\"summary\":\"" + jsonEscape(report.summary) + "\"}";
        *out_report_json = dupString(json);
    }
    return static_cast<int32_t>(regenerationCache().lossCount());
}

int32_t nc_regeneration_clear(NcEditor* editor, int32_t scope, char** out_cleared_json,
                              char** out_error) {
    if (editor == nullptr) {
        if (out_error != nullptr) *out_error = dupString("参数为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const Sequence* seq = editor->project.mainSequence();
    if (seq == nullptr) {
        if (out_error != nullptr) *out_error = dupString("工程没有主序列");
        return failNc(NC_ERROR_NOT_FOUND, "seq 为空");
    }
    const RegenerationScope regenScope =
        scope == 1 ? RegenerationScope::Sequence : RegenerationScope::WholeProject;
    if (regenerationCache().scope != regenScope) {
        regenerationCache() = analyzeRegenerationImpact(editor->project, seq->id, regenScope);
    }
    const RegenerationResult cleared =
        clearForRegeneration(*editor->editor, editor->project, seq->id, regenerationCache());
    if (!cleared.result.isOk()) {
        if (out_error != nullptr) *out_error = dupString(cleared.result.message);
        return failResult(cleared.result);
    }
    if (out_cleared_json != nullptr) {
        std::string json = "{\"tracksCleared\":" + std::to_string(cleared.tracksCleared) +
                           ",\"tracksProtected\":" + std::to_string(cleared.tracksProtected) +
                           ",\"markersCleared\":" + std::to_string(cleared.markersCleared) +
                           ",\"subtitlesCleared\":" + std::to_string(cleared.subtitlesCleared) +
                           ",\"summary\":\"" + jsonEscape(cleared.summary) + "\"}";
        *out_cleared_json = dupString(json);
    }
    if (out_error != nullptr) *out_error = nullptr;
    return NC_OK;
}

// ---- 隐形水印（文档第 8 部分 3.1「隐形水印（事后追溯）」）----

uint32_t nc_watermark_account_hash(const char* account_id) {
    return accountHashOf(account_id != nullptr ? account_id : "");
}

int32_t nc_watermark_set_export(NcEditor* editor, int32_t enabled, const char* account_id,
                                int32_t export_sequence) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    InvisibleWatermarkSpec spec;
    spec.enabled = enabled != 0;
    if (spec.enabled) {
        spec.payload.accountHash = accountHashOf(account_id != nullptr ? account_id : "");
        spec.payload.exportSequence =
            static_cast<std::uint16_t>(export_sequence < 0 ? 0 : export_sequence);
        spec.payload.finalize();
    }
    editor->invisibleWatermark = spec;
    return NC_OK;
}

int32_t nc_watermark_detect(const uint8_t* rgba, int32_t width, int32_t height,
                            uint32_t* out_account_hash, int32_t* out_export_sequence,
                            double* out_agreement, char** out_note) {
    if (rgba == nullptr || width <= 0 || height <= 0) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "rgba 为空");
    }
    const InvisibleDetectResult detected = detectInvisibleWatermark(rgba, width, height);
    if (out_account_hash != nullptr) *out_account_hash = detected.payload.accountHash;
    if (out_export_sequence != nullptr) {
        *out_export_sequence = static_cast<int32_t>(detected.payload.exportSequence);
    }
    if (out_agreement != nullptr) *out_agreement = detected.bitAgreement;
    if (out_note != nullptr) *out_note = dupString(detected.note);
    return detected.detected ? 1 : 0;
}

// ---- 会员心跳校验（文档第 8 部分「五、会员心跳校验具体流程」）----

int32_t nc_heartbeat_handle(NcEditor* editor, int64_t server_time_unix, int32_t tier,
                            int32_t lifetime, int64_t expires_at_unix, int32_t active_devices,
                            int32_t device_limit, int32_t signature_valid, int32_t server_locked,
                            const char* message, int32_t* out_verdict, char** out_message) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    HeartbeatResponse response;
    response.transportOk = true;
    response.serverTimeUnix = server_time_unix;
    response.tier = tier == 1 ? MembershipTier::Pro : MembershipTier::Free;
    response.lifetime = lifetime != 0;
    response.expiresAtUnix = expires_at_unix;
    response.activeDevices = active_devices < 0 ? 0 : active_devices;
    response.deviceLimit = device_limit < 0 ? 0 : device_limit;
    response.signatureValid = signature_valid != 0;
    response.serverLocked = server_locked != 0;
    if (message != nullptr) {
        response.message = message;
    }
    std::string outText;
    const HeartbeatVerdict verdict = editor->heartbeat.handleResponse(
        response, HeartbeatConfig{}, editor->entitlement,
        static_cast<std::int64_t>(std::time(nullptr)), &outText);
    if (out_verdict != nullptr) *out_verdict = static_cast<int32_t>(verdict);
    if (out_message != nullptr) *out_message = dupString(outText);
    return NC_OK;
}

int32_t nc_heartbeat_network_error(NcEditor* editor, char** out_message) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    HeartbeatResponse response;
    response.transportOk = false;
    std::string outText;
    const HeartbeatVerdict verdict = editor->heartbeat.handleResponse(
        response, HeartbeatConfig{}, editor->entitlement,
        static_cast<std::int64_t>(std::time(nullptr)), &outText);
    if (out_message != nullptr) *out_message = dupString(outText);
    return static_cast<int32_t>(verdict);
}

int32_t nc_heartbeat_status(const NcEditor* editor, int32_t* out_locked,
                            int32_t* out_warning_count, int64_t* out_last_checked_unix) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (out_locked != nullptr) *out_locked = editor->heartbeat.locked() ? 1 : 0;
    if (out_warning_count != nullptr) *out_warning_count = editor->heartbeat.warningCount();
    if (out_last_checked_unix != nullptr) {
        *out_last_checked_unix = editor->heartbeat.lastCheckedUnix();
    }
    return NC_OK;
}

int32_t nc_heartbeat_periodic_due(const NcEditor* editor, int64_t now_unix,
                                  int64_t interval_seconds) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    const std::int64_t interval = interval_seconds > 0 ? interval_seconds : 1800;
    return editor->heartbeat.periodicDue(now_unix, interval) ? 1 : 0;
}

int32_t nc_heartbeat_clear_lock(NcEditor* editor) {
    if (editor == nullptr) {
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    editor->heartbeat.clearLock();
    return NC_OK;
}

void nc_free_string_array(char** items, int32_t count) {
    if (items == nullptr) {
        return;
    }
    for (int32_t i = 0; i < count; ++i) {
        delete[] items[i];
    }
    delete[] items;
}

void nc_free_string(char* text) { delete[] text; }

const char* nc_last_error(void) { return g_lastError.c_str(); }

}  // extern "C"

// =============================================================================
// 剪辑模板（B2-1 ~ B2-4）
// =============================================================================

namespace {

/// 把单个模板序列化为 UI 列表项。
JsonValue templateSummaryJson(const EditTemplate& t) {
    JsonValue item = JsonValue::object();
    item.set("id", JsonValue::string(t.id));
    item.set("name", JsonValue::string(t.name));
    item.set("category", JsonValue::string(t.category));
    item.set("slotCount", JsonValue::integer(static_cast<std::int64_t>(t.slots.size())));
    item.set("totalDurationUs", JsonValue::integer(toMicroseconds(t.totalDuration)));
    if (!t.musicHint.empty()) item.set("musicHint", JsonValue::string(t.musicHint));
    if (!t.coverPath.empty()) item.set("coverPath", JsonValue::string(t.coverPath));

    /* 逐槽位详情（2026-11-06 新增，供 P-05 素材填充页）。
       ----------------------------------------------------------------------
       **为什么加在这里而不是新增一个 ABI**：
       填充页要画「参考镜头 01 / 02 / …」并标注每个槽位的时长与转场，
       这些数据只在 EditTemplate 里。新增一个 nc_template_slot_detail()
       会让前端「先拉列表、再逐槽位拉详情」—— N 次跨 JNI 调用，
       移动端很贵；而槽位数最多 9 个，内联进摘要 JSON 只多几百字节。

       字段：index / durationUs / role（主轴|前景2|前景3）/ transition（转场名）。
       角色与转场名用**中文展示名**（与 UI 直接对齐，前端不用再映射一遍）。 */
    JsonValue slots = JsonValue::array();
    for (std::size_t i = 0; i < t.slots.size(); ++i) {
        const TemplateSlot& sl = t.slots[i];
        JsonValue one = JsonValue::object();
        one.set("index", JsonValue::integer(static_cast<std::int64_t>(i)));
        one.set("durationUs", JsonValue::integer(toMicroseconds(sl.duration)));
        one.set("role", JsonValue::string(layerRoleName(sl.role)));
        one.set("transition",
                JsonValue::string(transitionName(sl.inTransition)));
        slots.push(std::move(one));
    }
    item.set("slots", std::move(slots));
    return item;
}

/// 把候选素材数组转成 FillCandidate（无特征数据时的路径）。
std::vector<FillCandidate> candidatesFromIds(const Project& project, const uint64_t* ids,
                                            int32_t count) {
    std::vector<FillCandidate> out;
    for (int32_t i = 0; i < count; ++i) {
        const MediaAsset* asset = project.findAsset(AssetId{ids[i]});
        if (asset == nullptr) continue;  // 不存在的素材直接跳过（摘要里会体现）
        FillCandidate c;
        c.asset = *asset;
        out.push_back(std::move(c));
    }
    return out;
}

}  // namespace

int32_t nc_template_list(char** out_json, char** out_error) {
    JsonValue arr = JsonValue::array();
    for (const auto& t : builtinTemplates()) {
        arr.push(templateSummaryJson(t));
    }
    if (out_json != nullptr) {
        *out_json = dupString(toJsonString(arr));
    }
    return NC_OK;
}

int32_t nc_template_slot_count(const char* template_id) {
    if (template_id == nullptr) {
        return -1;
    }
    const EditTemplate* t = findBuiltinTemplate(template_id);
    if (t == nullptr) {
        return -1;
    }
    return static_cast<int32_t>(t->slots.size());
}

int32_t nc_template_apply(NcEditor* editor, const char* template_id,
                          const uint64_t* material_ids, int32_t count, char** out_summary,
                          char** out_error) {
    if (editor == nullptr) {
        setDetail(out_error, "editor 为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (template_id == nullptr) {
        setDetail(out_error, "template_id 为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "template_id 为空");
    }
    if (material_ids == nullptr || count <= 0) {
        setDetail(out_error, "material_ids 为空或 count <= 0");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "material_ids 为空或 count <= 0");
    }
    const EditTemplate* tmpl = findBuiltinTemplate(template_id);
    if (tmpl == nullptr) {
        setDetail(out_error, std::string("模板不存在: ") + template_id);
        return failNc(NC_ERROR_NOT_FOUND, std::string("模板不存在: ") + template_id);
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        setDetail(out_error, "工程没有主序列");
        return failNc(NC_ERROR_NOT_FOUND, "工程没有主序列");
    }

    const std::vector<FillCandidate> candidates = candidatesFromIds(editor->project, material_ids, count);
    if (candidates.empty()) {
        setDetail(out_error, "给定的素材 ID 都不在工程素材表中");
        return failNc(NC_ERROR_NOT_FOUND, "候选素材都不在工程素材表中");
    }

    // 自动填充
    const FillResult fill = fillTemplateSlots(*tmpl, candidates);
    std::vector<MaterialAssignment> assigns = assignmentsFromFill(fill, candidates);
    if (assigns.empty()) {
        setDetail(out_error, "没有素材能覆盖任何槽位（可能时长都不够）");
        return failNc(NC_ERROR_OUT_OF_RANGE, "没有素材能覆盖任何槽位（可能时长都不够）");
    }

    TemplateApplyResult result;
    const Result applied = applyTemplate(*editor->editor, main->id, *tmpl, assigns, result);
    if (!applied.isOk()) {
        setDetail(out_error, applied.message);
        return failNc(toNcError(applied.code), applied.message);
    }

    std::string summary = describeApplyResult(result);
    if (!result.warnings.empty()) {
        summary += "；提示：";
        for (std::size_t i = 0; i < result.warnings.size(); ++i) {
            if (i > 0) summary += "；";
            summary += result.warnings[i];
        }
    }
    if (out_summary != nullptr) {
        *out_summary = dupString(summary);
    }
    return NC_OK;
}

int32_t nc_template_apply_slots(NcEditor* editor, const char* template_id,
                                const int32_t* slot_indices, const uint64_t* material_ids,
                                int32_t count, char** out_summary, char** out_error) {
    if (editor == nullptr) {
        setDetail(out_error, "editor 为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "editor 为空");
    }
    if (template_id == nullptr) {
        setDetail(out_error, "template_id 为空");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "template_id 为空");
    }
    if (slot_indices == nullptr || material_ids == nullptr || count <= 0) {
        setDetail(out_error, "slot_indices/material_ids 为空或 count <= 0");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "slot_indices/material_ids 为空或 count <= 0");
    }
    const EditTemplate* tmpl = findBuiltinTemplate(template_id);
    if (tmpl == nullptr) {
        setDetail(out_error, std::string("模板不存在: ") + template_id);
        return failNc(NC_ERROR_NOT_FOUND, std::string("模板不存在: ") + template_id);
    }
    const Sequence* main = editor->project.mainSequence();
    if (main == nullptr) {
        setDetail(out_error, "工程没有主序列");
        return failNc(NC_ERROR_NOT_FOUND, "工程没有主序列");
    }

    std::vector<MaterialAssignment> assigns;
    for (int32_t i = 0; i < count; ++i) {
        if (slot_indices[i] < 0) {
            setDetail(out_error, "slot_index 不能为负");
            return failNc(NC_ERROR_INVALID_ARGUMENT, "slot_index 不能为负");
        }
        MaterialAssignment m;
        m.slotIndex = static_cast<std::size_t>(slot_indices[i]);
        m.asset = AssetId{material_ids[i]};
        assigns.push_back(m);
    }

    TemplateApplyResult result;
    const Result applied = applyTemplate(*editor->editor, main->id, *tmpl, assigns, result);
    if (!applied.isOk()) {
        setDetail(out_error, applied.message);
        return failNc(toNcError(applied.code), applied.message);
    }

    std::string summary = describeApplyResult(result);
    if (!result.warnings.empty()) {
        summary += "；提示：";
        for (std::size_t i = 0; i < result.warnings.size(); ++i) {
            if (i > 0) summary += "；";
            summary += result.warnings[i];
        }
    }
    if (out_summary != nullptr) {
        *out_summary = dupString(summary);
    }
    return NC_OK;
}

// =============================================================================
// 拖放相容性查询（B2-8）
// =============================================================================

namespace {

bool trackTypeFromInt(int32_t v, TrackType& out) {
    switch (v) {
        case 0: out = TrackType::Video; return true;
        case 1: out = TrackType::Audio; return true;
        case 2: out = TrackType::Subtitle; return true;
        case 3: out = TrackType::Adjustment; return true;
        default: return false;
    }
}

bool mediaTypeFromInt(int32_t v, MediaType& out) {
    switch (v) {
        case 0: out = MediaType::Video; return true;
        case 1: out = MediaType::Audio; return true;
        case 2: out = MediaType::Image; return true;
        case 3: out = MediaType::Unknown; return true;
        default: return false;
    }
}

/// 生成不相容原因（中文，供 UI tooltip）。
std::string placementRejectReason(TrackType trackType, MediaType mediaType) {
    switch (trackType) {
        case TrackType::Video:
            return std::string(mediaTypeLabel(mediaType)) + "不能放入视频轨（会显示为黑屏）";
        case TrackType::Audio:
            return std::string(mediaTypeLabel(mediaType)) +
                   "不能放入音频轨（读不出声音）";
        case TrackType::Subtitle:
            return "字幕轨不接受片段（字幕请用字幕编辑）";
        case TrackType::Adjustment:
            return "调整图层不接受片段";
        case TrackType::Text:
            return "文本轨只接受文本片段";
    }
    return "不能放入该轨道";
}

}  // namespace

int32_t nc_track_accepts_media(int32_t track_type, int32_t media_type) {
    TrackType tt;
    MediaType mt;
    if (!trackTypeFromInt(track_type, tt) || !mediaTypeFromInt(media_type, mt)) {
        failNc(NC_ERROR_INVALID_ARGUMENT, "track_type 或 media_type 超出枚举范围");
        return -1;
    }
    return trackAcceptsClipType(tt, mt) == PlacementCompat::Rejected ? 0 : 1;
}

int32_t nc_track_placement_reason(int32_t track_type, int32_t media_type, char** out_reason,
                                  char** out_error) {
    TrackType tt;
    MediaType mt;
    if (!trackTypeFromInt(track_type, tt) || !mediaTypeFromInt(media_type, mt)) {
        setDetail(out_error, "track_type 或 media_type 超出枚举范围");
        return failNc(NC_ERROR_INVALID_ARGUMENT, "track_type 或 media_type 超出枚举范围");
    }
    const PlacementCompat compat = trackAcceptsClipType(tt, mt);
    if (compat == PlacementCompat::Rejected) {
        if (out_reason != nullptr) {
            *out_reason = dupString(placementRejectReason(tt, mt));
        }
        return 0;
    }
    if (compat == PlacementCompat::AllowedBecauseUnknown) {
        if (out_reason != nullptr) {
            *out_reason = dupString("素材类型未知（尚未探测），暂时允许");
        }
    }
    return 1;
}

/* ══════════════════════════════════════════════════════════════════════════
   性能埋点（P0）
   ══════════════════════════════════════════════════════════════════════════ */

void nc_perf_probe_enable(int32_t on) { perfSetEnabled(on != 0); }

int32_t nc_perf_probe_enabled(void) { return perfEnabled() ? 1 : 0; }

void nc_perf_probe_reset(void) { perfReset(); }

int32_t nc_perf_probe_get(int32_t stage, double* out_avg_ms, double* out_p99_ms,
                          double* out_max_ms, uint64_t* out_count) {
    if (stage < 0 || stage >= kPerfStageCount) {
        return failNc(NC_ERROR_OUT_OF_RANGE, "stage 超出 0..4");
    }
    perfGet(static_cast<PerfStage>(stage), out_avg_ms, out_p99_ms, out_max_ms, out_count);
    return NC_OK;
}

const char* nc_perf_stage_name(int32_t stage) {
    if (stage < 0 || stage >= kPerfStageCount) {
        return "unknown";
    }
    return perfStageName(static_cast<PerfStage>(stage));
}

/* ══════════════════════════════════════════════════════════════════════════
   崩溃捕获（§8.1 第 3 条）
   ══════════════════════════════════════════════════════════════════════════ */

int32_t nc_install_crash_handler(const char* crash_dir) {
    return installCrashHandler(crash_dir) ? 1 : 0;
}

const char* nc_crash_log_path(void) { return crashLogPath(); }

/* ══════════════════════════════════════════════════════════════════════════
   内存压力响应（§8.2 第 11 条）
   ══════════════════════════════════════════════════════════════════════════ */

int32_t nc_preview_reset_full_quality(NcEditor* editor) {
    if (editor == nullptr) return 0;
    PreviewRenderer* r = ensurePreviewRenderer(editor);
    if (r == nullptr) return 0;
    return r->resetToFullQuality() ? 1 : 0;
}

int32_t nc_preview_is_degraded(NcEditor* editor) {
    if (editor == nullptr) return 0;
    PreviewRenderer* r = ensurePreviewRenderer(editor);
    if (r == nullptr) return 0;
    return r->isDegraded() ? 1 : 0;
}

int32_t nc_asset_is_hdr(const NcEditor* editor, uint64_t asset_id) {
    if (editor == nullptr) return -1;
    const MediaAsset* asset = editor->project.findAsset(AssetId{asset_id});
    if (asset == nullptr) return -1;
    /* MediaAsset 里没有 probe 结果 —— 探测信息在 reader 里。
       这里走「按路径查一次」的成本较高，所以由平台层缓存。
       简化实现：从 project 的 asset 上取已缓存的宽高判断不了 HDR，
       改为查询 reader 侧的 probe。

       当前实现：调用 previewRenderer 的 reader（如果已打开）。
       未打开时返回 0（SDR）—— 这是保守的默认，
       错报 SDR 只是少一个提示，不会误报「你的素材有问题」。 */
    return asset->isHdr ? 1 : 0;
}

double nc_preview_min_scale(NcEditor* editor) {
    if (editor == nullptr) return 0.0;
    PreviewRenderer* r = ensurePreviewRenderer(editor);
    if (r == nullptr) return 0.0;
    return r->minAllowedScale();
}

uint64_t nc_release_memory(NcEditor* editor, int32_t level) {
    if (editor == nullptr) return 0;

    uint64_t freed = 0;

    /* level 0/1/2 都先清帧缓存 —— 它占得最多且最容易重建。
       估算释放量：缓存帧数 × 单帧字节。 */
    if (editor->previewRenderer != nullptr) {
        const PreviewRenderer::CacheStats st = editor->previewRenderer->cacheStats();
        const Sequence* seq = editor->project.mainSequence();
        std::size_t frameBytes = 0;
        if (seq != nullptr && seq->width > 0 && seq->height > 0) {
            frameBytes = static_cast<std::size_t>(seq->width) *
                         static_cast<std::size_t>(seq->height) * 4u;
        }
        freed += static_cast<uint64_t>(st.cachedFrames) * frameBytes;
        editor->previewRenderer->clearFrameCache();
    }

    /* level >= 1：连解码器一起释放。
       代价：下次预览要重新 open + 解码首帧，会有几十毫秒的恢复延迟。
       换来的是每个解码器数 MB 的缓冲。 */
    if (level >= 1) {
        /* 重置整个 PreviewRenderer 是最彻底的释放 ——
           它持有 frames_ / readers_ / adjustmentLuts_ 三类缓存。
           注意这不影响工程数据（renderer 是纯缓存层）。 */
        if (editor->previewRenderer != nullptr) {
            freed += 16ull * 1024ull * 1024ull;   // 解码器缓冲的保守估计
            editor->previewRenderer.reset();
        }
        ++editor->directEditCount;   // 强制下次重建
    }

    /* level >= 2：临时峰值缓冲之类也清掉。
       目前 core 里没有全局的图片/缩略图缓存池，
       这里留出接口位置，将来加了在那里释放。 */
    (void)level;

    return freed;
}
