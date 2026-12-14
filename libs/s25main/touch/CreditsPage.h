// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/MenuPage.h"

class Desktop;

namespace touch {

// ID of the "Back" button of dskCredits (dskCredits.cpp enum)
constexpr unsigned creditsBackId = 0;

/// Touch page of the credits (dskCredits): only "Back" is placed, centered at the bottom of the safe area. The desktop
/// draws the credits itself at fixed positions.
class CreditsPage : public MenuPage
{
public:
    explicit CreditsPage(Desktop& credits) : dsk_(credits) {}
    void layout(Desktop& desktop) override;

private:
    Desktop& dsk_;
};

} // namespace touch
