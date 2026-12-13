// Presentation-only registration for the Brood building artwork. No saved state.
#pragma once
#include "DrawPoint.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/Nation.h"
inline DrawPoint BroodBuildingOffset(Nation nation, BuildingType type)
{
    if(nation != Nation::BroodSwarm) return {0, 0};
    switch(type)
    {
        case BuildingType::Barracks: return {5, 5};
        case BuildingType::Skinner: return {5, 5};
        case BuildingType::Winery: return {3, 3};
        case BuildingType::Tannery: return {4, 4};
        case BuildingType::CoalMine: return {6, 6};
        case BuildingType::LeatherWorks: return {3, 3};
        case BuildingType::Fishery: return {1, 1};
        case BuildingType::Slaughterhouse: return {6, 6};
        case BuildingType::Hunter: return {2, 2};
        case BuildingType::Armory: return {4, 4};
        case BuildingType::Metalworks: return {2, 2};
        case BuildingType::Ironsmelter: return {1, 1};
        case BuildingType::Storehouse: return {5, 5};
        default: return {0, 0};
    }
}

// Common visible passage through the pig enclosure, parameterized from door to flag.
inline DrawPoint BroodPigAccessPoint(DrawPoint flag, unsigned percent)
{
    const DrawPoint door(-10, -10), gate(-5, 5);
    if(percent <= 30) return door + (gate - door) * static_cast<int>(percent) / 30;
    return gate + (flag - gate) * static_cast<int>(percent - 30) / 70;
}
