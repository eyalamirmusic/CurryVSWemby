#pragma once

#include <EACPModels/EACPModels.h>
#include <EACPModelsRender/EACPModelsRender.h>

namespace CurryVSWemby
{
// What the renderer draws the film with at a quality: ray-traced reflections,
// soft shadows and ambient occlusion where the device affords them, shadow
// maps, bloom, depth of field, motion blur, a grade and, at Full, the spots'
// beams in the haze. A software rasteriser gets the shadow maps, the bloom and
// the grade alone.
//
// stepsDown makes it lighter for a device that cannot keep up, up to
// lightestLook(quality): first the traced light goes, at Full its shadows and
// occlusion before its reflections, then the haze, half the pixels and the
// sun's shadow cascades but one, then the lens, the shutter and the shadow
// maps' detail.
EACPModels::Render::RenderOptions
    makeFilmLook(EACPModels::Render::DeviceQuality quality, int stepsDown = 0);

int lightestLook(EACPModels::Render::DeviceQuality quality);

// Fits the options to the picture's size: a picture over the pixel budget of
// the quality, that many steps down, is drawn smaller and upscaled.
void fitLookToPicture(EACPModels::Render::RenderOptions& options,
                      EACPModels::Render::DeviceQuality quality,
                      int stepsDown,
                      int width,
                      int height);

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
