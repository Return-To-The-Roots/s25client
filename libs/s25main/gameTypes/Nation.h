// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>

/// Nations (byte sized)
enum class Nation : uint8_t
{
    Africans,
    Japanese,
    Romans,
    Vikings,
    Babylonians,
    // IDs 5 and 6 are reserved. Keep existing Brood saves compatible.
    BroodSwarm = 7
};
constexpr auto maxEnumValue(Nation)
{
    return Nation::BroodSwarm;
}

/// Number of native nations
constexpr unsigned NUM_NATIVE_NATIONS = 4;

// The six supported nations; numeric holes are never playable.
inline constexpr std::array PLAYABLE_NATIONS = {Nation::Africans, Nation::Japanese, Nation::Romans,
                                                Nation::Vikings, Nation::Babylonians, Nation::BroodSwarm};
constexpr bool IsSupportedNation(Nation nation)
{
    return static_cast<unsigned>(nation) <= static_cast<unsigned>(Nation::Babylonians)
           || nation == Nation::BroodSwarm;
}

// Brood owns its figure resources.
constexpr bool IsBroodNation(Nation nation)
{
    return nation == Nation::BroodSwarm;
}
constexpr unsigned FigureCacheIndex(Nation nation)
{
    return IsBroodNation(nation) ? 1u : 0u;
}
