#include "buildings/nobUsual.h"
#include "factories/BuildingFactory.h"
#include "figures/nofMiner.h"
#include "figures/nofArmorer.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include <boost/test/unit_test.hpp>

namespace {
class MinerLoadProbe : public nofMiner
{
public:
    using nofMiner::nofMiner;
    using nofMiner::GetCarryID;
    void SetLoad(GoodType good) { ware = good; }
};
class ArmorerLoadProbe : public nofArmorer
{
public:
    using nofArmorer::nofArmorer;
    using nofArmorer::GetCarryID;
    using nofArmorer::ProduceWare;
};
}

BOOST_FIXTURE_TEST_CASE(BroodArmorerShowsSwordAndShield, WorldWithGCExecution2P)
{
    world.GetPlayer(0).nation = Nation::BroodSwarm;
    const MapPoint pos(10, 10);
    auto* armory = dynamic_cast<nobUsual*>(BuildingFactory::CreateBuilding(world, BuildingType::Armory, pos, 0,
                                                                          Nation::BroodSwarm));
    BOOST_REQUIRE(armory);
    auto& armorer = world.AddFigure(pos, std::make_unique<ArmorerLoadProbe>(pos, 0, armory));
    world.GetPlayer(0).IncreaseInventoryJob(Job::Armorer, 1);
    const auto sword = armorer.ProduceWare();
    BOOST_REQUIRE(sword);
    BOOST_CHECK(*sword == GoodType::Sword);
    BOOST_TEST(armorer.GetCarryID() == 56u);
    const auto shield = armorer.ProduceWare();
    BOOST_REQUIRE(shield);
    BOOST_CHECK(*shield == GoodType::ShieldRomans);
    BOOST_TEST(armorer.GetCarryID() == 57u);
}

BOOST_FIXTURE_TEST_CASE(BroodMinerShowsActualFallbackLoad, WorldWithGCExecution2P)
{
    world.GetPlayer(0).nation = Nation::BroodSwarm;
    unsigned x = 8;
    for(const auto type : {BuildingType::GoldMine, BuildingType::IronMine, BuildingType::CoalMine,
                           BuildingType::GraniteMine})
    {
        const MapPoint pos(x, 10);
        x += 3;
        auto* mine = dynamic_cast<nobUsual*>(BuildingFactory::CreateBuilding(world, type, pos, 0, Nation::BroodSwarm));
        BOOST_REQUIRE(mine);
        auto& miner = world.AddFigure(pos, std::make_unique<MinerLoadProbe>(pos, 0, mine));
        world.GetPlayer(0).IncreaseInventoryJob(Job::Miner, 1);
        unsigned expected = 65;
        for(const auto good : {GoodType::Gold, GoodType::IronOre, GoodType::Coal, GoodType::Stones})
        {
            miner.SetLoad(good);
            BOOST_TEST(miner.GetCarryID() == expected++);
        }
    }
}
