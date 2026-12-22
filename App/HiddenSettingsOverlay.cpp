#include "SettingsOverlay.h"

namespace CurryVSWemby
{
struct SettingsOverlay::Host
{
};

SettingsOverlay::SettingsOverlay(Graphics::View& viewToCover, bool)
    : view(viewToCover)
{
}

SettingsOverlay::~SettingsOverlay() = default;

void SettingsOverlay::show(const ShownLook&) {}

void SettingsOverlay::closeLists() {}

void SettingsOverlay::layout() {}

void SettingsOverlay::panelAnsweredInput() {}
} // namespace CurryVSWemby
