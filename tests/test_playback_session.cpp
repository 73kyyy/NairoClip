#include "test_framework.h"
#include "nairoclip/core/playback_session.h"
#include "nairoclip/core/editor.h"

#include <memory>
#include <utility>

using namespace nairoclip::core;

namespace {
class PlaybackMockFactory final : public MediaReaderFactory {
public:
    std::unique_ptr<MediaReader> create() override {
        MockMediaReader::Config config;
        config.probe.type = MediaType::Audio;
        config.probe.sampleRate = 48000;
        config.probe.channels = 2;
        config.probe.duration = Rational::make(20);
        config.audioBlockCount = 10000;
        config.audioBlockFrames = 1024;
        return std::make_unique<MockMediaReader>(config);
    }
};

struct PlaybackFixture {
    Project project;
    SequenceId sequenceId;
    TrackId audioTrack;
    PlaybackFixture() {
        Sequence sequence;
        sequence.id = SequenceId{project.ids.next()};
        sequence.width = 1080;
        sequence.height = 1920;
        project.sequences.push_back(sequence);
        sequenceId = sequence.id;

        MediaAsset asset;
        asset.id = AssetId{project.ids.next()};
        asset.path = "/mock/playback.wav";
        asset.type = MediaType::Audio;
        asset.duration = Rational::make(20);
        project.assets.push_back(asset);

        TimelineEditor editor(project);
        editor.addTrack(sequenceId, TrackType::Audio, "A1", &audioTrack);
        Clip clip;
        clip.asset = asset.id;
        clip.start = Time{};
        clip.duration = Rational::make(5);
        ClipId clipId;
        editor.insertClip(sequenceId, audioTrack, clip, &clipId);
    }

    PlaybackSession makeSession() {
        PlaybackSnapshot snapshot;
        (void)compilePlaybackSnapshot(project, sequenceId, 42, &snapshot);
        return PlaybackSession(std::move(snapshot), std::make_unique<PlaybackMockFactory>());
    }
};
}  // namespace

NC_TEST(PlaybackSession, OwnsSnapshotAndRunsLifecycle) {
    PlaybackFixture fixture;
    auto session = fixture.makeSession();
    NC_CHECK_EQ(session.state(), PlaybackSession::State::Ready);
    NC_CHECK_EQ(session.sourceRevision(), std::uint64_t(42));
    NC_CHECK(session.prepare());
    NC_CHECK(!session.prepare());
    NC_CHECK_EQ(session.state(), PlaybackSession::State::Ready);
    NC_CHECK(session.hasAudio());
    NC_CHECK_EQ(session.state(), PlaybackSession::State::Ready);

    OutputAudioBlock block;
    NC_CHECK(!session.readAudioBlock(block));
    NC_CHECK(session.start());
    NC_CHECK_EQ(session.state(), PlaybackSession::State::Playing);
    NC_CHECK(session.readAudioBlock(block));
    NC_CHECK_EQ(block.sampleRate, 48000);
    NC_CHECK_EQ(block.channels, 2);

    NC_CHECK(session.pause());
    NC_CHECK_EQ(session.state(), PlaybackSession::State::Paused);
    NC_CHECK(!session.readAudioBlock(block));
    NC_CHECK(session.seek(fromMilliseconds(500)));
    NC_CHECK_EQ(session.state(), PlaybackSession::State::Paused);
    NC_CHECK(session.start());
    NC_CHECK(session.stop());
    NC_CHECK_EQ(session.state(), PlaybackSession::State::Stopped);
    NC_CHECK(session.start());
    session.close();
    NC_CHECK_EQ(session.state(), PlaybackSession::State::Closed);
    NC_CHECK(!session.start());
}

NC_TEST(PlaybackSession, RejectsNegativeSeekAndInvalidPrepare) {
    PlaybackFixture fixture;
    auto session = fixture.makeSession();
    NC_CHECK(!session.seek(Rational::make(-1)));
    NC_CHECK(session.prepare());
    NC_CHECK(!session.seek(Rational::make(-1)));
    NC_CHECK(!session.seek(Rational::make(6)));
    NC_CHECK(session.state() == PlaybackSession::State::Ready);
    session.close();
}
