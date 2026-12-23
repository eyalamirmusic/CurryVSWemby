#pragma once

#include "FilmLook.h"

#include <optional>

namespace CurryVSWemby
{
// The choices and the automatic steps down that makeFilmLook() takes.
struct PickedLook
{
    bool operator==(const PickedLook&) const = default;

    LookChoices choices;
    int stepsDown = 0;
};

struct PreparableLook
{
    PickedLook look;
    LookPipelines pipelines;
};

// Every look the settings offer on a device of the quality and the automatic
// steps down, those that differ most from the device's own first.
EACPModels::Vector<PickedLook>
    looksWithinReach(EACPModels::Render::DeviceQuality quality);

// Which looks have their pipelines, which to prepare next, and when a look that
// was picked without them takes the place of the one on screen.
class LookPreparation
{
public:
    void markReady(const LookPipelines& pipelines);
    bool isReady(const LookPipelines& pipelines) const;

    // Looks to prepare with nobody waiting for them, in order. Those that need
    // the same pipelines as another are left out.
    void prepareAhead(EACPModels::Span<const PreparableLook> looks);

    // Whether the look can be drawn at once. If not, it waits, and either way
    // one that waited before no longer does.
    bool pick(const PreparableLook& look);

    bool isWaiting() const;

    // The time since the frame before. Returns the look that waited, once it
    // is ready or has waited for too long.
    std::optional<PickedLook> addFrame(double seconds);

    // The one that waits or, when there is time to work ahead, the next of the
    // others.
    std::optional<PreparableLook> next(bool mayWorkAhead) const;

private:
    EACPModels::Vector<LookPipelines> ready;
    EACPModels::Vector<PreparableLook> ahead;
    std::optional<PreparableLook> waiting;
    double secondsWaited = 0.0;
};
} // namespace CurryVSWemby
