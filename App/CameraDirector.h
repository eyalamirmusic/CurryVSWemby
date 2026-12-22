#pragma once

#include "Story.h"
#include "TimeWarp.h"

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

    // The lens: its vertical field of view in radians.
    float fov = 0.72f;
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

    // How much the operator's hands move the camera: 0 is a tripod. The same
    // hands show less through a wider lens.
    float handheld = 1.f;
};

// Something heavy that shakes the camera, 1 being the hardest.
struct Impact
{
    float time = 0.f;
    float strength = 0.f;
};

// The dunks, blocks and big landings among the clip's sounds.
Vector<Impact> impactsIn(const Vector<SoundCue>& cues);

// The film's shot list, timed to the clip. Shots.cpp is the place to change
// what the camera does.
Vector<Shot> makeShots();

class CameraDirector
{
public:
    // Shots in time order; the last one ends at endTime. Without impacts the
    // camera never shakes.
    CameraDirector(Vector<Shot> shotsToUse,
                   float endTime,
                   Vector<Impact> impactsToFeel = {});

    // Where the camera is at time, with the ball where the pose has it. The
    // same time always gives the same camera, whatever was asked before.
    EACPModels::SceneCamera cameraAt(float time, const Vec3& ball) const;

    // The first shot before the list starts, -1 with no shots.
    int shotAt(float time) const;
    const Vector<Shot>& getShots() const { return shots; }

private:
    float endOf(int shot) const;

    Vector<Shot> shots;
    float end = 0.f;
    Vector<Impact> impacts;

    // An impact shakes as fast as its sound plays, in slow motion too, where
    // it would otherwise rock the camera like a boat.
    TimeWarp warp;
};
} // namespace CurryVSWemby
