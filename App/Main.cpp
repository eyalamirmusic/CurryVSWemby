#include "Offline.h"
#include "SceneView.h"

#include <eacp/Core/App/Args.h>

int main(int argc, char** argv)
{
    auto film = CurryVSWemby::FilmSettings {};
    auto part = CurryVSWemby::FilmPart {};
    auto soundtrack = eacp::FilePath {};

    auto cli = eacp::Args::Parser {"CurryVSWemby",
                                   "A brick-built one-on-one, won from half court."};
    cli.option("--film",
               film.folder,
               "draw the film's frames as PNGs into this folder and exit");
    cli.option("--fps", film.framesPerSecond, "frames a second for --film (30)")
        .atLeast(1);
    cli.option("--from",
               part.from,
               "where --film or --soundtrack starts, in seconds of playback");
    cli.option(
        "--to", part.to, "where they end, in seconds of playback (the film's end)");
    cli.option("--width", film.width, "the width of a --film frame (1280)")
        .atLeast(1);
    cli.option("--height", film.height, "the height of a --film frame (720)")
        .atLeast(1);
    cli.option("--soundtrack", soundtrack, "mix the sound into this WAV and exit");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    if (!film.folder.empty())
        return CurryVSWemby::renderFilm(film, part);

    if (!soundtrack.empty())
        return CurryVSWemby::renderSoundtrack(soundtrack, part);

    auto options = eacp::Graphics::WindowOptions {.title = "Curry VS Wemby",
                                                  .width = 1280,
                                                  .height = 720,
                                                  .minWidth = 480,
                                                  .minHeight = 270};

    return eacp::Graphics::runWindowedApp<CurryVSWemby::PlayerView>(options);
}
