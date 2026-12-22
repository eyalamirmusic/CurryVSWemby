#include "CameraDirector.h"

#include <algorithm>
#include <utility>

namespace CurryVSWemby
{
namespace
{
constexpr auto verticalFov = 0.72f;
constexpr auto nearPlane = 0.05f;
constexpr auto farPlane = 80.f;

// Mostly a smoothstep, with enough steady drift that a shot is never at rest.
constexpr auto easedShare = 0.6f;

float easeThroughShot(float x)
{
    auto smooth = x * x * (3.f - 2.f * x);
    return smooth * easedShare + x * (1.f - easedShare);
}

Vec3 aimAt(const FollowTarget& follow, const Vec3& position)
{
    return Vec3 {position.x * follow.follow.x,
                 position.y * follow.follow.y,
                 position.z * follow.follow.z}
           + follow.offset;
}
} // namespace

CameraDirector::CameraDirector(Vector<Shot> shotsToUse, float endTime)
    : shots(std::move(shotsToUse))
    , end(endTime)
{
}

int CameraDirector::shotAt(float time) const
{
    if (shots.empty())
        return -1;

    auto current = 0;

    while (current + 1 < shots.size() && shots[current + 1].start <= time)
        ++current;

    return current;
}

float CameraDirector::endOf(int shot) const
{
    return shot + 1 < shots.size() ? shots[shot + 1].start : end;
}

EACPModels::SceneCamera CameraDirector::cameraAt(float time, const Vec3& ball) const
{
    auto camera = EACPModels::SceneCamera {};
    camera.verticalFov = verticalFov;
    camera.nearPlane = nearPlane;
    camera.farPlane = farPlane;

    auto index = shotAt(time);

    if (index < 0)
        return camera;

    const auto& shot = shots[index];
    auto length = std::max(endOf(index) - shot.start, 0.001f);
    auto progress = std::clamp((time - shot.start) / length, 0.f, 1.f);
    auto amount = easeThroughShot(progress);

    auto target = shot.ball ? aimAt(*shot.ball, ball)
                            : lerp(shot.from.target, shot.to.target, amount);

    camera.eye = lerp(shot.from.eye, shot.to.eye, amount);
    camera.view = EACPModels::Mat4::lookAt(camera.eye, target, Vec3 {0.f, 1.f, 0.f});
    return camera;
}
} // namespace CurryVSWemby
