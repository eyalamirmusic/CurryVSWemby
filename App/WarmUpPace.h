#pragma once

namespace CurryVSWemby
{
// Spreads the drawing of a warm-up over the frames of a film that plays, and
// tells which of those frames it slowed.
class WarmUpPace
{
public:
    // The time since the frame before.
    void addFrame(double seconds);

    // Whether this frame has time for a moment of the warm-up. It is urgent
    // when a player waits for it. While pipelines are being built, there is
    // little new to draw.
    bool isDue(bool isUrgent, bool isBuilding) const;

    // This frame draws one.
    void stepDrawn();

    // Whether the time last added says more about the warm-up than about the
    // film.
    bool wasDisturbed(bool isBuilding) const;

private:
    int framesSinceStep = 1000;
    double secondsSinceStep = 0.0;
};
} // namespace CurryVSWemby
