// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/MenuPage.h"
#include "desktops/Desktop.h"
#include "desktops/dskCampaignMissionSelection.h"
#include "desktops/dskCampaignSelection.h"
#include "desktops/dskCredits.h"
#include "desktops/dskDirectIP.h"
#include "desktops/dskGameLobby.h"
#include "desktops/dskIntro.h"
#include "desktops/dskLAN.h"
#include "desktops/dskLobby.h"
#include "desktops/dskMenuBase.h"
#include "desktops/dskSelectMap.h"
#include "touch/CampaignMissionPage.h"
#include "touch/CampaignSelectionPage.h"
#include "touch/CreditsPage.h"
#include "touch/IntroPage.h"
#include "touch/LanPage.h"
#include "touch/LobbyPage.h"
#include "touch/MenuButtonsPage.h"
#include "touch/PageGameLobby.h"
#include "touch/PageSelectMap.h"
#include "touch/TouchUi.h"
#include "touch/WindowAccess.h"
#include <utility>
#include <vector>

namespace touch {

// The defaults are defined here because MenuPage must be complete to destroy the unique_ptr
ControlState::ControlState() = default;
ControlState::~ControlState() = default;

std::unique_ptr<MenuPage> createMenuPage(Desktop& desktop)
{
    if(!isTouchDevice())
        return nullptr;
    // Steps 03 to 10 of the menu plan add one line per desktop here:
    // if(auto* d = dynamic_cast<dskX*>(&desktop)) return std::make_unique<XPage>(*d);
    // IDs of dskDirectIP (dskDirectIP.cpp enum): create game, join game, back; design y positions of the buttons
    if(auto* direct = dynamic_cast<dskDirectIP*>(&desktop))
    {
        return std::make_unique<MenuButtonsPage>(*direct,
                                                 std::vector<std::pair<unsigned, int>>{{3, 180}, {4, 210}, {5, 250}});
    }
    if(auto* selectMap = dynamic_cast<dskSelectMap*>(&desktop))
        return std::make_unique<SelectMapPage>(*selectMap);
    if(auto* lobby = dynamic_cast<dskGameLobby*>(&desktop))
        return std::make_unique<GameLobbyPage>(*lobby);
    if(auto* campaigns = dynamic_cast<dskCampaignSelection*>(&desktop))
        return std::make_unique<CampaignSelectionPage>(*campaigns);
    if(auto* missions = dynamic_cast<dskCampaignMissionSelection*>(&desktop))
        return std::make_unique<CampaignMissionPage>(*missions);
    if(auto* lan = dynamic_cast<dskLAN*>(&desktop))
        return std::make_unique<LanPage>(*lan);
    if(auto* lobby = dynamic_cast<dskLobby*>(&desktop))
        return std::make_unique<LobbyPage>(*lobby);
    if(dynamic_cast<dskIntro*>(&desktop))
        return std::make_unique<IntroPage>(desktop);
    if(dynamic_cast<dskCredits*>(&desktop))
        return std::make_unique<CreditsPage>(desktop);
    if(auto* menu = dynamic_cast<dskMenuBase*>(&desktop); menu && menu->hasMenuButtons())
        return std::make_unique<MenuButtonsPage>(*menu, menu->getMenuButtons());
    return nullptr;
}

MenuPage* getMenuPage(Desktop& desktop)
{
    return WindowAccess::state(desktop).page.get();
}

void setMenuPage(Desktop& desktop, std::unique_ptr<MenuPage> page)
{
    ControlState& state = WindowAccess::state(desktop);
    state.page = std::move(page);
    state.pageCreated = true;
}

} // namespace touch
