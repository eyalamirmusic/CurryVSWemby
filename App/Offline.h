#pragma once

#include <eacp/Core/Utils/FilePath.h>

namespace CurryVSWemby
{
// The part of the film to make, in seconds of playback: the slow motion counts
// for as long as it takes to watch. The same part of the film and of its
// soundtrack fit each other.
struct FilmPart
{
    float from = 0.f;

    // The film's end when not above from.
    float to = 0.f;
};

struct FilmSettings
{
    // A folder that exists; frames are frame_00000.png and on, counted from
    // the film's start whatever part of it is drawn.
    eacp::FilePath folder;
    int framesPerSecond = 30;
    int width = 1280;
    int height = 720;
};

// Draws the film's frames with the directed camera, opening no window. A frame
// looks the same wherever the film starts: it is drawn after its whole shot.
int renderFilm(const FilmSettings& settings, const FilmPart& part);

// Mixes the soundtrack with the app's own sound board into a stereo WAV,
// opening no audio device. A part starts with what still rings from before it.
int renderSoundtrack(const eacp::FilePath& output, const FilmPart& part);
} // namespace CurryVSWemby
