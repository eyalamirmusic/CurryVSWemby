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

int fail(const std::string& reason)
{
    Console::print(Strings::format("CurryVSWemby: {}", reason));
    return 1;
}
} // namespace

int renderFilm(const FilmSettings& settings)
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

    auto rate = static_cast<float>(settings.framesPerSecond);
    auto end = settings.to > settings.from ? settings.to : view.story.duration;
    auto first = static_cast<int>(std::lround(settings.from * rate));
    auto last = static_cast<int>(std::lround(end * rate));

    for (int frame = first; frame < last; ++frame)
    {
        view.showTime(static_cast<float>(frame) / rate);
        auto image = view.renderToImage(1.f);

        if (!image.isValid())
            return fail(Strings::format("frame {} did not read back", frame));

        image.save(settings.folder / Strings::format("frame_{:05}.png", frame));
    }

    return 0;
}

int renderSoundtrack(const FilePath& output)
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

    auto cues = CueTrack {story.cues};
    auto block = Buffer {2, blockSize};
    auto blocks = static_cast<int>(std::ceil(story.duration * framesPerSecond));
    auto peak = 0.f;
    sounds.startCrowd();

    for (int i = 0; i < blocks; ++i)
    {
        sounds.play(cues.advanceTo(static_cast<float>(i) / framesPerSecond));
        mixer.render(block);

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

    Console::print(Strings::format("CurryVSWemby: {}, {} cues, peak {:.2f}",
                                   output.str(),
                                   story.cues.size(),
                                   peak));
    return 0;
}
} // namespace CurryVSWemby
