#include "FrameMeter.h"

#include <cmath>
#include <utility>

namespace CurryVSWemby
{
namespace
{
constexpr auto windowLength = 0.5;

// Longer than this and nothing was being drawn: the app was loading or hidden.
constexpr auto longestFrame = 1.0;
} // namespace

bool FrameMeter::addFrame(double seconds)
{
    if (seconds <= 0.0)
        return false;

    if (seconds > longestFrame)
    {
        current = {};
        previous = {};
        return false;
    }

    current.seconds += seconds;
    ++current.frames;

    if (current.seconds < windowLength)
        return false;

    count = static_cast<int>(std::lround((current.frames + previous.frames)
                                         / (current.seconds + previous.seconds)));
    previous = std::exchange(current, {});
    return true;
}

int FrameMeter::framesPerSecond() const
{
    return count;
}
} // namespace CurryVSWemby
