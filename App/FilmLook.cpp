#include "FilmLook.h"

#include <algorithm>
#include <cmath>

namespace CurryVSWemby
{
using namespace EACPModels;
using namespace EACPModels::Render;

namespace
{
constexpr auto environmentIntensity = 0.35f;
constexpr auto bloomIntensity = 0.2f;

// Metres: enough to ground a shoe and fill the gaps between the seats.
constexpr auto occlusionRadius = 0.6f;

constexpr auto sceneSamples = 4;

// A 50 mm lens, wide open until the subjects ask for more depth.
constexpr auto focalLength = 0.05f;
constexpr auto widestAperture = 1.4f;

// The widest blur and the most a subject may have, as radii in shares of the
// picture's height: 7 and a little under 2 pixels of 720.
constexpr auto widestBlur = 0.01f;
constexpr auto subjectBlur = 0.0025f;

// Where the lens is focused with no subject in the picture.
constexpr auto restingFocus = 7.f;
constexpr auto restingWeight = 0.02f;

// The longest the shutter stays open, in seconds: 180 degrees at 24 frames a
// second. The longest streak is a share of the picture's height.
constexpr auto longestExposure = 1.f / 48.f;
constexpr auto longestStreak = 0.02f;

// Metres: past the far stand from any of the shots.
constexpr auto hazeDepth = 30.f;

ShadowSettings filmShadows(DeviceQuality quality)
{
    auto full = quality == DeviceQuality::Full;
    auto shadows = ShadowSettings {};
    shadows.enabled = true;
    shadows.directionalMapSize = full ? 2048 : 1024;
    shadows.spotMapSize = full ? 2048 : 1024;
    return shadows;
}

Blocks::BloomSettings filmBloom(DeviceQuality quality)
{
    auto bloom = Blocks::BloomSettings {};
    bloom.enabled = true;
    bloom.intensity = bloomIntensity;
    bloom.mipCount = quality == DeviceQuality::Full ? 6 : 4;
    return bloom;
}

// Highlights a little warm and shadows a little cool, gently enough that skin
// and the kits keep their colours.
Blocks::ColourGradingSettings filmGrading()
{
    auto grading = Blocks::ColourGradingSettings {};
    grading.enabled = true;
    grading.lift = {0.f, 0.004f, 0.014f};
    grading.gain = {1.025f, 1.f, 0.965f};
    grading.contrast = 1.07f;
    return grading;
}

// Enough dust to draw the spots' beams against the dark stands, too little to
// lift the blacks.
Blocks::LightShaftSettings filmHaze()
{
    auto haze = Blocks::LightShaftSettings {};
    haze.enabled = true;
    haze.density = 0.004f;
    haze.anisotropy = 0.5f;
    haze.steps = 32;
    haze.maxDistance = hazeDepth;
    return haze;
}

// The looks from the richest to the lightest. Reduced starts at the second.
enum class LookLevel
{
    Everything,
    TracedReflections,
    NoTracing,
    HalfThePixels,
    Lightest
};

LookLevel richestLevel(DeviceQuality quality)
{
    return quality == DeviceQuality::Full ? LookLevel::Everything
                                          : LookLevel::TracedReflections;
}

LookLevel lookLevel(DeviceQuality quality, int stepsDown)
{
    auto level = static_cast<int>(richestLevel(quality)) + stepsDown;
    return static_cast<LookLevel>(
        std::min(level, static_cast<int>(LookLevel::Lightest)));
}

double pixelBudget(DeviceQuality quality, LookLevel level)
{
    auto whole = renderPixelBudgetFor(quality);

    if (level == LookLevel::Lightest)
        return whole * 0.35;

    return level == LookLevel::HalfThePixels ? whole * 0.5 : whole;
}

void lightenLook(RenderOptions& options, LookLevel level)
{
    if (level >= LookLevel::TracedReflections)
    {
        options.rtShadows = false;
        options.rtAo = false;
    }

    if (level >= LookLevel::NoTracing)
        options.rtReflections = false;

    if (level >= LookLevel::HalfThePixels)
    {
        options.lightShafts.enabled = false;

        // Every cascade draws the arena again, for a sun that is all but off.
        options.shadows.cascadeCount = 1;
    }

    if (level >= LookLevel::Lightest)
    {
        options.depthOfField.enabled = false;
        options.motionBlur.enabled = false;
        options.shadows.directionalMapSize = 512;
        options.shadows.spotMapSize = 512;
        options.bloom.mipCount = 4;
    }
}

// 1 in the middle of the picture, falling to 0 at the corners of a 16:9 one.
float prominence(float depth, float offAxis, float verticalFov)
{
    if (depth <= 0.f)
        return 0.f;

    auto edge = 2.04f * std::tan(verticalFov * 0.5f);
    auto x = std::clamp(1.f - offAxis / (depth * edge), 0.f, 1.f);
    return x * x * (3.f - 2.f * x);
}
} // namespace

RenderOptions makeFilmLook(DeviceQuality quality, int stepsDown)
{
    auto options = RenderOptions {};
    options.sampleCount = sceneSamples;
    options.environmentIntensity = environmentIntensity;
    options.shadows = filmShadows(quality);
    options.bloom = filmBloom(quality);
    options.colourGrading = filmGrading();

    if (rayTracingIsAffordable(quality))
    {
        enableRayTracedLighting(options, quality, occlusionRadius);

        // Traced shadows take nearly half of a Reduced frame, more than a
        // laptop's browser has to spare; there the shadow maps do.
        options.rtShadows = quality == DeviceQuality::Full;

        // Light is traced once a pixel, where multisampling leaves the joints
        // between the bricks jagged; only the frames' jitter smooths them. The
        // upscaler does that at full size too, and where a player has moved
        // away it leaves no trace of him in the floor's joints, as the
        // temporal antialiasing does.
        options.upscaling.enabled = true;
        options.depthOfField.enabled = true;
        options.depthOfField.focalLength = focalLength;
        options.motionBlur.enabled = true;
        options.motionBlur.samples = quality == DeviceQuality::Full ? 16 : 8;
    }

    if (quality == DeviceQuality::Full)
        options.lightShafts = filmHaze();

    lightenLook(options, lookLevel(quality, stepsDown));
    return options;
}

int lightestLook(DeviceQuality quality)
{
    return static_cast<int>(LookLevel::Lightest)
           - static_cast<int>(richestLevel(quality));
}

void fitLookToPicture(RenderOptions& options,
                      DeviceQuality quality,
                      int stepsDown,
                      int width,
                      int height)
{
    auto budget = pixelBudget(quality, lookLevel(quality, stepsDown));
    options.renderScale =
        Blocks::getRenderScaleForPixelBudget(width, height, budget);

    // Both of these antialias by themselves.
    auto temporal = options.temporalAntialiasing.enabled || options.upscales();
    options.sampleCount = temporal ? 1 : sceneSamples;
}

void focusOnSubjects(Blocks::DepthOfFieldSettings& lens,
                     const SceneCamera& camera,
                     Span<const Vec3> subjects,
                     int pictureHeight)
{
    struct Seen
    {
        float depth = 0.f;
        float weight = 0.f;
    };

    auto forward = camera.forward();
    auto seen = Vector<Seen> {};

    // Blur grows with the difference of the distances' reciprocals, so that is
    // what is averaged: two subjects alike end up equally sharp.
    auto weights = restingWeight;
    auto reciprocals = restingWeight / restingFocus;

    for (const auto& subject: subjects)
    {
        auto toSubject = subject - camera.eye;
        auto depth = dot(toSubject, forward);
        auto offAxis = length(toSubject - forward * depth);
        auto weight = prominence(depth, offAxis, camera.verticalFov);

        if (weight <= 0.f)
            continue;

        seen.add({depth, weight});
        weights += weight;
        reciprocals += weight / depth;
    }

    auto height = static_cast<float>(pictureHeight);
    lens.focusDistance = weights / reciprocals;
    lens.fNumber = widestAperture;
    lens.maxRadiusPixels = widestBlur * height;

    auto wideOpen = Blocks::circleOfConfusionScale(lens, pictureHeight);
    auto worst = 0.f;

    for (const auto& subject: seen)
    {
        auto blur = wideOpen * std::abs(1.f - lens.focusDistance / subject.depth);

        // All but the subjects leaving the picture count in full.
        worst = std::max(worst, blur * std::min(4.f * subject.weight, 1.f));
    }

    lens.fNumber *= std::max(worst / (subjectBlur * height), 1.f);
}

void openShutter(Blocks::MotionBlurSettings& blur,
                 float share,
                 float clipStep,
                 int pictureHeight)
{
    auto moves = clipStep > 0.f;
    blur.shutterFraction = moves ? std::min(share, longestExposure / clipStep) : 0.f;
    blur.maxLengthPixels = longestStreak * static_cast<float>(pictureHeight);
}
} // namespace CurryVSWemby
