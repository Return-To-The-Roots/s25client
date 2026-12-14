// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Desktop.h"
#include "gameTypes/TextureColor.h"
#include <string>
#include <utility>
#include <vector>

class ctrlButton;
class glArchivItem_Bitmap;

/// Base class for all the desktops making up the menus
/// Adds the basic background logo and title and version texts at the bottom
class dskMenuBase : public Desktop
{
public:
    /// Create using the basic menu background
    dskMenuBase();
    /// Create using the specified background
    dskMenuBase(glArchivItem_Bitmap* background);

    enum ControlIds
    {
        ID_txtVersion,
        ID_txtURL,
        ID_txtCopyright,
        /// First free ID to use for own controls
        ID_FIRST_FREE
    };

    /// Were buttons added by AddMenuButton? (They keep their own layout)
    bool hasMenuButtons() const { return !menuButtons_.empty(); }
    /// The buttons added by AddMenuButton: (id, y in the 800x600 design) from top to bottom
    const std::vector<std::pair<unsigned, int>>& getMenuButtons() const { return menuButtons_; }

protected:
    /// Add a button to the vertical button list of the main menus (made for 800x600 with 22 pixel high buttons
    /// starting at y=180). The buttons are placed by the touch UI if it is built
    ctrlButton* addMenuButton(unsigned id, int y, TextureColor tc, const std::string& text);

    void msgScreenResize(const ScreenResizeEvent& sr) override;

private:
    void addBottomTexts();

    /// Buttons added by AddMenuButton with their y position in the 800x600 design
    std::vector<std::pair<unsigned, int>> menuButtons_;
};
