// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwBuildingSite.h"
#include "Loader.h"
#include "WindowManager.h"
#include "buildings/noBuildingSite.h"
#include "iwDemolishBuilding.h"
#include "iwHelp.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "touch/TouchUi.h"
#include "world/GameWorldView.h"
#include "world/MapBase.h"
#include "gameData/BuildingConsts.h"
#include "gameData/const_gui_ids.h"

iwBuildingSite::iwBuildingSite(GameWorldView& gwv, const noBuildingSite* const buildingsite)
    : IngameWindow(CGI_BUILDING + MapBase::createGUIID(buildingsite->getPos()), IngameWindow::posAtMouse,
                   Extent(226, 194), _(BUILDING_NAMES[buildingsite->getBuildingType()]),
                   LOADER.getImageN("resource", 41)),
      gwv(gwv), buildingsite(buildingsite)
{
    // Bild des Gebäudes
    addImage(0, DrawPoint(113, 130), &buildingsite->getBuildingImage());
    // Gebäudename
    addText(1, DrawPoint(113, 44), _("Order of building site"), COLOR_YELLOW, FontStyle::CENTER, NormalFont);

    // Hilfe
    addImageButton(2, DrawPoint(16, 147), Extent(30, 32), TextureColor::Grey, LOADER.getImageN("io", 225), _("Help"));
    // Gebäude abbrennen
    addImageButton(3, DrawPoint(50, 147), Extent(34, 32), TextureColor::Grey, LOADER.getImageN("io", 23),
                   _("Demolish house"));

    // "Gehe Zu Ort"
    addImageButton(4, DrawPoint(179, 147), Extent(30, 32), TextureColor::Grey, LOADER.getImageN("io", 107),
                   _("Go to place"));
}

void iwBuildingSite::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case 2: // Hilfe
        {
            WINDOWMANAGER.replaceWindow(
              std::make_unique<iwHelp>(_(BUILDING_HELP_STRINGS[buildingsite->getBuildingType()])));
        }
        break;
        case 3: // Gebäude abbrennen
        {
            // Abreißen?
            close();
            WINDOWMANAGER.show(std::make_unique<iwDemolishBuilding>(gwv, buildingsite));
        }
        break;
        case 4: // "Gehe Zu Ort"
        {
            gwv.moveToMapPt(buildingsite->getPos());
        }
        break;
    }
}

void iwBuildingSite::msgPaintAfter()
{
    IngameWindow::msgPaintAfter();
    // Baukosten zeichnen (with the coordinates of the classic window if it has the skin of the touch UI)
    touch::SkinDrawScope scope(*this);
    DrawPoint curPos = getDrawPos() + DrawPoint(touch::classicSize(*this).x / 2, 60);
    for(unsigned char i = 0; i < 2; ++i)
    {
        unsigned waresCount = 0;
        unsigned waresDelivered = 0;
        unsigned waresUsed = 0;

        if(i == 0)
        {
            waresCount = BUILDING_COSTS[buildingsite->getBuildingType()].boards;
            waresUsed = buildingsite->getUsedBoards();
            waresDelivered = buildingsite->getBoards() + waresUsed;
        } else
        {
            waresCount = BUILDING_COSTS[buildingsite->getBuildingType()].stones;
            waresUsed = buildingsite->getUsedStones();
            waresDelivered = buildingsite->getStones() + waresUsed;
        }

        if(waresCount == 0)
            break;

        // "Schwarzer Rahmen"
        DrawPoint waresPos = curPos - DrawPoint(24 * waresCount / 2, 0);
        drawRectangle(Rect(waresPos, Extent(24 * waresCount, 24)), 0x80000000);
        waresPos += DrawPoint(12, 12);

        // Die Waren
        for(unsigned char z = 0; z < waresCount; ++z)
        {
            LOADER.getWareTex(i == 0 ? GoodType::Boards : GoodType::Stones)
              ->drawFull(waresPos, (z < waresDelivered ? 0xFFFFFFFF : 0xFF404040));

            // Hammer wenn Ware verbaut
            if(z < waresUsed)
                LOADER.getWareTex(GoodType::Hammer)->drawFull(waresPos);
            waresPos.x += 24;
        }
        curPos.y += 29;
    }
}
