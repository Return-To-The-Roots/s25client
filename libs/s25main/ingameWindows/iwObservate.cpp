// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwObservate.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "PlatformFeatures.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlTimer.h"
#include "driver/MouseCoords.h"
#include "drivers/ScreenResizeEvent.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "touch/TouchUi.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noMovable.h"
#include "gameTypes/RoadBuildState.h"
#include "gameData/const_gui_ids.h"
#include <cmath>

const Extent smallWndSize(260, 190);
const Extent mediumWndSize(300, 250);
const Extent bigWndSize(340, 310);

enum
{
    ID_tmrUpdateFollow = 5
};

iwObservate::iwObservate(GameWorldView& gwv, const MapPoint selectedPt)
    : IngameWindow(CGI_OBSERVATION, IngameWindow::posAtMouse, smallWndSize, _("Observation window"), nullptr, false,
                   CloseBehavior::NoRightClick),
      parentView(gwv),
      view(new GameWorldView(gwv.getViewer(), Position(getDrawPos() * DrawPoint(10, 15)), getSize() - Extent::all(20))),
      selectedPt(selectedPt), lastWindowPos(Point<unsigned short>::invalid()), isScrolling(false), zoomLvl(0),
      followMovableId(0)
{
    view->moveToMapPt(selectedPt);
    view->setZoomFactor(1.9f, false);

    const Extent btSize(36, 36);
    DrawPoint btPos(getSize().x / 2, getSize().y);
    btPos -= DrawPoint(btSize.x * 2, 50);
    // Lupe: 36
    addImageButton(1, btPos, btSize, TextureColor::Grey, LOADER.getImageN("io", 36), _("Zoom"));
    // Kamera (Folgen): 43
    btPos.x += btSize.x;
    addImageButton(2, btPos, btSize, TextureColor::Grey, LOADER.getImageN("io", 43), _("Follow object"));
    // Zum Ort
    btPos.x += btSize.x;
    addImageButton(3, btPos, btSize, TextureColor::Grey, LOADER.getImageN("io", 107), _("Go to place"));
    // Fenster vergroessern/verkleinern
    btPos.x += btSize.x;
    addImageButton(4, btPos, btSize, TextureColor::Grey, LOADER.getImageN("io", 109), _("Resize window"));

    // Synchronize visibility of HUD elements with parentView
    parentView.copyHudSettingsTo(*view, false);
    gwvSettingsConnection =
      parentView.onHudSettingsChanged.connect([this]() { parentView.copyHudSettingsTo(*view, false); });

    // Check the followed object periodically
    using namespace std::chrono_literals;
    addTimer(ID_tmrUpdateFollow, 1s)->stop();
}

void iwObservate::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case 1:
            if(++zoomLvl > 4)
                zoomLvl = 0;
            if(zoomLvl == 0)
                view->setZoomFactor(1.f);
            else if(zoomLvl == 1)
                view->setZoomFactor(1.3f);
            else if(zoomLvl == 2)
                view->setZoomFactor(1.6f);
            else if(zoomLvl == 3)
                view->setZoomFactor(1.9f);
            else
                view->setZoomFactor(2.3f);
            break;
        case 2:
        {
            if(followMovableId)
            {
                followMovableId = 0;
                getCtrl<ctrlTimer>(ID_tmrUpdateFollow)->stop();
            } else
            {
                const DrawPoint centerDrawPt = DrawPoint(view->getSize() / 2u);

                double minDistance = std::numeric_limits<double>::max();

                for(int y = view->getFirstPt().y; y <= view->getLastPt().y; ++y)
                {
                    for(int x = view->getFirstPt().x; x <= view->getLastPt().x; ++x)
                    {
                        Position curOffset;
                        const MapPoint curPt =
                          view->getViewer().getTerrainRenderer().convertCoords(Position(x, y), &curOffset);
                        DrawPoint curDrawPt = view->getWorld().getNodePos(curPt) - view->getOffset() + curOffset;

                        if(view->getViewer().getVisibility(curPt) != Visibility::Visible)
                            continue;

                        for(const noBase& obj : view->getWorld().getFigures(curPt))
                        {
                            const auto* movable = dynamic_cast<const noMovable*>(&obj);
                            if(!movable)
                                continue;

                            DrawPoint objDrawPt = curDrawPt;

                            if(movable->isMoving())
                                objDrawPt += movable->calcWalkingRelative();

                            DrawPoint diffToCenter = objDrawPt - centerDrawPt;
                            double distance = sqrt(pow(diffToCenter.x, 2) + pow(diffToCenter.y, 2));

                            if(distance < minDistance)
                            {
                                followMovableId = movable->getObjId();
                                minDistance = distance;
                            }
                        }
                    }
                }
                if(followMovableId)
                    getCtrl<ctrlTimer>(ID_tmrUpdateFollow)->start();
            }

            break;
        }
        case 3:
            parentView.moveToMapPt(MapPoint(view->getLastPt() - (view->getLastPt() - view->getFirstPt()) / 2));
            break;
        case 4:
        {
            // Small -> medium -> big -> small. Sizes that do not fit on the screen are left out
            const unsigned curIdx = getSizeIndex();
            unsigned nextIdx = 0;
            for(unsigned i = 1; i < 3; ++i)
            {
                if(sizeFitsOnScreen((curIdx + i) % 3))
                {
                    nextIdx = (curIdx + i) % 3;
                    break;
                }
            }
            changeSize(nextIdx);
        }
    }
}

namespace {
const Extent& GetClassicSize(const unsigned sizeIdx)
{
    return sizeIdx == 0 ? smallWndSize : (sizeIdx == 1 ? mediumWndSize : bigWndSize);
}
} // namespace

unsigned iwObservate::getSizeIndex() const
{
    // The sizes are the ones of the classic window, with the skin of the touch UI they are larger
    if(getSize() == touch::skinWindowSize(*this, smallWndSize))
        return 0;
    if(getSize() == touch::skinWindowSize(*this, mediumWndSize))
        return 1;
    return 2;
}

bool iwObservate::sizeFitsOnScreen(const unsigned sizeIdx) const
{
    const Extent size = touch::skinWindowSize(*this, GetClassicSize(sizeIdx));
    const Extent screenSize = VIDEODRIVER.getRenderSize();
    return size.x <= screenSize.x && size.y <= screenSize.y;
}

void iwObservate::changeSize(const unsigned sizeIdx)
{
    int diff = getSize().x;
    resize(touch::skinWindowSize(*this, GetClassicSize(sizeIdx)));
    getCtrl<ctrlImageButton>(4)->setImage(LOADER.getImageN("io", sizeIdx == 2 ? 108 : 109));

    diff -= getSize().x;
    diff /= 2;

    view->resize(getSize() - Extent::all(20));

    for(unsigned i = 1; i <= 4; ++i)
        getCtrl<ctrlImageButton>(i)->setPos(
          DrawPoint(getCtrl<ctrlImageButton>(i)->getPos().x - diff, getSize().y - touch::skinLength(*this, 50)));
}

void iwObservate::msgScreenResize(const ScreenResizeEvent& sr)
{
    IngameWindow::msgScreenResize(sr);
    // A narrower screen: the window gets smaller, its buttons stay as large as they are
    unsigned sizeIdx = getSizeIndex();
    const unsigned oldIdx = sizeIdx;
    while(sizeIdx > 0 && !sizeFitsOnScreen(sizeIdx))
        --sizeIdx;
    if(sizeIdx != oldIdx)
        changeSize(sizeIdx);
}

void iwObservate::msgTimer(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_tmrUpdateFollow:
            if(followMovableId && !moveToFollowedObj())
            {
                followMovableId = 0;
                getCtrl<ctrlTimer>(ID_tmrUpdateFollow)->stop();
            }
            break;
    }
}

void iwObservate::drawBackground()
{
    // The window with the skin of the touch UI is built with the size of the classic window and made larger later
    if(view->getSize() != getSize() - Extent::all(20))
        view->resize(getSize() - Extent::all(20));
    if(getPos() != lastWindowPos)
    {
        view->setPos(getPos() + DrawPoint(10, 15));
        lastWindowPos = getPos();
    }

    RoadBuildState road;
    road.mode = RoadBuildMode::Disabled;

    view->draw(road, parentView.getSelectedPt(), false);
    // Draw indicator for center point
    if(!followMovableId)
        LOADER.getMapTexture(23)->drawFull(view->getPos() + view->getSize() / 2u);
}

bool iwObservate::moveToFollowedObj()
{
    // First look around the center (figure is normally still there)
    const GameWorldBase& world = view->getWorld();
    const MapPoint centerPt = world.makeMapPoint((view->getFirstPt() + view->getLastPt()) / 2);
    const std::vector<MapPoint> centerPts = world.getPointsInRadiusWithCenter(centerPt, 2);
    for(const MapPoint& curPt : centerPts)
    {
        if(moveToFollowedObj(curPt))
            return true;
    }

    // Not at the center (normally due to lags) -> Check full area
    for(int y = view->getFirstPt().y; y <= view->getLastPt().y; ++y)
    {
        for(int x = view->getFirstPt().x; x <= view->getLastPt().x; ++x)
        {
            const MapPoint curPt = world.makeMapPoint(Position(x, y));
            if(moveToFollowedObj(curPt))
                return true;
        }
    }
    return false;
}

bool iwObservate::moveToFollowedObj(const MapPoint ptToCheck)
{
    if(view->getViewer().getVisibility(ptToCheck) != Visibility::Visible)
        return false;
    for(const noBase& obj : view->getWorld().getFigures(ptToCheck))
    {
        if(obj.getObjId() == followMovableId)
        {
            const auto& followMovable = static_cast<const noMovable&>(obj);
            DrawPoint drawPt = view->getWorld().getNodePos(ptToCheck);

            if(followMovable.isMoving())
                drawPt += followMovable.calcWalkingRelative();

            view->moveTo(drawPt - view->getSize() / 2u);
            return true;
        }
    }
    return false;
}

bool iwObservate::msgMouseMove(const MouseCoords& mc)
{
    if(isScrolling)
    {
        const bool canWarp = SETTINGS.global.smartCursor && platform::canWarpMouseCursor;
        int acceleration = canWarp ? 2 : 3;

        if(SETTINGS.interface.mapScrollMode == MapScrollMode::ScrollSame)
            acceleration = -acceleration;

        view->moveBy((mc.pos - scrollOrigin) * acceleration);
        if(canWarp)
            VIDEODRIVER.setMousePos(scrollOrigin);
        else
            scrollOrigin = mc.pos;
        return true;
    } else
        return IngameWindow::msgMouseMove(mc);
}

bool iwObservate::msgRightDown(const MouseCoords& mc)
{
    if(isPointInRect(mc.pos, Rect(view->getPos(), view->getSize()))
       && !isPointInRect(mc.pos, getCtrl<ctrlImageButton>(1)->getDrawRect())
       && !isPointInRect(mc.pos, getCtrl<ctrlImageButton>(2)->getDrawRect())
       && !isPointInRect(mc.pos, getCtrl<ctrlImageButton>(3)->getDrawRect())
       && !isPointInRect(mc.pos, getCtrl<ctrlImageButton>(4)->getDrawRect()))
    {
        scrollOrigin = mc.pos;

        isScrolling = true;
        followMovableId = 0;
        WINDOWMANAGER.setCursor(Cursor::Scroll);
    } else
    {
        close();
    }

    return true;
}

bool iwObservate::msgRightUp(const MouseCoords& /*mc*/)
{
    if(isScrolling)
        WINDOWMANAGER.setCursor(Cursor::Hand);
    isScrolling = false;

    return true;
}
