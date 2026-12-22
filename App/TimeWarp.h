#pragma once

#include <EACPModels/EACPModels.h>

namespace CurryVSWemby
{
using EACPModels::Vector;

// How fast the clip runs as it passes a moment of its own, 1 being as animated.
struct SpeedKey
{
    float clipTime = 0.f;
    float speed = 1.f;
};

// The winning shot in slow motion, from the hands to the net. TimeWarp.cpp is
// the place to change how slow.
Vector<SpeedKey> winningShotSpeeds();

// Maps between playback time, which the audience and the sound live in, and
// clip time, which the scene, the shots and the story are written in. Both
// start at 0 and never go back. The speed eases from key to key, and is 1
// before the first and after the last, which should be 1 themselves.
class TimeWarp
{
public:
    explicit TimeWarp(const Vector<SpeedKey>& keys = winningShotSpeeds());

    float clipTimeAt(float playbackTime) const;
    float playbackTimeAt(float clipTime) const;

private:
    // Between two keys, which the speed eases across in playback time.
    struct Ramp
    {
        double clipTimeAt(double playbackTime) const;
        double playbackTimeAt(double clipTime) const;

        double clipStart = 0.0;
        double clipEnd = 0.0;
        double playbackStart = 0.0;
        double playbackEnd = 0.0;
        double fromSpeed = 1.0;
        double toSpeed = 1.0;
    };

    Vector<Ramp> ramps;
};

// Where a looping playback of the clip is.
class PlaybackClock
{
public:
    explicit PlaybackClock(float clipLength, TimeWarp warpToUse = TimeWarp {});

    void advance(float playbackSeconds);
    void seekClip(float clipTime);
    float clipTime() const;

private:
    TimeWarp warp;
    float length = 0.f;
    float position = 0.f;
};
} // namespace CurryVSWemby
