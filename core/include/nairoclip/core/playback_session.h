#pragma once

#include "nairoclip/core/audio_mixer.h"
#include "nairoclip/core/export_plan.h"
#include "nairoclip/core/preview.h"

#include <atomic>
#include <memory>
#include <mutex>

namespace nairoclip {
namespace core {

/// 独立播放会话。快照、视频解码器和音频解码器均由会话独立持有。
/// UI 编辑器不得在播放期间被播放线程直接读取。
///
/// 并发约束：prepare/start/pause/seek/stop/close 由控制线程串行调用；
/// Playing 状态下 renderVideoAt 与 readAudioBlock 可分别由视频/音频线程调用。
/// pause/seek/stop/close 前，平台层必须先停止并排空音频回调，再执行控制操作。
class PlaybackSession {
public:
    enum class State { Ready, Playing, Paused, Stopped, Failed, Closed };

    PlaybackSession(PlaybackSnapshot snapshot,
                    std::unique_ptr<MediaReaderFactory> readerFactory,
                    MixFormat audioFormat = {});
    ~PlaybackSession();

    PlaybackSession(const PlaybackSession&) = delete;
    PlaybackSession& operator=(const PlaybackSession&) = delete;

    /// 创建独立渲染器和混音器。没有音频轨时仍可成功准备静音视频会话。
    bool prepare();
    bool start();
    bool pause();
    bool seek(const Time& timelineTime);
    bool stop();
    void close();

    State state() const { return state_.load(std::memory_order_acquire); }
    bool hasAudio() const { return hasAudio_.load(std::memory_order_acquire); }
    std::uint64_t sourceRevision() const { return snapshot_.sourceRevision; }
    Time duration() const { return snapshot_.plan.duration; }

    /// 视频线程调用；只访问会话自己的 PreviewRenderer。
    PreviewFrame renderVideoAt(const Time& timelineTime);
    /// 音频回调/音频线程调用；只访问会话自己的 AudioMixer。
    bool readAudioBlock(OutputAudioBlock& out);

private:
    PlaybackSnapshot snapshot_;
    std::unique_ptr<MediaReaderFactory> readerFactory_;
    std::unique_ptr<MediaReaderFactory> synchronizedFactory_;
    MixFormat audioFormat_;
    std::unique_ptr<PreviewRenderer> preview_;
    std::unique_ptr<AudioMixer> mixer_;
    std::atomic<State> state_{State::Ready};
    std::atomic<bool> hasAudio_{false};
    std::atomic<bool> prepared_{false};
    mutable std::mutex controlMutex_;
    mutable std::mutex videoMutex_;
    mutable std::mutex audioMutex_;
};

}  // namespace core
}  // namespace nairoclip
