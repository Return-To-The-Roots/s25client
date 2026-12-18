// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include <array>

class Window;

namespace touch {

/// Sizes in the window with the addon settings. The default values are those of the desktop
struct AddonsMetrics
{
    unsigned windowWidth = 700;
    unsigned windowHeight = 530;
    /// Height of the line of an addon
    unsigned lineHeight = 30;
    unsigned controlHeight = 22;
    /// Heading with the title of the window (touch devices only, where the window has no title bar): center of its
    /// upper edge
    bool showTitle = false;
    DrawPoint titlePos{350, 0};
    /// Position and size of the buttons for the categories
    unsigned categoryWidth = 120;
    std::array<DrawPoint, 5> categoryPos{{{20, 50}, {150, 50}, {290, 50}, {430, 50}, {560, 50}}};
    /// Top of the list of addons and the space below it for the rows of buttons
    int listTop = 90;
    unsigned bottomSpace = 80;
    /// The scrolling list on touch devices (with its scrollbar on the right) and the width of one addon line in it
    DrawPoint listPos{0, 90};
    Extent listSize{680, 360};
    /// Margin of the rows left and right in the list (the same on both sides, holds the scrollbar) and the width of
    /// one addon line in it (the list without the two margins)
    unsigned listInset = 0;
    unsigned rowWidth = 660;
    /// Size and positions of Save, Load, Default, Apply and Abort
    unsigned footerWidth = 200;
    std::array<DrawPoint, 5> footerPos{{{20, 460}, {250, 460}, {480, 460}, {20, 490}, {250, 490}}};
    /// Narrow screens put the name above the value, so a line needs two rows
    bool compactRows = false;
};

#ifdef RTTR_TOUCH_UI

/// Touch devices: The window covers the whole screen without a frame. Its controls are at least as high as a finger
/// needs and stay out of the parts covered by the notch, the Dynamic Island and the home indicator; on a large screen
/// they are in a column in the middle. hasPresetButtons is false when the window has no Save/Load/Default buttons and
/// only Abort is shown.
AddonsMetrics getAddonsMetrics(bool hasPresetButtons = true);
/// Place the controls of one addon in its line. The viewport width is the part of the window the list can use.
void layoutAddonRow(Window& row, const AddonsMetrics& metrics, unsigned viewportWidth);

#else

inline AddonsMetrics getAddonsMetrics(bool = true)
{
    return AddonsMetrics{};
}
inline void layoutAddonRow(Window&, const AddonsMetrics&, unsigned) {}

#endif

} // namespace touch
