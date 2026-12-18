// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <SDL_events.h>
#include <map>

struct VideoMode;

namespace touch {

/// Position of the finger in window coordinates
PointF getFingerPos(const SDL_TouchFingerEvent& ev, const VideoMode& windowSize);

/// Multi-finger tracking: Converts the change of the distance between 2 fingers into zoom steps so the map follows the
/// fingers, and reports the center of all touching fingers
class TouchPinch
{
public:
    /// Finger touched the screen (window coordinates)
    void fingerDown(SDL_FingerID id, const PointF& pos);
    /// Finger lifted from the screen
    void fingerUp(SDL_FingerID id);
    /// Finger moved. Returns true if 2 or more fingers are on the screen, which then handles the movement at their
    /// center
    bool fingerMotion(SDL_FingerID id, const PointF& pos);
    /// Center of the touching fingers (window coordinates)
    PointF getCenter() const;
    /// Zoom steps (TOUCH_ZOOM_INCREMENT each) since the last call: Positive to zoom in, negative to zoom out
    int takeZoomSteps();

private:
    /// Reset the gesture after a finger was added or removed
    void restart();

    /// Fingers currently on the touchscreen, in window coordinates
    std::map<SDL_FingerID, PointF> fingers_;
    /// Distance between the first 2 fingers at the last update
    float distance_ = 0;
    /// Zoom (logarithmic) not yet returned as zoom steps
    float pendingZoom_ = 0;
};

} // namespace touch
