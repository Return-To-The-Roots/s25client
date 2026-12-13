#include "gameData/MilitaryConsts.h"
#include "gameData/NationConsts.h"
#include "gameData/ShieldConsts.h"
#include <boost/test/unit_test.hpp>
#include <string>

BOOST_AUTO_TEST_CASE(BroodSwarmNationIsolation)
{
    static_assert(static_cast<unsigned>(Nation::Babylonians) == 4);
    BOOST_TEST(PLAYABLE_NATIONS.size() == 6u);
    for(unsigned id = 0; id < 256; ++id)
        BOOST_TEST(IsSupportedNation(static_cast<Nation>(id)) == (id < 5 || id == 7));
    static_assert(static_cast<unsigned>(Nation::BroodSwarm) == 7);
    BOOST_TEST(std::string(NationNames[Nation::BroodSwarm]) == "Brood Swarm");
    BOOST_TEST(NATION_RTTR_TO_S2[Nation::BroodSwarm] == NATION_RTTR_TO_S2[Nation::Romans]);
    BOOST_TEST((SHIELD_TYPES[Nation::BroodSwarm] == GoodType::ShieldRomans));
    BOOST_TEST(FigureCacheIndex(Nation::BroodSwarm) != FigureCacheIndex(Nation::Romans));
    for(unsigned building = 0; building < NUM_MILITARY_BLDS; ++building)
    {
        BOOST_TEST(NUM_TROOPS[Nation::BroodSwarm][building] == NUM_TROOPS[Nation::Romans][building]);
        BOOST_TEST(NUM_GOLDS[Nation::BroodSwarm][building] == NUM_GOLDS[Nation::Romans][building]);
        BOOST_TEST(NUM_ARMOR[Nation::BroodSwarm][building] == NUM_ARMOR[Nation::Romans][building]);
    }
    for(unsigned rank = 0; rank < NUM_SOLDIER_RANKS; ++rank)
    {
        BOOST_TEST(HIT_SOLDIERS[Nation::BroodSwarm][rank] == 9895u + rank * 2u);
        for(unsigned side = 0; side < 2; ++side)
        {
            const auto& brood = FIGHT_ANIMATIONS[Nation::BroodSwarm][rank][side];
            const auto& roman = FIGHT_ANIMATIONS[Nation::Romans][rank][side];
            for(unsigned frame = 0; frame < 8; ++frame)
            {
                BOOST_TEST(brood.attacking[frame] == roman.attacking[frame] + 9000);
                for(unsigned defense = 0; defense < 3; ++defense)
                    BOOST_TEST(brood.defending[defense][frame] == roman.defending[defense][frame] + 9000);
            }
        }
    }
}
