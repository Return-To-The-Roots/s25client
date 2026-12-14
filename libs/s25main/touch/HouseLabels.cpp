// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/TouchUi.h"
#include "world/GameWorldView.h"

namespace touch {

bool cycleHouseLabels(GameWorldView& gwv)
{
    if(!isTouchDevice())
        return false;
    // Nothing -> names -> productivity -> both -> nothing: the names flip at every step, the productivity flips when
    // the names were shown before
    const bool names = gwv.isShowingNames();
    gwv.toggleShowNames();
    if(names)
        gwv.toggleShowProductivity();
    return true;
}

} // namespace touch
