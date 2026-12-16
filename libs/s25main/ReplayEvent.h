// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/MapCoordinates.h"

/// Something noteworthy that happened during a replay, shown as a marker on the replay timeline
struct ReplayEvent
{
    enum class Type
    {
        /// Soldiers of one player attacked a building of another player for the first time
        FirstAttack,
        /// A player was defeated
        Defeat,
    };
    Type type;
    unsigned gf;
    /// The defeated player or the attacker
    unsigned player;
    /// The attacked player, unused for defeats
    unsigned otherPlayer;
    /// Where the event happened, invalid if there is no single place
    MapPoint pos;
};
