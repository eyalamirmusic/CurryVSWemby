#pragma once

namespace CurryVSWemby
{
// Counts the frames a second for a person to read: twice a second, the average
// of about the last second.
class FrameMeter
{
public:
    // The time since the frame before. Returns whether there is a new count.
    bool addFrame(double seconds);

    // 0 before the first count.
    int framesPerSecond() const;

private:
    struct Window
    {
        double seconds = 0.0;
        int frames = 0;
    };

    Window current;
    Window previous;
    int count = 0;
};
} // namespace CurryVSWemby
