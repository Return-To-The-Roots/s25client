// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include <memory>
#include <optional>
#include <utility>

class Desktop;

namespace touch {

/// Touch layout of a desktop: places all of its controls for the current safe area. Layout() is a pure function of the
/// screen: it is called once per frame and after every change of the size and must give the same result every time
/// (it only moves what is not in place yet, see Place()).
class MenuPage
{
public:
    virtual ~MenuPage() = default;
    virtual void layout(Desktop& desktop) = 0;
    /// Where the desktop draws an image itself (e.g. the picture of a campaign), on the screen: the target rectangle
    /// and the rectangle the drawing is clipped to. Nothing if the page has no such place.
    virtual std::optional<std::pair<Rect, Rect>> imageRect() const { return std::nullopt; }
};

/// The page for the desktop or nullptr if it has none. Only on touch devices.
std::unique_ptr<MenuPage> createMenuPage(Desktop& desktop);
/// The page of the desktop or nullptr
MenuPage* getMenuPage(Desktop& desktop);
/// Give the desktop a page (for tests)
void setMenuPage(Desktop& desktop, std::unique_ptr<MenuPage> page);

} // namespace touch
