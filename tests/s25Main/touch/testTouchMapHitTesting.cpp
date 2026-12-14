// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Cheats.h"
#include "GamePlayer.h"
#include "NodalObjectTypes.h"
#include "PointOutput.h"
#include "WindowManager.h"
#include "buildings/noBuilding.h"
#include "buildings/nobMilitary.h"
#include "driver/MouseCoords.h"
#include "factories/BuildingFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "ingameWindows/iwAction.h"
#include "integration/GameInterfaceFixture.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "touch/MapHitTesting.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameTypes/MapTypes.h"
#include "gameData/MapConsts.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>

namespace {

/// A world with two players and a view of its own, so the tap resolution can be tested without the desktop
struct MapHitFixture : uiHelper::Fixture, WorldFixture<CreateEmptyWorld, 2, 40, 20>
{
    GameWorldViewer viewer{0, world};
    GameWorldView view{viewer, Position(0, 0), Extent(800, 600)};

    /// Screen position of the node of a map point (same coordinates as MouseCoords::pos)
    Position screenPos(const MapPoint pt) const { return view.mapToViewPos(world.getNodePos(pt) - view.getOffset()); }

    /// Remove any ownership from the area, so only the points a test owns have an action
    void neutral(const MapPoint center, const unsigned radius = 2)
    {
        for(const MapPoint pt : world.getPointsInRadiusWithCenter(center, radius))
            world.setOwner(pt, 0);
    }

    /// Give the point and its surroundings to a player, so a building spot or flag is valid there
    void ownArea(const MapPoint pt, const unsigned char player = 0, const unsigned radius = 2)
    {
        for(const MapPoint cur : world.getPointsInRadiusWithCenter(pt, radius))
            world.setOwner(cur, player + 1);
    }

    /// Give only the node itself to a player. Enough for an owned building, whose action does not depend on territory
    void ownPoint(const MapPoint pt, const unsigned char player = 0) { world.setOwner(pt, player + 1); }

    /// Clear the owner of a point that should only offer the watch tab
    MapPoint lupePoint(const MapPoint pt)
    {
        world.setOwner(pt, 0);
        BOOST_TEST_REQUIRE(!viewer.isOwner(pt));
        BOOST_TEST_REQUIRE(viewer.getBQ(pt) == BuildingQuality::Nothing);
        return pt;
    }

    MapPoint resolve(const Position fingerPos, const MapPoint original, const bool isRoadBuilding = false) const
    {
        MouseCoords mc(fingerPos);
        mc.num_tfingers = 1;
        return touch::resolveMapTap(view, mc, original, isRoadBuilding);
    }

    MapPoint resolveMouse(const Position fingerPos, const MapPoint original) const
    {
        MouseCoords mc(fingerPos);
        mc.num_tfingers = 0;
        return touch::resolveMapTap(view, mc, original, false);
    }

    void zoom(const float factor) { view.setZoomFactor(factor, false); }
};

bool isBuildingSite(const GameWorldBase& world, const MapPoint pt)
{
    return world.getNO(pt)->getType() == NodalObjectType::Buildingsite;
}

bool isFlag(const GameWorldBase& world, const MapPoint pt)
{
    return world.getNO(pt)->getType() == NodalObjectType::Flag;
}

} // namespace

BOOST_AUTO_TEST_SUITE(TouchMapHitTesting)

BOOST_FIXTURE_TEST_CASE(MapToViewPosIsInverseOfViewPosToMap, MapHitFixture)
{
    const std::array<Position, 4> points = {Position(0, 0), Position(1, 2), Position(123, 456), Position(799, 599)};
    for(const float zoomFactor : {0.5f, 0.75f, 1.f, 1.5f, 3.f})
    {
        zoom(zoomFactor);
        for(const Position origin : {Position(0, 0), Position(13, -7), Position(-120, 45)})
        {
            view.setPos(origin);
            for(const DrawPoint offset : {DrawPoint(0, 0), DrawPoint(17, -9), DrawPoint(123, 45)})
            {
                view.moveTo(offset);
                for(const Position pt : points)
                {
                    const Position back = view.mapToViewPos(view.viewPosToMap(pt));
                    BOOST_TEST(std::abs(back.x - pt.x) <= 2);
                    BOOST_TEST(std::abs(back.y - pt.y) <= 2);
                }
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(MagnetUsesTheCurrentZoom, MapHitFixture)
{
    const MapPoint bldPt(20, 4);
    neutral(bldPt);
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);
    BOOST_TEST_REQUIRE(viewer.isOwner(bldPt));
    const MapPoint original = lupePoint(world.getNeighbour(bldPt, Direction::East));

    // The reach is measured in view points: 8 map pixels are 4 view points at 50 % and 24 at 300 %, both inside the
    // 44 point reach of the building.
    zoom(0.5f);
    BOOST_TEST(resolve(screenPos(bldPt) + Position(4, 0), original) == bldPt);
    zoom(3.f);
    BOOST_TEST(resolve(screenPos(bldPt) + Position(24, 0), original) == bldPt);
    // 36 map pixels are inside at 50 % (18 view points) but outside at 300 % (108 view points)
    zoom(0.5f);
    BOOST_TEST(resolve(screenPos(bldPt) + Position(18, 0), original) == bldPt);
    zoom(3.f);
    BOOST_TEST(resolve(screenPos(bldPt) + Position(108, 0), original) == original);
}

BOOST_FIXTURE_TEST_CASE(MapToViewPosUsesTheZoomOfARunningAnimation, MapHitFixture)
{
    // Start a zoom animation to 300 % but only advance it by one frame: the current zoom is still about 100 %
    view.setZoomFactor(3.f, true);
    BOOST_TEST(view.getCurrentTargetZoomFactor() == 3.f);
    view.setNextZoomFactor();

    // The projection must use the current zoom (about 1x), not the target zoom (3x)
    const int nodeDistance = std::abs(view.mapToViewPos(Position(0, TR_H)).y - view.mapToViewPos(Position(0, 0)).y);
    BOOST_TEST(nodeDistance < 2 * TR_H);
    BOOST_TEST(nodeDistance > TR_H / 2);
}

BOOST_FIXTURE_TEST_CASE(MouseKeepsTheExactPoint, MapHitFixture)
{
    const MapPoint bldPt(20, 4);
    neutral(bldPt);
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);
    const MapPoint original = lupePoint(world.getNeighbour(bldPt, Direction::East));

    // The finger is directly on the building, but the event is a mouse event
    BOOST_TEST(resolveMouse(screenPos(bldPt), original) == original);
}

BOOST_FIXTURE_TEST_CASE(RoadBuildingKeepsTheExactPoint, MapHitFixture)
{
    const MapPoint bldPt(20, 4);
    neutral(bldPt);
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);
    const MapPoint original = lupePoint(world.getNeighbour(bldPt, Direction::East));

    BOOST_TEST(resolve(screenPos(bldPt), original, true) == original);
}

BOOST_FIXTURE_TEST_CASE(EmptyFieldWithoutActionStaysUnchanged, MapHitFixture)
{
    const MapPoint original(20, 4);
    neutral(original);
    BOOST_TEST(resolve(screenPos(original), original) == original);
}

BOOST_FIXTURE_TEST_CASE(OwnFinishedBuildingAttractsWithinItsReach, MapHitFixture)
{
    const MapPoint bldPt(20, 4);
    neutral(bldPt);
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);
    const MapPoint original = lupePoint(world.getNeighbour(bldPt, Direction::East));

    // 15 points are inside the reach
    BOOST_TEST(resolve(screenPos(bldPt) + Position(15, 0), original) == bldPt);
    // 70 points are clearly outside
    BOOST_TEST(resolve(screenPos(bldPt) + Position(70, 0), original) == original);
}

BOOST_FIXTURE_TEST_CASE(OwnBuildingSiteUsesItsReach, MapHitFixture)
{
    const MapPoint sitePt(20, 4);
    neutral(sitePt);
    ownArea(sitePt);
    BOOST_TEST_REQUIRE(viewer.getBQ(sitePt) >= BuildingQuality::Mine);
    world.SetBuildingSite(BuildingType::Woodcutter, sitePt, 0);
    BOOST_TEST_REQUIRE(isBuildingSite(world, sitePt));

    // A point two nodes away is still a pure watch point
    const MapPoint original = lupePoint(world.getNeighbour2(sitePt, 6));

    // 15 points are inside the reach
    BOOST_TEST(resolve(screenPos(sitePt) + Position(15, 0), original) == sitePt);
    // 70 points are outside
    BOOST_TEST(resolve(screenPos(sitePt) + Position(70, 0), original) == original);
}

BOOST_FIXTURE_TEST_CASE(OwnFlagUsesItsReach, MapHitFixture)
{
    const MapPoint flagPt(20, 4);
    neutral(flagPt);
    ownArea(flagPt);
    BOOST_TEST_REQUIRE(viewer.getBQ(flagPt) >= BuildingQuality::Mine);
    BOOST_TEST_REQUIRE(world.SetFlag(flagPt, 0));
    BOOST_TEST_REQUIRE(isFlag(world, flagPt));

    const MapPoint original = lupePoint(world.getNeighbour2(flagPt, 6));

    // 13 points are inside the reach
    BOOST_TEST(resolve(screenPos(flagPt) + Position(13, 0), original) == flagPt);
    // 70 points are outside
    BOOST_TEST(resolve(screenPos(flagPt) + Position(70, 0), original) == original);
}

BOOST_FIXTURE_TEST_CASE(OwnBuildSpotUsesItsReach, MapHitFixture)
{
    const MapPoint spotPt(20, 4);
    neutral(spotPt);
    ownArea(spotPt);
    BOOST_TEST_REQUIRE(viewer.getBQ(spotPt) >= BuildingQuality::Mine);

    // Two nodes away: clearing this point does not break the territory of the build spot
    const MapPoint original = lupePoint(world.getNeighbour2(spotPt, 6));

    // 11 points are inside the reach
    BOOST_TEST(resolve(screenPos(spotPt) + Position(11, 0), original) == spotPt);
    // 70 points are outside
    BOOST_TEST(resolve(screenPos(spotPt) + Position(70, 0), original) == original);
}

BOOST_FIXTURE_TEST_CASE(DirectBuildingSiteBeatsANearbyBuilding, MapHitFixture)
{
    const MapPoint sitePt(20, 4);
    const MapPoint bldPt = world.getNeighbour(sitePt, Direction::East);
    neutral(sitePt);
    ownArea(sitePt);
    BOOST_TEST_REQUIRE(viewer.getBQ(sitePt) >= BuildingQuality::Mine);
    world.SetBuildingSite(BuildingType::Woodcutter, sitePt, 0);
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);

    // The building is hit directly, but the site was selected: it must win
    BOOST_TEST(resolve(screenPos(bldPt), sitePt) == sitePt);
}

BOOST_FIXTURE_TEST_CASE(DirectFlagBeatsANearbyBuilding, MapHitFixture)
{
    const MapPoint flagPt(20, 4);
    const MapPoint bldPt = world.getNeighbour(flagPt, Direction::East);
    neutral(flagPt);
    ownArea(flagPt);
    BOOST_TEST_REQUIRE(viewer.getBQ(flagPt) >= BuildingQuality::Mine);
    BOOST_TEST_REQUIRE(world.SetFlag(flagPt, 0));
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);

    BOOST_TEST(resolve(screenPos(bldPt), flagPt) == flagPt);
}

BOOST_FIXTURE_TEST_CASE(DirectBuildSpotBeatsANearbyBuilding, MapHitFixture)
{
    const MapPoint spotPt(20, 4);
    const MapPoint bldPt = world.getNeighbour(spotPt, Direction::East);
    neutral(spotPt);
    ownArea(spotPt);
    BOOST_TEST_REQUIRE(viewer.getBQ(spotPt) >= BuildingQuality::Mine);
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);

    BOOST_TEST(resolve(screenPos(bldPt), spotPt) == spotPt);
}

BOOST_FIXTURE_TEST_CASE(NearerBuildingWinsAtEqualPriority, MapHitFixture)
{
    const MapPoint bld1(20, 4);
    const MapPoint bld2 = world.getNeighbour(bld1, Direction::East);
    neutral(bld1);
    ownPoint(bld1);
    ownPoint(bld2);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bld1, 0, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bld2, 0, Nation::Romans);

    // A common neighbour of both buildings is only a watch point
    const MapPoint original = world.getNeighbour(bld1, Direction::SouthEast);
    BOOST_TEST_REQUIRE(viewer.getBQ(original) == BuildingQuality::Nothing);

    // At 50 % both are in reach, the finger is closer to the first one
    zoom(0.5f);
    BOOST_TEST(resolve(screenPos(bld1) + Position(13, 0), original) == bld1);
}

BOOST_FIXTURE_TEST_CASE(FinishedBuildingBeatsABuildingSite, MapHitFixture)
{
    const MapPoint sitePt(20, 4);
    const MapPoint bldPt = world.getNeighbour(sitePt, Direction::East);
    neutral(sitePt);
    ownArea(sitePt);
    BOOST_TEST_REQUIRE(viewer.getBQ(sitePt) >= BuildingQuality::Mine);
    world.SetBuildingSite(BuildingType::Woodcutter, sitePt, 0);
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);

    const MapPoint original = lupePoint(world.getNeighbour(sitePt, Direction::SouthEast));

    // At 50 % both are in reach and the finger is closer to the site, but the finished building has the higher priority
    zoom(0.5f);
    BOOST_TEST(resolve(screenPos(sitePt) + Position(13, 0), original) == bldPt);
}

BOOST_FIXTURE_TEST_CASE(ForeignProductionBuildingDoesNotAttract, MapHitFixture)
{
    const MapPoint bldPt(20, 4);
    neutral(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 1, Nation::Romans);
    world.setVisibility(bldPt, 0, Visibility::Visible);
    BOOST_TEST_REQUIRE(viewer.getVisibility(bldPt) == Visibility::Visible);
    const MapPoint original = lupePoint(world.getNeighbour(bldPt, Direction::East));

    BOOST_TEST(resolve(screenPos(bldPt) + Position(10, 0), original) == original);
}

BOOST_FIXTURE_TEST_CASE(AttackableMilitaryBuildingAttracts, MapHitFixture)
{
    const MapPoint bldPt(20, 4);
    neutral(bldPt);
    auto* mil = static_cast<nobMilitary*>(
      BuildingFactory::createBuilding(world, BuildingType::Barracks, bldPt, 1, Nation::Romans));
    const MapPoint flagPt = mil->getFlagPos();
    world.addFigure(flagPt, std::make_unique<nofPassiveSoldier>(flagPt, 1, mil, mil, 0)).actAtFirst();
    RTTR_SKIP_GFS(50);
    BOOST_TEST_REQUIRE(!mil->isNewBuilt());
    world.setVisibility(bldPt, 0, Visibility::Visible);
    BOOST_TEST_REQUIRE(viewer.getVisibility(bldPt) == Visibility::Visible);
    const MapPoint original = lupePoint(world.getNeighbour(bldPt, Direction::East));

    BOOST_TEST(resolve(screenPos(bldPt) + Position(10, 0), original) == bldPt);
}

BOOST_FIXTURE_TEST_CASE(NewMilitaryBuildingDoesNotAttract, MapHitFixture)
{
    const MapPoint bldPt(20, 4);
    neutral(bldPt);
    auto* mil = static_cast<nobMilitary*>(
      BuildingFactory::createBuilding(world, BuildingType::Barracks, bldPt, 1, Nation::Romans));
    BOOST_TEST_REQUIRE(mil->isNewBuilt());
    world.setVisibility(bldPt, 0, Visibility::Visible);
    BOOST_TEST_REQUIRE(viewer.getVisibility(bldPt) == Visibility::Visible);
    const MapPoint original = lupePoint(world.getNeighbour(bldPt, Direction::East));

    BOOST_TEST(resolve(screenPos(bldPt) + Position(10, 0), original) == original);
}

BOOST_FIXTURE_TEST_CASE(DecorationDoesNotAttract, MapHitFixture)
{
    const MapPoint treePt(20, 4);
    neutral(treePt);
    world.setNO(treePt, new noTree(treePt, 0, 3));
    world.setVisibility(treePt, 0, Visibility::Visible);
    const MapPoint original = lupePoint(world.getNeighbour(treePt, Direction::East));

    BOOST_TEST(resolve(screenPos(treePt) + Position(10, 0), original) == original);
}

BOOST_FIXTURE_TEST_CASE(BuildingAtTheMapSeamIsFound, MapHitFixture)
{
    const MapPoint bldPt(0, 4);
    neutral(bldPt);
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);
    const MapPoint original = lupePoint(world.getNeighbour(bldPt, Direction::East));

    // The finger is at the opposite toroidal copy of the building
    const Position mapWidth(static_cast<int>(world.getSize().x * TR_W), 0);
    const Position finger = view.mapToViewPos(world.getNodePos(bldPt) + mapWidth - view.getOffset());
    BOOST_TEST(resolve(finger + Position(5, 0), original) == bldPt);
}

BOOST_FIXTURE_TEST_CASE(ResolvingIsRepeatable, MapHitFixture)
{
    const MapPoint bldPt(20, 4);
    neutral(bldPt);
    ownPoint(bldPt);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);
    const MapPoint original = lupePoint(world.getNeighbour(bldPt, Direction::East));
    const Position finger = screenPos(bldPt) + Position(10, 0);

    for(int i = 0; i < 5; i++)
        BOOST_TEST(resolve(finger, original) == bldPt);
}

BOOST_FIXTURE_TEST_CASE(ContextClickUsesTheResolvedPoint, GameInterfaceFixture)
{
    GameWorld& world = worldFixture.world;
    auto* video = uiHelper::getVideoDriver();

    // A flag two nodes away from the initial selection (0, 0). The mock desktop never draws the map, so the selection
    // stays at (0, 0) and is a pure watch point.
    const MapPoint flagPt(2, 0);
    for(const MapPoint pt : world.getPointsInRadiusWithCenter(flagPt, 2))
        world.setOwner(pt, 1);
    // The initial selection must stay a pure watch point, even if the HQ territory reaches it
    world.setOwner(MapPoint(0, 0), 0);
    BOOST_TEST_REQUIRE(view->getViewer().getBQ(flagPt) >= BuildingQuality::Mine);
    BOOST_TEST_REQUIRE(world.SetFlag(flagPt, 0));
    BOOST_TEST_REQUIRE(isFlag(world, flagPt));

    const Position flagScreen = view->mapToViewPos(world.getNodePos(flagPt) - view->getOffset());
    const Position finger = flagScreen + Position(12, 0);

    MouseCoords direct(finger);
    direct.num_tfingers = 1;
    BOOST_TEST_REQUIRE(touch::resolveMapTap(*view, direct, MapPoint(0, 0), false) == flagPt);

    // Finger: the tap snaps to the flag and the action window uses the resolved point
    video->numTfinger_ = 1;
    MouseCoords down(finger);
    down.num_tfingers = 1;
    WINDOWMANAGER.msgLeftDown(down);
    video->tickCount_ += 10;
    MouseCoords up(finger);
    up.num_tfingers = 1;
    up.ldown = false;
    WINDOWMANAGER.msgLeftUp(up);
    BOOST_TEST_REQUIRE(gameDesktop->actionwindow);
    BOOST_TEST(gameDesktop->actionwindow->getSelectedPt() == flagPt);
    gameDesktop->actionwindow->close();
    WINDOWMANAGER.draw();

    // Mouse: the exact selection (0, 0) is used, the flag is not snapped to
    video->numTfinger_ = 0;
    WINDOWMANAGER.msgLeftDown(MouseCoords(finger));
    BOOST_TEST_REQUIRE(gameDesktop->actionwindow);
    BOOST_TEST(gameDesktop->actionwindow->getSelectedPt() == MapPoint(0, 0));
}

BOOST_FIXTURE_TEST_CASE(CheatBuildPointIsNotReplaced, GameInterfaceFixture)
{
    GameWorld& world = worldFixture.world;
    Cheats& cheats = gameDesktop->GI_GetCheats();
    cheats.toggleCheatMode();
    BOOST_TEST_REQUIRE(cheats.isCheatModeOn());

    // An owned building next to the initial selection
    const MapPoint bldPt(2, 0);
    world.setOwner(bldPt, 1);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, bldPt, 0, Nation::Romans);

    // The initial selection is a valid cheat building spot: unowned, no owned neighbour, buildable
    for(const MapPoint pt : world.getPointsInRadiusWithCenter(MapPoint(0, 0), 1))
        world.setOwner(pt, 0);
    BOOST_TEST_REQUIRE(cheats.canPlaceCheatBuilding(MapPoint(0, 0)));

    const Position bldScreen = view->mapToViewPos(world.getNodePos(bldPt) - view->getOffset());
    MouseCoords mc(bldScreen + Position(10, 0));
    mc.num_tfingers = 1;
    BOOST_TEST(touch::resolveMapTap(*view, mc, MapPoint(0, 0), false) == MapPoint(0, 0));
}

BOOST_AUTO_TEST_SUITE_END()
