#pragma once

namespace CurryVSWemby
{
// Judges a warm-up that draws a round of moments over and over while the
// pipelines they need are built in the background: how far it is, and when it
// is over.
class WarmUpProgress
{
public:
    enum class State
    {
        Warming,

        // A whole round asked for nothing new and nothing was left to build.
        Ready,

        // Nothing has come for so long that waiting on is no use.
        Stalled
    };

    explicit WarmUpProgress(int stepsInRound);

    // After each moment drawn: the pipelines asked for so far, those of them
    // that are built or refused, and the seconds since the step before.
    void addStep(int requested, int settled, double seconds);

    State state() const;

    // From 0 to 1. It never goes back, though more pipelines may turn out to
    // be needed, and is 1 only once ready.
    float share() const;

private:
    int stepsInRound;
    int steps = 0;
    int quietSteps = 0;
    int lastRequested = 0;
    int lastSettled = 0;
    double secondsStalled = 0.0;
    float shareSoFar = 0.f;
    State current = State::Warming;
};
} // namespace CurryVSWemby
