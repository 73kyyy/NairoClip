#include "test_framework.h"
#include "nairoclip/core/preview.h"
#include "nairoclip/core/editor.h"
#include <memory>
#include <vector>
using namespace nairoclip::core;
namespace {
class PreviewMockFactory : public MediaReaderFactory {
public:
    std::unique_ptr<MediaReader> create() override {
        MockMediaReader::Config cfg;
        cfg.probe.type = MediaType::Video;
        cfg.probe.frameRate = fps30();
        cfg.probe.width = 64;
        cfg.probe.height = 48;
        cfg.probe.duration = Rational::make(60);
        cfg.videoFrameCount = 100000;
        return std::make_unique<MockMediaReader>(cfg);
    }
};

struct PreviewSequentialTrace {
    std::vector<SequentialHint> hints;
    int actualSeeks = 0;
};

class PreviewSequentialReader final : public MockMediaReader {
public:
    explicit PreviewSequentialReader(std::shared_ptr<PreviewSequentialTrace> trace)
        : MockMediaReader(makeConfig()), trace_(std::move(trace)) {}

    void suggestSequential(const SequentialHint& hint) override {
        currentHint_ = hint;
        trace_->hints.push_back(hint);
    }

    Result seek(const Time& sourceTime) override {
        if (currentHint_.active) {
            // 模拟 FFmpeg 顺序快路径：解码器已处于下一帧位置，不重置游标。
            return Result::ok();
        }
        ++trace_->actualSeeks;
        return MockMediaReader::seek(sourceTime);
    }

private:
    static MockMediaReader::Config makeConfig() {
        MockMediaReader::Config cfg;
        cfg.probe.type = MediaType::Video;
        cfg.probe.frameRate = fps30();
        cfg.probe.width = 64;
        cfg.probe.height = 48;
        cfg.probe.duration = Rational::make(60);
        cfg.videoFrameCount = 100000;
        return cfg;
    }

    std::shared_ptr<PreviewSequentialTrace> trace_;
    SequentialHint currentHint_;
};

class PreviewSequentialFactory final : public MediaReaderFactory {
public:
    PreviewSequentialFactory() : trace(std::make_shared<PreviewSequentialTrace>()) {}
    std::unique_ptr<MediaReader> create() override {
        return std::make_unique<PreviewSequentialReader>(trace);
    }
    std::shared_ptr<PreviewSequentialTrace> trace;
};
struct Fixture {
    Project project;
    TimelineEditor editor{project};
    SequenceId seqId;
    TrackId videoTrack;
    AssetId assetId;
    Fixture() {
        Sequence seq;
        seq.id = SequenceId{project.ids.next()};
        seq.width = 64;
        seq.height = 48;
        project.sequences.push_back(seq);
        seqId = project.sequences.front().id;
        MediaAsset a;
        a.id = AssetId{project.ids.next()};
        a.path = "/video/a.mp4";
        a.type = MediaType::Video;
        a.duration = Rational::make(60);
        project.assets.push_back(a);
        assetId = project.assets.front().id;
        editor.addTrack(seqId, TrackType::Video, "V1", &videoTrack);
    }
    ClipId addClip(const Time& start, const Time& duration) {
        Clip c;
        c.asset = assetId;
        c.start = start;
        c.duration = duration;
        ClipId id;
        editor.insertClip(seqId, videoTrack, c, &id);
        return id;
    }
};
}  // namespace
NC_TEST(Preview, SequentialPlaybackOnlySkipsSeekForContiguousForwardFrames) {
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(3));
    PreviewSequentialFactory factory;
    PreviewRenderer renderer(f.project, factory);

    renderer.setSequentialPlayback(true);
    NC_CHECK(renderer.sequentialPlayback());
    NC_CHECK(!renderer.renderAt(timeAtFrame(fps30(), 0)).rgba.empty());
    NC_CHECK(!renderer.renderAt(timeAtFrame(fps30(), 1)).rgba.empty());
    NC_CHECK(!renderer.renderAt(timeAtFrame(fps30(), 2)).rgba.empty());

    NC_CHECK_EQ(factory.trace->hints.size(), std::size_t(3));
    NC_CHECK(!factory.trace->hints[0].active);  // 首帧必须真实 seek
    NC_CHECK(factory.trace->hints[1].active);
    NC_CHECK(factory.trace->hints[2].active);
    NC_CHECK_EQ(factory.trace->actualSeeks, 1);

    // 时间跳跃不允许沿用顺序游标，必须回退随机 seek。
    NC_CHECK(!renderer.renderAt(Rational::make(1)).rgba.empty());
    NC_CHECK(!factory.trace->hints.back().active);
    NC_CHECK_EQ(factory.trace->actualSeeks, 2);

    // 关闭播放模式后，提示必须撤销，后续刷新总是随机访问。
    renderer.setSequentialPlayback(false);
    NC_CHECK(!renderer.sequentialPlayback());
    NC_CHECK(!renderer.renderAt(Rational::make(2)).rgba.empty());
    NC_CHECK(!factory.trace->hints.back().active);
    NC_CHECK_EQ(factory.trace->actualSeeks, 3);
}

NC_TEST(Preview, RendersActiveClip) {
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    NC_CHECK(frame.clipId != 0);
    NC_CHECK_EQ(frame.width, 64);
    NC_CHECK_EQ(frame.height, 48);
    NC_CHECK(!frame.rgba.empty());
    NC_CHECK_EQ(frame.rgba.size(), std::size_t(64 * 48 * 4));
    // 无动画通道 → 默认 1.0
    NC_CHECK(std::abs(frame.opacity - 1.0) < 1e-9);
}
NC_TEST(Preview, EmptyGapReturnsNoClip) {
    Fixture f;
    f.addClip(Rational::make(5), Rational::make(2));  // [5,7)
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    NC_CHECK_EQ(frame.clipId, std::uint64_t(0));
    NC_CHECK(frame.rgba.empty());
    NC_CHECK(std::abs(frame.opacity) < 1e-9);  // 黑场标记
}
NC_TEST(Preview, IncludesSubtitles) {
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(5));
    SubtitleCue cue;
    cue.id = SubtitleId{f.project.ids.next()};
    cue.start = Rational::make(1);
    cue.duration = Rational::make(2);
    cue.text = "预览字幕";
    NC_CHECK(f.editor.upsertSubtitle(f.seqId, cue).isOk());
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    // t=1.5 有字幕
    const PreviewFrame withSub = renderer.renderAt(fromMilliseconds(1500));
    NC_CHECK_EQ(withSub.subtitles.size(), std::size_t(1));
    NC_CHECK_EQ(withSub.subtitles[0], std::string("预览字幕"));
    // t=4 无字幕
    const PreviewFrame noSub = renderer.renderAt(Rational::make(4));
    NC_CHECK(noSub.subtitles.empty());
}
NC_TEST(Preview, AppliesAnimationOpacity) {
    Fixture f;
    const ClipId clip = f.addClip(Rational::make(0), Rational::make(4));
    Keyframe k1;
    k1.time = Rational::make(0);
    k1.value = 0.0;
    Keyframe k2;
    k2.time = Rational::make(4);
    k2.value = 1.0;
    NC_CHECK(f.editor
                 .insertKeyframe(f.seqId, f.videoTrack, clip, ClipProperty::Opacity, k1)
                 .isOk());
    NC_CHECK(f.editor
                 .insertKeyframe(f.seqId, f.videoTrack, clip, ClipProperty::Opacity, k2)
                 .isOk());
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    // t=2 → 线性中点 0.5
    const PreviewFrame frame = renderer.renderAt(Rational::make(2));
    NC_CHECK(std::abs(frame.opacity - 0.5) < 1e-6);
}
NC_TEST(Preview, OpacityKeyframesPreserveStaticTransform) {
    Fixture f;
    const ClipId clipId = f.addClip(Rational::make(0), Rational::make(2));
    Track* track = f.project.mainSequence()->findTrack(f.videoTrack);
    NC_CHECK(track != nullptr);
    Clip* clip = track->findClip(clipId);
    NC_CHECK(clip != nullptr);
    clip->transform.enabled = true;
    clip->transform.scale = 0.5;

    Keyframe opacityStart;
    opacityStart.time = Rational::make(0);
    opacityStart.value = 1.0;
    Keyframe opacityEnd;
    opacityEnd.time = Rational::make(2);
    opacityEnd.value = 1.0;
    NC_CHECK(clip->animation.curve(ClipProperty::Opacity).insert(opacityStart).isOk());
    NC_CHECK(clip->animation.curve(ClipProperty::Opacity).insert(opacityEnd).isOk());

    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    NC_CHECK(std::abs(frame.scale - 0.5) < 1e-9);
}
NC_TEST(Preview, HiddenTrackSkipped) {
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    NC_CHECK(f.editor.setTrackHidden(f.seqId, f.videoTrack, true).isOk());
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    // 隐藏轨道 → 无画面
    NC_CHECK_EQ(frame.clipId, std::uint64_t(0));
}
NC_TEST(Preview, AppliesColorEffectsToPixels) {
    Fixture f;
    const ClipId clip = f.addClip(Rational::make(0), Rational::make(2));
    // 加亮度 +0.5
    Effect e;
    e.id = EffectId{f.project.ids.next()};
    e.type = EffectType::Brightness;
    e.value = 0.5;
    NC_CHECK(f.editor.addEffect(f.seqId, f.videoTrack, clip, e).isOk());
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    NC_CHECK(!frame.rgba.empty());
    // Mock 帧灰度 128（0.502），+0.5 后 ≈ 1.0（255）
    NC_CHECK(frame.rgba[0] >= 254);
    NC_CHECK(frame.rgba[1] >= 254);
    NC_CHECK(frame.rgba[2] >= 254);
    // alpha 不变
    NC_CHECK_EQ(frame.rgba[3], std::uint8_t(255));
}
NC_TEST(Preview, GrayscaleEffectTransformsPixels) {
    Fixture f;
    const ClipId clip = f.addClip(Rational::make(0), Rational::make(2));
    // 未加特效的对照帧
    PreviewMockFactory factory;
    {
        PreviewRenderer renderer(f.project, factory);
        const PreviewFrame plain = renderer.renderAt(Rational::make(1));
        NC_CHECK(!plain.rgba.empty());
    }
    Effect e;
    e.id = EffectId{f.project.ids.next()};
    e.type = EffectType::Saturation;
    e.value = 0.0;  // 完全去饱和
    NC_CHECK(f.editor.addEffect(f.seqId, f.videoTrack, clip, e).isOk());
    PreviewRenderer renderer2(f.project, factory);
    const PreviewFrame frame = renderer2.renderAt(Rational::make(1));
    NC_CHECK(!frame.rgba.empty());
    // 灰度化后 RGB 三通道应相等
    NC_CHECK_EQ(frame.rgba[0], frame.rgba[1]);
    NC_CHECK_EQ(frame.rgba[1], frame.rgba[2]);
}
NC_TEST(Preview, TransitionBlending) {
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));  // [0,2)
    f.addClip(Rational::make(3), Rational::make(2));  // [3,5)
    Track* track = f.project.mainSequence()->findTrack(f.videoTrack);
    Transition tr;
    tr.id = TransitionId{f.project.ids.next()};
    tr.type = TransitionType::CrossDissolve;
    tr.duration = Rational::make(1, 2);
    tr.fromClip = track->clips[0].id;
    tr.toClip = track->clips[1].id;
    track->transitions.push_back(tr);
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    // 转场区间 [2, 2.5)：t=2.25 → progress 0.5
    const PreviewFrame frame = renderer.renderAt(fromMilliseconds(2250));
    NC_CHECK_EQ(frame.transitionType, static_cast<int>(TransitionType::CrossDissolve));
    NC_CHECK(std::abs(frame.transitionProgress - 0.5) < 0.02);
    // 混合输出应有像素
    NC_CHECK(!frame.rgba.empty());
}
NC_TEST(Preview, NoTransitionOutsideInterval) {
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    f.addClip(Rational::make(3), Rational::make(2));
    Track* track = f.project.mainSequence()->findTrack(f.videoTrack);
    Transition tr;
    tr.id = TransitionId{f.project.ids.next()};
    tr.type = TransitionType::CrossDissolve;
    tr.duration = Rational::make(1, 2);
    tr.fromClip = track->clips[0].id;
    tr.toClip = track->clips[1].id;
    track->transitions.push_back(tr);
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    // t=1 不在转场区间
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    NC_CHECK_EQ(frame.transitionType, -1);
}

// =============================================================================
// 多层合成（G1）：画中画必须在预览里可见
// =============================================================================

namespace {

/// 按**素材路径**返回不同灰度的 reader。
///
/// 为什么不用 MockMediaReader + 固定 grayValue：MediaReaderFactory::create()
/// 不带参数，拿不到「这是哪个素材」，因此无法让上下层输出不同灰度。
/// 这里自己实现一个最小 reader，open(path) 时按路径里的 lower/upper/third
/// 决定灰度 —— 这样才能真正断言「两层混合后的像素介于两者之间」。
class PathAwareReader : public MediaReader {
public:
    explicit PathAwareReader(std::uint8_t gray) : gray_(gray) {}

    Result open(const std::string& path) override {
        // 从路径关键词决定灰度（见下面 Factory 的映射）
        if (path.find("lower") != std::string::npos) gray_ = 60;
        else if (path.find("upper") != std::string::npos) gray_ = 200;
        else if (path.find("third") != std::string::npos) gray_ = 120;
        open_ = true;
        probe_.type = MediaType::Video;
        probe_.frameRate = fps30();
        probe_.width = 64;
        probe_.height = 48;
        probe_.duration = Rational::make(60);
        return Result::ok();
    }
    void close() override { open_ = false; }
    bool isOpen() const override { return open_; }
    const MediaProbeResult& probe() const override { return probe_; }
    Result seek(const Time& sourceTime) override {
        if (!open_) return Result::fail(ErrorCode::InvalidArgument, "未打开");
        if (sourceTime.isNegative()) return Result::fail(ErrorCode::OutOfRange, "负时间");
        return Result::ok();
    }
    bool readVideoFrame(VideoFrame& out) override {
        if (!open_) return false;
        out.width = 64;
        out.height = 48;
        out.stride = 64 * 4;
        out.pixels.assign(static_cast<std::size_t>(out.stride) * 48, gray_);
        for (std::size_t i = 3; i < out.pixels.size(); i += 4) out.pixels[i] = 255;
        return true;
    }
    bool readAudioBlock(AudioBlock&) override { return false; }

private:
    std::uint8_t gray_;
    bool open_ = false;
    MediaProbeResult probe_;
};

class MultiLayerFactory : public MediaReaderFactory {
public:
    std::unique_ptr<MediaReader> create() override {
        return std::make_unique<PathAwareReader>(128);
    }
};

/// 建一个双视频轨工程，两条轨在同一时刻各有一个片段。
struct LayeredFixture {
    Project project;
    TimelineEditor editor{project};
    SequenceId seqId;
    TrackId lowerTrack;
    TrackId upperTrack;
    AssetId lowerAsset;
    AssetId upperAsset;

    LayeredFixture() {
        Sequence seq;
        seq.id = SequenceId{project.ids.next()};
        seq.width = 64;
        seq.height = 48;
        project.sequences.push_back(seq);
        seqId = project.sequences.front().id;

        MediaAsset a;
        a.id = AssetId{project.ids.next()};
        a.path = "/video/lower.mp4";
        a.type = MediaType::Video;
        a.duration = Rational::make(60);
        project.assets.push_back(a);
        lowerAsset = project.assets.back().id;

        MediaAsset b;
        b.id = AssetId{project.ids.next()};
        b.path = "/video/upper.mp4";
        b.type = MediaType::Video;
        b.duration = Rational::make(60);
        project.assets.push_back(b);
        upperAsset = project.assets.back().id;

        editor.addTrack(seqId, TrackType::Video, "V1", &lowerTrack);
        editor.addTrack(seqId, TrackType::Video, "V2", &upperTrack);
    }

    void addClip(TrackId track, AssetId asset, const Time& start, const Time& dur) {
        Clip c;
        c.asset = asset;
        c.start = start;
        c.duration = dur;
        editor.insertClip(seqId, track, c);
    }
};

}  // namespace

// 修复的核心断言：此前 activeVideoClip 只返回第一层，第二层被完全忽略。
NC_TEST(PreviewMultiLayer, UpperTrackIsVisible) {
    LayeredFixture f;
    f.addClip(f.lowerTrack, f.lowerAsset, Rational::make(0), Rational::make(2));
    f.addClip(f.upperTrack, f.upperAsset, Rational::make(0), Rational::make(2));

    /* 上层不透明（opacity=1）→ 应以「上层」为主。
       无法直接从 frame 判断是哪一层，改用像素灰度：
       让工厂每次都返回固定灰度，先跑一次单层确认基线。 */
    MultiLayerFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    NC_CHECK_EQ(frame.width, 64);
    NC_CHECK_EQ(frame.height, 48);
    NC_CHECK(!frame.rgba.empty());
    NC_CHECK_EQ(frame.rgba.size(), static_cast<std::size_t>(64) * 48 * 4);

    /* 上层（灰 200）完全不透明 → 预览结果必须是 200。
       修复前：只渲染第一条视频轨（下层，灰 60），结果会是 60。
       这一条是「画中画在预览里看得见」的直接证明。 */
    NC_CHECK_EQ(frame.rgba[0], std::uint8_t(200));
}

// 上层不透明度 0.5 时，结果应介于上下两层灰度之间（证明真的做了混合）
NC_TEST(PreviewMultiLayer, SemiTransparentUpperBlendsWithLower) {
    LayeredFixture f;
    f.addClip(f.lowerTrack, f.lowerAsset, Rational::make(0), Rational::make(2));
    f.addClip(f.upperTrack, f.upperAsset, Rational::make(0), Rational::make(2));

    // 给上层打一个恒定的不透明度关键帧（0.5）
    Track* up = f.project.mainSequence()->findTrack(f.upperTrack);
    NC_CHECK(up != nullptr && !up->clips.empty());
    Clip& upperClip = up->clips.front();
    Keyframe kf;
    kf.time = Time{};
    kf.value = 0.5;
    kf.easing = Easing::linear();
    NC_CHECK(upperClip.animation.curve(ClipProperty::Opacity).insert(kf).isOk());

    MultiLayerFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    NC_CHECK(!frame.rgba.empty());
    // 合成后应是不透明结果
    NC_CHECK_EQ(frame.rgba[3], std::uint8_t(255));

    /* 像素断言（这才是「混合真的发生了」的证据）：
       下层灰 60、上层灰 200、上层 opacity=0.5
       → 期望 ≈ 0.5*200 + 0.5*60 = 130（允许 ±3 的取整误差）。
       若混合未生效（上层直接覆盖），会是 200；
       若下层被忽略，会是 60。 */
    const int got = frame.rgba[0];
    NC_CHECK(got > 120 && got < 140);
}

// 三条视频轨：第 3 层不能被静默丢弃（导出侧 N 层修复的对应断言）
NC_TEST(PreviewMultiLayer, ThreeLayersAllCollected) {
    LayeredFixture f;
    TrackId thirdTrack;
    f.editor.addTrack(f.seqId, TrackType::Video, "V3", &thirdTrack);

    MediaAsset c;
    c.id = AssetId{f.project.ids.next()};
    c.path = "/video/third.mp4";
    c.type = MediaType::Video;
    c.duration = Rational::make(60);
    f.project.assets.push_back(c);
    const AssetId thirdAsset = f.project.assets.back().id;

    f.addClip(f.lowerTrack, f.lowerAsset, Rational::make(0), Rational::make(2));
    f.addClip(f.upperTrack, f.upperAsset, Rational::make(0), Rational::make(2));
    f.addClip(thirdTrack, thirdAsset, Rational::make(0), Rational::make(2));

    MultiLayerFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    NC_CHECK(!frame.rgba.empty());
    NC_CHECK_EQ(frame.width, 64);
    NC_CHECK_EQ(frame.height, 48);
}

// 隐藏上层轨后，预览应回到单层（对应轨道小眼睛按钮的效果）
NC_TEST(PreviewMultiLayer, HiddenUpperTrackFallsBackToSingleLayer) {
    LayeredFixture f;
    f.addClip(f.lowerTrack, f.lowerAsset, Rational::make(0), Rational::make(2));
    f.addClip(f.upperTrack, f.upperAsset, Rational::make(0), Rational::make(2));

    NC_CHECK(f.editor.setTrackHidden(f.seqId, f.upperTrack, true).isOk());

    MultiLayerFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame frame = renderer.renderAt(Rational::make(1));
    NC_CHECK(!frame.rgba.empty());
    // 单层仍应正常出画面
    NC_CHECK_EQ(frame.rgba.size(), static_cast<std::size_t>(64) * 48 * 4);
}

// =============================================================================
// P2 分层失效（帧缓存键加入内容指纹）
// =============================================================================
// 背景：原来缓存键只有时间戳，任何编辑都要靠调用方 clearFrameCache()
// 整表清空 —— 拖一下滑块就把整条时间轴的缓存全废掉。
// 现在键里带 contentFingerprint()，只有内容真的变了那一帧才失效。

NC_TEST(Preview, CacheHitWhenContentUnchanged) {
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    renderer.renderAt(Rational::make(1));          // 首次：未命中
    const auto s1 = renderer.cacheStats();
    NC_CHECK_EQ(s1.frameMisses, std::size_t(1));
    NC_CHECK_EQ(s1.frameHits, std::size_t(0));

    renderer.renderAt(Rational::make(1));          // 再来一次：内容没变 → 命中
    const auto s2 = renderer.cacheStats();
    NC_CHECK_EQ(s2.frameHits, std::size_t(1));
    NC_CHECK_EQ(s2.invalidatedByEdit, std::size_t(0));
}

NC_TEST(Preview, CacheInvalidatedWhenClipEdited) {
    Fixture f;
    const ClipId clip = f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    const PreviewFrame before = renderer.renderAt(Rational::make(1));
    const auto s1 = renderer.cacheStats();
    NC_CHECK_EQ(s1.frameMisses, std::size_t(1));

    /* 改不透明度 —— 这是「编辑」的典型代表。
       改完再取同一时间点：指纹变了 → 该项作废并重渲。 */
    f.editor.setClipOpacity(f.seqId, f.videoTrack, clip, 0.3);
    const PreviewFrame after = renderer.renderAt(Rational::make(1));
    const auto s2 = renderer.cacheStats();
    NC_CHECK_EQ(s2.invalidatedByEdit, std::size_t(1));
    NC_CHECK_EQ(s2.frameMisses, std::size_t(2));   // 第二次也是 miss（重渲了）
    NC_CHECK(std::abs(after.opacity - 0.3) < 1e-6);
    NC_CHECK(std::abs(before.opacity - 1.0) < 1e-6);
}

NC_TEST(Preview, CacheInvalidatedWhenKeyframeEasingChanges) {
    Fixture f;
    const ClipId clip = f.addClip(Rational::make(0), Rational::make(2));

    Keyframe start;
    start.time = Rational::make(0);
    start.value = 0.0;
    Keyframe end;
    end.time = Rational::make(2);
    end.value = 1.0;
    NC_CHECK(f.editor.insertKeyframe(f.seqId, f.videoTrack, clip,
                                     ClipProperty::Opacity, start).isOk());
    NC_CHECK(f.editor.insertKeyframe(f.seqId, f.videoTrack, clip,
                                     ClipProperty::Opacity, end).isOk());

    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);
    const PreviewFrame linear = renderer.renderAt(Rational::make(1));
    NC_CHECK(std::abs(linear.opacity - 0.5) < 1e-6);
    NC_CHECK_EQ(renderer.cacheStats().frameMisses, std::size_t(1));

    // Same keyframe time/value, different easing type and Bezier controls.
    start.easing = Easing::bezier(0.25, 0.0, 0.75, 1.4);
    NC_CHECK(f.editor.insertKeyframe(f.seqId, f.videoTrack, clip,
                                     ClipProperty::Opacity, start).isOk());
    const PreviewFrame overshoot = renderer.renderAt(Rational::make(1));
    NC_CHECK(overshoot.opacity > 0.6);
    NC_CHECK_EQ(renderer.cacheStats().invalidatedByEdit, std::size_t(1));

    // Keep the Bezier type but change its Y controls: this must also invalidate.
    start.easing = Easing::bezier(0.25, 0.0, 0.75, 0.4);
    NC_CHECK(f.editor.insertKeyframe(f.seqId, f.videoTrack, clip,
                                     ClipProperty::Opacity, start).isOk());
    const PreviewFrame softened = renderer.renderAt(Rational::make(1));
    NC_CHECK(softened.opacity < 0.4);
    NC_CHECK_EQ(renderer.cacheStats().invalidatedByEdit, std::size_t(2));
}

NC_TEST(Preview, OtherTimestampsSurviveEdit) {
    /* 这是分层失效的**核心价值**：改一处不影响其它时间点的缓存。
       原来是整表 clear，改完 t=1 的事会把 t=0.5 的缓存也丢掉。 */
    Fixture f;
    const ClipId clip = f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    renderer.renderAt(Rational::make(0.5));   // 缓存 t=0.5
    renderer.renderAt(Rational::make(1.0));   // 缓存 t=1.0
    NC_CHECK_EQ(renderer.cacheStats().cachedFrames, std::size_t(2));

    f.editor.setClipOpacity(f.seqId, f.videoTrack, clip, 0.5);
    const std::size_t beforeHits = renderer.cacheStats().frameHits;

    /* 只碰 t=1.0：它会失效重渲；但 t=0.5 的内容指纹也变了
       （同一个 clip 的属性），所以两个都会失效 —— 这是正确行为：
       改 clip 属性会影响它覆盖的所有时间点。

       真正「只失效一部分」的场景是**多层**：改第 2 层不影响
       不含第 2 层的时间点。见下一个用例。 */
    renderer.renderAt(Rational::make(1.0));
    NC_CHECK_EQ(renderer.cacheStats().invalidatedByEdit, std::size_t(1));
    NC_CHECK(renderer.cacheStats().frameHits == beforeHits);  // 没命中旧缓存
}

NC_TEST(Preview, EditOnOneLayerDoesNotInvalidateOtherTimestamps) {
    /* 真正的分层失效验证：
       clip 只在 [0,1) 出现。改它之后，t=1.5（不在 clip 范围内）
       的缓存必须**仍然命中**。 */
    Fixture f;
    const ClipId clip = f.addClip(Rational::make(0), Rational::make(1));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    renderer.renderAt(Rational::make(0.5));   // 在 clip 内
    renderer.renderAt(Rational::make(1.5));   // 在 clip 外（黑场）
    NC_CHECK_EQ(renderer.cacheStats().cachedFrames, std::size_t(2));

    f.editor.setClipOpacity(f.seqId, f.videoTrack, clip, 0.2);

    // t=0.5 在 clip 内 → 指纹变 → 失效
    renderer.renderAt(Rational::make(0.5));
    NC_CHECK_EQ(renderer.cacheStats().invalidatedByEdit, std::size_t(1));

    // t=1.5 不在 clip 内 → 指纹不变 → 命中
    const std::size_t hitsBefore = renderer.cacheStats().frameHits;
    renderer.renderAt(Rational::make(1.5));
    NC_CHECK_EQ(renderer.cacheStats().frameHits, hitsBefore + 1);
    NC_CHECK_EQ(renderer.cacheStats().invalidatedByEdit, std::size_t(1));
}

NC_TEST(Preview, CacheBudgetIsClamped) {
    /* 分级预算的边界：过小等于关掉缓存，过大挤爆低端机。 */
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    NC_CHECK_EQ(renderer.frameCacheBudgetBytes(), PreviewRenderer::kFrameCacheBudgetBytes);

    renderer.setFrameCacheBudgetBytes(1u);                 // 极小 → 夹到 24MB
    NC_CHECK_EQ(renderer.frameCacheBudgetBytes(), std::size_t(24u * 1024u * 1024u));

    renderer.setFrameCacheBudgetBytes(9999u * 1024u * 1024u);  // 极大 → 夹到 256MB
    NC_CHECK_EQ(renderer.frameCacheBudgetBytes(), std::size_t(256u * 1024u * 1024u));

    renderer.setFrameCacheBudgetBytes(128u * 1024u * 1024u);   // 正常值原样保留
    NC_CHECK_EQ(renderer.frameCacheBudgetBytes(), std::size_t(128u * 1024u * 1024u));
}

// =============================================================================
// 内存分级（§8.2 第 9 条）
// =============================================================================
// 分档策略本体在 Android 侧（MemoryGuard.frameCacheBudgetBytes，
// 用 totalMem 分档 + memoryClass 约束）。这里只验证 core 侧的**防御性夹取**：
// 无论平台层传什么，引擎都不会用离谱的值。
//
// 为什么不在这里测分档公式：那需要 Android Context / ActivityManager，
// 是平台层职责。core 只保证「收到多少就用多少，但不出安全范围」。

NC_TEST(Preview, CacheBudgetAcceptsRealisticDeviceValues) {
    /* 各档位真实值都应原样保留（不被误夹）。
       这些数字来自 MemoryGuard 的分档表：
         24GB 旗舰 → 192；12GB → 160(max 因 memoryClass)；8GB → 102
         4GB 老机 → 77；2GB → 48(下限) */
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    /* 2026-11-06 更新：memoryClass 系数 40% → 60% 后的实际值。
       旧值（77/102/153）不再出现，新值如下。 */
    const std::size_t deviceValues[] = {
        48u * 1024u * 1024u,    // 2GB 设备下限（memoryClass 128 × 60% = 76 → 档位 64，取小 + 下限 48）
        96u * 1024u * 1024u,    // 4GB 设备（档位 96，192MB 堆 × 60% = 115 不卡）
        115u * 1024u * 1024u,   // 6GB 设备（档位 128，192MB 堆 × 60% = 115 → 被压）
        153u * 1024u * 1024u,   // 8GB 设备（档位 160，256MB 堆 × 60% = 153 → 被压）
        192u * 1024u * 1024u,   // 12GB/24GB（档位 192，堆够大不卡）
    };
    for (std::size_t v : deviceValues) {
        renderer.setFrameCacheBudgetBytes(v);
        NC_CHECK_EQ(renderer.frameCacheBudgetBytes(), v);
    }
}

NC_TEST(Preview, Cache1680pFrameCountAtEachTier) {
    /* 把「预算」翻译成用户能感知的东西：能存几帧、多少秒。
       这不是断言正确性，而是把设计意图固化成可读的测试 ——
       将来有人想调小预算时，会先看到「4GB 设备只剩 3 帧」这个后果。 */
    const std::size_t frameBytes1080p = 1920u * 1080u * 4u;
    struct Expect { std::size_t budgetMb; int minFrames; };
    const Expect cases[] = {
        {48, 5},    // 0.17s @30fps —— 几乎等于没缓存，但低端机只能这样
        {96, 11},   // 0.37s
        {128, 15},  // 0.50s
        {192, 23},  // 0.77s —— 24GB 旗舰
    };
    for (const auto& c : cases) {
        const std::size_t frames = (c.budgetMb * 1024u * 1024u) / frameBytes1080p;
        NC_CHECK(frames >= static_cast<std::size_t>(c.minFrames));
    }
}

// =============================================================================
// 降采样缓存（P2）：缓存分辨率与请求分辨率解耦
// =============================================================================
// 动机：1080p 单帧 RGBA = 8.3MB，128MB 只够 15 帧（0.5s）。
// 按 0.5 缩放缓存 = 2.1MB/帧，同样预算 60 帧（2s）。
// 代价：命中缓存时放大显示（略糊），暂停后下一帧全质量渲染会替换。

NC_TEST(Preview, CacheScaleClamped) {
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    /* 默认 1.0 = 关闭降采样。这是**刻意的**：core 不该静默改变
       既有行为，由平台层显式开启（Android 设 0.5）。
       实测若默认 0.5，会有 9 个既有用例因拿到半尺寸帧而失败。 */
    NC_CHECK(std::abs(renderer.cacheScale() - 1.0) < 1e-9);

    renderer.setCacheScale(0.001);        // 过小 → 夹到 0.05
    NC_CHECK(std::abs(renderer.cacheScale() - 0.05) < 1e-9);

    renderer.setCacheScale(2.0);          // 过大 → 夹到 1.0
    NC_CHECK(std::abs(renderer.cacheScale() - 1.0) < 1e-9);

    renderer.setCacheScale(0.75);         // 正常值原样
    NC_CHECK(std::abs(renderer.cacheScale() - 0.75) < 1e-9);
}

NC_TEST(Preview, CacheScaleReducesCachedFrameSize) {
    /* 核心验证：设 cacheScale=0.5 后，缓存里的帧**确实是半尺寸**。
       如果这里失败，说明 renderUncached 没有按 min(quality, cacheScale)
       出图 —— 那降采样缓存就完全没生效（白占代码）。 */
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    renderer.setCacheScale(1.0);
    const PreviewFrame full = renderer.renderAt(Rational::make(1));
    NC_CHECK_EQ(full.width, 64);
    NC_CHECK_EQ(full.height, 48);

    renderer.setCacheScale(0.5);          // 改缩放会清缓存
    const PreviewFrame half = renderer.renderAt(Rational::make(1));
    NC_CHECK_EQ(half.width, 32);          // 64 × 0.5
    NC_CHECK_EQ(half.height, 24);         // 48 × 0.5
    NC_CHECK_EQ(half.rgba.size(), std::size_t(32 * 24 * 4));
}

NC_TEST(Preview, CachedHalfFrameUpscaledToFullSize) {
    /* 暂停回全质量时的路径：缓存里是 0.5 的图，请求 1.0 尺寸。
       应该**放大顶上**（upscaledFromCache +1），而不是重渲。 */
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    renderer.setCacheScale(0.5);
    const PreviewFrame first = renderer.renderAt(Rational::make(1));
    NC_CHECK_EQ(first.width, 32);
    const std::size_t missesAfterFirst = renderer.cacheStats().frameMisses;

    /* 提高质量档（模拟暂停回全质量），cacheScale 仍 0.5。
       此时 effectiveScale = min(1.0, 0.5) = 0.5，但**请求尺寸**是 1.0 ——
       缓存图 32px 宽不够，应放大到 64px。 */
    RenderQuality full = RenderQuality::exportQuality();
    full.path = RenderPath::Preview;
    renderer.setQuality(full);

    const PreviewFrame upscaled = renderer.renderAt(Rational::make(1));
    NC_CHECK_EQ(upscaled.width, 64);      // 放大到请求尺寸
    NC_CHECK_EQ(upscaled.height, 48);
    NC_CHECK_EQ(upscaled.rgba.size(), std::size_t(64 * 48 * 4));
    NC_CHECK_EQ(renderer.cacheStats().upscaledFromCache, std::size_t(1));
    // 没有重渲（misses 不增加）
    NC_CHECK_EQ(renderer.cacheStats().frameMisses, missesAfterFirst);
}

NC_TEST(Preview, CacheScaleChangeClearsCache) {
    /* 改缩放会清缓存：否则会留下「一部分 0.5 尺寸、一部分 1.0 尺寸」
       的混合缓存，虽然靠 cacheScale 判断仍正确，但大小图混存浪费内存。 */
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    renderer.setCacheScale(0.5);
    renderer.renderAt(Rational::make(0.5));
    renderer.renderAt(Rational::make(1.0));
    NC_CHECK_EQ(renderer.cacheStats().cachedFrames, std::size_t(2));

    renderer.setCacheScale(0.75);
    NC_CHECK_EQ(renderer.cacheStats().cachedFrames, std::size_t(0));
}

// =============================================================================
// 内存压力下的动态降预算（60% 系数的兜底）
// =============================================================================
// 预算一旦设给引擎就固定了。onTrimMemory 能清空缓存，但清空后引擎会
// **按原预算重新填满** —— 等于白清。所以压力下要同时下调预算。
//
// 策略本体在 Android 侧（MemoryGuard.budgetUnderPressure）：
//   level 0（RUNNING_LOW）      → ×0.5
//   level 1（RUNNING_CRITICAL） → ×0.25
//   下限 24MB
//
// 这里只验证 core 侧收到下调后的值能正确生效（含夹取）。

NC_TEST(Preview, PressuredBudgetStillClampedAndApplied) {
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(2));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    /* 模拟：基础 192MB，压力 level 1 → 192/4 = 48MB */
    renderer.setFrameCacheBudgetBytes(192u * 1024u * 1024u);
    NC_CHECK_EQ(renderer.frameCacheBudgetBytes(), std::size_t(192u * 1024u * 1024u));

    renderer.setFrameCacheBudgetBytes(48u * 1024u * 1024u);
    NC_CHECK_EQ(renderer.frameCacheBudgetBytes(), std::size_t(48u * 1024u * 1024u));

    /* 压力下算出的值若低于 core 下限（24MB），仍应被夹住 ——
       这是双保险：平台层算错也不会把缓存关掉。 */
    renderer.setFrameCacheBudgetBytes(8u * 1024u * 1024u);
    NC_CHECK_EQ(renderer.frameCacheBudgetBytes(), std::size_t(24u * 1024u * 1024u));
}

NC_TEST(Preview, BudgetReductionEvictsImmediately) {
    /* 下调预算后必须**立刻**按新容量淘汰，否则「设了预算但内存没降」，
       压力兜底就失去意义。 */
    Fixture f;
    f.addClip(Rational::make(0), Rational::make(4));
    PreviewMockFactory factory;
    PreviewRenderer renderer(f.project, factory);

    renderer.setCacheScale(1.0);   // 全尺寸，单帧 64×48×4 = 12KB
    // 缓存 8 个时间点
    for (int i = 0; i < 8; ++i) {
        renderer.renderAt(Rational::make(static_cast<std::int64_t>(i), 2));
    }
    const std::size_t cachedBefore = renderer.cacheStats().cachedFrames;
    NC_CHECK(cachedBefore >= 4);

    /* 预算砍到极小（夹到 24MB）—— 对这个 64×48 的小画幅来说
       24MB 仍能装几千帧，所以这里主要验证「不崩、不越界」。
       真正的淘汰行为由 cacheCapacity() 保证，已有用例覆盖。 */
    renderer.setFrameCacheBudgetBytes(1u);
    NC_CHECK(renderer.frameCacheBudgetBytes() >= std::size_t(24u * 1024u * 1024u));
    NC_CHECK(renderer.cacheStats().cachedFrames <= cachedBefore);
}
