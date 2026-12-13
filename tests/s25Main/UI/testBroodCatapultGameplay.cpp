#include "CatapultStone.h"
#include "PointOutput.h"
#include "GameEvent.h"
#include "Ware.h"
#include "buildings/nobUsual.h"
#include "buildings/nobMilitary.h"
#include "factories/BuildingFactory.h"
#include "figures/nofCatapultMan.h"
#include "figures/nofPassiveSoldier.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "worldFixtures/initGameRNG.hpp"
#include <boost/test/unit_test.hpp>

BOOST_FIXTURE_TEST_CASE(BroodCatapultFiresAndReturnsToIdle, WorldWithGCExecution2P)
{
    initGameRNG();
    world.GetPlayer(0).nation = Nation::BroodSwarm;
    const MapPoint catPos(15,10), targetPos(23,10);
    auto* target = dynamic_cast<nobMilitary*>(BuildingFactory::CreateBuilding(world,BuildingType::Barracks,targetPos,1,Nation::Romans));
    BOOST_REQUIRE(target);
    auto& defender=world.AddFigure(targetPos,std::make_unique<nofPassiveSoldier>(targetPos,1,target,target,0));
    world.GetPlayer(1).IncreaseInventoryJob(Job::Private,1);
    defender.WalkToGoal();
    BOOST_REQUIRE(!target->IsNewBuilt());
    world.MakeVisibleAroundPoint(targetPos,2,0);
    BOOST_TEST_CHECKPOINT("target made visible");
    auto* cat = dynamic_cast<nobUsual*>(BuildingFactory::CreateBuilding(world,BuildingType::Catapult,catPos,0,Nation::BroodSwarm));
    BOOST_REQUIRE(cat);
    auto& worker=world.AddFigure(catPos,std::make_unique<nofCatapultMan>(catPos,0,cat));
    world.GetPlayer(0).IncreaseInventoryJob(Job::Helper,1);
    BOOST_TEST_CHECKPOINT("worker created");
    cat->GotWorker(Job::Helper,worker);
    BOOST_TEST_CHECKPOINT("worker assigned");
    worker.WalkToGoal();
    BOOST_TEST(!cat->is_working);
    world.GetPlayer(0).IncreaseInventoryWare(GoodType::Stones,1);
    cat->AddWare(std::make_unique<Ware>(GoodType::Stones,cat,cat));
    BOOST_TEST(cat->GetNumWares(0)==1u);
    RTTR_EXEC_TILL(5000,worker.GetState()==nofBuildingWorker::State::CatapultTargetBuilding);
    BOOST_TEST(cat->is_working);
    BOOST_TEST(cat->GetNumWares(0)==0u);
    RTTR_EXEC_TILL(150,worker.GetState()==nofBuildingWorker::State::CatapultBackoff);
    const auto projectiles=[&] {
        unsigned count=0;
        for(const auto* event:em.GetEvents()) if(const auto* stone=dynamic_cast<CatapultStone*>(event->obj)) {
            BOOST_TEST(stone->dest_building==targetPos);
            ++count;
        }
        return count;
    };
    BOOST_TEST(projectiles()==1u);
    RTTR_SKIP_GFS(150);
    BOOST_TEST(projectiles()==0u);
    BOOST_TEST(!cat->is_working);
    BOOST_CHECK(worker.GetState()==nofBuildingWorker::State::WaitingForWaresOrProductionStopped);
}
