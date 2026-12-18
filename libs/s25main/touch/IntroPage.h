// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/MenuPage.h"

class Desktop;

namespace touch {

class ZoomedImage;

// ID of the "Back" button of dskIntro (dskIntro.cpp enum)
constexpr unsigned introBackId = 0;

/// Touch page of the intro (dskIntro): "Back" centered at the bottom of the safe area, the logo as in the main menu
/// (left aligned on wide screens, centered on narrow ones) and smaller or hidden if it would overlap the button.
class IntroPage : public MenuPage
{
public:
    explicit IntroPage(Desktop& intro);
    void layout(Desktop& desktop) override;

private:
    Desktop& dsk_;
    ZoomedImage* logo_ = nullptr;
};

} // namespace touch
