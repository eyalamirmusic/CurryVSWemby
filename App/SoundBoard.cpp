#include "SoundBoard.h"

namespace CurryVSWemby
{
namespace
{
constexpr auto masterVolume = 0.7f;
constexpr auto crowdVolume = 0.55f;
} // namespace

MakeASound::MSampler::MixerOptions soundBoardMixerOptions()
{
    auto options = MakeASound::MSampler::MixerOptions {};
    options.numSoundVoices = 24;
    return options;
}

SoundBoard::SoundBoard(MakeASound::MSampler::Mixer& mixerToUse,
                       const SoundFile& fileOf)
    : mixer(mixerToUse)
    , soundFile(fileOf)
{
    mixer.setMasterVolume(masterVolume);
    mixer.setMusicVolume(crowdVolume);
}

bool SoundBoard::load(const std::string& name)
{
    if (samples.contains(name))
        return true;

    auto bytes = soundFile(name);

    if (!bytes)
        return false;

    auto sample = MakeASound::MSampler::loadWav(bytes->data(), bytes->size());

    if (!sample)
        return false;

    samples[name] = sample;
    return true;
}

Vector<std::string> SoundBoard::loadAll(const Story& story)
{
    auto missing = Vector<std::string> {};

    auto loadOrReport = [&](const std::string& name)
    {
        if (!load(name) && !missing.contains(name))
            missing.add(name);
    };

    loadOrReport(crowdSound);

    for (const auto& cue: story.cues)
        loadOrReport(cue.sound);

    return missing;
}

void SoundBoard::startCrowd()
{
    if (auto crowd = samples.find(crowdSound); crowd != samples.end())
        mixer.playMusic(crowd->second);
}

void SoundBoard::play(const Vector<SoundCue>& cues)
{
    for (const auto& cue: cues)
        if (auto found = samples.find(cue.sound); found != samples.end())
            mixer.play(found->second, cue.volume);
}

void SoundBoard::pause()
{
    mixer.pauseMusic();
    mixer.stopAllSounds();
}

void SoundBoard::resume()
{
    mixer.resumeMusic();
}

void SoundBoard::silence()
{
    mixer.stopAllSounds();
}

void SoundBoard::setMuted(bool shouldBeMuted)
{
    muted = shouldBeMuted;
    mixer.setMasterVolume(muted ? 0.f : masterVolume);
}
} // namespace CurryVSWemby
