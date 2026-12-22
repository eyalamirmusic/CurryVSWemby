#pragma once

#include "SettingsOverlay.h"

#include <eacp/UI/UI.h>

namespace CurryVSWemby
{
// A "Settings" button and, while open, the panel under it: the quality, the
// resolution and, where the device can trace them, the reflections, then the
// size drawn and the frames a second.
class SettingsPanel final : public UI::Component
{
public:
    explicit SettingsPanel(bool offerReflections);

    std::function<void(const LookChoices&)> onChoose = [](const LookChoices&) {};

    // Repaints what differs from the last look shown, and nothing else.
    void show(const ShownLook& look);

    void setOpen(bool shouldBeOpen);
    bool isOpen() const;

    // With one of the lists down, which needs room below the panel.
    bool isChoosing() const;
    void closeLists();

    Graphics::Point getWantedSize() const;

    // Where a press belongs to the panel rather than to the view behind it.
    bool covers(Graphics::Point point) const;

    void paint(UI::Graphics& g) override;
    void resized() override;

private:
    void choose(const LookChoices& choices);
    void showRows();
    Graphics::Rect getBodyBounds() const;

    LookChoices choices;
    bool offersReflections;
    bool open = false;

    UI::Button button {"Settings"};
    UI::Label qualityName {"Quality"};
    UI::ComboBox qualities;
    UI::Label resolutionName {"Resolution"};
    UI::ComboBox resolutions;
    UI::Checkbox reflections {"Reflections"};
    UI::Label drawnSize;
    UI::Label frameRate;
};
} // namespace CurryVSWemby
