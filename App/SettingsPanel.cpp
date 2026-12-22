#include "SettingsPanel.h"

#include <algorithm>

namespace CurryVSWemby
{
using EACPModels::Render::renderResolutionChoices;

namespace
{
constexpr auto buttonWidth = 84.f;
constexpr auto bodyWidth = 236.f;
constexpr auto bodyGap = 6.f;
constexpr auto padding = 12.f;
constexpr auto nameWidth = 84.f;
constexpr auto readoutHeight = 20.f;
constexpr auto frameRateWidth = 58.f;
constexpr auto rowGap = 6.f;
constexpr auto bodyCorner = 8.f;
constexpr auto popupRowHeight = 30.f;
constexpr auto popupMargin = 12.f;
constexpr auto bodyColour = Graphics::Color {0.08f, 0.09f, 0.12f, 0.86f};

float controlHeight()
{
    return Graphics::primaryPointerIsTouch() ? 44.f : 28.f;
}

// Where a list ends when it opens downwards.
float popupBottom(const UI::ComboBox& box)
{
    return box.getBounds().bottom()
           + static_cast<float>(box.getNumItems()) * popupRowHeight + popupMargin;
}

int resolutionIndex(const std::optional<float>& scale)
{
    const auto& listed = renderResolutionChoices();

    for (auto index = 0; index < listed.size(); ++index)
        if (listed[index].scale == scale)
            return index;

    return -1;
}

void setTextIfChanged(UI::Label& label, const std::string& text)
{
    if (label.getText() != text)
        label.setText(text);
}
} // namespace

SettingsPanel::SettingsPanel(bool offerReflections)
    : offersReflections(offerReflections)
{
    // In LookQuality's order.
    for (const auto* name: {"Auto", "Low", "Medium", "High"})
        qualities.addItem(name);

    for (const auto& choice: renderResolutionChoices())
        resolutions.addItem(choice.name);

    button.onClick = [this] { setOpen(!open); };
    qualities.onChange = [this](int index)
    { choose(withQuality(choices, static_cast<LookQuality>(index))); };
    resolutions.onChange = [this](int index)
    {
        auto chosen = choices;
        chosen.renderScale = renderResolutionChoices()[index].scale;
        choose(chosen);
    };
    reflections.onChange = [this](bool on)
    {
        auto chosen = choices;
        chosen.reflections = on;
        choose(chosen);
    };

    drawnSize.setThemeColour(UI::ThemeKeys::dimText);
    frameRate.setThemeColour(UI::ThemeKeys::dimText);
    frameRate.setJustification(UI::Justification::Right);

    addChildren({button,
                 qualityName,
                 qualities,
                 resolutionName,
                 resolutions,
                 reflections,
                 drawnSize,
                 frameRate});
    showRows();
    show({});
}

void SettingsPanel::choose(const LookChoices& chosen)
{
    choices = chosen;
    onChoose(choices);
}

void SettingsPanel::show(const ShownLook& look)
{
    choices = look.choices;
    qualities.setSelectedIndex(static_cast<int>(choices.quality));
    resolutions.setSelectedIndex(resolutionIndex(choices.renderScale));
    reflections.setChecked(look.reflections);
    setTextIfChanged(drawnSize, look.drawnSize);
    setTextIfChanged(frameRate, look.frameRate);
}

void SettingsPanel::showRows()
{
    for (auto* row: std::initializer_list<UI::Component*> {&qualityName,
                                                           &qualities,
                                                           &resolutionName,
                                                           &resolutions,
                                                           &drawnSize,
                                                           &frameRate})
        row->setVisible(open);

    reflections.setVisible(open && offersReflections);
}

void SettingsPanel::setOpen(bool shouldBeOpen)
{
    if (open == shouldBeOpen)
        return;

    open = shouldBeOpen;
    closeLists();
    showRows();
    repaint();
}

bool SettingsPanel::isOpen() const
{
    return open;
}

bool SettingsPanel::isChoosing() const
{
    return qualities.isPopupOpen() || resolutions.isPopupOpen();
}

void SettingsPanel::closeLists()
{
    qualities.hidePopup();
    resolutions.hidePopup();
}

Graphics::Rect SettingsPanel::getBodyBounds() const
{
    if (!open)
        return {};

    auto rows = offersReflections ? 3.f : 2.f;
    auto height =
        padding * 2.f + rows * (controlHeight() + rowGap) + readoutHeight;
    return {0.f, controlHeight() + bodyGap, bodyWidth, height};
}

Graphics::Point SettingsPanel::getWantedSize() const
{
    if (!open)
        return {buttonWidth, controlHeight()};

    auto bottom = getBodyBounds().bottom();

    for (const auto* box: {&qualities, &resolutions})
        if (box->isPopupOpen())
            bottom = std::max(bottom, popupBottom(*box));

    return {bodyWidth, bottom};
}

bool SettingsPanel::covers(Graphics::Point point) const
{
    return isChoosing() || button.getBounds().contains(point)
           || (open && getBodyBounds().contains(point));
}

void SettingsPanel::paint(UI::Graphics& g)
{
    if (!open)
        return;

    auto body = getBodyBounds();
    g.setColour(bodyColour);
    g.fillRoundedRect(body, bodyCorner);
    g.setColour(getHostTheme().get(UI::ThemeKeys::outline));
    g.drawRoundedRect(body, bodyCorner);
}

void SettingsPanel::resized()
{
    auto rowHeight = controlHeight();
    auto width = bodyWidth - padding * 2.f;
    auto y = rowHeight + bodyGap + padding;

    button.setBounds({0.f, 0.f, buttonWidth, rowHeight});

    auto placeChoice = [&](UI::Label& name, UI::ComboBox& box)
    {
        name.setBounds({padding, y, nameWidth, rowHeight});
        box.setBounds({padding + nameWidth, y, width - nameWidth, rowHeight});

        // An open list is laid out in the panel, whose size may have changed
        // where the box's has not.
        box.resized();
        y += rowHeight + rowGap;
    };

    placeChoice(qualityName, qualities);
    placeChoice(resolutionName, resolutions);

    if (offersReflections)
    {
        reflections.setBounds({padding, y, width, rowHeight});
        y += rowHeight + rowGap;
    }

    drawnSize.setBounds({padding, y, width - frameRateWidth, readoutHeight});
    frameRate.setBounds(
        {padding + width - frameRateWidth, y, frameRateWidth, readoutHeight});
}
} // namespace CurryVSWemby
