// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/OptionalEnum.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>

class GlobalGameSettings;
class GameWorld;
enum class AddonId;
enum class BuildingType : unsigned char;
enum class ResourceType : uint8_t;
enum class GoodType : uint8_t;

enum class MineResourceBehavior
{
    Default,
    Inexhaustible,
    S4LikeExhaustion,
    WorkEverywhere,
    SlowDepletion1_5x,
    SlowDepletion2x,
    SlowDepletion3x,
    SlowDepletion4x
};
constexpr auto maxEnumValue(MineResourceBehavior)
{
    return MineResourceBehavior::SlowDepletion4x;
}

AddonId getMineResourceBehaviorAddonId(BuildingType buildingType);
ResourceType getMineResourceType(BuildingType buildingType);
/// The ware a mine of the given type produces (granite/stones for any non-mineral mine)
GoodType getMineOutput(BuildingType buildingType);
helpers::OptionalEnum<BuildingType> getMineBuildingType(ResourceType resourceType);
unsigned getRemainingMineResources(const GameWorld& world, MapPoint pos, ResourceType resourceType);
unsigned getS4LikeMineProductionChance(unsigned remainingMatchingResources);
MineResourceBehavior getMineResourceBehavior(const GlobalGameSettings& settings, BuildingType buildingType);
bool isMineResourceDepletable(const GlobalGameSettings& settings, BuildingType buildingType);
/// Whether a work cycle of a depletable mine reduces its deposit. Only the slow-depletion options draw a random value.
bool shouldReduceMineResource(MineResourceBehavior behavior, unsigned objId);
