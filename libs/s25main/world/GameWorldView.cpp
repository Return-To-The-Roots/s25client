// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "world/GameWorldView.h"
#include "CatapultStone.h"
#include "Cheats.h"
#include "FOWObjects.h"
#include "GameInterface.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "MapGeometry.h"
#include "ReturnMapPointWithRadius.h"
#include "Settings.h"
#include "Window.h"
#include "WindowManager.h"
#include "addons/AddonMaxWaterwayLength.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "drivers/VideoDriverWrapper.h"
#include "figures/nofFarmhand.h"
#include "helpers/EnumArray.h"
#include "helpers/Range.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include "ogl/glSmartBitmap.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/RoadBuildState.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GuiConsts.h"
#include "gameData/JobConsts.h"
#include "gameData/MapConsts.h"
#include "gameData/MilitaryConsts.h"
#include "s25util/error.h"
#include <glad/glad.h>
#include <boost/format.hpp>
#include <algorithm>
#include <cmath>
#include <optional>

GameWorldView::GameWorldView(const GameWorldViewer& gwv, const Position& pos, const Extent& size)
    : gwv(gwv), origin_(pos), size_(size), selPt(0, 0), show_bq(SETTINGS.ingame.showBQ),
      show_names(SETTINGS.ingame.showNames), show_productivity(SETTINGS.ingame.showProductivity),
      isBuildingRadiusEnabled_(getWorld().getGGS().isEnabled(AddonId::BUILDING_RADIUS)), offset(0, 0), lastOffset(0, 0),
      zoomFactor_(1.f), targetZoomFactor_(1.f), zoomSpeed_(0.f)
{
    updateEffectiveZoomFactor();
    moveBy({0, 0});
}

const GameWorldBase& GameWorldView::getWorld() const
{
    return gwv.getWorld();
}

SoundManager& GameWorldView::getSoundMgr()
{
    return const_cast<GameWorldViewer&>(gwv).getSoundMgr();
}

void GameWorldView::setNextZoomFactor()
{
    if(zoomFactor_ == targetZoomFactor_) // == with float is ok here, is explicitly set in last step //-V550
    {
        lastZoomTime_.reset();
        return;
    }

    // Speed and acceleration are per frame, assuming 60 FPS. If the display rate changes (dynamic frame rate), the
    // steps are scaled by the time since the last frame, so the animation takes the same time at any frame rate
    float frames = 1.f;
    if(VIDEODRIVER.hasDynamicFramerate())
    {
        const auto now = std::chrono::steady_clock::now();
        if(lastZoomTime_)
        {
            frames = std::chrono::duration<float>(now - *lastZoomTime_).count() * 60.f;
            frames = std::clamp(frames, 0.f, 6.f); // Don't jump after a long frame
        }
        lastZoomTime_ = now;
        VIDEODRIVER.requestHighFramerate();
    }

    float remainingZoomDiff = targetZoomFactor_ - zoomFactor_;

    if(std::abs(remainingZoomDiff) <= 0.5 * zoomSpeed_ * zoomSpeed_ / ZOOM_ACCELERATION)
    {
        // deceleration towards zero zoom speed
        if(zoomSpeed_ > 0)
            zoomSpeed_ -= ZOOM_ACCELERATION * frames;
        else
            zoomSpeed_ += ZOOM_ACCELERATION * frames;
    } else
    {
        // acceleration to unlimited speed
        if(remainingZoomDiff > 0)
            zoomSpeed_ += ZOOM_ACCELERATION * frames;
        else
            zoomSpeed_ -= ZOOM_ACCELERATION * frames;
    }

    if(std::abs(remainingZoomDiff) < std::abs(zoomSpeed_ * frames))
    {
        // last step
        zoomFactor_ = targetZoomFactor_;
        zoomSpeed_ = 0;
    }

    zoomFactor_ = zoomFactor_ + zoomSpeed_ * frames;
    updateEffectiveZoomFactor();
    calcFxLx();
}

float GameWorldView::setZoomFactor(float zoomFactor, bool smoothTransition /* = true*/)
{
    targetZoomFactor_ = zoomFactor;
    if(!smoothTransition)
    {
        zoomFactor_ = targetZoomFactor_;
        updateEffectiveZoomFactor();
        calcFxLx();
    }
    return targetZoomFactor_;
}

float GameWorldView::getCurrentTargetZoomFactor() const
{
    return targetZoomFactor_;
}

Position GameWorldView::viewPosToMap(Position pos) const
{
    pos -= origin_;
    if(effectiveZoomFactor_ != 1.f)
    {
        PointF diff(size_.x - size_.x / effectiveZoomFactor_, size_.y - size_.y / effectiveZoomFactor_);
        diff /= 2.f;
        pos = Position(PointF(pos) / effectiveZoomFactor_ + diff);
    }

    return pos;
}

Position GameWorldView::mapToViewPos(Position pos) const
{
    if(effectiveZoomFactor_ != 1.f)
    {
        // Undo the centering zoom correction applied by ViewPosToMap
        PointF diff(size_.x - size_.x / effectiveZoomFactor_, size_.y - size_.y / effectiveZoomFactor_);
        diff /= 2.f;
        pos = Position((PointF(pos) - diff) * effectiveZoomFactor_);
    }

    return pos + origin_;
}

struct ObjectBetweenLines
{
    noBase& obj;
    DrawPoint pos;
    ObjectBetweenLines(noBase& obj, const DrawPoint& pos) : obj(obj), pos(pos) {}
};

void GameWorldView::draw(const RoadBuildState& rb, const MapPoint selected, bool drawMouse, unsigned* water)
{
    setNextZoomFactor();

    const auto framebufferSize = VIDEODRIVER.getFramebufferSize();
    const auto& guiScale = VIDEODRIVER.getGuiScale();
    const auto screenOrigin = guiScale.viewToScreen(origin_);
    const auto screenSize = guiScale.viewToScreen(size_);
    glScissor(screenOrigin.x, framebufferSize.y - (screenOrigin.y + screenSize.y), screenSize.x, screenSize.y);

    int shortestDistToMouse = 100000;
    Position mousePos = VIDEODRIVER.getMousePos();
    mousePos -= Position(origin_);
    if(effectiveZoomFactor_ != 1.f) //-V550
    {
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glScalef(effectiveZoomFactor_, effectiveZoomFactor_, 1);
        // Offset to center view
        PointF diff(size_.x - size_.x / effectiveZoomFactor_, size_.y - size_.y / effectiveZoomFactor_);
        diff = diff / 2.f;
        glTranslatef(-diff.x, -diff.y, 0.f);
        // Also adjust mouse
        mousePos = Position(PointF(mousePos) / effectiveZoomFactor_ + diff);
        glMatrixMode(GL_MODELVIEW);
    }

    glPushMatrix();
    glTranslatef(static_cast<GLfloat>(origin_.x) / effectiveZoomFactor_,
                 static_cast<GLfloat>(origin_.y) / effectiveZoomFactor_, 0.0f);

    glTranslatef(static_cast<GLfloat>(-offset.x), static_cast<GLfloat>(-offset.y), 0.0f);
    const TerrainRenderer& terrainRenderer = gwv.getTerrainRenderer();
    terrainRenderer.draw(getFirstPt(), getLastPt(), gwv, water);
    glTranslatef(static_cast<GLfloat>(offset.x), static_cast<GLfloat>(offset.y), 0.0f);

    const auto& world = getWorld();
    const auto resourceRevealMode = world.getGameInterface()->GI_GetCheats().getResourceRevealMode();

    // Save figures that are between rows (due to moving) to draw later
    std::vector<ObjectBetweenLines> objsBetweenRows;
    for(const int y : helpers::range(firstPt.y, lastPt.y + 1))
    {
        objsBetweenRows.clear();
        for(const int x : helpers::range(firstPt.x, lastPt.x + 1))
        {
            Position curOffset;
            const MapPoint curPt = terrainRenderer.convertCoords(Position(x, y), &curOffset);
            const DrawPoint curPos = world.getNodePos(curPt) - offset + curOffset;

            Position mouseDist = mousePos - curPos;
            mouseDist *= mouseDist;
            if(std::abs(mouseDist.x) + std::abs(mouseDist.y) < shortestDistToMouse)
            {
                selPt = curPt;
                selPtOffset = curOffset;
                shortestDistToMouse = std::abs(mouseDist.x) + std::abs(mouseDist.y);
            }

            const Visibility visibility = gwv.getVisibility(curPt);

            drawBoundaryStone(curPt, curPos, visibility);

            if(visibility == Visibility::Visible)
            {
                drawObject(curPt, curPos);
                drawMovingFiguresFromBelow(terrainRenderer, Position(x, y), objsBetweenRows);
                drawFigures(curPt, curPos, objsBetweenRows);

                if(show_bq)
                    drawConstructionAid(curPt, curPos);
                if(resourceRevealMode != Cheats::ResourceRevealMode::Nothing)
                    drawResource(curPt, curPos, resourceRevealMode);
            } else if(visibility == Visibility::FogOfWar)
            {
                const FOWObject* fowobj = gwv.getYoungestFOWObject(MapPoint(curPt));
                if(fowobj)
                    fowobj->draw(curPos);
            }

            for(IDrawNodeCallback* callback : drawNodeCallbacks)
                callback->onDraw(curPt, curPos);
        }

        // Draw objects that are between rows now
        for(auto& betweenLine : objsBetweenRows)
            betweenLine.obj.draw(betweenLine.pos);
    }

    if(show_names || show_productivity)
        drawNameProductivityOverlay(terrainRenderer);

    if(isBuildingRadiusEnabled_)
    {
        if(drawMouse)
            updateRadiusPreviewForMousePos();
        drawRadiusOutline();
    }

    drawGUI(rb, terrainRenderer, selected, drawMouse);

    // Draw catapult stones
    for(auto* catapultStone : world.catapult_stones)
    {
        if(gwv.getVisibility(catapultStone->dest_building) == Visibility::Visible
           || gwv.getVisibility(catapultStone->dest_map) == Visibility::Visible)
            catapultStone->draw(offset);
    }

    if(effectiveZoomFactor_ != 1.f) //-V550
    {
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
    }
    glPopMatrix();

    glScissor(0, 0, framebufferSize.x, framebufferSize.y);
}

void GameWorldView::drawGUI(const RoadBuildState& rb, const TerrainRenderer& terrainRenderer,
                            const MapPoint& selectedPt, bool drawMouse)
{
    // Falls im Straßenbaumodus: Punkte um den aktuellen Straßenbaupunkt herum ermitteln
    helpers::EnumArray<MapPoint, Direction> roadPoints;

    unsigned maxWaterWayLen = 0;
    if(rb.mode != RoadBuildMode::Disabled)
    {
        for(const auto dir : helpers::EnumRange<Direction>{})
            roadPoints[dir] = getWorld().getNeighbour(rb.point, dir);

        const unsigned index = getWorld().getGGS().getSelection(AddonId::MAX_WATERWAY_LENGTH);
        RTTR_Assert(index < waterwayLengths.size());
        maxWaterWayLen = waterwayLengths[index];
    }

    for(int x = firstPt.x; x <= lastPt.x; ++x)
    {
        for(int y = firstPt.y; y <= lastPt.y; ++y)
        {
            // Coordinates transform
            Position curOffset;
            MapPoint curPt = terrainRenderer.convertCoords(Position(x, y), &curOffset);
            Position curPos = getWorld().getNodePos(curPt) - offset + curOffset;

            /// Current point indicated by Mouse
            if(drawMouse && selPt == curPt)
            {
                // Mauszeiger am boden
                unsigned mid = 22;
                if(rb.mode == RoadBuildMode::Disabled)
                {
                    switch(gwv.getBQ(curPt))
                    {
                        case BuildingQuality::Flag: mid = 40; break;
                        case BuildingQuality::Mine: mid = 41; break;
                        case BuildingQuality::Hut: mid = 42; break;
                        case BuildingQuality::House: mid = 43; break;
                        case BuildingQuality::Castle: mid = 44; break;
                        case BuildingQuality::Harbor: mid = 45; break;
                        default: break;
                    }
                }
                LOADER.getMapTexture(mid)->drawFull(curPos);
            }

            // Currently selected point
            if(selectedPt == curPt)
                LOADER.getMapTexture(20)->drawFull(curPos);

            // not building roads, no further action needed
            if(rb.mode == RoadBuildMode::Disabled)
                continue;

            // we dont own curPt, no need for any rendering...
            if(!gwv.isPlayerTerritory(curPt))
                continue;

            // we are in road build mode
            // highlight current route pt
            if(rb.point == curPt)
            {
                LOADER.getMapTexture(21)->drawFull(curPos);
                continue;
            }

            // ensure that curPt is a neighbour of rb.point
            if(!helpers::contains(roadPoints, curPt))
            {
                continue;
            }

            // test on maximal water way length
            if(rb.mode == RoadBuildMode::Boat && maxWaterWayLen != 0 && rb.route.size() >= maxWaterWayLen)
                continue;

            // render special icon for route revert
            if(!rb.route.empty() && roadPoints[rb.route.back() + 3u] == curPt)
            {
                LOADER.getMapTexture(67)->drawFull(curPos);
                continue;
            }

            // is a flag but not the route start flag, as it would revert the route.
            const bool targetFlag = getWorld().getNO(curPt)->getType() == NodalObjectType::Flag && curPt != rb.start;
            int altitude = getWorld().getNode(rb.point).altitude;
            if(targetFlag || gwv.isRoadAvailable(rb.mode == RoadBuildMode::Boat, curPt))
            {
                unsigned id;
                switch(int(getWorld().getNode(curPt).altitude) - altitude)
                {
                    case 1: id = 61; break;
                    case 2:
                    case 3: id = 62; break;
                    case 4:
                    case 5: id = 63; break;
                    case -1: id = 64; break;
                    case -2:
                    case -3: id = 65; break;
                    case -4:
                    case -5: id = 66; break;
                    default: id = 60; break;
                }
                if(!targetFlag)
                    LOADER.getMapTexture(id)->drawFull(curPos);
                else
                {
                    DrawPoint lastPos = getWorld().getNodePos(rb.point) - offset + curOffset;
                    DrawPoint halfWayPos = (curPos + lastPos) / 2;
                    LOADER.getMapTexture(id)->drawFull(halfWayPos);
                    LOADER.getMapTexture(20)->drawFull(curPos);
                }
            }
        }
    }
}

void GameWorldView::drawNameProductivityOverlay(const TerrainRenderer& terrainRenderer)
{
    const bool showEnemyProductivity =
      getWorld().getGameInterface()->GI_GetCheats().shouldShowEnemyProductivityOverlay();
    auto* attackAidImage =
      (getWorld().getGGS().getSelection(AddonId::MILITARY_AID) == 2) ? LOADER.getImageN("map_new", 20000) : nullptr;
    const bool isAllVisible = gwv.isAllVisible();
    for(int x = firstPt.x; x <= lastPt.x; ++x)
    {
        for(int y = firstPt.y; y <= lastPt.y; ++y)
        {
            // Coordinate transform
            Position curOffset;
            MapPoint pt = terrainRenderer.convertCoords(Position(x, y), &curOffset);

            const auto* no = getWorld().getSpecObj<noBaseBuilding>(pt);
            if(!no)
                continue;

            Position curPos = getWorld().getNodePos(pt) - offset + curOffset;
            curPos.y -= 22;

            // Is object not belonging to local player?
            if(no->getPlayer() != gwv.getPlayerId())
            {
                if(!isAllVisible && gwv.getVisibility(pt, false) != Visibility::Visible)
                    continue;
                if(attackAidImage && gwv.getNumSoldiersForAttack(pt) > 0)
                    attackAidImage->drawFull(curPos - DrawPoint(0, attackAidImage->getHeight()));
                // Do not draw enemy productivity overlay unless the related cheat is on
                if(!showEnemyProductivity)
                    continue;
            }

            // Draw object name
            if(show_names)
            {
                unsigned color = (no->getGOT() == GO_Type::Buildingsite) ? COLOR_GREY : COLOR_YELLOW;
                SmallFont->draw(curPos, _(BUILDING_NAMES[no->getBuildingType()]),
                                FontStyle::CENTER | FontStyle::VCENTER, color);
                curPos.y += SmallFont->getHeight();
            }

            // Draw productivity/soldiers
            if(show_productivity)
                drawProductivity(*no, curPos);
        }
    }
}

void GameWorldView::drawProductivity(const noBaseBuilding& no, const DrawPoint& curPos)
{
    const GO_Type got = no.getGOT();
    if(got == GO_Type::Buildingsite)
    {
        unsigned color = COLOR_GREY;

        unsigned short p = static_cast<const noBuildingSite&>(no).getBuildProgress();
        SmallFont->draw(curPos, (boost::format("(%1% %%)") % p).str(), FontStyle::CENTER | FontStyle::VCENTER, color);
    } else if(got == GO_Type::NobUsual || got == GO_Type::NobShipyard || got == GO_Type::NobTemple)
    {
        const auto& n = static_cast<const nobUsual&>(no);
        std::string text;
        unsigned color = COLOR_0_PERCENT;

        if(!n.hasWorker())
            text = _("(House unoccupied)");
        else if(n.isProductionDisabledVirtual())
            text = _("(stopped)");
        else
        {
            // Catapult and Lookout tower doesn't have productivity!
            if(n.getBuildingType() == BuildingType::Catapult || n.getBuildingType() == BuildingType::LookoutTower)
                return;

            unsigned short p = n.getProductivity();
            text = helpers::toString(p) + " %";
            if(p >= 60)
                color = COLOR_60_PERCENT;
            else if(p >= 30)
                color = COLOR_30_PERCENT;
            else if(p >= 20)
                color = COLOR_20_PERCENT;
        }
        SmallFont->draw(curPos, text, FontStyle::CENTER | FontStyle::VCENTER, color);
    } else if(got == GO_Type::NobMilitary)
    {
        // Display amount of soldiers
        unsigned soldiers_count = static_cast<const nobMilitary&>(no).getNumTroops();
        std::string sSoldiers;
        if(soldiers_count == 1)
            sSoldiers = _("(1 soldier)");
        else
            sSoldiers = boost::str(boost::format(_("(%d soldiers)")) % soldiers_count);

        SmallFont->draw(curPos, sSoldiers, FontStyle::CENTER | FontStyle::VCENTER,
                        (soldiers_count > 0) ? COLOR_YELLOW : COLOR_RED);
    }
}

void GameWorldView::drawFigures(const MapPoint& pt, const DrawPoint& curPos,
                                std::vector<ObjectBetweenLines>& objsBetweenRows) const
{
    for(noBase& figure : getWorld().getFigures(pt))
    {
        if(figure.isMoving())
        {
            // Drawn from above
            Direction curMoveDir = static_cast<noMovable&>(figure).getCurMoveDir();
            if(curMoveDir == Direction::NorthEast || curMoveDir == Direction::NorthWest)
                continue;
            // Draw later
            objsBetweenRows.push_back(ObjectBetweenLines(figure, curPos));
        } else if(figure.getGOT() == GO_Type::Ship)
            objsBetweenRows.push_back(ObjectBetweenLines(figure, curPos)); // TODO: Why special handling for ships?
        else
            figure.draw(curPos); // Draw normally
    }
}

void GameWorldView::drawMovingFiguresFromBelow(const TerrainRenderer& terrainRenderer, const DrawPoint& curPos,
                                               std::vector<ObjectBetweenLines>& objsBetweenRows)
{
    // First draw figures moving towards this point from below
    for(Direction dir : {Direction::NorthEast, Direction::NorthWest})
    {
        // Get figures opposite the current dir and check if they are moving in this dir
        // Coordinates transform
        Position curOffset;
        MapPoint curPt = terrainRenderer.convertCoords(getNeighbour(curPos, dir + 3u), &curOffset);
        Position figPos = getWorld().getNodePos(curPt) - offset + curOffset;

        for(noBase& figure : getWorld().getFigures(curPt))
        {
            if(figure.isMoving() && static_cast<noMovable&>(figure).getCurMoveDir() == dir)
                objsBetweenRows.push_back(ObjectBetweenLines(figure, figPos));
        }
    }
}

constexpr auto getBqImgs()
{
    helpers::EnumArray<unsigned, BuildingQuality> imgs{};
    imgs[BuildingQuality::Flag] = 50;
    imgs[BuildingQuality::Hut] = 51;
    imgs[BuildingQuality::House] = 52;
    imgs[BuildingQuality::Castle] = 53;
    imgs[BuildingQuality::Mine] = 54;
    imgs[BuildingQuality::Harbor] = 55;
    return imgs;
}

void GameWorldView::drawConstructionAid(const MapPoint& pt, const DrawPoint& curPos)
{
    BuildingQuality bq = gwv.getBQ(pt);
    if(bq != BuildingQuality::Nothing)
    {
        constexpr auto bqImgs = getBqImgs();
        auto* bm = LOADER.getMapTexture(bqImgs[bq]);
        // Draw building quality icon
        bm->drawFull(curPos);
        // Show ability to construct military buildings
        if(getWorld().getGGS().isEnabled(AddonId::MILITARY_AID))
        {
            if(!getWorld().isMilitaryBuildingNearNode(pt, gwv.getPlayerId())
               && (bq == BuildingQuality::Hut || bq == BuildingQuality::House || bq == BuildingQuality::Castle
                   || bq == BuildingQuality::Harbor))
                LOADER.getImageN("map_new", 20000)->drawFull(curPos - DrawPoint(-1, bm->getSize().y + 5));
        }
    }
}

void GameWorldView::drawObject(const MapPoint& pt, const DrawPoint& curPos) const
{
    noBase* obj = getWorld().getNode(pt).obj;
    if(!obj)
        return;

    obj->draw(curPos);
}

void GameWorldView::drawBoundaryStone(const MapPoint& pt, const DrawPoint pos, Visibility vis)
{
    if(vis == Visibility::Invisible)
        return;

    const bool isFoW = vis == Visibility::FogOfWar;

    const BoundaryStones& boundary_stones =
      isFoW ? gwv.getYoungestFOWNode(pt).boundary_stones : getWorld().getNode(pt).boundary_stones;
    const unsigned char owner = boundary_stones[BorderStonePos::OnPoint];

    if(!owner)
        return;

    const Nation nation = getWorld().getPlayer(owner - 1).nation;
    unsigned player_color = getWorld().getPlayer(owner - 1).color;
    if(isFoW)
        player_color = calcPlayerFOWDrawColor(player_color);

    const auto curVertexPos = gwv.getTerrainRenderer().getVertexPos(pt);
    for(const auto bPos : helpers::EnumRange<BorderStonePos>{})
    {
        DrawPoint curPos;
        if(bPos == BorderStonePos::OnPoint)
            curPos = pos;
        else if(boundary_stones[bPos])
            curPos = pos
                     - DrawPoint((curVertexPos - gwv.getTerrainRenderer().getNeighbourVertexPos(pt, toDirection(bPos)))
                                 / 2.0f);
        else
            continue;
        LOADER.boundary_stone_cache[nation].draw(curPos, isFoW ? FOW_DRAW_COLOR : COLOR_WHITE, player_color);
    }
}

void GameWorldView::drawResource(const MapPoint& pt, DrawPoint curPos, const Cheats::ResourceRevealMode resRevealMode)
{
    using RRM = Cheats::ResourceRevealMode;

    if(resRevealMode == RRM::Nothing)
        return;

    const Resource res = gwv.getNode(pt).resources;
    const auto amount = res.getAmount();

    if(!amount)
        return;

    GoodType gt = GoodType::Nothing;
    RTTR_Assert(resRevealMode >= RRM::Ores);
    switch(res.getType())
    {
        case ResourceType::Iron: gt = GoodType::IronOre; break;
        case ResourceType::Gold: gt = GoodType::Gold; break;
        case ResourceType::Coal: gt = GoodType::Coal; break;
        case ResourceType::Granite: gt = GoodType::Stones; break;
        case ResourceType::Water:
            if(resRevealMode < RRM::Water)
                return;
            gt = GoodType::Water;
            break;
        case ResourceType::Fish:
            if(resRevealMode < RRM::Fish)
                return;
            gt = GoodType::Fish;
            break;
        case ResourceType::Nothing: return;
    }

    if(auto* bm = LOADER.getWareTex(gt))
    {
        for([[maybe_unused]] const auto i : helpers::range(amount))
        {
            bm->drawFull(curPos);
            curPos.y -= 4;
        }
    }
}

void GameWorldView::toggleShowBQ()
{
    show_bq = !show_bq;
    saveIngameSettingsValues();
    onHudSettingsChanged();
}

void GameWorldView::toggleShowNames()
{
    show_names = !show_names;
    saveIngameSettingsValues();
    onHudSettingsChanged();
}

void GameWorldView::toggleShowProductivity()
{
    show_productivity = !show_productivity;
    saveIngameSettingsValues();
    onHudSettingsChanged();
}

void GameWorldView::toggleShowNamesAndProductivity()
{
    if(show_productivity && show_names)
        show_productivity = show_names = false;
    else
        show_productivity = show_names = true;
    saveIngameSettingsValues();
    onHudSettingsChanged();
}

void GameWorldView::copyHudSettingsTo(GameWorldView& other, bool copyBQ) const
{
    other.show_bq = (copyBQ ? show_bq : false);
    other.show_names = show_names;
    other.show_productivity = show_productivity;
}

void GameWorldView::moveBy(const DrawPoint& numPixels)
{
    moveTo(offset + numPixels);
}

void GameWorldView::moveTo(const DrawPoint& newPos)
{
    offset = newPos;
    DrawPoint size(getWorld().getWidth() * TR_W, getWorld().getHeight() * TR_H);
    if(size.x && size.y)
    {
        offset.x %= size.x;
        offset.y %= size.y;

        if(offset.x < 0)
            offset.x += size.x;
        if(offset.y < 0)
            offset.y += size.y;
    }

    calcFxLx();
}

void GameWorldView::moveToMapPt(const MapPoint pt)
{
    if(!pt.isValid())
        return;

    lastOffset = offset;
    Position nodePos = getWorld().getNodePos(pt);

    moveTo(nodePos - getSize() / 2u);
}

void GameWorldView::moveToLastPosition()
{
    Position newLastOffset = offset;

    moveTo(lastOffset);

    lastOffset = newLastOffset;
}

unsigned GameWorldView::getBuildingRadius(BuildingType bld) const
{
    switch(bld)
    {
        // Military buildings (territory influence radius)
        case BuildingType::Barracks: return MILITARY_RADIUS[0];
        case BuildingType::Guardhouse: return MILITARY_RADIUS[1];
        case BuildingType::Watchtower: return MILITARY_RADIUS[2];
        case BuildingType::Fortress: return MILITARY_RADIUS[3];
        case BuildingType::Headquarters: return HQ_RADIUS;
        case BuildingType::HarborBuilding: return HARBOR_RADIUS;

        // Scouting visibility range
        case BuildingType::LookoutTower: return VISUALRANGE_LOOKOUTTOWER;
        // Catapult attack range
        case BuildingType::Catapult: return CATAPULT_MAX_TARGET_RANGE;
        case BuildingType::Hunter:
        case BuildingType::Skinner: return ANIMAL_RADIUS;
        // Mines — miner stays inside and extracts from adjacent tiles
        case BuildingType::GraniteMine:
        case BuildingType::CoalMine:
        case BuildingType::IronMine:
        case BuildingType::GoldMine:
        case BuildingType::Well: // Well uses the same radius
            return MINER_RADIUS;
        // Farmhand-based buildings — worker goes out to gather resources from the map.
        case BuildingType::Charburner:
        case BuildingType::Farm:
        case BuildingType::Fishery:
        case BuildingType::Forester:
        case BuildingType::Quarry:
        case BuildingType::Vineyard:
        case BuildingType::Woodcutter:
        {
            return nofFarmhand::getWorkRadius(getWorld().getGGS(), BLD_WORK_DESC[bld].job.value());
        }
        // Remaining building types have no relevant radius
        case BuildingType::Armory:
        case BuildingType::Bakery:
        case BuildingType::Brewery:
        case BuildingType::DonkeyBreeder:
        case BuildingType::Ironsmelter:
        case BuildingType::LeatherWorks:
        case BuildingType::Metalworks:
        case BuildingType::Mill:
        case BuildingType::Mint:
        case BuildingType::Nothing9:
        case BuildingType::PigFarm:
        case BuildingType::Sawmill:
        case BuildingType::Shipyard:
        case BuildingType::Slaughterhouse:
        case BuildingType::Storehouse:
        case BuildingType::Tannery:
        case BuildingType::Temple:
        case BuildingType::Winery: return 0;
    }
    BOOST_UNREACHABLE_RETURN(0); // LCOV_EXCL_LINE
}

void GameWorldView::addDrawNodeCallback(IDrawNodeCallback* newCallback)
{
    RTTR_Assert(newCallback);
    drawNodeCallbacks.push_back(newCallback);
}

void GameWorldView::removeDrawNodeCallback(IDrawNodeCallback* callbackToRemove)
{
    auto itPos = helpers::find(drawNodeCallbacks, callbackToRemove);
    RTTR_Assert(itPos != drawNodeCallbacks.end());
    drawNodeCallbacks.erase(itPos);
}

void GameWorldView::showRadiusPreview(MapPoint center, unsigned radius)
{
    if(radiusPreview_ && radiusPreview_->center == center && radiusPreview_->radius == radius)
        return;
    std::vector<Position> pts;
    for(const auto& [mapPt, dist] : getWorld().getPointsInRadius(center, radius, ReturnMapPointWithRadius{}))
    {
        if(dist == radius)
            pts.push_back(getWorld().getNodePos(mapPt));
    }
    radiusPreview_ = RadiusPreview{center, radius, std::move(pts)};
}

DrawPoint GameWorldView::snapToNearestCopy(const DrawPoint pt, const DrawPoint ref, const Extent mapSize)
{
    // Find how many map sizes separate `pt` from `ref`, round to the nearest integer number of wraps.
    const auto k = PointF(ref - pt) / mapSize;
    const auto kRounded = PointF(std::round(k.x), std::round(k.y));
    // Shift `pt` by that many map sizes to get the nearest toroidal copy.
    return pt + DrawPoint(kRounded) * mapSize;
}

void GameWorldView::drawRadiusOutline()
{
    if(!radiusPreview_)
        return;

    const auto& world = getWorld();

    const MapExtent mapSize = world.getSize();
    constexpr unsigned BORDER_COLOR = 0xFFFF0000;
    constexpr auto BORDER_SIZE = Extent::all(5);
    const Extent mapPxSize = mapSize * Extent(TR_W, TR_H);

    // Screen position of the center vertex.
    // selPtOffset accounts for the pixel shift when the map wraps at the seam.
    const DrawPoint centerScr = world.getNodePos(radiusPreview_->center) + selPtOffset;

    for(auto screenPt : radiusPreview_->outline)
    {
        screenPt = snapToNearestCopy(screenPt, centerScr, mapPxSize) - offset;
        Window::drawRectangle(Rect(screenPt - BORDER_SIZE / 2, BORDER_SIZE), BORDER_COLOR);
    }
}

void GameWorldView::updateRadiusPreviewForMousePos()
{
    const auto& world = getWorld();
    std::optional<BuildingType> bldType;
    switch(gwv.getVisibility(selPt))
    {
        case Visibility::Visible:
        {
            const auto* bld = world.getSpecObj<noBaseBuilding>(selPt);
            if(bld)
                bldType = bld->getBuildingType();
        }
        break;
        case Visibility::FogOfWar:
        {
            const FOWObject* fow = gwv.getYoungestFOWObject(selPt);
            if(fow && fow->getType() == FoW_Type::Building)
                bldType = static_cast<const fowBuilding&>(*fow).getBuildingType();
        }
        break;
        case Visibility::Invisible: break;
    }

    if(bldType)
    {
        const unsigned bldRadius = getBuildingRadius(*bldType);
        if(bldRadius > 0)
            showRadiusPreview(selPt, bldRadius);
        else
            hideRadiusPreview();
    } else
        hideRadiusPreview();
}

void GameWorldView::calcFxLx()
{
    // Calc first and last point in map units (with 1 extra for incomplete triangles)
    firstPt.x = offset.x / TR_W - 1;
    firstPt.y = offset.y / TR_H - 1;
    lastPt.x = (offset.x + size_.x) / TR_W + 1;
    const auto maxAltitude = gwv.getMaxNodeAltitude();
    lastPt.y = (offset.y + size_.y + maxAltitude * HEIGHT_FACTOR) / TR_H + 1;

    if(effectiveZoomFactor_ != 1.f) //-V550
    {
        // Calc pixels we can remove from sides, as they are not drawn due to zoom
        PointF diff(size_.x - size_.x / effectiveZoomFactor_, size_.y - size_.y / effectiveZoomFactor_);
        // Stay centered by removing half the pixels from opposite sites
        diff = diff / 2.f;
        // Convert to map points
        diff.x /= TR_W;
        diff.y /= TR_H;
        // Don't remove to much
        diff.x = std::floor(diff.x);
        diff.y = std::floor(diff.y);
        firstPt = Position(PointF(firstPt) + diff);
        lastPt = Position(PointF(lastPt) - diff);
    }
}

void GameWorldView::resize(const Extent& newSize)
{
    size_ = newSize;
    calcFxLx();
}

void GameWorldView::saveIngameSettingsValues() const
{
    auto& ingameSettings = SETTINGS.ingame;
    ingameSettings.showBQ = show_bq;
    ingameSettings.showNames = show_names;
    ingameSettings.showProductivity = show_productivity;
}

void GameWorldView::updateEffectiveZoomFactor()
{
    // partially "undo" GUI scale depending on DPI scale
    // => zoom levels should look the same on screens with different DPI regardless of GUI scale
    effectiveZoomFactor_ = VIDEODRIVER.getGuiScale().screenToView(zoomFactor_ * VIDEODRIVER.getDpiScale());
}
