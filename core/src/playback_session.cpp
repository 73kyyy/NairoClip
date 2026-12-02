#include "nairoclip/core/playback_session.h"

#include <algorithm>
#include <utility>

namespace {
class LockedReaderFactory final : public nairoclip::core::MediaReaderFactory {
public:
    explicit LockedReaderFactory(nairoclip::core::MediaReaderFactory& delegate)
        : delegate_(delegate) {}
    std::unique_ptr<nairoclip::core::MediaReader> create() override {
        std::lock_guard<std::mutex> lock(mutex_);
        return delegate_.create();
    }
private:
    nairoclip::core::MediaReaderFactory& delegate_;
    std::mutex mutex_;
};
}  // namespace

namespace nairoclip {
namespace core {

PlaybackSession::PlaybackSession(PlaybackSnapshot snapshot,
                                 std::unique_ptr<MediaReaderFactory> readerFactory,
                                 MixFormat audioFormat)
    : snapshot_(std::move(snapshot)),
      readerFactory_(std::move(readerFactory)),
      audioFormat_(audioFormat) {}

PlaybackSession::~PlaybackSession() {
    close();
}

bool PlaybackSession::prepare() {
    std::lock_guard<std::mutex> controlLock(controlMutex_);
    if (state_.load(std::memory_order_acquire) == State::Closed) {
        return false;
    }
    if (prepared_.load(std::memory_order_acquire)) {
        return false;
    }
    if (!readerFactory_ || !audioFormat_.valid() || !exportPlanValid(snapshot_.plan)) {
        state_.store(State::Failed, std::memory_order_release);
        return false;
    }

    Sequence* selected = snapshot_.project.findSequence(snapshot_.plan.sequenceId);
    if (selected == nullptr) {
        state_.store(State::Failed, std::memory_order_release);
        return false;
    }
    // PreviewRenderer 当前以 Project::mainSequence() 作为预览序列。
    // 将快照中的目标序列置首，不触碰 UI 工程，也不改变计划中的序列 ID。
    auto& sequences = snapshot_.project.sequences;
    const auto selectedIt = std::find_if(sequences.begin(), sequences.end(),
        [this](const Sequence& sequence) {
            return sequence.id == snapshot_.plan.sequenceId;
        });
    if (selectedIt == sequences.end()) {
        state_.store(State::Failed, std::memory_order_release);
        return false;
    }
    std::rotate(sequences.begin(), selectedIt, selectedIt + 1);

    synchronizedFactory_ = std::make_unique<LockedReaderFactory>(*readerFactory_);
    auto preview = std::make_unique<PreviewRenderer>(snapshot_.project, *synchronizedFactory_);
    auto mixer = std::make_unique<AudioMixer>(audioFormat_, *synchronizedFactory_);
    const bool audioReady = mixer->prepare(snapshot_.plan, snapshot_.project);
    // prepare() 返回 false 代表没有可混音音频片段，不是视频准备失败。
    preview_ = std::move(preview);
    mixer_ = std::move(mixer);
    hasAudio_.store(audioReady, std::memory_order_release);
    prepared_.store(true, std::memory_order_release);
    state_.store(State::Ready, std::memory_order_release);
    return true;
}

bool PlaybackSession::start() {
    std::lock_guard<std::mutex> controlLock(controlMutex_);
    const State current = state_.load(std::memory_order_acquire);
    if (!prepared_.load(std::memory_order_acquire) || (current != State::Ready && current != State::Paused &&
                       current != State::Stopped)) {
        return false;
    }
    if (current == State::Stopped && hasAudio_.load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> audioLock(audioMutex_);
        if (!mixer_->seek(Time{}).isOk()) {
            state_.store(State::Failed, std::memory_order_release);
            return false;
        }
    }
    {
        std::lock_guard<std::mutex> videoLock(videoMutex_);
        preview_->setSequentialPlayback(true);
    }
    state_.store(State::Playing, std::memory_order_release);
    return true;
}

bool PlaybackSession::pause() {
    std::lock_guard<std::mutex> controlLock(controlMutex_);
    if (state_.load(std::memory_order_acquire) != State::Playing) {
        return false;
    }
    state_.store(State::Paused, std::memory_order_release);
    std::lock_guard<std::mutex> videoLock(videoMutex_);
    preview_->setSequentialPlayback(false);
    return true;
}

bool PlaybackSession::seek(const Time& timelineTime) {
    if (timelineTime.isNegative() || timelineTime > snapshot_.plan.duration) {
        return false;
    }
    std::lock_guard<std::mutex> controlLock(controlMutex_);
    const State current = state_.load(std::memory_order_acquire);
    if (!prepared_.load(std::memory_order_acquire) || (current != State::Ready && current != State::Playing &&
                       current != State::Paused && current != State::Stopped)) {
        return false;
    }
    // 调用方须先停止/排空 AudioTrack 回调，避免 seek 与 readBlock 并发。
    state_.store(State::Paused, std::memory_order_release);
    {
        std::lock_guard<std::mutex> videoLock(videoMutex_);
        preview_->setSequentialPlayback(false);
        preview_->clearFrameCache();
    }
    if (hasAudio_.load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> audioLock(audioMutex_);
        if (!mixer_->seek(timelineTime).isOk()) {
            state_.store(State::Failed, std::memory_order_release);
            return false;
        }
    }
    return true;
}

bool PlaybackSession::stop() {
    std::lock_guard<std::mutex> controlLock(controlMutex_);
    const State current = state_.load(std::memory_order_acquire);
    if (!prepared_.load(std::memory_order_acquire) || current == State::Closed || current == State::Failed) {
        return false;
    }
    state_.store(State::Stopped, std::memory_order_release);
    {
        std::lock_guard<std::mutex> videoLock(videoMutex_);
        preview_->setSequentialPlayback(false);
        preview_->clearFrameCache();
    }
    if (hasAudio_.load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> audioLock(audioMutex_);
        if (!mixer_->seek(Time{}).isOk()) {
            state_.store(State::Failed, std::memory_order_release);
            return false;
        }
    }
    return true;
}

void PlaybackSession::close() {
    std::lock_guard<std::mutex> controlLock(controlMutex_);
    if (state_.load(std::memory_order_acquire) == State::Closed) {
        return;
    }
    state_.store(State::Closed, std::memory_order_release);
    {
        std::lock_guard<std::mutex> videoLock(videoMutex_);
        preview_.reset();
    }
    {
        std::lock_guard<std::mutex> audioLock(audioMutex_);
        mixer_.reset();
    }
    synchronizedFactory_.reset();
    readerFactory_.reset();
    hasAudio_.store(false, std::memory_order_release);
    prepared_.store(false, std::memory_order_release);
}

PreviewFrame PlaybackSession::renderVideoAt(const Time& timelineTime) {
    const State current = state_.load(std::memory_order_acquire);
    if (!prepared_.load(std::memory_order_acquire) || (current != State::Ready && current != State::Playing &&
                       current != State::Paused)) {
        return {};
    }
    std::lock_guard<std::mutex> videoLock(videoMutex_);
    if (!preview_) {
        return {};
    }
    return preview_->renderAt(timelineTime);
}

bool PlaybackSession::readAudioBlock(OutputAudioBlock& out) {
    if (state_.load(std::memory_order_acquire) != State::Playing ||
        !hasAudio_.load(std::memory_order_acquire)) {
        return false;
    }
    std::lock_guard<std::mutex> audioLock(audioMutex_);
    return mixer_ && mixer_->readBlock(out);
}

}  // namespace core
}  // namespace nairoclip
