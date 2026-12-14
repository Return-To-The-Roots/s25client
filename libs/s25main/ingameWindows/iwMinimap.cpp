// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwMinimap.h"
#include "Loader.h"
#include "Settings.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlIngameMinimap.h"
#include "drivers/ScreenResizeEvent.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/containerUtils.h"
#include "touch/TouchUi.h"
#include "gameData/const_gui_ids.h"
#include "s25util/error.h"

/// (maximum) size of the minimap
const Extent MINIMAP_SIZE = Extent::all(170);
/// (maximum) size of the zoomed minimap
const Extent MINIMAP_SIZE_BIG = Extent::all(370);

/// Abstand der Kartenränder zum Fensterrand
const unsigned short WINDOW_MAP_SPACE = 8;
/// Size of the lower buttons
const Extent BUTTON_SIZE(36, 36);
/// Abstand zwischen Buttons und Karte (Y)
const unsigned short BUTTON_MAP_SPACE = 3;
/// Abstand zwischen Buttons und unteren Fensterrand
const unsigned short BUTTON_WINDOW_SPACE = 5;

iwMinimap::iwMinimap(IngameMinimap& minimap, GameWorldView& gwv)
    : IngameWindow(CGI_MINIMAP, IngameWindow::posLastOrCenter, MINIMAP_SIZE, _("Outline map"),
                   LOADER.getImageN("resource", 41)),
      extended(SETTINGS.ingame.minimapExtended)
{
    addCtrl(std::make_unique<ctrlIngameMinimap>(this, 0, DrawPoint(contentOffset), Extent::all(WINDOW_MAP_SPACE),
                                                Extent::all(WINDOW_MAP_SPACE), minimap, gwv));

    // Land, Häuser, Straßen an/aus
    DrawPoint curPos(contentOffset.x + WINDOW_MAP_SPACE, 0);
    for(unsigned i = 0; i < 3; ++i)
    {
        addImageButton(i + 1, curPos, BUTTON_SIZE, TextureColor::Grey, LOADER.getImageN("io", 85 + i));
        curPos.x += BUTTON_SIZE.x;
    }

    // Fenster vergrößern/verkleinern
    addImageButton(4, DrawPoint(0, 0), BUTTON_SIZE, TextureColor::Grey, LOADER.getImageN("io", 109));

    resize(touch::skinWindowSize(*this, extended ? MINIMAP_SIZE_BIG : MINIMAP_SIZE));
}

/// Verändert die Größe des Fensters und positioniert alle Controls etc. neu
void iwMinimap::resize(const Extent& newSize)
{
    IngameWindow::resize(newSize);
    auto* im = getCtrl<ctrlIngameMinimap>(0);

    im->resize(newSize - contentOffset - contentOffsetEnd);

    // Control kürzen in der Höhe
    // (The sizes are the ones of the classic window, with the skin of the touch UI they are larger)
    const auto len = [this](unsigned length) { return touch::skinLength(*this, length); };
    im->removeBoundingBox(Extent(len(BUTTON_SIZE.x) * 4 + len(WINDOW_MAP_SPACE) * 2, 0));

    // Fensterbreite anpassen
    setIwSize(
      im->getSize()
      + Extent(0, len(WINDOW_MAP_SPACE) + len(BUTTON_MAP_SPACE) + len(BUTTON_SIZE.y) + len(BUTTON_WINDOW_SPACE)));

    // Buttonpositionen anpassen, nach unten verschieben
    for(unsigned i = 1; i < 4; ++i)
    {
        auto* ctrl = getCtrl<Window>(i);
        DrawPoint ctrlPos = ctrl->getPos();
        ctrlPos.y = getRightBottomBoundary().y - len(BUTTON_SIZE.y) - len(BUTTON_WINDOW_SPACE);
        ctrl->setPos(ctrlPos);
    }

    // Vergrößern/Verkleinern-Button nach unten rechts verschieben
    getCtrl<Window>(4)->setPos(getRightBottomBoundary() - DrawPoint(len(BUTTON_SIZE.x), len(BUTTON_SIZE.y))
                               - DrawPoint(len(WINDOW_MAP_SPACE), len(BUTTON_WINDOW_SPACE)));

    // Bild vom Vergrößern/Verkleinern-Button anpassen
    getCtrl<ctrlImageButton>(4)->setImage(LOADER.getTextureN("io", extended ? 108 : 109));
}

bool iwMinimap::bigSizeFitsOnScreen() const
{
    const Extent size = touch::skinWindowSize(*this, MINIMAP_SIZE_BIG);
    const Extent screenSize = VIDEODRIVER.getRenderSize();
    return size.x <= screenSize.x && size.y <= screenSize.y;
}

void iwMinimap::msgScreenResize(const ScreenResizeEvent& sr)
{
    IngameWindow::msgScreenResize(sr);
    // A narrower screen: the window gets smaller, its buttons stay as large as they are
    if(extended && !bigSizeFitsOnScreen())
    {
        extended = false;
        resize(touch::skinWindowSize(*this, MINIMAP_SIZE));
    }
}

void iwMinimap::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case 1: getCtrl<ctrlIngameMinimap>(0)->toggleTerritory(); break;
        case 2: getCtrl<ctrlIngameMinimap>(0)->toggleHouses(); break;
        case 3: getCtrl<ctrlIngameMinimap>(0)->toggleRoads(); break;
        case 4:
        {
            // Fenster vergrößern/verkleinern
            this->extended = !extended;
            // A narrow screen has no space for the large window
            if(extended && !bigSizeFitsOnScreen())
                extended = false;
            SETTINGS.ingame.minimapExtended = extended;

            resize(touch::skinWindowSize(*this, extended ? MINIMAP_SIZE_BIG : MINIMAP_SIZE));
        }
        break;
    }
}
