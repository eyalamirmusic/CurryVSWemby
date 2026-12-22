#pragma once

#include <eacp/Core/Utils/FilePath.h>

namespace CurryVSWemby
{
struct FilmSettings
{
    // A folder that exists; frames are frame_00000.png and on.
    eacp::FilePath folder;
    int framesPerSecond = 30;
    float from = 0.f;

    // The clip's end when not above from.
    float to = 0.f;
    int width = 1280;
    int height = 720;
};

// Draws the film's frames with the directed camera, opening no window.
int renderFilm(const FilmSettings& settings);

// Mixes the whole soundtrack with the app's own sound board into a stereo WAV,
// opening no audio device.
int renderSoundtrack(const eacp::FilePath& output);
} // namespace CurryVSWemby
