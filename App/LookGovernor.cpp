#include "LookGovernor.h"

#include <algorithm>
#include <limits>

namespace CurryVSWemby
{
using EACPModels::Blocks::QualityGovernor;

namespace
{
// Playback this long is not judged: the shaders compile and the page settles.
constexpr auto warmUp = 3.0;

// The longest a frame counts for, in seconds, so that a hitch or a tab that
// was hidden moves a window's average by a millisecond and no more.
constexpr auto longestFrame = 0.1;

// Milliseconds: under 49 frames a second is slow. A 50 Hz display is not.
constexpr auto slowFrame = 20.5;
constexpr auto windowLength = 1500.0;

// Looks whose paces are this close, slowest over quickest, are equally fast.
constexpr auto samePace = 1.08;

QualityGovernor::Settings governorSettings(int lightestLook)
{
    auto settings = QualityGovernor::Settings {};
    settings.numLevels = lightestLook + 1;
    settings.startLevel = lightestLook;
    settings.budgetMilliseconds = slowFrame;
    settings.windowMilliseconds = windowLength;

    // A window is a length of time, however many frames that is.
    settings.windowFrames = std::numeric_limits<int>::max();

    // What the new look has to compile or allocate is not held against it.
    settings.framesToSettle = 30;
    settings.climbingWindows = 0;
    settings.windowsToDecide = 1;
    return settings;
}
} // namespace

void LookGovernor::Pace::add(double milliseconds)
{
    total += milliseconds;
    ++frames;
}

double LookGovernor::Pace::average() const
{
    return frames > 0 ? total / frames : 0.0;
}

LookGovernor::LookGovernor(int lightestLook)
    : governor(governorSettings(lightestLook))
    , secondsToWarmUp(warmUp)
    , quickest(std::numeric_limits<double>::max())
{
}

bool LookGovernor::addFrame(double seconds)
{
    if (holdsWholeLook || seconds <= 0.0)
        return false;

    auto counted = std::min(seconds, longestFrame);

    if (secondsToWarmUp > 0.0)
    {
        secondsToWarmUp -= counted;
        return false;
    }

    auto milliseconds = counted * 1000.0;
    pace.add(milliseconds);

    if (governor.addFrame(milliseconds))
    {
        finishStep();
        return true;
    }

    holdsWholeLook = displaySetsThePace();
    return holdsWholeLook;
}

int LookGovernor::stepsDown() const
{
    return holdsWholeLook ? 0
                          : governor.getSettings().startLevel - governor.getLevel();
}

void LookGovernor::finishStep()
{
    quickest = std::min(quickest, pace.average());
    slowest = std::max(slowest, pace.average());
    pace = {};
}

bool LookGovernor::displaySetsThePace() const
{
    auto triedEverything = stepsDown() > 0 && governor.getLevel() == 0;

    if (!triedEverything || !governor.hasDecided())
        return false;

    auto now = pace.average();
    return now > slowFrame
           && std::max(slowest, now) < samePace * std::min(quickest, now);
}
} // namespace CurryVSWemby
