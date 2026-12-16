// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/EnumArray.h"
#include "gameTypes/StatisticTypes.h"
#include <cstdint>
#include <vector>

/// Statistic values of all players at one point in time
struct ReplayStatisticSample
{
    unsigned gf;
    /// Indexed by player id
    std::vector<helpers::EnumArray<uint32_t, StatisticType>> values;
};
