// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"

class IngameMinimap;
class GameWorldView;
struct ScreenResizeEvent;

/// Fenster für die Minimap
class iwMinimap final : public IngameWindow
{
    /// Fenster vergrößert?
    bool extended;

private:
    void msgButtonClick(unsigned ctrl_id) override;
    void msgScreenResize(const ScreenResizeEvent& sr) override;
    /// Is there space on the screen for the large window? (With the skin of the touch UI it is larger)
    bool bigSizeFitsOnScreen() const;

public:
    iwMinimap(IngameMinimap& minimap, GameWorldView& gwv);
    void resize(const Extent& newSize) override;
};
