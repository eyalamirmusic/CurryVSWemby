#include "LookGovernor.h"
#include "WarmUpPace.h"

#include <NanoTest/NanoTest.h>

#include <algorithm>

using namespace nano;
using namespace CurryVSWemby;

namespace
{
// Plays at a pace with a warm-up beside it, each of whose moments holds the
// frame after it up, and returns the steps down that the frames left to judge
// were good for.
int stepsDownBesideWarmUp(double frame, bool isUrgent, double heldUp)
{
    auto governor = LookGovernor {3};
    auto pace = WarmUpPace {};
    auto justDrew = false;

    for (auto played = 0.0; played < 20.0; played += frame)
    {
        auto seconds = justDrew ? frame + heldUp : frame;
        pace.addFrame(seconds);

        if (!pace.wasDisturbed(false))
            governor.addFrame(seconds);

        justDrew = pace.isDue(isUrgent, false);

        if (justDrew)
            pace.stepDrawn();
    }

    return governor.stepsDown();
}
} // namespace

auto tNeverConsecutive = test("WarmUpPace/neverDrawsInConsecutiveFrames") = []
{
    for (auto isUrgent: {true, false})
    {
        auto pace = WarmUpPace {};
        auto sinceLast = 1000;
        auto shortest = 1000;

        for (int i = 0; i < 600; ++i)
        {
            pace.addFrame(1.0 / 8.0);
            ++sinceLast;

            if (!pace.isDue(isUrgent, false))
                continue;

            pace.stepDrawn();
            shortest = std::min(shortest, sinceLast);
            sinceLast = 0;
        }

        check(shortest == (isUrgent ? 3 : 6));
    }
};

auto tGaps = test("WarmUpPace/takesItsTimeWhenNobodyWaits") = []
{
    auto pace = WarmUpPace {};
    pace.stepDrawn();

    for (int i = 0; i < 11; ++i)
        pace.addFrame(1.0 / 60.0);

    check(pace.isDue(true, false));
    check(!pace.isDue(false, false));
    pace.addFrame(0.02);
    check(pace.isDue(false, false));
    check(!pace.isDue(false, true), "and more while pipelines are built");
    pace.addFrame(0.9);
    check(pace.isDue(false, true));
};

auto tDisturbed = test("WarmUpPace/theFramesAfterAMomentAreDisturbed") = []
{
    auto pace = WarmUpPace {};
    pace.addFrame(1.0 / 60.0);
    check(!pace.wasDisturbed(false));
    check(pace.wasDisturbed(true), "as is every one while pipelines are built");
    pace.stepDrawn();

    for (int i = 0; i < 3; ++i)
    {
        pace.addFrame(1.0 / 60.0);
        check(pace.wasDisturbed(false));
    }

    pace.addFrame(1.0 / 60.0);
    check(!pace.wasDisturbed(false));
};

auto tGovernor = test("WarmUpPace/theGovernorDecidesAsWithoutIt") = []
{
    // Held up by 90 ms each time, a display that keeps up still does.
    for (auto rate: {60.0, 120.0})
        check(stepsDownBesideWarmUp(1.0 / rate, false, 0.09) == 0);

    // And one that does not is still found out.
    check(stepsDownBesideWarmUp(1.0 / 40.0, false, 0.09) == 3);
    check(stepsDownBesideWarmUp(1.0 / 40.0, false, 0.0) == 3);
};
