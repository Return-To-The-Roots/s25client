// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dskMultiPlayer.h"

#include "Loader.h"
#include "WindowManager.h"

#include "desktops/dskDirectIP.h"
#include "desktops/dskLAN.h"
#include "desktops/dskMainMenu.h"
#include "ingameWindows/iwLobbyConnect.h"

/** @class dskMultiPlayer
 *
 *  Klasse des Multispieler Desktops.
 */

dskMultiPlayer::dskMultiPlayer()
{
    RTTR_Assert(dskMenuBase::ID_FIRST_FREE <= 3);

    // "Internet - Lobby"
    addMenuButton(3, 180, TextureColor::Green2, _("Internet Lobby"));
    // "Netzwerk / LAN"
    addMenuButton(4, 210, TextureColor::Green2, _("Network/LAN"));
    // "Direkte IP"
    addMenuButton(5, 250, TextureColor::Green2, _("Direct IP"));
    // "Zurück"
    addMenuButton(6, 290, TextureColor::Red1, _("Back"));

    addImage(11, DrawPoint(20, 20), LOADER.getImageN("logo", 0));
}

void dskMultiPlayer::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case 3: // Lobby
            WINDOWMANAGER.show(std::make_unique<iwLobbyConnect>(), true);
            break;
        case 4: // Local Area Network
            WINDOWMANAGER.switchTo(std::make_unique<dskLAN>());
            break;
        case 5: // Direct IP
            WINDOWMANAGER.switchTo(std::make_unique<dskDirectIP>());
            break;
        case 6: // Zurück
            WINDOWMANAGER.switchTo(std::make_unique<dskMainMenu>());
            break;
    }
}
