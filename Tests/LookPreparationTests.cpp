#include "LookPreparation.h"

#include <NanoTest/NanoTest.h>

#include <algorithm>

using namespace nano;
using namespace CurryVSWemby;
using namespace EACPModels::Render;

namespace
{
constexpr auto frame = 1.0 / 60.0;

PreparableLook lookOf(LookQuality quality,
                      std::optional<bool> reflections = {},
                      int stepsDown = 0)
{
    auto look = PickedLook {{quality, {}, reflections}, stepsDown};
    auto options = makeFilmLook(DeviceQuality::Reduced, look.choices, stepsDown);
    options.sampleCount = 1;
    return {look, pipelinesOf(options)};
}

const auto low = lookOf(LookQuality::Low);
const auto medium = lookOf(LookQuality::Medium);
const auto mediumTraced = lookOf(LookQuality::Medium, true);
const auto high = lookOf(LookQuality::High);
const auto highUntraced = lookOf(LookQuality::High, false);

// What the app starts with: the device's own look, drawn as Medium is.
LookPreparation startedPreparation()
{
    auto preparation = LookPreparation {};
    preparation.markReady(lookOf(LookQuality::Auto).pipelines);
    auto looks = EACPModels::Vector<PreparableLook> {};

    for (const auto& look: {medium, high, low, highUntraced, mediumTraced, high})
        looks.add(look);

    preparation.prepareAhead(looks);
    return preparation;
}
} // namespace

auto tPipelines = test("LookPreparation/sizesAndStrengthsNeedNoPipelines") = []
{
    check(low.pipelines == medium.pipelines);
    check(lookOf(LookQuality::Auto, {}, 2).pipelines == medium.pipelines);
    check(!(mediumTraced.pipelines == medium.pipelines));
    check(!(high.pipelines == highUntraced.pipelines));
    check(!(high.pipelines == mediumTraced.pipelines));
};

auto tReach = test("LookPreparation/everyChoiceIsWithinReach") = []
{
    auto looks = looksWithinReach(DeviceQuality::Reduced);
    auto isThere = [&](const LookChoices& choices, int steps)
    {
        return std::find(looks.begin(), looks.end(), PickedLook {choices, steps})
               != looks.end();
    };

    for (const auto& resolution: renderResolutionChoices())
    {
        auto steps = lightestLook(DeviceQuality::Reduced);
        check(isThere({LookQuality::Auto, resolution.scale, {}}, steps));
        check(isThere({LookQuality::Low, resolution.scale, true}, 0));
        check(isThere({LookQuality::High, resolution.scale, false}, 0));
    }
};

auto tOrder = test("LookPreparation/preparesInOrderAndOnlyWhatIsNew") = []
{
    auto preparation = startedPreparation();

    for (const auto& expected: {high, highUntraced, mediumTraced})
    {
        auto next = preparation.next(true);
        check(next && next->look == expected.look);
        preparation.markReady(expected.pipelines);
    }

    check(!preparation.next(true));
};

auto tNoTime = test("LookPreparation/withNoTimeToWorkAheadOnlyAPickIsPrepared") = []
{
    auto preparation = startedPreparation();
    check(!preparation.next(false));
    check(!preparation.pick(mediumTraced));
    auto next = preparation.next(false);
    check(next && next->look == mediumTraced.look);
};

auto tReadyPick = test("LookPreparation/aReadyLookIsDrawnAtOnce") = []
{
    auto preparation = startedPreparation();
    check(preparation.pick(low));
    check(!preparation.isWaiting());
    check(!preparation.addFrame(frame));
};

auto tPickFirst = test("LookPreparation/aPickGoesFirstAndSwitchesWhenReady") = []
{
    auto preparation = startedPreparation();
    check(!preparation.pick(mediumTraced));
    check(preparation.isWaiting());
    check(preparation.next(true)->look == mediumTraced.look);
    check(!preparation.addFrame(frame));

    preparation.markReady(mediumTraced.pipelines);
    auto due = preparation.addFrame(frame);
    check(due && *due == mediumTraced.look);
    check(!preparation.isWaiting());
    check(!preparation.addFrame(frame), "and only once");
    check(preparation.next(true)->look == high.look, "then the rest goes on");
};

auto tNewerPick = test("LookPreparation/aNewerPickReplacesTheOneWaiting") = []
{
    auto preparation = startedPreparation();
    preparation.pick(mediumTraced);
    preparation.pick(high);
    preparation.markReady(mediumTraced.pipelines);
    check(!preparation.addFrame(frame));
    check(preparation.next(true)->look == high.look);

    check(preparation.pick(medium), "back to what is on screen");
    preparation.markReady(high.pipelines);
    check(!preparation.addFrame(frame));
};

auto tTooLong = test("LookPreparation/aPickWaitsTwentySecondsAtMost") = []
{
    auto preparation = startedPreparation();
    preparation.pick(mediumTraced);

    for (int i = 0; i < 19 * 60; ++i)
        check(!preparation.addFrame(frame));

    // The newer one waits from when it was picked.
    preparation.pick(high);

    for (int i = 0; i < 19 * 60; ++i)
        check(!preparation.addFrame(frame));

    auto due = std::optional<PickedLook> {};

    for (int i = 0; i < 2 * 60 && !due; ++i)
        due = preparation.addFrame(frame);

    check(due && *due == high.look);
    check(preparation.isReady(high.pipelines), "drawing it builds them");
};

auto tHiddenWait =test("LookPreparation/aHiddenTabIsNoWait") = []
{
    auto preparation = startedPreparation();
    preparation.pick(high);
    check(!preparation.addFrame(600.0));
    check(preparation.isWaiting());
};
