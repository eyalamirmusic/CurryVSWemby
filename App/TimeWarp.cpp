#include "TimeWarp.h"

#include <cmath>
#include <utility>

namespace CurryVSWemby
{
// The ball leaves his hands at 53, is highest at 54.4 and is in the net at
// 55.7. Steph's turn away, from 54.65 to 55.2, runs a little faster so that it
// does not drag.
Vector<SpeedKey> winningShotSpeeds()
{
    return {{52.85f, 1.f},
            {53.1f, 0.4f},
            {53.4f, 0.4f},
            {54.6f, 0.55f},
            {55.1f, 0.55f},
            {55.4f, 0.3f},
            {55.8f, 0.3f},
            {56.2f, 1.f}};
}

// The speed is a smoothstep from one key's to the other's, and this is its
// integral.
double TimeWarp::Ramp::clipTimeAt(double playbackTime) const
{
    auto length = playbackEnd - playbackStart;
    auto x = (playbackTime - playbackStart) / length;
    auto eased = x * x * x * (1.0 - 0.5 * x);
    return clipStart + length * (fromSpeed * x + (toSpeed - fromSpeed) * eased);
}

double TimeWarp::Ramp::playbackTimeAt(double clipTime) const
{
    // Each halves what is left of a second or so: far finer than a float.
    constexpr auto halvings = 40;

    auto early = playbackStart;
    auto late = playbackEnd;

    for (int i = 0; i < halvings; ++i)
    {
        auto middle = 0.5 * (early + late);
        (clipTimeAt(middle) < clipTime ? early : late) = middle;
    }

    return 0.5 * (early + late);
}

TimeWarp::TimeWarp(const Vector<SpeedKey>& keys)
{
    auto playback = keys.empty() ? 0.0 : static_cast<double>(keys[0].clipTime);

    for (int i = 0; i + 1 < keys.size(); ++i)
    {
        auto ramp = Ramp {};
        ramp.clipStart = keys[i].clipTime;
        ramp.clipEnd = keys[i + 1].clipTime;
        ramp.fromSpeed = keys[i].speed;
        ramp.toSpeed = keys[i + 1].speed;

        // A smoothstep's mean is halfway.
        auto meanSpeed = 0.5 * (ramp.fromSpeed + ramp.toSpeed);
        ramp.playbackStart = playback;
        playback += (ramp.clipEnd - ramp.clipStart) / meanSpeed;
        ramp.playbackEnd = playback;
        ramps.add(ramp);
    }
}

float TimeWarp::clipTimeAt(float playbackTime) const
{
    auto time = static_cast<double>(playbackTime);

    if (ramps.empty() || time <= ramps[0].playbackStart)
        return playbackTime;

    for (const auto& ramp: ramps)
        if (time < ramp.playbackEnd)
            return static_cast<float>(ramp.clipTimeAt(time));

    const auto& last = ramps.back();
    return static_cast<float>(time - last.playbackEnd + last.clipEnd);
}

float TimeWarp::playbackTimeAt(float clipTime) const
{
    auto time = static_cast<double>(clipTime);

    if (ramps.empty() || time <= ramps[0].clipStart)
        return clipTime;

    for (const auto& ramp: ramps)
        if (time < ramp.clipEnd)
            return static_cast<float>(ramp.playbackTimeAt(time));

    const auto& last = ramps.back();
    return static_cast<float>(time - last.clipEnd + last.playbackEnd);
}

PlaybackClock::PlaybackClock(float clipLength, TimeWarp warpToUse)
    : warp(std::move(warpToUse))
    , length(warp.playbackTimeAt(clipLength))
{
}

void PlaybackClock::advance(float playbackSeconds)
{
    position += playbackSeconds;

    if (length > 0.f && position >= length)
        position = std::fmod(position, length);
}

void PlaybackClock::seekClip(float clipTime)
{
    position = warp.playbackTimeAt(clipTime);
}

float PlaybackClock::clipTime() const
{
    return warp.clipTimeAt(position);
}
} // namespace CurryVSWemby
