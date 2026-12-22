#pragma once

#include <EACPModels/EACPModels.h>

#include <string>

namespace CurryVSWemby
{
using EACPModels::Vector;

// A sound that belongs to a moment of the clip: the name of a WAV in
// Assets/Sounds without its extension.
struct SoundCue
{
    float time = 0.f;
    std::string sound;
    float volume = 1.f;
};

struct Beat
{
    std::string name;
    float start = 0.f;
};

struct ScoreChange
{
    float time = 0.f;
    int steph = 0;
    int wemby = 0;
};

// What the .glb says about its own clip, in its asset's extras, where
// Assets/src/build_scene.py writes it. Every list is in time order.
struct Story
{
    float duration = 0.f;
    Vector<Beat> beats;
    Vector<ScoreChange> score;
    Vector<SoundCue> cues;

    // -1 before the first beat.
    int beatAt(float time) const;
    ScoreChange scoreAt(float time) const;
};

// Empty lists where the extras hold no story.
Story readStory(const EACPModels::Extras& extras);

// Hands out the cues playback passes, each once.
class CueTrack
{
public:
    explicit CueTrack(Vector<SoundCue> cuesToPlay = {});

    // Plays on from time, whose own cues are still to come.
    void seek(float time);

    // The cues from the last position up to and including time. Going back
    // in time is the clip starting over: the rest of it, then its beginning.
    Vector<SoundCue> advanceTo(float time);

private:
    void collectUpTo(float time, Vector<SoundCue>& passed);

    Vector<SoundCue> cues;
    int next = 0;
    float position = 0.f;
};
} // namespace CurryVSWemby
