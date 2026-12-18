// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/MenuPage.h"
#include "touch/PageTools.h"
#include <utility>
#include <vector>

class Desktop;
class dskMenuBase;

namespace touch {

class ZoomedImage;

/// Touch page of the menus with a list of buttons below the logo (main menu, single player, multiplayer, direct IP).
/// The block of buttons is left aligned on large screens and centered on narrow ones. The logo gets smaller (in steps
/// that keep it sharp) or moves next to the buttons if the height is short, and as the last resort the buttons scroll.
/// Where the screen is wide enough for a column of buttons left of the ship in the background (landscape phones, small
/// windows) the logo and the buttons stay in that column (left aligned, tighter spacing) and the ship stays free,
/// see MenuShipLeftEdge.
class MenuButtonsPage : public MenuPage
{
public:
    /// buttons: (id, y in the 800x600 design) from top to bottom
    MenuButtonsPage(dskMenuBase& menu, std::vector<std::pair<unsigned, int>> buttons);
    void layout(Desktop& desktop) override;

private:
    dskMenuBase& menu_;
    std::vector<std::pair<unsigned, int>> buttons_;
    PageBody body_;
    /// Replaces the classic logo image (hidden), nullptr if the menu has no logo
    ZoomedImage* logo_ = nullptr;
};

} // namespace touch
