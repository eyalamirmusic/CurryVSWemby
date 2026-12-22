#include "LookGovernor.h"

#include <NanoTest/NanoTest.h>

using namespace nano;
using namespace CurryVSWemby;

namespace
{
constexpr auto steps = 3;

// Plays for that long at a pace, and returns how often the look changed.
int play(LookGovernor& governor, double seconds, double frame)
{
    auto changes = 0;

    for (auto played = 0.0; played < seconds; played += frame)
        changes += governor.addFrame(frame) ? 1 : 0;

    return changes;
}

LookGovernor warmGovernor()
{
    auto governor = LookGovernor {steps};
    play(governor, 4.0, 1.0 / 60.0);
    return governor;
}
} // namespace

auto tSteadyFrames = test("LookGovernor/displaysThatKeepUpKeepTheWholeLook") = []
{
    for (auto rate: {144.0, 120.0, 60.0, 50.0})
    {
        auto governor = LookGovernor {steps};
        check(play(governor, 60.0, 1.0 / rate) == 0);
        check(governor.stepsDown() == 0);
    }
};

auto tStartup = test("LookGovernor/startupIsNotJudged") = []
{
    auto governor = LookGovernor {steps};
    play(governor, 2.5, 0.25);
    check(play(governor, 60.0, 1.0 / 60.0) == 0);
};

auto tSlowFrames = test("LookGovernor/slowFramesTakeOneStepWithinSeconds") = []
{
    auto governor = warmGovernor();
    check(play(governor, 3.0, 1.0 / 40.0) == 1);
    check(governor.stepsDown() == 1);
};

auto tUnevenFrames = test("LookGovernor/framesMissingTheDisplayAreSlow") = []
{
    // 40 frames a second on a 60 Hz display: every other one is late.
    auto governor = warmGovernor();
    auto changes = 0;

    for (int i = 0; i < 120; ++i)
        changes += governor.addFrame((i % 2 + 1) / 60.0) ? 1 : 0;

    check(changes == 1);
};

auto tSettles = test("LookGovernor/neverClimbsBackOnceItHelped") = []
{
    auto governor = warmGovernor();
    play(governor, 2.0, 1.0 / 40.0);
    check(play(governor, 120.0, 1.0 / 60.0) == 0);
    check(governor.stepsDown() == 1);
};

auto tLightest = test("LookGovernor/stopsAtTheLightestLook") = []
{
    // Each step helps, and none enough.
    auto governor = warmGovernor();

    for (auto rate: {30.0, 34.0, 38.0})
        play(governor, 3.0, 1.0 / rate);

    play(governor, 60.0, 1.0 / 42.0);
    check(governor.stepsDown() == steps);
};

auto tCrawls = test("LookGovernor/crawlingFramesGoStraightToTheLightest") = []
{
    auto governor = LookGovernor {steps};
    check(play(governor, 12.0, 1.0 / 8.0) == 1);
    check(governor.stepsDown() == steps);
};

auto tHitches = test("LookGovernor/aHitchOrAHiddenTabIsNotSlowness") = []
{
    auto governor = warmGovernor();

    for (int i = 0; i < 20; ++i)
    {
        check(!governor.addFrame(i % 2 == 0 ? 0.4 : 600.0));
        check(play(governor, 3.0, 1.0 / 60.0) == 0);
    }
};

auto tEquallySlow = test("LookGovernor/equallySlowLooksStayAtTheLightest") = []
{
    // A processor that cannot keep up, or a display or browser held to 30.
    auto governor = LookGovernor {steps};
    check(play(governor, 20.0, 1.0 / 30.0) == steps);
    check(governor.stepsDown() == steps);
    check(play(governor, 60.0, 1.0 / 30.0) == 0);
    check(governor.stepsDown() == steps, "and keeps it");
};

auto tDisabled = test("LookGovernor/aChosenLookIsLeftAlone") = []
{
    auto governor = warmGovernor();
    play(governor, 3.0, 1.0 / 40.0);
    governor.setEnabled(false);
    check(governor.stepsDown() == 0);
    check(play(governor, 60.0, 1.0 / 8.0) == 0);
    check(governor.stepsDown() == 0);
};

auto tEnabledAgain = test("LookGovernor/startsAfreshWhenTurnedBackOn") = []
{
    auto governor = warmGovernor();
    play(governor, 3.0, 1.0 / 40.0);
    governor.setEnabled(false);
    governor.setEnabled(true);
    check(governor.stepsDown() == 0);
    check(play(governor, 2.5, 1.0 / 40.0) == 0, "it warms up again");
    check(play(governor, 4.0, 1.0 / 40.0) >= 1, "and then judges");
};

auto tStillEnabled = test("LookGovernor/stayingOnKeepsItsSteps") = []
{
    auto governor = warmGovernor();
    play(governor, 3.0, 1.0 / 40.0);
    governor.setEnabled(true);
    check(governor.stepsDown() == 1);
};
