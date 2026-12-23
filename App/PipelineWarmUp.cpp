#include "PipelineWarmUp.h"

#include <algorithm>
#include <utility>

namespace CurryVSWemby
{
namespace
{
constexpr auto pictureShare = 0.25f;

// Enough for every level of the bloom.
constexpr auto shortestSide = 256;

int shrunkSide(float side)
{
    auto whole = static_cast<int>(side);
    return std::clamp(static_cast<int>(side * pictureShare),
                      std::min(shortestSide, whole),
                      whole);
}
} // namespace

PipelineWarmUp::PipelineWarmUp(EACPModels::Vector<float> momentsToDraw,
                               EACPModels::Render::EnvironmentLighting environment)
    : moments(std::move(momentsToDraw))
    , progress(moments.size())
{
    renderer.setEnvironment(std::move(environment));
}

void PipelineWarmUp::restart()
{
    progress = WarmUpProgress {moments.size()};
    lastStep = Time::Instant::now();
}

// A pipeline is made for its target's format, whatever the size.
const GPU::Texture& PipelineWarmUp::pictureFor(const GPU::Frame& frame)
{
    auto size = frame.pixelSize();
    auto width = shrunkSide(size.x);
    auto height = shrunkSide(size.y);
    auto format = frame.drawableFormat();

    if (picture.has_value() && picture->width() == width
        && picture->height() == height && picture->format() == format)
        return *picture;

    auto descriptor = GPU::TextureDescriptor {};
    descriptor.width = width;
    descriptor.height = height;
    descriptor.format = format;
    descriptor.renderTarget = true;
    picture = GPU::Device::shared().makeTexture(descriptor);
    return *picture;
}

void PipelineWarmUp::step(GPU::Frame& frame, const DrawMoment& draw)
{
    auto& device = GPU::Device::shared();

    if (!moments.empty())
    {
        const auto& target = pictureFor(frame);
        auto redirect = GPU::Frame::Redirect {frame, target, frame.backingScale()};
        auto scope = GPU::AsyncPipelines::Scope {device};
        draw(renderer, frame, moments[next]);
        next = (next + 1) % moments.size();
    }

    auto now = Time::Instant::now();
    auto sinceLast = (now - std::exchange(lastStep, now)).seconds();
    auto stats = GPU::AsyncPipelines::stats(device);
    progress.addStep(stats.requested, stats.requested - stats.pending(), sinceLast);
}

const WarmUpProgress& PipelineWarmUp::getProgress() const
{
    return progress;
}
} // namespace CurryVSWemby
