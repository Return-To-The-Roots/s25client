// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/MapHitTesting.h"
#include "Cheats.h"
#include "GameInterface.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "addons/const_addons.h"
#include "buildings/noBuilding.h"
#include "buildings/nobMilitary.h"
#include "driver/MouseCoords.h"
#include "helpers/EnumRange.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noBase.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/Direction.h"
#include "gameTypes/MapTypes.h"
#include "gameData/BuildingProperties.h"
#include "gameData/MapConsts.h"
#include <cstdint>
#include <vector>

namespace touch {

namespace {

    /// Tap target classes ordered from the most to the least important action
    enum class TapPriority : unsigned
    {
        None = 0,
        BuildSpot = 1, ///< Usable building or flag spot, or a road that can be removed or upgraded
        OwnFlag = 2,
        SiteOrAttack = 3, ///< Attackable enemy building, allied warehouse, or own building site
        OwnBuilding = 4
    };

    /// Additional tap reach in view points for each target class
    constexpr unsigned tapRange(const TapPriority priority)
    {
        switch(priority)
        {
            case TapPriority::OwnBuilding: return 44;
            case TapPriority::SiteOrAttack: return 40;
            case TapPriority::OwnFlag: return 36;
            case TapPriority::BuildSpot: return 32;
            default: return 0;
        }
    }

    /// The action that the regular context click would offer at this point, without opening a window or changing the
    /// game
    TapPriority getTapPriority(const GameWorldView& view, const MapPoint pt)
    {
        const GameWorldViewer& viewer = view.getViewer();
        const GameWorldBase& world = view.getWorld();

        if(viewer.getShip(pt))
            return TapPriority::OwnBuilding;

        const noBase& obj = *world.getNO(pt);
        if(obj.getType() == NodalObjectType::Building && viewer.isOwner(pt))
            return TapPriority::OwnBuilding;
        if(obj.getType() == NodalObjectType::Buildingsite && viewer.isOwner(pt))
            return TapPriority::SiteOrAttack;

        // Mirrors the branches of dskGameInterface::ContextClick
        if(viewer.isOwner(pt))
        {
            const BuildingQuality bq = viewer.getBQ(pt);
            if(bq >= BuildingQuality::Mine || bq == BuildingQuality::Flag)
                return TapPriority::BuildSpot;
            if(obj.getType() == NodalObjectType::Flag)
                return TapPriority::OwnFlag;
            if(obj.getType() != NodalObjectType::Flag && obj.getType() != NodalObjectType::Building)
            {
                for(const Direction dir : helpers::EnumRange<Direction>{})
                {
                    if(viewer.getVisiblePointRoad(pt, dir) != PointRoad::None)
                        return TapPriority::BuildSpot;
                }
            }
        } else if(viewer.getVisibility(pt) == Visibility::Visible)
        {
            if(obj.getType() == NodalObjectType::Building)
            {
                const auto* building = world.getSpecObj<noBuilding>(pt);
                const BuildingType bt = building->getBuildingType();
                if(world.getGGS().isEnabled(AddonId::TRADE) && BuildingProperties::isWareHouse(bt)
                   && viewer.getPlayer().isAlly(building->getPlayer()))
                    return TapPriority::SiteOrAttack;
                if(BuildingProperties::isMilitary(bt))
                {
                    // A building that is not occupied yet cannot be attacked
                    if(!static_cast<const nobMilitary*>(building)->isNewBuilt())
                        return TapPriority::SiteOrAttack;
                }
                if(bt == BuildingType::Headquarters || bt == BuildingType::HarborBuilding)
                    return TapPriority::SiteOrAttack;
            }
        }

        return TapPriority::None;
    }

    /// Cheat mode adds a "build headquarters" button to the watch tab, so such a point is not a pure watch point
    bool hasCheatAction(const GameWorldView& view, const MapPoint pt)
    {
        const GameInterface* gi = view.getWorld().getGameInterface();
        return gi && gi->GI_GetCheats().canPlaceCheatBuilding(pt);
    }

} // namespace

MapPoint resolveMapTap(const GameWorldView& view, const MouseCoords& mc, const MapPoint original,
                       const bool isRoadBuilding)
{
    // Mouse, trackpad and pencil events have no finger, and road building has to stay exact
    if(mc.num_tfingers == 0 || isRoadBuilding)
        return original;

    // A directly hit action target is never replaced. Cheat mode adds an action to otherwise empty points.
    if(getTapPriority(view, original) != TapPriority::None || hasCheatAction(view, original))
        return original;

    const GameWorldBase& world = view.getWorld();
    const Extent mapPxSize = world.getSize() * Extent(TR_W, TR_H);
    const Position offset = view.getOffset();
    // Finger position in the same map pixel world as GetNodePos
    const Position fingerMapPos = view.viewPosToMap(mc.pos) + offset;

    MapPoint best = original;
    TapPriority bestPriority = TapPriority::None;
    std::int64_t bestDist2 = 0;

    // At most 19 points per tap: cheap enough for every tap
    for(const MapPoint candidate : world.getPointsInRadiusWithCenter(original, 2))
    {
        const TapPriority priority = getTapPriority(view, candidate);
        if(priority == TapPriority::None)
            continue;

        const unsigned range = tapRange(priority);
        const Position nodePos = world.getNodePos(candidate);
        // Use the nearest toroidal copy so buildings at the map seam are found as well
        const Position snappedPos = GameWorldView::snapToNearestCopy(nodePos, fingerMapPos, mapPxSize);
        const Position screenPos = view.mapToViewPos(snappedPos - offset);
        const Position diff = screenPos - mc.pos;
        const std::int64_t dist2 =
          static_cast<std::int64_t>(diff.x) * diff.x + static_cast<std::int64_t>(diff.y) * diff.y;

        if(dist2 > static_cast<std::int64_t>(range) * range)
            continue;

        // Higher priority first, then the shortest distance; ties keep the candidate list order
        if(priority > bestPriority || (priority == bestPriority && dist2 < bestDist2))
        {
            best = candidate;
            bestPriority = priority;
            bestDist2 = dist2;
        }
    }

    return best;
}

} // namespace touch
