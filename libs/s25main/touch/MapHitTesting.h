// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/MapCoordinates.h"

class GameWorldView;
struct MouseCoords;

namespace touch {

#ifdef RTTR_TOUCH_UI

/// Resolve the map point for a finger tap. If the point that the tap selected has no action besides the watch tab, a
/// nearby point with a useful action may win. Direct hits, mouse input and road building are never changed.
MapPoint resolveMapTap(const GameWorldView& view, const MouseCoords& mc, MapPoint original, bool isRoadBuilding);

#else

/// Without the touch module every tap keeps the map point that the regular selection found
inline MapPoint resolveMapTap(const GameWorldView&, const MouseCoords&, MapPoint original, bool)
{
    return original;
}

#endif

} // namespace touch
