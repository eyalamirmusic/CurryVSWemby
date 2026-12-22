#include "CameraDirector.h"
#include "SoundBoard.h"
#include "Story.h"

#include <eacp/Core/Utils/Files.h>

#include <NanoTest/NanoTest.h>

#include <algorithm>
#include <cmath>
#include <map>

using namespace nano;
using namespace CurryVSWemby;

namespace
{
const auto assets = std::string {CURRY_VS_WEMBY_ASSETS};

const EACPModels::Model& scene()
{
    static const auto model = []
    {
        auto result = EACPModels::importGltf(assets + "/BrickOneOnOne.glb");
        return result.model ? std::move(*result.model) : EACPModels::Model {};
    }();

    return model;
}

const Story& story()
{
    static const auto loaded = readStory(scene().extras);
    return loaded;
}

// The WAVs from the source tree, held for as long as a Span may point at them.
std::optional<EACPModels::Span<const std::uint8_t>>
    soundFile(const std::string& name)
{
    static auto files = std::map<std::string, std::string> {};
    auto& bytes = files[name];

    if (bytes.empty())
        bytes = eacp::Files::readFile(assets + "/Sounds/" + name + ".wav");

    if (bytes.empty())
        return std::nullopt;

    return EACPModels::Span<const std::uint8_t> {
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()};
}

CueTrack threeCues()
{
    return CueTrack {
        {{0.f, "first", 1.f}, {1.f, "second", 1.f}, {2.f, "third", 1.f}}};
}

bool near(float a, float b)
{
    return std::abs(a - b) < 0.001f;
}

bool near(const Vec3& a, const Vec3& b)
{
    return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z);
}
} // namespace

auto cueAtZero = test("CueTrack/playsTheCueAtItsStart") = []
{
    auto track = threeCues();
    auto passed = track.advanceTo(0.f);

    check(passed.size() == 1);
    check(passed[0].sound == "first");
};

auto cuesOnce = test("CueTrack/playsEachCueOnce") = []
{
    auto track = threeCues();

    check(track.advanceTo(1.f).size() == 2);
    check(track.advanceTo(1.f).empty());
    check(track.advanceTo(1.9f).empty());
    check(track.advanceTo(2.1f).size() == 1);
};

auto cuesLoop = test("CueTrack/finishesTheClipAndStartsAgainOnALoop") = []
{
    auto track = threeCues();
    track.advanceTo(1.5f);
    auto passed = track.advanceTo(0.1f);

    check(passed.size() == 2);
    check(passed[0].sound == "third");
    check(passed[1].sound == "first");
};

auto cuesSeek = test("CueTrack/skipsWhatASeekJumpsOver") = []
{
    auto track = threeCues();
    track.seek(1.f);
    auto passed = track.advanceTo(1.2f);

    check(passed.size() == 1);
    check(passed[0].sound == "second");

    track.seek(0.f);
    check(track.advanceTo(0.f).size() == 1);
};

auto storyReads = test("Scene/carriesItsStory") = []
{
    check(scene().animations.size() == 1);
    check(near(story().duration, 62.f));
    check(!story().beats.empty());
    check(story().cues.size() > 100);

    auto last = story().scoreAt(story().duration);
    check(last.steph > last.wemby);
    check(story().scoreAt(0.f).steph == 0);
};

auto cuesOrdered = test("Scene/cuesAreInOrderAndInsideTheClip") = []
{
    auto previous = 0.f;

    for (const auto& cue: story().cues)
    {
        check(cue.time >= previous);
        check(cue.time <= story().duration);
        check(cue.volume > 0.f);
        previous = cue.time;
    }
};

auto cameraIsCode = test("Scene/leavesTheCameraToTheCode") = []
{
    check(scene().cameras.empty());
    check(EACPModels::findNode(scene(), "Ball") >= 0);
};

auto soundsExist = test("SoundBoard/hasAFileForEveryCue") = []
{
    auto mixer = MakeASound::MSampler::Mixer {soundBoardMixerOptions()};
    auto sounds = SoundBoard {mixer, soundFile};

    check(!story().cues.empty());
    check(sounds.loadAll(story()).empty());
};

auto soundsPlay = test("SoundBoard/isHeardUntilMuted") = []
{
    auto mixer = MakeASound::MSampler::Mixer {soundBoardMixerOptions()};
    auto sounds = SoundBoard {mixer, soundFile};
    check(sounds.load("dunk"));
    check(!sounds.load("no such sound"));

    auto spec = MakeASound::ProcessSpec {};
    spec.sampleRate = 48000;
    spec.maxBlockSize = 480;
    spec.layout = MakeASound::BusLayout::stereoOut();
    mixer.prepare(spec);

    auto peakOfNextBlocks = [&]
    {
        auto block = MakeASound::Buffer {2, 480};
        auto peak = 0.f;

        for (int i = 0; i < 20; ++i)
        {
            mixer.render(block);
            const auto* samples = block.getChannelPointer(0);

            for (int k = 0; k < 480; ++k)
                peak = std::max(peak, std::abs(samples[k]));
        }

        return peak;
    };

    check(peakOfNextBlocks() == 0.f);

    sounds.play({{0.f, "dunk", 1.f}});
    check(peakOfNextBlocks() > 0.05f);

    sounds.silence();
    sounds.setMuted(true);
    peakOfNextBlocks();
    sounds.play({{0.f, "dunk", 1.f}});
    check(peakOfNextBlocks() < 0.001f);
};

auto shotsOrdered = test("CameraDirector/shotsStartAtZeroInOrder") = []
{
    auto shots = makeShots();
    check(shots[0].start == 0.f);

    for (int i = 1; i < shots.size(); ++i)
        check(shots[i].start > shots[i - 1].start);

    check(shots.back().start < story().duration);
};

auto cameraFramings = test("CameraDirector/movesBetweenAShotsFramings") = []
{
    auto director = CameraDirector {
        {{0.f, "one", {{0.f, 1.f, 0.f}, {}}, {{4.f, 1.f, 0.f}, {}}, {}},
         {2.f, "two", {{0.f, 9.f, 1.f}, {}}, {{0.f, 5.f, 1.f}, {}}, {}}},
        4.f};

    check(near(director.cameraAt(0.f, {}).eye, {0.f, 1.f, 0.f}));
    check(near(director.cameraAt(1.f, {}).eye, {2.f, 1.f, 0.f}));
    check(near(director.cameraAt(2.f, {}).eye, {0.f, 9.f, 1.f}));
    check(near(director.cameraAt(4.f, {}).eye, {0.f, 5.f, 1.f}));
    check(director.shotAt(1.99f) == 0);
    check(director.shotAt(2.f) == 1);
};

auto cameraFollows = test("CameraDirector/looksWhereTheBallIs") = []
{
    auto shot = Shot {0.f, "ball", {{0.f, 0.f, 5.f}, {}}, {{0.f, 0.f, 5.f}, {}}, {}};
    shot.ball = FollowTarget {{1.f, 1.f, 1.f}, {}};
    auto director = CameraDirector {{shot}, 1.f};

    // The point looked at is on the view's own axis.
    auto ball = Vec3 {1.f, 2.f, 0.f};
    auto seen = transformPoint(director.cameraAt(0.5f, ball).view, ball);
    check(near(seen.x, 0.f));
    check(near(seen.y, 0.f));
};
