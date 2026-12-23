#include "WarmUpPace.h"

#include <algorithm>

namespace CurryVSWemby
{
namespace
{
// The frame after a moment was drawn is timed with the moment in it, and the
// graphics card may be behind for two more.
constexpr auto disturbedFrames = 3;

constexpr auto urgentFrames = 3;
constexpr auto unhurriedFrames = 6;

// In seconds, with nobody waiting.
constexpr auto unhurriedGap = 0.2;
constexpr auto buildingGap = 1.0;

constexpr auto manyFrames = 1000;
} // namespace

void WarmUpPace::addFrame(double seconds)
{
    framesSinceStep = std::min(framesSinceStep + 1, manyFrames);
    secondsSinceStep += std::max(seconds, 0.0);
}

bool WarmUpPace::isDue(bool isUrgent, bool isBuilding) const
{
    if (isUrgent)
        return framesSinceStep >= urgentFrames;

    return framesSinceStep >= unhurriedFrames
           && secondsSinceStep >= (isBuilding ? buildingGap : unhurriedGap);
}

void WarmUpPace::stepDrawn()
{
    framesSinceStep = 0;
    secondsSinceStep = 0.0;
}

bool WarmUpPace::wasDisturbed(bool isBuilding) const
{
    return isBuilding || framesSinceStep <= disturbedFrames;
}
} // namespace CurryVSWemby
