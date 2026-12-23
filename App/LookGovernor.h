#pragma once

#include <EACPModelsBlocks/Quality/QualityGovernor.h>

namespace CurryVSWemby
{
// Takes the look down a step whenever live frames keep coming too slowly, and
// straight to the lightest where they crawl. It never goes back up, even where
// lighter looks came no faster: a display that sets the pace (a 30 Hz one, or a
// browser saving energy) looks just like a processor that cannot keep up.
class LookGovernor
{
public:
    // lightestLook is the most steps there are to take down.
    explicit LookGovernor(int lightestLook);

    // Off while a player has chosen the look: frames count for nothing and
    // there are no steps to take down. Turned back on, it starts afresh, its
    // warm-up included.
    void setEnabled(bool shouldBeEnabled);

    // The time since the frame before, which only a film being played should
    // count. Returns whether stepsDown changed.
    bool addFrame(double seconds);

    int stepsDown() const;

    // Whether the look has kept its place for several judgements in a row.
    bool hasSettled() const;

private:
    int lightest;
    bool enabled = true;
    EACPModels::Blocks::QualityGovernor governor;
    double secondsToWarmUp;
};
} // namespace CurryVSWemby
