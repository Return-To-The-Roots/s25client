// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlobalGameSettings.h"
#include "Loader.h"
#include "addons/const_addons.h"
#include "ingameWindows/IngameWindow.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "touch/PauseButton.h"
#include "touch/SpeedButton.h"
#include "touch/TouchUi.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include <mygettext/mygettext.h>

namespace touch {

namespace {
    // Positions in the classic layout of iwMainMenu: the row with the scroll (diplomacy) is at y 166
    constexpr int scrollRowY = 166;
    constexpr int secondRowY = 214;
    constexpr unsigned secondRowHeight = 48;
    constexpr unsigned tileSizeX = 53, tileSizeY = 44;
    enum
    {
        // Behind the IDs of iwMainMenu
        ID_btPause = 14,
        ID_btSpeed
    };
    // IDs of iwMainMenu that move
    constexpr unsigned idBuildOrder = 10, idDiplomacy = 11, idEconomy = 12;

    /// The building sequence and the economic progress (rarely there) move into a row of their own
    bool hasSecondRow(const GameWorldView& gwv)
    {
        const GameWorldBase& world = gwv.getWorld();
        return world.getGGS().isEnabled(AddonId::CUSTOM_BUILD_SEQUENCE) || world.getEconHandler();
    }
} // namespace

unsigned mainMenuRowHeight(const GameWorldView& gwv)
{
    return isTouchDevice() && hasSecondRow(gwv) ? secondRowHeight : 0u;
}

DrawPoint mainMenuButtonPos(const unsigned ctrlId, const DrawPoint& classicPos)
{
    if(!isTouchDevice())
        return classicPos;
    // Pause and speed take the places right of the scroll, so the scroll moves to the left
    switch(ctrlId)
    {
        case idDiplomacy: return DrawPoint(12, scrollRowY);
        case idBuildOrder: return DrawPoint(12, secondRowY);
        case idEconomy: return DrawPoint(68, secondRowY);
    }
    return classicPos;
}

void addMainMenuRow(IngameWindow& wnd, GameWorldView& gwv)
{
    if(!isTouchDevice())
        return;
    // Same restriction as for the keyboard shortcuts
    const bool canChangeSpeed = GAMECLIENT.isReplayModeOn() || gwv.getWorld().isSinglePlayer();
    const Extent tileSize(tileSizeX, tileSizeY);
    DrawPoint tilePos(68, scrollRowY);
    wnd.addCtrl(
      std::make_unique<PauseButton>(&wnd, unsigned(ID_btPause), tilePos, tileSize, TextureColor::Grey, _("Pause")));
    if(canChangeSpeed)
    {
        tilePos.x += 56;
        // Zoom 1: the skin sets the zoom when the window is shown
        auto speed = std::make_unique<SpeedButton>(&wnd, unsigned(ID_btSpeed), tilePos, tileSize, TextureColor::Grey,
                                                   LOADER.getImageN("io", 164), _("Game speed"), 1.f);
        speed->setFitInside(true);
        wnd.addCtrl(std::move(speed));
    }
}

bool handleMainMenuButton(unsigned ctrlId, GameWorldView&)
{
    switch(ctrlId)
    {
        case ID_btPause: GAMECLIENT.togglePause(); return true;
        // One step faster, after the fastest speed back to the slowest
        case ID_btSpeed: GAMECLIENT.increaseSpeed(true); return true;
    }
    return false;
}

} // namespace touch
