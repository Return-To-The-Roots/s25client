// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "factories/BuildingFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "helpers/EnumArray.h"
#include "helpers/Range.h"
#include "ingameWindows/iwBuildingProductivities.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "gameTypes/MineResourceBehavior.h"
#include "gameTypes/Resource.h"
#include "gameData/BuildingProperties.h"
#include "gameData/JobConsts.h"
#include "rttr/test/random.hpp"
#include "s25util/warningSuppression.h"
#include <boost/test/unit_test.hpp>
#include <numeric>

using WorldFixtureEmpty2P = WorldFixture<CreateEmptyWorld, 2>;

BOOST_FIXTURE_TEST_CASE(Defeat, WorldFixtureEmpty2P)
{
    BOOST_TEST_REQUIRE(!world.getPlayer(0).isDefeated());
    BOOST_TEST_REQUIRE(!world.getPlayer(1).isDefeated());
    // Destroy HQ -> defeated
    world.destroyNO(world.getPlayer(1).getHQPos()); //-V522
    BOOST_TEST_REQUIRE(!world.getPlayer(0).isDefeated());
    BOOST_TEST_REQUIRE(world.getPlayer(1).isDefeated());
    // Destroy HQ but leave a military bld
    MapPoint milBldPos = world.makeMapPoint(world.getPlayer(0).getFirstWH()->getPos() + Position(4, 0)); //-V522
    auto* milBld = dynamic_cast<nobMilitary*>(
      BuildingFactory::createBuilding(world, BuildingType::Watchtower, milBldPos, 0, Nation::Babylonians));
    auto& sld = world.addFigure(milBldPos, std::make_unique<nofPassiveSoldier>(milBldPos, 0, milBld, milBld, 0));
    milBld->gotWorker(Job::Private, sld);
    sld.walkToGoal();
    world.destroyNO(world.getPlayer(0).getHQPos());
    BOOST_TEST_REQUIRE(!world.getPlayer(0).isDefeated());
    // Destroy this -> defeated
    world.destroyNO(milBldPos);
    BOOST_TEST_REQUIRE(world.getPlayer(0).isDefeated());
}

namespace {
// Hack to access protected member for testing
struct SetProductivity : nobUsual
{
    using nobUsual::productivity;
};
RTTR_ATTRIBUTE_NO_UBSAN(vptr) void setProductivity(nobUsual* bld, unsigned short newProd)
{
    static_cast<SetProductivity*>(bld)->productivity = newProd;
}
} // namespace

using WorldFixtureEmpty1P = WorldFixture<CreateEmptyWorld, 1, 2 * helpers::MaxEnumValue_v<BuildingType> + 14, 4>;

namespace {
// S4-like mine productivity reaches the mine's base productivity once this many matching resources remain in the
// mine radius, degrading linearly below it (see getS4LikeMineProductionChance).
constexpr unsigned S4LIKE_FULL_PRODUCTIVITY_AMOUNT = 20;

// Places a coal mine and drives its S4-like productivity purely through the resources in its radius.
// Size chosen such that the mine radius never wraps onto itself.
constexpr auto MINE_MAP_SIZE = MINER_RADIUS * 2 + 6;
struct MineProductivityFixture : WorldFixture<CreateEmptyWorld, 1, MINE_MAP_SIZE, MINE_MAP_SIZE>
{
    nobUsual* coalMine;
    MapPoint minePos;

    MineProductivityFixture()
    {
        minePos = world.makeMapPoint(world.getPlayer(0).getHQPos() + Position(4, 0));
        coalMine = static_cast<nobUsual*>(
          BuildingFactory::createBuilding(world, BuildingType::CoalMine, minePos, 0, Nation::Romans));
        // Clear resources in the radius explicitly.
        for(const MapPoint pt : world.getPointsInRadiusWithCenter(minePos, MINER_RADIUS))
            world.setResource(pt, Resource());
    }

    // Puts given amounts of coal on the mine node and its eastern neighbor
    void setCoalAmounts(const unsigned atMine, const unsigned atNeighbor)
    {
        world.setResource(minePos, Resource(ResourceType::Coal, atMine));
        world.setResource(world.getNeighbour(minePos, Direction::East), Resource(ResourceType::Coal, atNeighbor));
    }

    // Spreads the given total coal amount as evenly as possible over every node in the radius (rest set to none).
    // Only the summed amount in range matters, so the exact distribution is irrelevant.
    void spreadCoalInRadius(const unsigned total)
    {
        const std::vector<MapPoint> pts = world.getPointsInRadiusWithCenter(minePos, MINER_RADIUS);
        unsigned remaining = total;
        for(unsigned i = 0; i < pts.size(); ++i)
        {
            const unsigned here = remaining / (static_cast<unsigned>(pts.size()) - i);
            world.setResource(pts[i], here ? Resource(ResourceType::Coal, here) : Resource());
            remaining -= here;
        }
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(ProductivityStats, WorldFixtureEmpty1P)
{
    using boost::test_tools::per_element;
    const auto& buildingRegister = world.getPlayer(0).getBuildingRegister();
    helpers::EnumArray<unsigned short, BuildingType> expectedProductivity{};
    BOOST_TEST(buildingRegister.calcProductivities() == expectedProductivity, per_element());
    BOOST_TEST(buildingRegister.calcAverageProductivity() == 0u);

    const auto buildingTypesEnum = helpers::EnumRange<BuildingType>{};
    std::vector<BuildingType> buildingTypes(buildingTypesEnum.begin(), buildingTypesEnum.end());

    // Sort buildings so military buildings are created first
    // and no buildings are destroyed when borders are recalculated
    std::partition(buildingTypes.begin(), buildingTypes.end(),
                   [](BuildingType bld) { return !BuildingProperties::isUsual(bld); });

    MapPoint curPos(0, 0);
    for(const auto bldType : buildingTypes)
    {
        if(!BuildingProperties::isValid(bldType))
            continue;

        noBuilding* bld;
        if(bldType == BuildingType::Headquarters)
            bld = world.getPlayer(0).getFirstWH();
        else
        {
            // Size checks (in x) only for safety. Should never fail due to construction of map size
            while(world.getNode(curPos).bq != BuildingQuality::Castle)
                BOOST_TEST_REQUIRE((++curPos.x) < world.getSize().x);
            bld = BuildingFactory::createBuilding(world, bldType, curPos, 0, Nation::Babylonians);
            BOOST_TEST_REQUIRE((curPos.x += 2) < world.getSize().x);
        }
        // Test productivity calculation for all buildings shown in the productivity window
        if(helpers::contains(iwBuildingProductivities::allIcons, bldType))
        {
            auto* productionBld = dynamic_cast<nobUsual*>(bld);
            BOOST_TEST_REQUIRE(productionBld);
            const auto productivity = rttr::test::randomValue(1, 100);
            setProductivity(productionBld, productivity);
            expectedProductivity[bldType] = productivity;
        }
    }
    BOOST_TEST(buildingRegister.calcProductivities() == expectedProductivity, per_element());
    unsigned avgProd = std::accumulate(expectedProductivity.begin(), expectedProductivity.end(), 0u)
                       / iwBuildingProductivities::allIcons.size();
    BOOST_TEST(buildingRegister.calcAverageProductivity() == avgProd);

    // Average productivity over multiple buildings of same type
    avgProd = 0;
    for(const BuildingType bldType : iwBuildingProductivities::allIcons)
    {
        auto* bld =
          static_cast<nobUsual*>(BuildingFactory::createBuilding(world, bldType, curPos, 0, Nation::Babylonians));
        if((curPos.x += 2) >= world.getSize().x)
            curPos = MapPoint(0, curPos.y + 2);
        const auto productivity = rttr::test::randomValue(1, 100);
        setProductivity(bld, productivity);
        avgProd += productivity + expectedProductivity[bldType];
        expectedProductivity[bldType] = (productivity + expectedProductivity[bldType]) / 2;
    }
    avgProd /= iwBuildingProductivities::allIcons.size() * 2;
    BOOST_TEST(buildingRegister.calcProductivities() == expectedProductivity, per_element());
    BOOST_TEST(buildingRegister.calcAverageProductivity() == avgProd);
}

BOOST_FIXTURE_TEST_CASE(MineProductivityAccountsForS4LikeResourceChance, MineProductivityFixture)
{
    setProductivity(coalMine, 100);

    // Without the S4-like behavior the base productivity is reported unchanged, regardless of the resources left.
    setCoalAmounts(1, 0);
    BOOST_TEST(coalMine->getProductivity() == 100u);

    ggs.setSelection(AddonId::COALMINE_RESOURCE_BEHAVIOR,
                     static_cast<unsigned>(MineResourceBehavior::S4LikeExhaustion));

    // S4-like scales productivity with the resources left, reaching the full base value at 20 (full productivity).
    setCoalAmounts(15, 5); // == S4LIKE_FULL_PRODUCTIVITY_AMOUNT
    BOOST_TEST(coalMine->getProductivity() == 100u);
    // Halving the resources halves the reported productivity.
    setCoalAmounts(5, 5);
    BOOST_TEST(coalMine->getProductivity() == 50u);
    // Lowering the base productivity scales the result by the same factor: 80% of the 50% chance -> 40%.
    setProductivity(coalMine, 80);
    BOOST_TEST(coalMine->getProductivity() == 40u);
    BOOST_TEST(world.getPlayer(0).getBuildingRegister().calcProductivities()[BuildingType::CoalMine] == 40u);
    // No resources left -> no production.
    setProductivity(coalMine, 100);
    setCoalAmounts(0, 0);
    BOOST_TEST(coalMine->getProductivity() == 0u);

    // Inexhaustible mines always report their base productivity again, ignoring the resources.
    ggs.setSelection(AddonId::COALMINE_RESOURCE_BEHAVIOR, static_cast<unsigned>(MineResourceBehavior::Inexhaustible));
    BOOST_TEST(coalMine->getProductivity() == 100u);
}

BOOST_FIXTURE_TEST_CASE(MineProductivityUsesAllMatchingResourcesWithinMineRadius, MineProductivityFixture)
{
    // Base productivity 100 so getProductivity() directly mirrors the resource-based production chance.
    setProductivity(coalMine, 100);
    ggs.setSelection(AddonId::COALMINE_RESOURCE_BEHAVIOR,
                     static_cast<unsigned>(MineResourceBehavior::S4LikeExhaustion));

    // A different resource type in range and matching coal just outside the radius must not count as coal.
    world.setResource(world.getNeighbour(minePos, Direction::NorthWest), Resource(ResourceType::Iron, 15));
    const MapPoint outOfRangePt = world.makeMapPoint(minePos + Position(MINER_RADIUS + 1, 0));
    world.setResource(outOfRangePt, Resource(ResourceType::Coal, 15));
    BOOST_TEST(getRemainingMineResources(world, minePos, ResourceType::Coal) == 0u);
    BOOST_TEST(coalMine->getProductivity() == 0u);

    // Half of the full amount, but spread across every node of the radius: productivity depends only on the sum in
    // range, not on how it is distributed. This overwrites the in-range iron, which no longer matters here.
    spreadCoalInRadius(S4LIKE_FULL_PRODUCTIVITY_AMOUNT / 2);
    BOOST_TEST(getRemainingMineResources(world, minePos, ResourceType::Coal) == 10u);
    BOOST_TEST(coalMine->getProductivity() == 50u);
    BOOST_TEST(world.getPlayer(0).getBuildingRegister().calcProductivities()[BuildingType::CoalMine] == 50u);
}

BOOST_FIXTURE_TEST_CASE(IsHQTent_ReturnsFalse_IfPrimaryHQIsNotTent, WorldFixtureEmpty1P)
{
    GamePlayer& p1 = world.getPlayer(0);

    // place another HQ that is a tent
    MapPoint newHqPos = p1.getHQPos();
    newHqPos.x += 3;
    static_cast<nobHQ*>(
      BuildingFactory::createBuilding(world, BuildingType::Headquarters, newHqPos, 0, Nation::Babylonians))
      ->setIsTent(true);

    BOOST_TEST_REQUIRE(p1.isHQTent() == false);
}

BOOST_FIXTURE_TEST_CASE(IsHQTent_ReturnsTrue_IfPrimaryHQIsTent, WorldFixtureEmpty1P)
{
    GamePlayer& p1 = world.getPlayer(0);
    p1.setHQIsTent(true);

    // place another HQ that is not a tent
    MapPoint newHqPos = p1.getHQPos();
    newHqPos.x += 3;
    static_cast<nobHQ*>(
      BuildingFactory::createBuilding(world, BuildingType::Headquarters, newHqPos, 0, Nation::Babylonians))
      ->setIsTent(false);

    BOOST_TEST_REQUIRE(p1.isHQTent() == true);
}

BOOST_FIXTURE_TEST_CASE(MerchandiseStatistic_CoarseBucketsSumFinerBuckets, WorldFixtureEmpty1P)
{
    GamePlayer& p1 = world.getPlayer(0);
    // Each timescale closes a bucket every 4 buckets of the next finer one, so a 16h bucket spans 4*4*4 base steps.
    constexpr unsigned stepsPer16h = 4 * 4 * 4;
    // Run for two 16h buckets, so the 15min and 1h ring buffers (NUM_STAT_STEPS entries each) also wrap around.
    constexpr unsigned numSteps = 2 * stepsPer16h;
    static_assert(numSteps > 4 * NUM_STAT_STEPS);
    // One wood (merchandise index 0) and some boats (index 13) per base step, so each timescale holds 4 times the
    // amount of the one below it.
    constexpr unsigned boatsPerStep = 3;
    for([[maybe_unused]] const auto step : helpers::range(numSteps))
    {
        p1.increaseMerchandiseStatistic(GoodType::Wood);
        for([[maybe_unused]] const auto j : helpers::range(boatsPerStep))
            p1.increaseMerchandiseStatistic(GoodType::Boat);
        p1.statisticStep();
    }
    const helpers::EnumArray<unsigned, StatisticTime> expectedFactors = {1, 4, 16, 64};
    for(const auto t : helpers::enumRange<StatisticTime>())
    {
        const GamePlayer::Statistic& stat = p1.getStatistic(t);
        const unsigned factor = expectedFactors[t];
        BOOST_TEST_CONTEXT("time " << rttr::enumCast(t))
        {
            BOOST_TEST(stat.merchandiseData[0][stat.currentIndex] == factor);
            BOOST_TEST(stat.merchandiseData[13][stat.currentIndex] == boatsPerStep * factor);
        }
    }
}
