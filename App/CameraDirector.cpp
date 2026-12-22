#include "CameraDirector.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace CurryVSWemby
{
namespace
{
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

// How far the camera is turned off its aim, in radians.
struct Turn
{
    float pitch = 0.f;
    float yaw = 0.f;
    float roll = 0.f;
};

Turn operator+(const Turn& a, const Turn& b)
{
    return {a.pitch + b.pitch, a.yaw + b.yaw, a.roll + b.roll};
}

Turn operator*(const Turn& turn, float amount)
{
    return {turn.pitch * amount, turn.yaw * amount, turn.roll * amount};
}

// The independent wanderings noise is asked for.
enum Seed : std::uint32_t
{
    handPitch,
    handYaw,
    handRoll,
    shakeYaw,
    shakeRoll,
    seedCount
};

// -1 to 1, always the same for the same step and seed.
float randomAt(int step, std::uint32_t seed)
{
    auto bits =
        static_cast<std::uint32_t>(step) * 0x9e3779b1u + (seed + 1u) * 0x85ebca77u;
    bits = (bits ^ (bits >> 15u)) * 0x2c1b3c6du;
    bits = (bits ^ (bits >> 12u)) * 0x297a2d39u;
    bits ^= bits >> 15u;
    return static_cast<float>(bits >> 8u) / 8388607.5f - 1.f;
}

// Wanders smoothly between -1 and 1, to a new value each whole x.
float noiseAt(float x, std::uint32_t seed)
{
    auto step = std::floor(x);
    auto part = x - step;
    auto blend = part * part * (3.f - 2.f * part);
    auto index = static_cast<int>(step);
    auto from = randomAt(index, seed);
    return from + (randomAt(index + 1, seed) - from) * blend;
}

// A slow sway with a little of a quicker one on top.
float swayAt(float time, std::uint32_t seed)
{
    constexpr auto slow = 0.8f;
    constexpr auto quick = 2.3f;
    constexpr auto quickShare = 0.3f;

    return noiseAt(time * slow, seed) * (1.f - quickShare)
           + noiseAt(time * quick, seed + seedCount) * quickShare;
}

// Radians, whatever the lens, so a long one shows more of it.
Turn handheldAt(float time)
{
    constexpr auto reach = 0.007f;
    constexpr auto rollShare = 0.7f;

    return Turn {swayAt(time, handPitch),
                 swayAt(time, handYaw),
                 swayAt(time, handRoll) * rollShare}
           * reach;
}

// The jolt of one impact of strength 1, as a share of the picture's height.
// It starts at rest, drops, and rings out.
Turn joltAt(float time, float age)
{
    constexpr auto length = 0.6f;
    constexpr auto reach = 0.03f;
    constexpr auto beatsPerSecond = 7.f;
    constexpr auto wandersPerSecond = 12.f;
    constexpr auto yawShare = 0.6f;
    constexpr auto rollShare = 0.5f;
    constexpr auto turn = 6.2831853f;

    if (age < 0.f || age >= length)
        return {};

    auto left = 1.f - age / length;
    auto attack = std::min(age * beatsPerSecond * 4.f, 1.f);
    auto size = reach * left * left * attack;

    return Turn {-std::sin(age * beatsPerSecond * turn),
                 noiseAt(time * wandersPerSecond, shakeYaw) * yawShare,
                 noiseAt(time * wandersPerSecond, shakeRoll) * rollShare}
           * size;
}

float weightOf(const std::string& sound)
{
    if (sound == "dunk")
        return 1.f;

    if (sound == "land_big")
        return 0.7f;

    if (sound == "block")
        return 0.6f;

    return 0.f;
}

EACPModels::Mat4 lookTurned(const Vec3& eye, const Vec3& target, const Turn& turn)
{
    auto forward = normalize(target - eye);
    auto right = normalize(cross(forward, Vec3 {0.f, 1.f, 0.f}));
    auto up = cross(right, forward);

    auto aim = forward + right * std::tan(turn.yaw) + up * std::tan(turn.pitch);
    auto tilted = up * std::cos(turn.roll) + right * std::sin(turn.roll);
    return EACPModels::Mat4::lookAt(eye, eye + aim, tilted);
}
} // namespace

Vector<Impact> impactsIn(const Vector<SoundCue>& cues)
{
    auto impacts = Vector<Impact> {};

    for (const auto& cue: cues)
        if (auto weight = weightOf(cue.sound); weight > 0.f)
            impacts.add(Impact {cue.time, cue.volume * weight});

    return impacts;
}

CameraDirector::CameraDirector(Vector<Shot> shotsToUse,
                               float endTime,
                               Vector<Impact> impactsToFeel)
    : shots(std::move(shotsToUse))
    , end(endTime)
    , impacts(std::move(impactsToFeel))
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
    camera.verticalFov = Framing {}.fov;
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
    camera.verticalFov = shot.from.fov + (shot.to.fov - shot.from.fov) * amount;

    auto turn = handheldAt(time) * shot.handheld;

    auto playbackTime = warp.playbackTimeAt(time);

    // A cut leaves the shake of what came before it behind.
    for (const auto& impact: impacts)
        if (impact.time >= shot.start && impact.time <= time)
            turn = turn
                   + joltAt(playbackTime,
                            playbackTime - warp.playbackTimeAt(impact.time))
                         * (impact.strength * camera.verticalFov);

    camera.view = lookTurned(camera.eye, target, turn);
    return camera;
}
} // namespace CurryVSWemby
