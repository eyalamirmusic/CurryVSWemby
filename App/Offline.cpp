#include "Offline.h"

#include "SceneView.h"

#include <MakeASound/Files/MakeASoundFiles.h>

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace CurryVSWemby
{
namespace
{
constexpr auto soundRate = 48000;

// The cues land on the display's frames in the app, so here too.
constexpr auto framesPerSecond = 60;
constexpr auto blockSize = soundRate / framesPerSecond;

// What a shot opens on is drawn this many times over before it is kept, as
// many as the traced light's average holds.
constexpr auto openingFrames = 32;

int fail(const std::string& reason)
{
    Console::print(Strings::format("CurryVSWemby: {}", reason));
    return 1;
}

float endOf(const FilmPart& part, const Story& story, const TimeWarp& warp)
{
    return part.to > part.from ? part.to : warp.playbackTimeAt(story.duration);
}

// The first step of the shot that a step is in.
int openingStep(const CameraDirector& director,
                const TimeWarp& warp,
                int step,
                float stepsPerSecond)
{
    auto shotAt = [&](int at)
    {
        auto playbackTime = static_cast<float>(at) / stepsPerSecond;
        return director.shotAt(warp.clipTimeAt(playbackTime));
    };

    auto shot = shotAt(step);

    while (step > 0 && shotAt(step - 1) == shot)
        --step;

    return step;
}

void settleOpening(SceneView& view)
{
    // The renderer jitters its first frame of all otherwise than its first
    // after a reset, so the film's opening is reset once like any cut.
    view.renderToImage(1.f);
    view.renderer.resetTemporalHistory();

    for (int i = 0; i < openingFrames; ++i)
        view.renderToImage(1.f);
}
} // namespace

int renderFilm(const FilmSettings& settings, const FilmPart& part)
{
    if (!GPU::Device::shared().isValid())
        return fail("no GPU device");

    auto result = importScene();

    if (!result.model)
        return fail(result.error);

    auto view = SceneView {std::move(*result.model)};
    view.setBounds({0.f,
                    0.f,
                    static_cast<float>(settings.width),
                    static_cast<float>(settings.height)});

    // Reduced makes do with one cascade to keep up; a film has the time.
    view.options.shadows.cascadeCount = ShadowSettings {}.cascadeCount;

    auto rate = static_cast<float>(settings.framesPerSecond);
    auto warp = TimeWarp {};
    auto end = endOf(part, view.story, warp);
    auto first = static_cast<int>(std::lround(part.from * rate));
    auto last = static_cast<int>(std::lround(end * rate));

    // The light gathers over frames as close together as the app draws them.
    // The shutter is a film frame's, across the steps it is made of.
    auto steps = std::max(framesPerSecond / settings.framesPerSecond, 1);
    auto stepRate = rate * static_cast<float>(steps);
    view.shutter = std::min(filmShutter * static_cast<float>(steps), 1.f);

    for (int step = openingStep(view.director, warp, first * steps, stepRate);
         step <= (last - 1) * steps;
         ++step)
    {
        view.showTime(warp.clipTimeAt(static_cast<float>(step) / stepRate));

        if (view.startsAfresh())
            settleOpening(view);

        auto image = view.renderToImage(1.f);
        auto frame = step / steps;

        if (!image.isValid())
            return fail(Strings::format("frame {} did not read back", frame));

        if (step % steps != 0 || frame < first)
            continue;

        image.save(settings.folder / Strings::format("frame_{:05}.png", frame));
    }

    return 0;
}

int renderSoundtrack(const FilePath& output, const FilmPart& part)
{
    using namespace MakeASound;

    auto result = importScene();

    if (!result.model)
        return fail(result.error);

    auto story = readStory(result.model->extras);
    auto mixer = MSampler::Mixer {soundBoardMixerOptions()};
    auto sounds = SoundBoard {mixer, bundledSound};

    for (const auto& name: sounds.loadAll(story))
        return fail(Strings::format("no sound \"{}\"", name));

    auto spec = ProcessSpec {};
    spec.sampleRate = soundRate;
    spec.maxBlockSize = blockSize;
    spec.layout = BusLayout::stereoOut();
    mixer.prepare(spec);

    auto sink = MakeASound::Files::FileSink {output};
    auto writer = MakeASound::Files::WavWriter {};
    auto format = MakeASound::Files::WavWriterOptions {};
    format.sampleRate = soundRate;

    if (!sink.isOpen() || !writer.open(sink, format))
        return fail(Strings::format("cannot write {}", output.str()));

    auto warp = TimeWarp {};
    auto cues = CueTrack {story.cues};
    auto block = Buffer {2, blockSize};
    auto end = endOf(part, story, warp);
    auto first = static_cast<int>(std::lround(part.from * framesPerSecond));
    auto last = static_cast<int>(std::ceil(end * framesPerSecond));
    auto peak = 0.f;
    auto played = 0;
    sounds.startCrowd();

    for (int i = 0; i < last; ++i)
    {
        auto clipTime = warp.clipTimeAt(static_cast<float>(i) / framesPerSecond);
        auto passed = cues.advanceTo(clipTime);
        sounds.setCrowdMoment(clipTime);
        sounds.play(passed);
        mixer.render(block);

        if (i < first)
            continue;

        played += passed.size();

        auto channels = std::array<const float*, 2> {block.getChannelPointer(0),
                                                     block.getChannelPointer(1)};

        for (const auto* channel: channels)
            for (int k = 0; k < blockSize; ++k)
                peak = std::max(peak, std::abs(channel[k]));

        if (!writer.write(channels.data(), blockSize))
            return fail("the soundtrack could not be written");
    }

    if (!writer.finish() || !sink.close())
        return fail("the soundtrack could not be finished");

    Console::print(Strings::format(
        "CurryVSWemby: {}, {} cues, peak {:.2f}", output.str(), played, peak));
    return 0;
}
} // namespace CurryVSWemby
