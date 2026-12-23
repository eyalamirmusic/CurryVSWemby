#pragma once

#include <EACPModels/EACPModels.h>
#include <EACPModelsRender/EACPModelsRender.h>

#include <optional>

namespace CurryVSWemby
{
// Auto is the device's own look, lighter where it cannot keep up. Low is the
// lightest of the device's looks, Medium what Reduced starts with, and High
// what Full does, though a Reduced device traces nothing but reflections.
enum class LookQuality
{
    Auto,
    Low,
    Medium,
    High
};

// What a player picks. Left alone, the look is the device's own.
struct LookChoices
{
    bool operator==(const LookChoices&) const = default;

    LookQuality quality = LookQuality::Auto;

    // The scale of one of Render::renderResolutionChoices(); none is Auto,
    // which keeps the picture within a pixel budget.
    std::optional<float> renderScale;

    // None follows the quality.
    std::optional<bool> reflections;
};

// The choices with another quality picked, which the reflections follow again.
LookChoices withQuality(LookChoices choices, LookQuality quality);

// Whether a device of the quality can trace reflections; where it cannot,
// choosing them does nothing.
bool reflectionsAreAvailable(EACPModels::Render::DeviceQuality quality);

// What the renderer draws the film with on a device of the quality: shadow
// maps, bloom and a grade and, at Full, ray-traced reflections, soft shadows
// and ambient occlusion, depth of field, motion blur and the spots' beams in
// the haze.
//
// While the quality chosen is Auto,
// stepsDown makes it lighter for a device that cannot keep up, up to
// lightestLook(quality). At Full the traced shadows and occlusion go first,
// then the reflections, then the haze, half the pixels and the sun's shadow
// cascades but one, then the lens, the shutter and detail in the pixels, the
// shadow maps and the bloom. Reduced starts with none of the effects and one
// cascade, so there half the pixels go first and then the detail.
EACPModels::Render::RenderOptions
    makeFilmLook(EACPModels::Render::DeviceQuality quality,
                 const LookChoices& choices = {},
                 int stepsDown = 0);

int lightestLook(EACPModels::Render::DeviceQuality quality);

// Fits the options to the picture's size: they draw it at the scale chosen or,
// where none is, draw a picture over the look's pixel budget smaller, to be
// upscaled.
void fitLookToPicture(EACPModels::Render::RenderOptions& options,
                      EACPModels::Render::DeviceQuality quality,
                      const LookChoices& choices,
                      int stepsDown,
                      int width,
                      int height);

// What of a look decides which GPU pipelines draw it: two that are equal here
// are drawn with the same ones, whatever their sizes and strengths.
struct LookPipelines
{
    bool operator==(const LookPipelines&) const = default;

    int sampleCount = 1;
    bool upscales = false;
    bool rtReflections = false;
    bool rtShadows = false;
    bool rtAo = false;
    bool shadows = false;
    bool bloom = false;
    bool lightShafts = false;
    bool depthOfField = false;
    bool motionBlur = false;
};

// For options that fitLookToPicture() is done with.
LookPipelines pipelinesOf(const EACPModels::Render::RenderOptions& options);

// Focuses the lens between the subjects the camera has in its picture, those
// nearer the middle counting for more, and stops it down as far as keeping
// them all sharp takes. pictureHeight is in pixels.
void focusOnSubjects(EACPModels::Blocks::DepthOfFieldSettings& lens,
                     const EACPModels::SceneCamera& camera,
                     EACPModels::Span<const EACPModels::Vec3> subjects,
                     int pictureHeight);

// The share of a frame the shutter stays open: 79 degrees, much crisper than
// film's 180, so a face still reads through a dunk while the ball and the hands
// streak.
inline constexpr auto filmShutter = 0.22f;

// Opens the shutter for a share of clipStep, the seconds of the clip since the
// frame before, though never for longer than a film camera would: a late frame
// smears no further. A clip that stands still or goes back has no blur.
void openShutter(EACPModels::Blocks::MotionBlurSettings& blur,
                 float share,
                 float clipStep,
                 int pictureHeight);
} // namespace CurryVSWemby
