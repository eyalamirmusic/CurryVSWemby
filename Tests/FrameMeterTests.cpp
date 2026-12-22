#include "FrameMeter.h"

#include <NanoTest/NanoTest.h>

#include <cmath>

using namespace nano;
using namespace CurryVSWemby;

namespace
{
// Draws for that long at a pace, and returns how many counts it made.
int draw(FrameMeter& meter, double seconds, double rate)
{
    auto counts = 0;
    auto frames = static_cast<int>(std::lround(seconds * rate));

    for (auto frame = 0; frame < frames; ++frame)
        counts += meter.addFrame(1.0 / rate) ? 1 : 0;

    return counts;
}
} // namespace

auto tRates = test("FrameMeter/countsTheRateAboutTwiceASecond") = []
{
    for (auto rate: {144.0, 60.0, 30.0, 7.0})
    {
        auto meter = FrameMeter {};
        check(meter.framesPerSecond() == 0);

        auto counts = draw(meter, 10.0, rate);
        check(counts >= 17 && counts <= 20);
        check(meter.framesPerSecond() == static_cast<int>(rate));
    }
};

auto tSmooth = test("FrameMeter/aLateFrameIsAveragedOut") = []
{
    auto meter = FrameMeter {};
    draw(meter, 2.0, 60.0);
    meter.addFrame(0.1);
    draw(meter, 0.6, 60.0);
    check(meter.framesPerSecond() >= 50 && meter.framesPerSecond() < 60);

    draw(meter, 2.0, 60.0);
    check(meter.framesPerSecond() == 60);
};

auto tHidden = test("FrameMeter/timeSpentHiddenIsNotCounted") = []
{
    auto meter = FrameMeter {};
    draw(meter, 2.0, 60.0);
    check(!meter.addFrame(30.0));
    draw(meter, 2.0, 60.0);
    check(meter.framesPerSecond() == 60);
};
