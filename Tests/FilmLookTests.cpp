#include "FilmLook.h"

#include <NanoTest/NanoTest.h>

#include <cmath>

using namespace nano;
using namespace CurryVSWemby;
using namespace EACPModels::Render;

namespace
{
constexpr auto devices = {DeviceQuality::Full, DeviceQuality::Reduced};

LookChoices chosen(LookQuality quality)
{
    auto choices = LookChoices {};
    choices.quality = quality;
    return choices;
}

// A 4K picture, which is over every budget.
RenderOptions
    lookAt4K(DeviceQuality device, const LookChoices& choices, int steps = 0)
{
    auto options = makeFilmLook(device, choices, steps);
    fitLookToPicture(options, device, choices, steps, 3840, 2160);
    return options;
}

double pixelsAt4K(const RenderOptions& options)
{
    return 3840.0 * 2160.0 * options.renderScale * options.renderScale;
}

bool sameEffects(const RenderOptions& a, const RenderOptions& b)
{
    return a.rtReflections == b.rtReflections && a.rtShadows == b.rtShadows
           && a.rtAo == b.rtAo && a.depthOfField.enabled == b.depthOfField.enabled
           && a.motionBlur.enabled == b.motionBlur.enabled
           && a.lightShafts.enabled == b.lightShafts.enabled
           && a.shadows.cascadeCount == b.shadows.cascadeCount
           && a.shadows.directionalMapSize == b.shadows.directionalMapSize
           && a.shadows.spotMapSize == b.shadows.spotMapSize
           && a.bloom.mipCount == b.bloom.mipCount;
}

bool traces(const RenderOptions& options)
{
    return options.rtReflections || options.rtShadows || options.rtAo;
}
} // namespace

auto tAutoFull = test("FilmLook/autoOnFullStartsWithEverything") = []
{
    auto look = lookAt4K(DeviceQuality::Full, {});
    check(look.rtReflections && look.rtShadows && look.rtAo);
    check(look.depthOfField.enabled && look.motionBlur.enabled);
    check(look.lightShafts.enabled);
    check(look.shadows.cascadeCount == ShadowSettings {}.cascadeCount);

    auto lighter = lookAt4K(DeviceQuality::Full, {}, 1);
    check(lighter.rtReflections && !lighter.rtShadows && !lighter.rtAo);
};

auto tAutoReduced = test("FilmLook/autoOnReducedStartsWithoutEffects") = []
{
    auto look = lookAt4K(DeviceQuality::Reduced, {});
    check(!traces(look));
    check(!look.depthOfField.enabled && !look.motionBlur.enabled);
    check(look.shadows.cascadeCount == 1);
    check(std::abs(pixelsAt4K(look) - 1280.0 * 720.0) < 100.0);
};

auto tLow = test("FilmLook/lowIsTheLightestLookOfTheDevice") = []
{
    for (auto device: devices)
    {
        auto low = lookAt4K(device, chosen(LookQuality::Low));
        auto lightest = lookAt4K(device, {}, lightestLook(device));
        check(sameEffects(low, lightest));
        check(low.renderScale == lightest.renderScale);
    }
};

auto tMedium = test("FilmLook/mediumHasTheEffectsReducedStartsWith") = []
{
    auto reduced = makeFilmLook(DeviceQuality::Reduced);

    for (auto device: devices)
    {
        auto medium = lookAt4K(device, chosen(LookQuality::Medium));
        check(sameEffects(medium, reduced));
        check(medium.renderScale == lookAt4K(device, {}).renderScale,
              "within the device's own budget");
    }
};

auto tHighFull = test("FilmLook/highOnFullIsWhatItStartsWith") = []
{
    auto high = lookAt4K(DeviceQuality::Full, chosen(LookQuality::High));
    auto whole = lookAt4K(DeviceQuality::Full, {});
    check(sameEffects(high, whole));
    check(high.renderScale == whole.renderScale);
};

auto tHighReduced = test("FilmLook/highOnReducedTracesOnlyReflections") = []
{
    auto device = DeviceQuality::Reduced;
    auto high = lookAt4K(device, chosen(LookQuality::High));
    check(high.rtReflections == reflectionsAreAvailable(device));
    check(!high.rtShadows && !high.rtAo);
    check(high.depthOfField.enabled && high.motionBlur.enabled);
    check(high.shadows.cascadeCount == ShadowSettings {}.cascadeCount);
    check(high.renderScale == lookAt4K(device, {}).renderScale);

    auto tier = EACPModels::Blocks::makeRayTracingTier(rayTracingProfileFor(device));
    check(high.rayTracingTier.occlusion == tier.occlusion, "at the device's tier");
};

auto tChosenIsFixed = test("FilmLook/stepsDownLeaveAChosenQualityAlone") = []
{
    for (auto device: devices)
        for (auto quality:
             {LookQuality::Low, LookQuality::Medium, LookQuality::High})
        {
            auto look = lookAt4K(device, chosen(quality));
            auto stepped = lookAt4K(device, chosen(quality), lightestLook(device));
            check(sameEffects(look, stepped));
            check(look.renderScale == stepped.renderScale);
        }
};

auto tResolution = test("FilmLook/aChosenResolutionReplacesTheBudget") = []
{
    for (auto device: devices)
        for (const auto& resolution: renderResolutionChoices())
        {
            if (!resolution.scale)
                continue;

            auto choices = LookChoices {};
            choices.renderScale = resolution.scale;
            auto steps = lightestLook(device);
            auto look = lookAt4K(device, choices, steps);
            check(look.renderScale == *resolution.scale);
            check(look.sampleCount == (look.upscales() ? 1 : 4));
            check(sameEffects(look, lookAt4K(device, {}, steps)),
                  "the rest still gets lighter");
        }
};

auto tSamples = test("FilmLook/onlyAPictureNotUpscaledIsMultisampled") = []
{
    auto choices = LookChoices {};
    choices.renderScale = 1.f;
    auto look = makeFilmLook(DeviceQuality::Full, choices);
    look.upscaling.enabled = false;
    fitLookToPicture(look, DeviceQuality::Full, choices, 0, 3840, 2160);
    check(look.sampleCount == 4);

    choices.renderScale = 0.5f;
    fitLookToPicture(look, DeviceQuality::Full, choices, 0, 3840, 2160);
    check(look.sampleCount == 1);
};

auto tReflections = test("FilmLook/chosenReflectionsOverrideTheQuality") = []
{
    for (auto device: devices)
        for (auto quality: {LookQuality::Auto,
                            LookQuality::Low,
                            LookQuality::Medium,
                            LookQuality::High})
        {
            auto choices = chosen(quality);
            auto steps = lightestLook(device);

            choices.reflections = true;
            check(makeFilmLook(device, choices, steps).rtReflections
                  == reflectionsAreAvailable(device));

            choices.reflections = false;
            check(!makeFilmLook(device, choices, steps).rtReflections);
        }
};

auto tQualityPicked = test("FilmLook/anotherQualityPickedBringsItsReflections") = []
{
    auto choices = LookChoices {};
    choices.renderScale = 0.5f;
    choices.reflections = false;

    choices = withQuality(choices, LookQuality::High);
    check(choices.quality == LookQuality::High);
    check(choices.renderScale == 0.5f);
    check(!choices.reflections);
    check(makeFilmLook(DeviceQuality::Full, choices).rtReflections);

    choices.reflections = true;
    choices = withQuality(choices, LookQuality::Low);
    check(!makeFilmLook(DeviceQuality::Full, choices).rtReflections);
};
