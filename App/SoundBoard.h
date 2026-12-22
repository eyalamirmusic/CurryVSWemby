#pragma once

#include "Story.h"

#include <MakeASound/MSampler/MSampler.h>

#include <functional>
#include <map>
#include <optional>
#include <string>

namespace CurryVSWemby
{
// Plays the story's sounds on a MakeASound mixer, the crowd's murmur looping
// under them as its music. One thread, the mixer's control thread.
class SoundBoard
{
public:
    // The WAV of a sound, by its name without the extension.
    using SoundFile =
        std::function<std::optional<EACPModels::Span<const std::uint8_t>>(
            const std::string& name)>;

    SoundBoard(MakeASound::MSampler::Mixer& mixerToUse, const SoundFile& fileOf);

    // Decodes a sound ahead of its first use; false when it has no usable file.
    bool load(const std::string& name);

    // Every cue's sound and the crowd. The names that could not be loaded.
    Vector<std::string> loadAll(const Story& story);

    void startCrowd();

    // Has the crowd as loud as it is at a moment of the clip.
    void setCrowdMoment(float clipTime);
    void play(const Vector<SoundCue>& cues);

    // Holds the crowd and cuts what is ringing, until resume().
    void pause();
    void resume();
    void silence();

    void setMuted(bool shouldBeMuted);
    bool isMuted() const { return muted; }

    static constexpr auto crowdSound = "crowd_loop";

private:
    MakeASound::MSampler::Mixer& mixer;
    SoundFile soundFile;
    std::map<std::string, MakeASound::MSampler::SamplePtr> samples;
    bool muted = false;
};

// How loud the crowd's murmur is at a moment of the clip, 1 being as usual: it
// holds its breath while the winning shot flies, and surges as it goes in.
float crowdLevelAt(float clipTime);

// Voices enough for a dunk, its landing, the crowd and what still rings.
MakeASound::MSampler::MixerOptions soundBoardMixerOptions();
} // namespace CurryVSWemby
