#include "SettingsOverlay.h"

#include "SettingsPanel.h"

#include <algorithm>

namespace CurryVSWemby
{
namespace
{
constexpr auto margin = 12.f;

// The closed button lets the film through; the open panel's controls and its
// lists have to cover what is under them.
UI::Theme overlayTheme(bool open)
{
    auto theme = UI::Theme {};
    theme.set(UI::ThemeKeys::panel, {0.16f, 0.17f, 0.21f, open ? 1.f : 0.5f});
    theme.set(UI::ThemeKeys::outline, {1.f, 1.f, 1.f, 0.2f});
    theme.set(UI::ThemeKeys::dimText, {0.74f, 0.77f, 0.83f, 1.f});
    return theme;
}
} // namespace

struct SettingsOverlay::Host final : UI::HostFor<SettingsPanel>
{
    explicit Host(bool offerReflections)
        : HostFor(UI::HostOptions {.background = Graphics::Color::transparent()},
                  offerReflections)
    {
        setTransparent(true);
        setRespectsSafeArea(false);
        setAcceptsFileDrops(false);
        setTheme(overlayTheme(false));
    }

    Graphics::View* hitTest(const Graphics::Point& point) override
    {
        return root.covers(point) ? HostFor::hitTest(point) : nullptr;
    }

    void mouseDown(const Graphics::MouseEvent& event) override
    {
        HostFor::mouseDown(event);
        onPanelInput();
    }

    void mouseUp(const Graphics::MouseEvent& event) override
    {
        HostFor::mouseUp(event);
        onPanelInput();
    }

    void keyDown(const Graphics::KeyEvent& event) override
    {
        HostFor::keyDown(event);
        onPanelInput();
    }

    void safeAreaInsetsChanged() override
    {
        HostFor::safeAreaInsetsChanged();
        onPlaceChange();
    }

    std::function<void()> onPanelInput = [] {};
    std::function<void()> onPlaceChange = [] {};
    bool themedOpen = false;
};

SettingsOverlay::SettingsOverlay(Graphics::View& viewToCover, bool offerReflections)
    : view(viewToCover)
    , host(std::make_unique<Host>(offerReflections))
{
    host->root.onChoose = [this](const LookChoices& choices) { onChoose(choices); };
    host->onPanelInput = [this] { panelAnsweredInput(); };
    host->onPlaceChange = [this] { layout(); };
    view.addSubview(*host);
    layout();
}

SettingsOverlay::~SettingsOverlay() = default;

void SettingsOverlay::show(const ShownLook& look)
{
    host->root.show(look);
}

void SettingsOverlay::closeLists()
{
    if (!host->root.isChoosing())
        return;

    host->root.closeLists();
    layout();
}

void SettingsOverlay::panelAnsweredInput()
{
    layout();

    if (host->root.isChoosing())
        return;

    host->setFocusedComponent(nullptr);
    view.focus();
}

void SettingsOverlay::layout()
{
    auto isOpen = host->root.isOpen();

    if (host->themedOpen != isOpen)
    {
        host->themedOpen = isOpen;
        host->setTheme(overlayTheme(isOpen));
    }

    auto area = view.getLocalBounds();
    auto insets = view.getSafeAreaInsets();
    auto wanted = host->root.getWantedSize();
    auto left = insets.left + margin;
    auto top = insets.top + margin;
    auto bounds =
        Graphics::Rect {left,
                        top,
                        std::clamp(area.w - insets.right - left, 0.f, wanted.x),
                        std::clamp(area.h - insets.bottom - top, 0.f, wanted.y)};

    if (bounds == host->getBounds())
        return;

    // The platform's own resize can come a layout pass later, and a list needs
    // its room at once.
    host->setBounds(bounds);
    host->resized();
}
} // namespace CurryVSWemby
