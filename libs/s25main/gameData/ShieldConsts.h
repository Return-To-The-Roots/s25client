// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/EnumArray.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/Nation.h"

/// Umgekehrte Konvertierung: Gibt den Schildtyp fĂĽr jede Nation an
constexpr helpers::EnumArray<GoodType, Nation> SHIELD_TYPES = {GoodType::ShieldAfricans, GoodType::ShieldJapanese,
                                                               GoodType::ShieldRomans, GoodType::ShieldVikings,
                                                               GoodType::ShieldJapanese, {},
   {},
   GoodType::ShieldRomans};

/// Macht ggf. aus den verschiedenen Schilden der Nationen jeweils immer das rĂ¶mische normale Schild fĂĽr
/// die Warensysteme usw
constexpr GoodType ConvertShields(const GoodType& good)
{
    return (good == GoodType::ShieldVikings || good == GoodType::ShieldAfricans || good == GoodType::ShieldJapanese) ?
             GoodType::ShieldRomans :
             good;
}

constexpr GoodType convertShieldToNation(const GoodType good, const Nation nation)
{
    return (good == GoodType::ShieldRomans) ? SHIELD_TYPES[nation] : good;
}
