#pragma once

#include <EACPModels/EACPModels.h>

#include <optional>

namespace CurryVSWemby
{
using EACPModels::Vec3;
using EACPModels::Vector;

struct Framing
{
    Vec3 eye;
    Vec3 target;
};

// Keeps a moving thing in the picture without chasing it: the camera looks at
// its position scaled by follow and moved by offset.
struct FollowTarget
{
    Vec3 follow {1.f, 1.f, 1.f};
    Vec3 offset;
};

// One set-up of the camera, from start until the next shot's. The camera
// moves from one framing to the other over the shot.
struct Shot
{
    float start = 0.f;
    const char* name = "";
    Framing from;
    Framing to;

    // Looks at the ball in place of the framings' targets.
    std::optional<FollowTarget> ball;
};

// The film's shot list, timed to the clip. Shots.cpp is the place to change
// what the camera does.
Vector<Shot> makeShots();

class CameraDirector
{
public:
    // Shots in time order; the last one ends at endTime.
    CameraDirector(Vector<Shot> shotsToUse, float endTime);

    // Where the camera is at time, with the ball where the pose has it.
    EACPModels::SceneCamera cameraAt(float time, const Vec3& ball) const;

    // The first shot before the list starts, -1 with no shots.
    int shotAt(float time) const;
    const Vector<Shot>& getShots() const { return shots; }

private:
    float endOf(int shot) const;

    Vector<Shot> shots;
    float end = 0.f;
};
} // namespace CurryVSWemby
