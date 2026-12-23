#pragma once

#include "WarmUpProgress.h"

#include <EACPModelsRender/EACPModelsRender.h>

#include <eacp/Core/Utils/Time.h>
#include <eacp/GPU/GPU.h>

#include <functional>
#include <optional>

namespace CurryVSWemby
{
using namespace eacp;

// Has the pipelines a look needs built in the background, where eacp can (the
// web): it draws moments of the story offscreen with a renderer of its own,
// whose draws are skipped until their pipelines are there. The device keeps
// the pipelines, so the renderer that is shown finds them. That one has to stay
// out of it: what it bakes once would be baked with draws missing.
class PipelineWarmUp
{
public:
    // Draws a moment, in clip time, exactly as it will be shown, with nothing
    // culled.
    using DrawMoment = std::function<void(
        EACPModels::Render::Renderer& renderer, GPU::Frame& frame, float moment)>;

    PipelineWarmUp(EACPModels::Vector<float> momentsToDraw,
                   EACPModels::Render::EnvironmentLighting environment);

    // Draws the next moment, into a smaller picture than the frame's own,
    // which is left empty. No pass may be open.
    void step(GPU::Frame& frame, const DrawMoment& draw);

    // Measures the progress anew, for the moments to be drawn in another look.
    void restart();

    const WarmUpProgress& getProgress() const;

private:
    const GPU::Texture& pictureFor(const GPU::Frame& frame);

    EACPModels::Vector<float> moments;
    int next = 0;
    EACPModels::Render::Renderer renderer;
    std::optional<GPU::Texture> picture;
    WarmUpProgress progress;
    Time::Instant lastStep = Time::Instant::now();
};
} // namespace CurryVSWemby
