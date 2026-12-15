// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofMiner.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "SoundManager.h"
#include "addons/const_addons.h"
#include "buildings/nobUsual.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "gameTypes/MineNoOutputFallback.h"
#include "gameTypes/MineResourceBehavior.h"
#include "gameTypes/Resource.h"
#include "gameData/JobConsts.h"
#include <algorithm>
#include <optional>
#include <vector>

namespace {
constexpr unsigned MAX_PRODUCTION_PERCENT = 100;
constexpr unsigned GRANITE_FALLBACK_25_PERCENT = 25;
constexpr unsigned GRANITE_FALLBACK_50_PERCENT = 50;
constexpr unsigned S4LIKE_MIN_RESOURCE_AMOUNT = 1;

MineNoOutputFallback getConfiguredNoOutputFallback(const GlobalGameSettings& settings)
{
    const unsigned selection = settings.getSelection(AddonId::MINE_NO_OUTPUT_FALLBACK);
    if(!helpers::isValidEnumValue<MineNoOutputFallback>(selection))
        return MineNoOutputFallback::ProduceNothing;
    return static_cast<MineNoOutputFallback>(selection);
}

unsigned getGraniteFallbackChance(const MineNoOutputFallback fallback)
{
    switch(fallback)
    {
        case MineNoOutputFallback::ProduceGranite25: return GRANITE_FALLBACK_25_PERCENT;
        case MineNoOutputFallback::ProduceGranite50: return GRANITE_FALLBACK_50_PERCENT;
        case MineNoOutputFallback::ProduceGranite100: return MAX_PRODUCTION_PERCENT;
        default: return 0;
    }
}

helpers::OptionalEnum<GoodType> getLowerGradeFallbackGood(const BuildingType buildingType)
{
    switch(buildingType)
    {
        case BuildingType::GoldMine: return GoodType::IronOre;
        case BuildingType::IronMine: return GoodType::Coal;
        case BuildingType::CoalMine: return GoodType::Stones;
        default: return {};
    }
}

helpers::OptionalEnum<GoodType> getNoOutputFallbackGood(const GlobalGameSettings& settings,
                                                        const BuildingType buildingType, const unsigned objId)
{
    const MineNoOutputFallback fallback = getConfiguredNoOutputFallback(settings);
    const unsigned graniteFallbackChance = getGraniteFallbackChance(fallback);
    if(graniteFallbackChance > 0)
    {
        if(graniteFallbackChance == MAX_PRODUCTION_PERCENT
           || static_cast<unsigned>(RANDOM.rand(RANDOM_CONTEXT2(objId), MAX_PRODUCTION_PERCENT))
                < graniteFallbackChance)
            return GoodType::Stones;

        return {};
    }

    if(fallback == MineNoOutputFallback::ProduceLowerGradeResource)
        return getLowerGradeFallbackGood(buildingType);

    return {};
}

std::vector<MapPoint> getPointsWithResource(const GameWorld& world, const MapPoint pos, const ResourceType type)
{
    return world.getMatchingPointsInRadius(
      pos, MINER_RADIUS, [&world, type](const MapPoint pt) { return world.getNode(pt).resources.has(type); }, true);
}

void reduceS4LikeResource(GameWorld& world, const std::vector<MapPoint>& resourcePts)
{
    for(const MapPoint pt : resourcePts)
    {
        if(world.getNode(pt).resources.getAmount() > S4LIKE_MIN_RESOURCE_AMOUNT)
        {
            world.reduceResource(pt);
            return;
        }
    }
}

// The slow-depletion options skip a fixed fraction of the otherwise automatic depletions: `depletions` out of every
// `cycles` work cycles reduce the deposit, e.g. 2 of 3 makes a deposit last 1.5x as long. Nothing has to be counted per
// mine, so no state is added to the savegame.
struct MineDepletionRate
{
    unsigned depletions;
    unsigned cycles;
};

std::optional<MineDepletionRate> getMineDepletionRate(const MineResourceBehavior behavior)
{
    switch(behavior)
    {
        case MineResourceBehavior::SlowDepletion1_5x: return MineDepletionRate{2, 3};
        case MineResourceBehavior::SlowDepletion2x: return MineDepletionRate{1, 2};
        case MineResourceBehavior::SlowDepletion3x: return MineDepletionRate{1, 3};
        case MineResourceBehavior::SlowDepletion4x: return MineDepletionRate{1, 4};
        default: return std::nullopt;
    }
}

// The default behavior does not draw a random value here, so it consumes the random generator exactly as before and
// replays recorded with it stay valid.
bool shouldReduceResource(const MineResourceBehavior behavior, const unsigned objId)
{
    const std::optional<MineDepletionRate> rate = getMineDepletionRate(behavior);
    if(!rate)
        return true;
    return static_cast<unsigned>(RANDOM.rand(RANDOM_CONTEXT2(objId), rate->cycles)) < rate->depletions;
}
} // namespace

nofMiner::nofMiner(const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : nofWorkman(Job::Miner, pos, player, workplace)
{}

nofMiner::nofMiner(SerializedGameData& sgd, const unsigned obj_id) : nofWorkman(sgd, obj_id) {}

void nofMiner::drawWorking(DrawPoint drawPt)
{
    constexpr helpers::EnumArray<std::array<DrawPoint, 4>, Nation>
      offsets = // work animation offset per nation and (granite, coal, iron, gold)
      {{
        {{{5, 3}, {5, 3}, {5, 3}, {5, 3}}},     // africans
        {{{4, 1}, {4, 1}, {4, 1}, {4, 1}}},     // japanese
        {{{9, 4}, {9, 4}, {9, 4}, {9, 4}}},     // romans
        {{{10, 3}, {10, 3}, {10, 3}, {10, 3}}}, // vikings
        {{{8, 3}, {8, 3}, {8, 3}, {8, 3}}}      // babylonians
      }};
    const unsigned mineIdx = rttr::enumCast(workplace->getBuildingType()) - rttr::enumCast(BuildingType::GraniteMine);
    RTTR_Assert(mineIdx < offsets.size());

    unsigned nowId = GAMECLIENT.interpolate(160, current_ev);
    unsigned texture;
    if(workplace->getNation() == Nation::Romans)
        texture = 92 + nowId % 8;
    else
        texture = 1799 + nowId % 4;
    LOADER.getPlayerImage("rom_bobs", texture)->drawFull(drawPt + offsets[workplace->getNation()][mineIdx]);

    if(nowId % 8 == 3)
    {
        world->getSoundMgr().playNOSound(59, *this, nowId);
        was_sounding = true;
    }
}

unsigned short nofMiner::getCarryID() const
{
    switch(workplace->getBuildingType())
    {
        case BuildingType::GoldMine: return 65;
        case BuildingType::IronMine: return 66;
        case BuildingType::CoalMine: return 67;
        default: return 68;
    }
}

helpers::OptionalEnum<GoodType> nofMiner::produceWare()
{
    const GlobalGameSettings& settings = world->getGGS();
    const MineResourceBehavior behavior = getMineResourceBehavior(settings, workplace->getBuildingType());

    if(behavior == MineResourceBehavior::S4LikeExhaustion)
    {
        const std::vector<MapPoint> resourcePts = getPointsWithResource(*world, pos, getRequiredResType());
        const auto productionRoll = static_cast<unsigned>(RANDOM_RAND(MAX_PRODUCTION_PERCENT));
        const bool produceNothingThisCycle = resourcePts.empty()
                                             || productionRoll >= getS4LikeMineProductionChance(
                                                  getRemainingMineResources(*world, pos, getRequiredResType()));
        if(produceNothingThisCycle)
            return getNoOutputFallbackGood(settings, workplace->getBuildingType(), getObjId());

        // S4-like exhaustion always depletes, but only down to the minimum amount
        reduceS4LikeResource(*world, resourcePts);
    }

    return getMineOutput(workplace->getBuildingType());
}

bool nofMiner::areWaresAvailable() const
{
    if(!nofWorkman::areWaresAvailable())
        return false;

    const MineResourceBehavior behavior = getMineResourceBehavior(world->getGGS(), workplace->getBuildingType());
    if(behavior == MineResourceBehavior::WorkEverywhere)
        return true;

    const bool hasResources = findPointWithResource(getRequiredResType()).isValid();
    if(!hasResources)
        workplace->onOutOfResources();
    return hasResources;
}

bool nofMiner::startWorking()
{
    const GlobalGameSettings& settings = world->getGGS();
    const MineResourceBehavior behavior = getMineResourceBehavior(settings, workplace->getBuildingType());
    if(behavior == MineResourceBehavior::WorkEverywhere)
        return nofWorkman::startWorking();

    const MapPoint resPt = findPointWithResource(getRequiredResType());
    if(!resPt.isValid())
    {
        workplace->onOutOfResources();
        return false;
    }

    if(behavior != MineResourceBehavior::S4LikeExhaustion
       && isMineResourceDepletable(settings, workplace->getBuildingType())
       && shouldReduceResource(behavior, getObjId()))
        world->reduceResource(resPt);

    return nofWorkman::startWorking();
}

ResourceType nofMiner::getRequiredResType() const
{
    return getMineResourceType(workplace->getBuildingType());
}
