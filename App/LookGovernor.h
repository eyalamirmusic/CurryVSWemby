#pragma once

#include <EACPModelsBlocks/Quality/QualityGovernor.h>

namespace CurryVSWemby
{
// Takes the look down a step whenever live frames keep coming too slowly, and
// straight to the lightest where they crawl. It never goes back up, but for
// one case: when even the lightest look came no faster, the display sets the
// pace (a 30 Hz one, or a browser saving energy) and not the drawing, so the
// whole look comes back for good.
class LookGovernor
{
public:
    // lightestLook is the most steps there are to take down.
    explicit LookGovernor(int lightestLook);

    // The time since the frame before, which only a film being played should
    // count. Returns whether stepsDown changed.
    bool addFrame(double seconds);

    int stepsDown() const;

private:
    struct Pace
    {
        void add(double milliseconds);
        double average() const;

        double total = 0.0;
        int frames = 0;
    };

    void finishStep();
    bool displaySetsThePace() const;

    EACPModels::Blocks::QualityGovernor governor;
    double secondsToWarmUp;
    bool holdsWholeLook = false;

    // The frames since the last step, and the quickest and slowest averages
    // of the steps before.
    Pace pace;
    double quickest;
    double slowest = 0.0;
};
} // namespace CurryVSWemby
