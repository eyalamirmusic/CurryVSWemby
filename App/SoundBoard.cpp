#include "SoundBoard.h"

#include <algorithm>
#include <array>

namespace CurryVSWemby
{
namespace
{
constexpr auto masterVolume = 0.7f;
constexpr auto crowdVolume = 0.55f;

struct CrowdLevel
{
    float clipTime = 0.f;
    float level = 1.f;
};

// The winning shot leaves the hands at 53 and is in the net at 55.7.
constexpr auto crowdLevels = std::array {CrowdLevel {53.f, 1.f},
                                         CrowdLevel {53.8f, 0.3f},
                                         CrowdLevel {55.68f, 0.3f},
                                         CrowdLevel {55.85f, 1.6f},
                                         CrowdLevel {57.5f, 1.6f},
                                         CrowdLevel {59.5f, 1.f}};
} // namespace

float crowdLevelAt(float clipTime)
{
    auto before = crowdLevels.front();

    for (const auto& after: crowdLevels)
    {
        if (clipTime < after.clipTime)
        {
            auto length = std::max(after.clipTime - before.clipTime, 0.001f);
            auto x = std::clamp((clipTime - before.clipTime) / length, 0.f, 1.f);
            auto amount = x * x * (3.f - 2.f * x);
            return before.level + (after.level - before.level) * amount;
        }

        before = after;
    }

    return before.level;
}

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

void SoundBoard::setCrowdMoment(float clipTime)
{
    if (auto volume = crowdVolume * crowdLevelAt(clipTime);
        volume != mixer.getMusicVolume())
        mixer.setMusicVolume(volume);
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
