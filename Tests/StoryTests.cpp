#include "CameraDirector.h"
#include "SoundBoard.h"
#include "Story.h"
#include "TimeWarp.h"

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

// The angle in radians between where the camera looks and the origin.
float offAxis(const CameraDirector& director, float time)
{
    auto seen = transformPoint(director.cameraAt(time, {}).view, Vec3 {});
    return std::hypot(seen.x, seen.y) / -seen.z;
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

auto crowdHushes = test("SoundBoard/hushesTheCrowdUntilTheWinnerIsIn") = []
{
    check(crowdLevelAt(0.f) == 1.f);
    check(crowdLevelAt(53.f) == 1.f);
    check(near(crowdLevelAt(55.f), 0.3f));
    check(crowdLevelAt(56.f) > 1.f);
    check(crowdLevelAt(story().duration) == 1.f);

    for (int i = 5200; i < 6000; ++i)
        check(std::abs(crowdLevelAt(static_cast<float>(i + 1) / 100.f)
                       - crowdLevelAt(static_cast<float>(i) / 100.f))
              < 0.15f);
};

auto warpMoves = test("TimeWarp/onlyMovesForwardAndWithoutSteps") = []
{
    constexpr auto step = 1.0 / 240.0;
    auto warp = TimeWarp {};
    auto speedAt = [&](int i)
    {
        auto from = warp.clipTimeAt(static_cast<float>(i * step));
        auto to = warp.clipTimeAt(static_cast<float>((i + 1) * step));
        return (to - from) / static_cast<float>(step);
    };

    auto steps = static_cast<int>(warp.playbackTimeAt(story().duration) / step);
    auto slowest = 1.f;

    for (int i = 0; i < steps; ++i)
    {
        auto speed = speedAt(i);
        slowest = std::min(slowest, speed);
        check(speed > 0.29f);
        check(speed < 1.01f);
        check(std::abs(speedAt(i + 1) - speed) < 0.03f);
    }

    check(slowest < 0.31f);
};

auto warpInverts = test("TimeWarp/goesBothWays") = []
{
    auto warp = TimeWarp {};

    for (int i = 0; i <= 6200; ++i)
    {
        auto clipTime = static_cast<float>(i) / 100.f;
        auto there = warp.playbackTimeAt(clipTime);
        check(std::abs(warp.clipTimeAt(there) - clipTime) < 0.00002f);
        check(std::abs(warp.playbackTimeAt(warp.clipTimeAt(there)) - there)
              < 0.00004f);
    }
};

auto warpLeavesAlone = test("TimeWarp/leavesTheRestOfTheClipAlone") = []
{
    auto warp = TimeWarp {};
    auto keys = winningShotSpeeds();
    auto end = keys.back().clipTime;
    auto added = warp.playbackTimeAt(end) - end;

    check(keys[0].speed == 1.f);
    check(keys.back().speed == 1.f);

    for (auto time: {0.f, 10.f, 33.f, 52.8f})
        check(warp.clipTimeAt(time) == time);

    for (auto time: {56.3f, 58.f, 62.f})
        check(std::abs(warp.playbackTimeAt(time) - time - added) < 0.00002f);

    check(TimeWarp {{}}.clipTimeAt(54.f) == 54.f);
};

auto warpLength = test("TimeWarp/addsAFewSeconds") = []
{ check(near(TimeWarp {}.playbackTimeAt(story().duration), 65.8471f)); };

auto warpCues = test("PlaybackClock/playsEveryCueOnceALoopAndOnTime") = []
{
    constexpr auto frame = 1.f / 60.f;
    auto clock = PlaybackClock {story().duration};
    auto track = CueTrack {story().cues};
    auto heard = Vector<SoundCue> {};
    auto loops = 0;
    auto previous = 0.f;

    while (loops < 2)
    {
        auto now = clock.clipTime();
        auto looped = now < previous;

        for (const auto& cue: track.advanceTo(now))
        {
            check(looped || (cue.time <= now && cue.time >= previous));
            heard.add(cue);
        }

        loops += looped ? 1 : 0;
        previous = now;
        clock.advance(frame);
    }

    // The second loop has begun its third, whose first cues may have come.
    auto count = story().cues.size();
    check(heard.size() >= 2 * count);

    for (int i = 0; i < heard.size(); ++i)
        check(heard[i].time == story().cues[i % count].time);
};

auto clockSeeks = test("PlaybackClock/startsFromAnyMomentOfTheClip") = []
{
    auto clock = PlaybackClock {story().duration};

    for (auto time: {0.f, 49.9f, 53.f, 55.7f, 56.6f})
    {
        clock.seekClip(time);
        check(std::abs(clock.clipTime() - time) < 0.00002f);
    }

    clock.seekClip(55.6f);
    clock.advance(0.1f);
    check(near(clock.clipTime(), 55.63f));

    clock.seekClip(61.9f);
    clock.advance(0.15f);
    check(near(clock.clipTime(), 0.05f));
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
    shot.handheld = 0.f;
    auto director = CameraDirector {{shot}, 1.f};

    // The point looked at is on the view's own axis.
    auto ball = Vec3 {1.f, 2.f, 0.f};
    auto seen = transformPoint(director.cameraAt(0.5f, ball).view, ball);
    check(near(seen.x, 0.f));
    check(near(seen.y, 0.f));
};

auto cameraLens = test("CameraDirector/movesBetweenAShotsLenses") = []
{
    auto director = CameraDirector {
        {{0.f, "one", {{0.f, 0.f, 5.f}, {}, 0.4f}, {{0.f, 0.f, 5.f}, {}, 0.8f}, {}}},
        2.f};

    check(near(director.cameraAt(0.f, {}).verticalFov, 0.4f));
    check(near(director.cameraAt(1.f, {}).verticalFov, 0.6f));
    check(near(director.cameraAt(2.f, {}).verticalFov, 0.8f));
};

auto cameraRepeats = test("CameraDirector/givesTheSameCameraForTheSameTime") = []
{
    auto impacts = impactsIn(story().cues);
    auto played = CameraDirector {makeShots(), story().duration, impacts};
    auto sought = CameraDirector {makeShots(), story().duration, impacts};
    auto frames = static_cast<int>(story().duration * 10.f);
    auto views = Vector<EACPModels::Mat4> {};

    for (int i = 0; i < frames; ++i)
        views.add(played.cameraAt(static_cast<float>(i) / 10.f, {}).view);

    for (int i = frames - 1; i >= 0; --i)
        check(sought.cameraAt(static_cast<float>(i) / 10.f, {}).view.values
              == views[i].values);
};

auto cameraSways = test("CameraDirector/isHeldInHandsThatHardlyMove") = []
{
    auto framing = Framing {{0.f, 0.f, 5.f}, {}};
    auto director = CameraDirector {{{0.f, "still", framing, framing, {}}}, 60.f};
    auto widest = 0.f;

    for (int i = 0; i < 600; ++i)
        widest = std::max(widest, offAxis(director, static_cast<float>(i) / 10.f));

    check(widest > 0.002f);
    check(widest < 0.011f);
};

auto cameraShakes = test("CameraDirector/shakesOnAnImpactAndSettles") = []
{
    auto framing = Framing {{0.f, 0.f, 5.f}, {}};
    auto shot = Shot {0.f, "still", framing, framing, {}, 0.f};
    auto next = shot;
    next.start = 1.2f;
    auto director = CameraDirector {{shot, next}, 3.f, {{1.f, 1.f}, {2.f, 1.f}}};

    auto largestFrom = [&](float start)
    {
        auto largest = 0.f;

        for (int i = 0; i < 15; ++i)
            largest = std::max(
                largest, offAxis(director, start + static_cast<float>(i) / 100.f));

        return largest;
    };

    check(largestFrom(0.8f) < 0.0001f);
    check(largestFrom(1.f) > 0.01f);
    check(largestFrom(1.21f) < 0.0001f);
    check(largestFrom(2.f) > 2.f * largestFrom(2.3f));
    check(largestFrom(2.3f) > 0.0001f);
    check(largestFrom(2.61f) < 0.0001f);
};

auto cameraShakesInTime = test("CameraDirector/shakesNoLongerInSlowMotion") = []
{
    auto framing = Framing {{0.f, 0.f, 5.f}, {}};
    auto shot = Shot {0.f, "still", framing, framing, {}, 0.f};
    auto director = CameraDirector {{shot}, 60.f, {{53.45f, 1.f}}};
    auto warp = TimeWarp {};
    auto impact = warp.playbackTimeAt(53.45f);

    check(offAxis(director, warp.clipTimeAt(impact + 0.04f)) > 0.01f);
    check(offAxis(director, warp.clipTimeAt(impact + 0.61f)) < 0.0001f);
};

auto impactsFound = test("CameraDirector/feelsTheDunksAndLandingsInTheClip") = []
{
    auto impacts = impactsIn(story().cues);
    auto isSoftSound = [](const Impact& impact) { return impact.strength <= 0.f; };

    check(impacts.size() >= 12);
    check(std::none_of(impacts.begin(), impacts.end(), isSoftSound));
    check(impactsIn({{0.f, "squeak1", 1.f}, {1.f, "swish", 1.f}}).empty());

    auto hard = impactsIn({{0.f, "dunk", 0.9f}, {1.f, "dunk", 0.5f}});
    check(hard.size() == 2);
    check(hard[0].strength > hard[1].strength);
};
