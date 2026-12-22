#include "WarmUpProgress.h"

#include <algorithm>
#include <utility>

namespace CurryVSWemby
{
namespace
{
constexpr auto longestStall = 20.0;

// The longest a step counts for, in seconds: a tab that was hidden draws
// nothing, which is no stall.
constexpr auto longestStep = 1.0;

// What the bar shows of a warm-up that has everything but its last quiet round.
constexpr auto mostBeforeReady = 0.99f;
} // namespace

WarmUpProgress::WarmUpProgress(int stepsInRoundToUse)
    : stepsInRound(std::max(stepsInRoundToUse, 1))
{
}

void WarmUpProgress::addStep(int requested, int settled, double seconds)
{
    if (current != State::Warming)
        return;

    ++steps;

    auto asksForMore = std::exchange(lastRequested, requested) != requested;
    auto settledMore = std::exchange(lastSettled, settled) != settled;
    auto isSettled = settled >= requested;

    quietSteps = asksForMore || !isSettled ? 0 : quietSteps + 1;

    if (asksForMore || settledMore || isSettled)
        secondsStalled = 0.0;
    else
        secondsStalled += std::clamp(seconds, 0.0, longestStep);

    if (quietSteps >= stepsInRound)
        current = State::Ready;
    else if (secondsStalled >= longestStall)
        current = State::Stalled;

    if (current == State::Ready)
    {
        shareSoFar = 1.f;
        return;
    }

    // Until every moment was drawn once, the count is known to be short.
    auto seen = std::min(static_cast<float>(steps) / stepsInRound, 1.f);
    auto built = static_cast<float>(settled) / std::max(requested, 1);
    shareSoFar = std::max(shareSoFar, std::min(seen * built, mostBeforeReady));
}

WarmUpProgress::State WarmUpProgress::state() const
{
    return current;
}

float WarmUpProgress::share() const
{
    return shareSoFar;
}
} // namespace CurryVSWemby
