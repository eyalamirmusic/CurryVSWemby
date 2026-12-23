#include "LookPreparation.h"

#include <algorithm>
#include <utility>

namespace CurryVSWemby
{
using namespace EACPModels;
using namespace EACPModels::Render;

namespace
{
constexpr auto longestWait = 20.0;

// The longest a frame counts for, in seconds: a tab that was hidden draws
// nothing, and prepares nothing either.
constexpr auto longestFrame = 1.0;
} // namespace

Vector<PickedLook> looksWithinReach(DeviceQuality quality)
{
    auto looks = Vector<PickedLook> {};

    for (const auto& resolution: renderResolutionChoices())
    {
        auto add = [&](LookQuality chosen, std::optional<bool> reflections, int steps)
        { looks.add({{chosen, resolution.scale, reflections}, steps}); };

        for (auto chosen: {LookQuality::High, LookQuality::Medium, LookQuality::Low})
            for (auto reflections: {true, false})
                add(chosen, reflections, 0);

        for (int steps = 0; steps <= lightestLook(quality); ++steps)
            for (auto reflections: {std::optional<bool> {}, {true}, {false}})
                add(LookQuality::Auto, reflections, steps);
    }

    return looks;
}

void LookPreparation::markReady(const LookPipelines& pipelines)
{
    if (!isReady(pipelines))
        ready.add(pipelines);
}

bool LookPreparation::isReady(const LookPipelines& pipelines) const
{
    return std::find(ready.begin(), ready.end(), pipelines) != ready.end();
}

void LookPreparation::prepareAhead(Span<const PreparableLook> looks)
{
    ahead.clear();

    for (const auto& look: looks)
    {
        auto needsTheSame = [&](const PreparableLook& other)
        { return other.pipelines == look.pipelines; };

        if (std::none_of(ahead.begin(), ahead.end(), needsTheSame))
            ahead.add(look);
    }
}

bool LookPreparation::pick(const PreparableLook& look)
{
    waiting.reset();

    if (isReady(look.pipelines))
        return true;

    waiting = look;
    secondsWaited = 0.0;
    return false;
}

bool LookPreparation::isWaiting() const
{
    return waiting.has_value();
}

std::optional<PickedLook> LookPreparation::addFrame(double seconds)
{
    if (!waiting)
        return {};

    secondsWaited += std::clamp(seconds, 0.0, longestFrame);

    if (!isReady(waiting->pipelines) && secondsWaited < longestWait)
        return {};

    // Drawing it builds whatever is still missing.
    markReady(waiting->pipelines);
    return std::exchange(waiting, std::nullopt)->look;
}

std::optional<PreparableLook> LookPreparation::next(bool mayWorkAhead) const
{
    if (waiting && !isReady(waiting->pipelines))
        return waiting;

    if (mayWorkAhead)
        for (const auto& look: ahead)
            if (!isReady(look.pipelines))
                return look;

    return {};
}
} // namespace CurryVSWemby
