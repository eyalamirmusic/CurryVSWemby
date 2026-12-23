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
    return settings;
}
} // namespace

LookGovernor::LookGovernor(int lightestLook)
    : lightest(lightestLook)
    , governor(governorSettings(lightestLook))
    , secondsToWarmUp(warmUp)
{
}

void LookGovernor::setEnabled(bool shouldBeEnabled)
{
    if (shouldBeEnabled == enabled)
        return;

    *this = LookGovernor {lightest};
    enabled = shouldBeEnabled;
}

bool LookGovernor::addFrame(double seconds)
{
    if (!enabled || seconds <= 0.0)
        return false;

    auto counted = std::min(seconds, longestFrame);

    if (secondsToWarmUp > 0.0)
    {
        secondsToWarmUp -= counted;
        return false;
    }

    return governor.addFrame(counted * 1000.0);
}

int LookGovernor::stepsDown() const
{
    return governor.getSettings().startLevel - governor.getLevel();
}

bool LookGovernor::hasSettled() const
{
    return governor.hasDecided();
}
} // namespace CurryVSWemby
