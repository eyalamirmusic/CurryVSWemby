#pragma once

#include "FilmLook.h"

#include <eacp/Graphics/Graphics.h>

#include <functional>
#include <memory>
#include <string>

namespace CurryVSWemby
{
using namespace eacp;

// How the film is drawn, for the settings to show.
struct ShownLook
{
    LookChoices choices;

    // Those in effect, whether chosen or the quality's.
    bool reflections = false;

    std::string drawnSize;
    std::string frameRate;
};

// EACPModels' settings overlay with the choices of this app, which the
// library's panel has no rows for: a "Settings" button in the top left corner
// of a view, opening a panel. It is a view of its own, as sharp as the display
// whatever the film is drawn at. Presses beside it go to the view behind, and
// so does the keyboard once a press on it is answered.
//
// Where eacp has no text to draw it with, nothing is on screen.
class SettingsOverlay
{
public:
    SettingsOverlay(Graphics::View& viewToCover, bool offerReflections);
    ~SettingsOverlay();

    SettingsOverlay(const SettingsOverlay&) = delete;
    SettingsOverlay& operator=(const SettingsOverlay&) = delete;

    // The player picked something. The view answers with show().
    std::function<void(const LookChoices&)> onChoose = [](const LookChoices&) {};

    // Not to be called with a frame open.
    void show(const ShownLook& look);

    void closeLists();

    // Follows the view's size and safe area.
    void layout();

private:
    struct Host;

    void panelAnsweredInput();

    Graphics::View& view;
    std::unique_ptr<Host> host;
};
} // namespace CurryVSWemby
