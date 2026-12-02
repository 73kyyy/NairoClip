#include "nairoclip/core/audio_mixer.h"

#include "nairoclip/core/auto_duck.h"
#include "nairoclip/core/export_executor.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nairoclip {
namespace core {

namespace {

constexpr double kMinGainDb = -60.0;
/// 降噪流历史保留帧数（源采样率；供小块回退时直接恢复，不必重置重建）。
constexpr long long kDenoiseHistoryRetainSeconds = 1;
/// 降噪流前跳重置阈值（源采样率秒数）：请求位置超过「已产出前沿」该距离时
/// 重置重建（直接 seek 到目标，避免长时间空转处理）；正常连续播放不触发。
constexpr long long kDenoiseForwardResetSeconds = 2;

/// 与 export_executor 的时间映射保持一致：曲线定义源位置上的播放速度，
/// 对时间轴局部时长做 64 步积分，得到对应源时间。倒放与曲线互斥。
Time audioSourceTimeAtLocal(const Time& sourceIn, const Time& localTime,
                            const Time& clipDuration, const Rational& speed,
                            const SpeedCurve& speedCurve, bool reversed) {
    if (reversed) {
        return sourceIn + Time{(clipDuration - localTime) * speed};
    }
    if (speedCurve.empty()) {
        return sourceIn + Time{localTime * speed};
    }
    constexpr int kSteps = 64;
    const double localSeconds = localTime.toDouble();
    const double step = localSeconds / static_cast<double>(kSteps);
    double sourceSeconds = sourceIn.toDouble();
    for (int i = 0; i < kSteps; ++i) {
        const Time cursor = fromMicroseconds(
            static_cast<std::int64_t>(std::llround(sourceSeconds * 1000000.0)));
        sourceSeconds += speedCurve.speedAt(cursor, speed) * step;
    }
    return fromMicroseconds(
        static_cast<std::int64_t>(std::llround(sourceSeconds * 1000000.0)));
}

/// 源时间 → 时间轴时间，供自动闪避分析把触发音频重采样到播放时间轴。
Time audioTimelineTimeAtSource(const Time& sourceIn, const Time& sourceOut,
                               const Time& timelineDuration, const Time& sourceTime,
                               const Rational& speed, const SpeedCurve& speedCurve,
                               bool reversed) {
    if (sourceTime <= sourceIn) return reversed ? timelineDuration : Time{};
    if (sourceTime >= sourceOut) return reversed ? Time{} : timelineDuration;
    // 反解与导出端完全相同的 source(t) 函数，而不是另用 Simpson 积分；
    // 这样自动闪避时间戳与导出/播放采样映射一致。
    if (speedCurve.empty()) {
        const Time linear = Time{(sourceTime - sourceIn) / speed};
        return reversed ? timelineDuration - linear : linear;
    }
    double low = 0.0;
    double high = timelineDuration.toDouble();
    for (int i = 0; i < 32; ++i) {
        const double middle = (low + high) * 0.5;
        const Time local = fromMicroseconds(
            static_cast<std::int64_t>(std::llround(middle * 1000000.0)));
        const Time mapped = audioSourceTimeAtLocal(
            sourceIn, local, timelineDuration, speed, speedCurve, reversed);
        const bool moveLow = reversed ? mapped > sourceTime : mapped < sourceTime;
        if (moveLow) low = middle;
        else high = middle;
    }
    return fromMicroseconds(static_cast<std::int64_t>(
        std::llround(((low + high) * 0.5) * 1000000.0)));
}

}  // namespace

std::vector<DuckRegion> AudioMixer::duckRegions(TrackId trackId) const {
    for (const auto& dupPlan : duckPlans_) {
        if (dupPlan.trackId == trackId) {
            return dupPlan.regions;
        }
    }
    return {};
}

AudioMixer::AudioMixer(MixFormat format, MediaReaderFactory& readerFactory)
    : format_(format), readerFactory_(readerFactory) {}

double AudioMixer::dbToLinear(double db) {
    if (db <= kMinGainDb) {
        return 0.0;
    }
    return std::pow(10.0, db / 20.0);
}

bool AudioMixer::prepare(const ExportPlan& plan, const Project& project) {
    clips_.clear();
    readers_.clear();
    mixReadStates_.clear();
    mixReaders_.clear();
    duckPlans_.clear();
    denoiseStates_.clear();
    denoiseReaders_.clear();
    duration_ = plan.duration;
    cursor_ = Rational::make(0);
    masterGain_ = 1.0;
    hasSolo_ = false;

    // 混音台：先扫描是否存在独奏轨（决定静音过滤策略）
    for (const auto& track : plan.tracks) {
        if (track.type != TrackType::Audio) {
            continue;
        }
        const Track* sourceTrack = findTrack(project, plan.sequenceId, track.trackId);
        if (sourceTrack != nullptr && sourceTrack->solo) {
            hasSolo_ = true;
            break;
        }
    }
    // 主输出增益（序列级）
    const Sequence* sequence = project.findSequence(plan.sequenceId);
    if (sequence != nullptr) {
        masterGain_ = dbToLinear(sequence->masterGainDb);
    }

    for (const auto& track : plan.tracks) {
        if (track.type != TrackType::Audio) {
            continue;
        }
        const Track* sourceTrack = findTrack(project, plan.sequenceId, track.trackId);
        // 混音台过滤：静音优先排除；有独奏时非独奏轨排除
        if (track.muted) {
            continue;
        }
        if (hasSolo_ && (sourceTrack == nullptr || !sourceTrack->solo)) {
            continue;
        }
        for (const auto& renderClip : track.clips) {
            TrackedClip tc;
            tc.clipId = renderClip.clipId;
            tc.asset = renderClip.asset;
            tc.assetPath = renderClip.assetPath;
            tc.timelineStart = renderClip.timelineStart;
            tc.timelineEnd = renderClip.timelineEnd;
            tc.sourceIn = renderClip.sourceIn;
            tc.sourceOut = renderClip.sourceOut;
            tc.speed = renderClip.speed;
            tc.speedCurve = renderClip.speedCurve;
            tc.reversed = renderClip.reversed;
            tc.linearGain = 1.0;
            tc.trackId = track.trackId;
            tc.ducked = false;
            // 从工程中查找源片段的音频属性
            const Clip* source = findClip(project, plan.sequenceId, track.trackId,
                                          renderClip.clipId);
            if (source != nullptr) {
                tc.linearGain = dbToLinear(source->audioGainDb);
                tc.fadeIn = source->audioFadeIn;
                tc.fadeOut = source->audioFadeOut;
                // 降噪（文档「🎵音频 → 降噪 → 开关/强度(弱中强)」）
                tc.denoise = source->denoise;
            }
            // 轨道级混音台控制
            if (sourceTrack != nullptr) {
                tc.trackGain = dbToLinear(sourceTrack->gainDb);
                if (sourceTrack->autoDuck.enabled) {
                    tc.ducked = true;
                }
            }
            clips_.push_back(std::move(tc));
        }
    }

    // 自动闪避：分析触发轨语音活动 → 为被压低轨生成压低区间
    buildDuckPlans(plan, project);

    // 无音频片段：仍可产出静音流（返回 false 提示调用方）
    return !clips_.empty();
}

bool AudioMixer::trackAudible(TrackId trackId) const {
    for (const auto& clip : clips_) {
        if (clip.trackId == trackId) {
            return true;
        }
    }
    return false;
}

void AudioMixer::buildDuckPlans(const ExportPlan& plan, const Project& project) {
    // 收集所有启用自动闪避的音频轨（被压低轨）
    struct DuckTarget {
        TrackId trackId;
        AutoDuckSettings settings;
    };
    std::vector<DuckTarget> targets;
    for (const auto& track : plan.tracks) {
        if (track.type != TrackType::Audio || track.muted) {
            continue;
        }
        const Track* sourceTrack = findTrack(project, plan.sequenceId, track.trackId);
        if (sourceTrack != nullptr && sourceTrack->autoDuck.enabled &&
            sourceTrack->autoDuck.valid()) {
            targets.push_back(DuckTarget{track.trackId, sourceTrack->autoDuck});
        }
    }
    if (targets.empty()) {
        return;
    }

    // 触发源：除被压低轨之外的其他音频轨（旁白/人声通常在视频轨或专用音频轨）。
    // 说明：视频轨自带音频（人声）在本工程中通过音频轨承载（音画分离/导入），
    //      这里以「其他音频轨」为触发源，符合「音乐被旁白压低」的典型用法。
    std::vector<TrackId> triggerTracks;
    for (const auto& track : plan.tracks) {
        if (track.type != TrackType::Audio || track.muted || track.clips.empty()) {
            continue;
        }
        bool isTarget = false;
        for (const auto& target : targets) {
            if (target.trackId == track.trackId) {
                isTarget = true;
                break;
            }
        }
        if (!isTarget) {
            triggerTracks.push_back(track.trackId);
        }
    }
    if (triggerTracks.empty()) {
        // 无旁白源：无可压低对象（音乐不会被压低）
        return;
    }

    // 解码触发轨音频（跨触发轨合并为单条语音活动序列；多源时取并集效果）
    std::vector<AudioBlock> triggerBlocks;
    for (const auto& track : plan.tracks) {
        bool isTrigger = false;
        for (const auto& id : triggerTracks) {
            if (id == track.trackId) {
                isTrigger = true;
                break;
            }
        }
        if (!isTrigger) {
            continue;
        }
        for (const auto& renderClip : track.clips) {
            auto it = readers_.find(renderClip.asset.value);
            if (it == readers_.end()) {
                auto reader = readerFactory_.create();
                if (!reader->open(renderClip.assetPath).isOk()) {
                    continue;
                }
                it = readers_.emplace(renderClip.asset.value, std::move(reader)).first;
            }
            MediaReader* reader = it->second.get();
            if (!reader->isOpen()) {
                continue;
            }
            if (!reader->seek(renderClip.sourceIn).isOk()) {
                continue;
            }
            // 按源区间读取；10x 变速时源时长可能远大于时间轴时长。
            for (std::int64_t b = 0; b < 100000; ++b) {
                AudioBlock block;
                if (!reader->readAudioBlock(block)) {
                    break;
                }
                if (block.start >= renderClip.sourceOut) {
                    break;
                }
                // 将触发音频按片段时间映射重采样到时间轴。小块映射可跟随
                // 变速曲线；倒放时反转块内帧序，避免自动闪避分析听到反向错位信号。
                const int sourceRate = block.sampleRate;
                const int sourceChannels = block.channels;
                if (sourceRate <= 0 || sourceChannels <= 0) {
                    continue;
                }
                const Time clipDuration = renderClip.timelineEnd - renderClip.timelineStart;
                constexpr std::size_t kDuckMapFrames = 256;
                const std::size_t frames = block.frameCount();
                const double remainingSourceSeconds =
                    (renderClip.sourceOut - block.start).toDouble();
                if (remainingSourceSeconds <= 0.0) break;
                const double leadingSourceSeconds =
                    (renderClip.sourceIn - block.start).toDouble();
                const std::size_t validFirst = leadingSourceSeconds > 0.0
                    ? std::min(frames, static_cast<std::size_t>(std::ceil(
                          leadingSourceSeconds * sourceRate)))
                    : 0;
                const std::size_t validEnd = std::min(
                    frames, static_cast<std::size_t>(std::ceil(
                        remainingSourceSeconds * sourceRate)));
                if (validEnd <= validFirst) continue;
                const std::size_t validFrames = validEnd - validFirst;
                for (std::size_t offset = 0; offset < validFrames; offset += kDuckMapFrames) {
                    const std::size_t count = std::min(kDuckMapFrames, validFrames - offset);
                    const std::size_t first = renderClip.reversed
                        ? validEnd - offset - count
                        : validFirst + offset;
                    const Time firstSourceTime = block.start +
                        Time{Rational::make(static_cast<std::int64_t>(first), sourceRate)};
                    const Time lastSourceTime = block.start +
                        Time{Rational::make(static_cast<std::int64_t>(first + count - 1), sourceRate)};
                    const Time mappedSourceTime =
                        renderClip.reversed ? lastSourceTime : firstSourceTime;
                    const Time mappedOffset = audioTimelineTimeAtSource(
                        renderClip.sourceIn, renderClip.sourceOut, clipDuration,
                        mappedSourceTime, renderClip.speed, renderClip.speedCurve,
                        renderClip.reversed);
                    const Time speedProbe = mappedSourceTime;
                    const double localSpeed = renderClip.speedCurve.empty()
                        ? renderClip.speed.toDouble()
                        : renderClip.speedCurve.speedAt(speedProbe, renderClip.speed);
                    const int mappedRate = std::max(1, static_cast<int>(
                        std::llround(sourceRate * localSpeed)));
                    AudioBlock mapped;
                    mapped.start = renderClip.timelineStart + mappedOffset;
                    mapped.sampleRate = mappedRate;
                    mapped.channels = sourceChannels;
                    mapped.samples.resize(count * static_cast<std::size_t>(sourceChannels));
                    for (std::size_t frame = 0; frame < count; ++frame) {
                        const std::size_t sourceFrame = renderClip.reversed
                            ? first + count - 1 - frame
                            : first + frame;
                        for (int channel = 0; channel < sourceChannels; ++channel) {
                            mapped.samples[frame * static_cast<std::size_t>(sourceChannels) +
                                           static_cast<std::size_t>(channel)] =
                                block.samples[sourceFrame * static_cast<std::size_t>(sourceChannels) +
                                              static_cast<std::size_t>(channel)];
                        }
                    }
                    triggerBlocks.push_back(std::move(mapped));
                }
            }
        }
    }
    if (triggerBlocks.empty()) {
        return;  // 触发轨无可用音频：保持原音量
    }
    std::sort(triggerBlocks.begin(), triggerBlocks.end(),
              [](const AudioBlock& a, const AudioBlock& b) { return a.start < b.start; });

    // 为每个被压低轨生成计划（当前使用共享分析结果，参数按轨独立）
    for (const auto& target : targets) {
        AutoDuckConfig config;
        config.targetGain = duckTargetGain(target.settings);
        config.attackSeconds = target.settings.attackSeconds;
        config.releaseSeconds = target.settings.releaseSeconds;
        config.holdSeconds = target.settings.holdSeconds;
        config.voiceThreshold = target.settings.voiceThreshold();
        const AutoDuckResult analysis = analyzeAutoDuck(triggerBlocks, config);
        if (!analysis.valid()) {
            continue;
        }
        DuckPlan planEntry;
        planEntry.trackId = target.trackId;
        planEntry.regions = analysis.regions;
        duckPlans_.push_back(std::move(planEntry));
    }
}

void AudioMixer::mixInto(std::vector<float>& buffer, const Time& blockStart) {
    const std::int64_t blockFrames = static_cast<std::int64_t>(
        buffer.size() / static_cast<std::size_t>(format_.channels));
    const Time blockEnd = blockStart + Time{Rational::make(blockFrames, format_.sampleRate)};

    for (const auto& clip : clips_) {
        // 快速跳过：片段与块无交集
        if (clip.timelineEnd <= blockStart || clip.timelineStart >= blockEnd) {
            continue;
        }
        // 每片段独立 reader：同一素材的多个片段不能共享可 seek 的 demux 游标。
        auto it = mixReaders_.find(clip.clipId);
        if (it == mixReaders_.end()) {
            auto reader = readerFactory_.create();
            if (!reader->open(clip.assetPath).isOk()) {
                continue;
            }
            it = mixReaders_.emplace(clip.clipId, std::move(reader)).first;
        }
        MediaReader* reader = it->second.get();

        // 计算重叠区间 [overlapStart, overlapEnd)
        const Time overlapStart =
            clip.timelineStart > blockStart ? clip.timelineStart : blockStart;
        const Time overlapEnd = clip.timelineEnd < blockEnd ? clip.timelineEnd : blockEnd;
        if (!(overlapStart < overlapEnd)) {
            continue;
        }

        // 输出块内的样本偏移与数量（有理数精度 → 四舍五入到采样帧）
        const Rational offsetFrames = (overlapStart - blockStart) *
                                      Rational::make(format_.sampleRate);
        std::int64_t outOffset = static_cast<std::int64_t>(
            offsetFrames.toDouble() + 0.5);
        if (outOffset < 0) outOffset = 0;
        if (outOffset >= blockFrames) continue;
        const Rational countFrames = (overlapEnd - overlapStart) *
                                     Rational::make(format_.sampleRate);
        std::int64_t outCount = static_cast<std::int64_t>(countFrames.toDouble() + 0.5);
        if (outCount <= 0) continue;
        if (outOffset + outCount > blockFrames) {
            outCount = blockFrames - outOffset;
        }

        // 按每个输出采样点计算源时间。变速曲线与导出端采用同一积分规则；
        // 倒放按离散采样帧的左侧样本取值，避免从 sourceOut 这个排他边界开始读。
        const int sourceRate = reader->probe().sampleRate > 0
                                   ? reader->probe().sampleRate
                                   : format_.sampleRate;
        if (sourceRate <= 0) {
            continue;
        }
        const Time clipDuration = clip.timelineEnd - clip.timelineStart;
        std::vector<Time> sourceTimes;
        sourceTimes.reserve(static_cast<std::size_t>(outCount));
        double minSourceSeconds = std::numeric_limits<double>::max();
        double maxSourceSeconds = std::numeric_limits<double>::lowest();
        for (std::int64_t i = 0; i < outCount; ++i) {
            const Time frameTime =
                overlapStart + Time{Rational::make(i, format_.sampleRate)};
            const Time localTime = frameTime - clip.timelineStart;
            Time sourceTime = audioSourceTimeAtLocal(
                clip.sourceIn, localTime, clipDuration, clip.speed, clip.speedCurve,
                clip.reversed);
            if (clip.reversed) {
                sourceTime = sourceTime - Time{Rational::make(1, sourceRate)};
            }
            if (sourceTime < clip.sourceIn) {
                sourceTime = clip.sourceIn;
            }
            if (!(clip.sourceOut > clip.sourceIn)) {
                continue;
            }
            if (sourceTime >= clip.sourceOut) {
                sourceTime = clip.sourceOut - Time{Rational::make(1, sourceRate)};
            }
            if (sourceTime < clip.sourceIn) {
                sourceTime = clip.sourceIn;
            }
            const double seconds = sourceTime.toDouble();
            sourceTimes.push_back(sourceTime);
            minSourceSeconds = std::min(minSourceSeconds, seconds);
            maxSourceSeconds = std::max(maxSourceSeconds, seconds);
        }

        const long long firstRequestedFrame = std::max(
            0LL, static_cast<long long>(std::floor(minSourceSeconds * sourceRate)));
        // 多取一个尾帧供线性插值；解码器 seek 可能落在更早的关键帧，
        // 因此后续按 AudioBlock.start 计算实际缓冲区基准，而不假设 seek 精确。
        const long long endRequestedFrame = std::max(
            firstRequestedFrame + 1,
            static_cast<long long>(std::floor(maxSourceSeconds * sourceRate)) + 2);
        const std::int64_t sourceFramesNeeded =
            endRequestedFrame - firstRequestedFrame;
        const Time sourceReadStart = Rational::make(firstRequestedFrame, sourceRate);

        // 降噪器也按连续的升序源区间工作；倒放只在最终采样索引上反向，
        // 不把降噪输入流倒过来。普通路径收集完整源区间，覆盖 0.1x–10x。
        AudioBlock sourceBlock;
        if (clip.denoise != DenoiseStrength::Off) {
            if (!serveDenoisedBlock(clip, sourceReadStart, sourceFramesNeeded, sourceBlock) ||
                sourceBlock.samples.empty()) {
                continue;
            }
        } else {
            MixReadState& cache = mixReadStates_[clip.clipId];
            const long long cachedEnd = cache.endFrame();
            const int expectedChannels = std::max(1, reader->probe().channels);
            const bool sameFormat = cache.valid && cache.sampleRate == sourceRate &&
                                    cache.channels == expectedChannels;
            const bool alreadyCached = sameFormat &&
                firstRequestedFrame >= cache.firstFrame &&
                endRequestedFrame <= cachedEnd;
            if (!alreadyCached) {
                const bool canAppend = sameFormat &&
                    firstRequestedFrame >= cache.firstFrame &&
                    firstRequestedFrame <= cachedEnd &&
                    endRequestedFrame > cachedEnd;
                if (!canAppend) {
                    if (!reader->seek(sourceReadStart).isOk()) {
                        cache = MixReadState{};
                        continue;
                    }
                    cache = MixReadState{};
                    cache.valid = true;
                    cache.sampleRate = sourceRate;
                    cache.channels = std::max(1, reader->probe().channels);
                    cache.firstFrame = firstRequestedFrame;
                }

                for (int readGuard = 0;
                     readGuard < 256 && cache.endFrame() < endRequestedFrame;
                     ++readGuard) {
                    AudioBlock part;
                    if (!reader->readAudioBlock(part) || part.frameCount() == 0 ||
                        part.sampleRate != sourceRate || part.channels <= 0) {
                        break;
                    }
                    const long long partFirst = static_cast<long long>(
                        std::llround(part.start.toDouble() * sourceRate));
                    if (cache.samples.empty()) {
                        cache.firstFrame = partFirst;
                        cache.channels = part.channels;
                    }
                    long long appendFirst = partFirst;
                    std::size_t sourceOffset = 0;
                    const long long expectedNext = cache.endFrame();
                    if (appendFirst < expectedNext) {
                        sourceOffset = static_cast<std::size_t>(expectedNext - appendFirst);
                        if (sourceOffset >= part.frameCount()) {
                            continue;
                        }
                        appendFirst = expectedNext;
                    } else if (appendFirst > expectedNext) {
                        const long long gap = appendFirst - expectedNext;
                        if (gap > sourceRate / 20) {
                            cache = MixReadState{};
                            break;
                        }
                        cache.samples.resize(
                            cache.samples.size() +
                                static_cast<std::size_t>(gap) *
                                    static_cast<std::size_t>(cache.channels),
                            0.0f);
                    }
                    if (part.channels != cache.channels) {
                        cache = MixReadState{};
                        break;
                    }
                    cache.samples.insert(
                        cache.samples.end(),
                        part.samples.begin() + static_cast<std::ptrdiff_t>(
                            sourceOffset * static_cast<std::size_t>(part.channels)),
                        part.samples.end());
                }
            }
            if (!cache.valid || cache.channels <= 0 || cache.samples.empty() ||
                cache.firstFrame > firstRequestedFrame ||
                cache.endFrame() < endRequestedFrame) {
                continue;
            }

            sourceBlock.start = Rational::make(cache.firstFrame, sourceRate);
            sourceBlock.sampleRate = cache.sampleRate;
            sourceBlock.channels = cache.channels;
            sourceBlock.samples = cache.samples;

            // 保留 1 秒回退窗口；顺序播放只追加解码，不会每个输出块重新 seek。
            const long long keepFrom = std::max(
                cache.firstFrame, firstRequestedFrame - static_cast<long long>(sourceRate));
            if (keepFrom > cache.firstFrame) {
                const std::size_t dropFrames = static_cast<std::size_t>(
                    keepFrom - cache.firstFrame);
                const std::size_t dropSamples =
                    dropFrames * static_cast<std::size_t>(cache.channels);
                cache.samples.erase(cache.samples.begin(),
                    cache.samples.begin() + static_cast<std::ptrdiff_t>(dropSamples));
                cache.firstFrame = keepFrom;
            }
        }

        const std::int64_t srcFrames =
            static_cast<std::int64_t>(sourceBlock.frameCount());
        if (srcFrames <= 0 || sourceBlock.sampleRate <= 0 || sourceBlock.channels <= 0) {
            continue;
        }
        const long long sourceBufferFirstFrame = static_cast<long long>(
            std::llround(sourceBlock.start.toDouble() * sourceBlock.sampleRate));

        // 采样率转换 + 变速/倒放：源位置由时间映射决定，不再错误地使用 srcIndex=i。
        for (std::int64_t i = 0; i < outCount; ++i) {
            const double sourcePosition =
                sourceTimes[static_cast<std::size_t>(i)].toDouble() *
                    sourceBlock.sampleRate -
                static_cast<double>(sourceBufferFirstFrame);
            if (sourcePosition < 0.0 || sourcePosition > static_cast<double>(srcFrames - 1)) {
                continue;
            }
            const std::int64_t srcIndex0 =
                static_cast<std::int64_t>(std::floor(sourcePosition));
            const std::int64_t srcIndex1 = std::min(srcIndex0 + 1, srcFrames - 1);
            const float fraction = static_cast<float>(sourcePosition -
                                                       static_cast<double>(srcIndex0));

            // 淡入淡出包络（本地时间）
            const Time frameTime = overlapStart + Time{Rational::make(i, format_.sampleRate)};
            const Time localTime = frameTime - clip.timelineStart;
            double envelope = 1.0;
            if (clip.fadeIn.isPositive() && localTime < clip.fadeIn) {
                envelope *= localTime.toDouble() / clip.fadeIn.toDouble();
            }
            if (clip.fadeOut.isPositive()) {
                const Time fadeOutStart = clip.timelineEnd - clip.fadeOut;
                if (frameTime > fadeOutStart) {
                    const double remain = (clip.timelineEnd - frameTime).toDouble();
                    envelope *= remain / clip.fadeOut.toDouble();
                }
            }
            if (envelope < 0.0) envelope = 0.0;
            if (clip.ducked) {
                for (const auto& duckPlan : duckPlans_) {
                    if (duckPlan.trackId == clip.trackId) {
                        envelope *= duckGainAt(duckPlan.regions, frameTime);
                        break;
                    }
                }
            }
            const float gain =
                static_cast<float>(clip.linearGain * clip.trackGain * envelope);
            for (int ch = 0; ch < format_.channels; ++ch) {
                const int srcCh = ch < sourceBlock.channels ? ch : 0;
                const std::size_t channelOffset =
                    static_cast<std::size_t>(srcCh);
                const std::size_t frameOffset0 =
                    static_cast<std::size_t>(srcIndex0) *
                    static_cast<std::size_t>(sourceBlock.channels) + channelOffset;
                const std::size_t frameOffset1 =
                    static_cast<std::size_t>(srcIndex1) *
                    static_cast<std::size_t>(sourceBlock.channels) + channelOffset;
                if (frameOffset1 >= sourceBlock.samples.size()) {
                    continue;
                }
                const float a = sourceBlock.samples[frameOffset0];
                const float b = sourceBlock.samples[frameOffset1];
                const float sample = a + (b - a) * fraction;
                buffer[static_cast<std::size_t>(outOffset + i) *
                           static_cast<std::size_t>(format_.channels) +
                       static_cast<std::size_t>(ch)] += sample * gain;
            }
        }
    }
    // 硬限幅（防削顶保护）；先应用主输出增益（混音台「主输出」推子）
    for (auto& s : buffer) {
        s = static_cast<float>(s * masterGain_);
        if (s > 1.0f) s = 1.0f;
        if (s < -1.0f) s = -1.0f;
    }
}
bool AudioMixer::serveDenoisedBlock(const TrackedClip& clip, const Time& sourceTime,
                                    std::int64_t outCount, AudioBlock& out) {
    if (outCount <= 0) {
        return false;
    }
    // 专用读取器（连续顺序读取；与共享读取器互相独立）
    auto readerIt = denoiseReaders_.find(clip.clipId);
    if (readerIt == denoiseReaders_.end()) {
        auto reader = readerFactory_.create();
        if (!reader->open(clip.assetPath).isOk()) {
            return false;
        }
        readerIt = denoiseReaders_.emplace(clip.clipId, std::move(reader)).first;
    }
    MediaReader* reader = readerIt->second.get();
    const int srcRate = reader->probe().sampleRate > 0 ? reader->probe().sampleRate : 48000;
    const int srcChannels = reader->probe().channels > 0 ? reader->probe().channels : 1;

    DenoiseState& state = denoiseStates_[clip.clipId];
    // 强度变化 / 首次使用 / 源参数变化 → 重建流
    if (!state.valid || state.strength != clip.denoise || state.srcRate != srcRate ||
        state.srcChannels != srcChannels) {
        state = DenoiseState{};
        state.valid = true;
        state.strength = clip.denoise;
        state.srcRate = srcRate;
        state.srcChannels = srcChannels;
        state.denoiser = AudioDenoiser(clip.denoise, srcChannels);
    }

    // 请求区间（源帧号，源采样率；四舍五入到帧）
    const long long reqFrame =
        static_cast<long long>(sourceTime.toDouble() * srcRate + 0.5);

    // 重置判定：
    //   · 前跳超过阈值（> 2s 未处理区）：直接重建（并 seek 到目标）；
    //   · 回退超过保留历史：重建（罕见；小块回退在历史窗内直接恢复）。
    const long long producedFront = state.bufFirst +
                                    static_cast<long long>(state.buf.size() /
                                                           static_cast<std::size_t>(srcChannels));
    const bool forwardJump = !state.buf.empty() && reqFrame > producedFront +
                                                                   srcRate * kDenoiseForwardResetSeconds;
    const bool rewindFar = !state.buf.empty() && reqFrame <
                                                      state.bufFirst -
                                                          srcRate * kDenoiseHistoryRetainSeconds;
    if (!state.buf.empty() && (forwardJump || rewindFar)) {
        state = DenoiseState{};
        state.valid = true;
        state.strength = clip.denoise;
        state.srcRate = srcRate;
        state.srcChannels = srcChannels;
        state.denoiser = AudioDenoiser(clip.denoise, srcChannels);
    }

    // 首次初始化：锚定输出流起点为请求位置（流从请求处开始产出）
    if (state.buf.empty() && !state.flushed) {
        state.baseToken = reqFrame;
        state.fedCount = 0;
        state.bufFirst = reqFrame;
        if (!reader->seek(sourceTime).isOk()) {
            return false;
        }
    }

    const std::size_t channels = static_cast<std::size_t>(srcChannels);
    const std::size_t needFrames = static_cast<std::size_t>(outCount);
    const long long needEnd = reqFrame + static_cast<long long>(needFrames);

    // 目标：buf 覆盖 [reqFrame, needEnd)
    // 循环：喂入输入（按需）→ 取产出 → 检查覆盖
    int guard = 0;
    while (guard++ < 100000) {
        const long long haveFront = state.bufFirst;
        const long long haveEnd = haveFront + static_cast<long long>(state.buf.size() / channels);
        if (haveFront <= reqFrame && haveEnd >= needEnd) {
            break;  // 覆盖满足
        }

        // 需要更多数据：喂入（输入连续推进；源耗尽后零填充）
        const long long feedTarget =
            std::max(needEnd - state.baseToken, 0LL) + 4096;  // 目标喂入前沿（含余量）
        if (state.fedCount < feedTarget) {
            const long long wantFeed =
                std::min(feedTarget - state.fedCount, 16384LL);
            std::vector<float> chunk(static_cast<std::size_t>(wantFeed) * channels, 0.0f);
            long long got = 0;
            if (!state.sourceExhausted) {
                // MediaReader 返回的 AudioBlock 大小不保证与本次 feed 剩余量对齐。
                // 必须保留未消费尾部；若 take < frames 后直接读下一块，会丢失
                // 当前块的剩余样本，造成降噪输入时间轴跳跃和语音突发被误抑制。
                while (got < wantFeed) {
                    if (!state.hasPendingSourceBlock) {
                        AudioBlock block;
                        if (!reader->readAudioBlock(block) || block.frameCount() == 0) {
                            state.sourceExhausted = true;
                            break;
                        }
                        if (block.channels <= 0 ||
                            block.samples.size() % static_cast<std::size_t>(block.channels) != 0) {
                            state.sourceExhausted = true;
                            break;
                        }
                        state.pendingSourceBlock = std::move(block);
                        state.pendingSourceOffsetFrames = 0;
                        state.hasPendingSourceBlock = true;
                    }

                    const AudioBlock& pending = state.pendingSourceBlock;
                    const long long pendingFrames = static_cast<long long>(pending.frameCount());
                    const long long available = pendingFrames - state.pendingSourceOffsetFrames;
                    if (available <= 0) {
                        state.pendingSourceBlock = AudioBlock{};
                        state.pendingSourceOffsetFrames = 0;
                        state.hasPendingSourceBlock = false;
                        continue;
                    }
                    const long long take = std::min(available, wantFeed - got);
                    for (long long frame = 0; frame < take; ++frame) {
                        for (std::size_t channel = 0; channel < channels; ++channel) {
                            const std::size_t sourceChannel =
                                std::min(channel, static_cast<std::size_t>(pending.channels - 1));
                            const std::size_t sourceIndex =
                                static_cast<std::size_t>(state.pendingSourceOffsetFrames + frame) *
                                    static_cast<std::size_t>(pending.channels) +
                                sourceChannel;
                            const std::size_t destinationIndex =
                                static_cast<std::size_t>(got + frame) * channels + channel;
                            chunk[destinationIndex] =
                                sourceIndex < pending.samples.size() ? pending.samples[sourceIndex] : 0.0f;
                        }
                    }
                    got += take;
                    state.pendingSourceOffsetFrames += take;
                    if (state.pendingSourceOffsetFrames >= pendingFrames) {
                        state.pendingSourceBlock = AudioBlock{};
                        state.pendingSourceOffsetFrames = 0;
                        state.hasPendingSourceBlock = false;
                    }
                }
            }
            const bool isFinal = state.sourceExhausted;
            std::vector<float> produced;
            if (got > 0 || isFinal) {
                state.denoiser.pushAndPull(chunk.data(), static_cast<int>(wantFeed), isFinal,
                                           produced);
            }
            state.fedCount += wantFeed;
            // 追加产出
            if (!produced.empty()) {
                const std::size_t base = state.buf.size();
                state.buf.resize(base + produced.size());
                std::copy(produced.begin(), produced.end(),
                          state.buf.begin() + static_cast<std::ptrdiff_t>(base));
            }
            if (isFinal) {
                state.flushed = true;
            }
            continue;
        }
        break;  // 无法继续（防御）
    }

    // 从 buf 切片交付 [reqFrame, min(needEnd, bufEnd))
    const long long bufEnd = state.bufFirst + static_cast<long long>(state.buf.size() / channels);
    const long long start = std::max(reqFrame, state.bufFirst);
    const long long end = std::min(needEnd, bufEnd);
    if (end <= start) {
        return false;
    }
    const std::size_t frames = static_cast<std::size_t>(end - start);
    out.sampleRate = srcRate;
    out.channels = srcChannels;
    out.start = Rational::make(reqFrame, srcRate);
    out.samples.resize(frames * channels);
    const std::size_t off = static_cast<std::size_t>(start - state.bufFirst) * channels;
    std::copy(state.buf.begin() + static_cast<std::ptrdiff_t>(off),
              state.buf.begin() + static_cast<std::ptrdiff_t>(off + frames * channels),
              out.samples.begin());

    // 修剪：保留 [reqFrame - 历史保留, ...)，避免 buf 无限增长
    const long long retainFrom =
        std::max(reqFrame - srcRate * kDenoiseHistoryRetainSeconds, state.bufFirst);
    if (retainFrom > state.bufFirst) {
        const std::size_t dropFrames = static_cast<std::size_t>(retainFrom - state.bufFirst);
        const std::size_t dropSamples = dropFrames * channels;
        if (dropSamples < state.buf.size()) {
            state.buf.erase(state.buf.begin(),
                            state.buf.begin() + static_cast<std::ptrdiff_t>(dropSamples));
            state.bufFirst = retainFrom;
        }
    }
    return true;
}
bool AudioMixer::readBlock(OutputAudioBlock& out) {
    if (!(cursor_ < duration_)) {
        return false;
    }
    out.start = cursor_;
    out.sampleRate = format_.sampleRate;
    out.channels = format_.channels;
    out.samples.assign(static_cast<std::size_t>(blockFrames_) *
                           static_cast<std::size_t>(format_.channels),
                       0.0f);
    mixInto(out.samples, cursor_);
    cursor_ = cursor_ + Time{Rational::make(blockFrames_, format_.sampleRate)};
    return true;
}

Result AudioMixer::seek(const Time& timelineTime) {
    if (timelineTime.isNegative()) {
        return Result::fail(ErrorCode::OutOfRange, "seek 目标为负");
    }
    cursor_ = timelineTime;
    // 跳转后降噪流与专用读取器位置失效：整体重置（下次 mixInto 重新锚定）
    denoiseStates_.clear();
    denoiseReaders_.clear();
    return Result::ok();
}

}  // namespace core
}  // namespace nairoclip
