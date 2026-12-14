// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TouchPinch.h"
#include "driver/MouseCoords.h"
#include "driver/VideoMode.h"
#include <cmath>
#include <iterator>

namespace touch {

PointF getFingerPos(const SDL_TouchFingerEvent& ev, const VideoMode& windowSize)
{
    return PointF(ev.x * windowSize.width, ev.y * windowSize.height);
}

namespace {
    float getDistance(const std::map<SDL_FingerID, PointF>& fingers)
    {
        const PointF diff = std::next(fingers.begin())->second - fingers.begin()->second;
        return std::sqrt(diff.x * diff.x + diff.y * diff.y);
    }
} // namespace

void TouchPinch::fingerDown(SDL_FingerID id, const PointF& pos)
{
    fingers_[id] = pos;
    restart();
}

void TouchPinch::fingerUp(SDL_FingerID id)
{
    fingers_.erase(id);
    restart();
}

bool TouchPinch::fingerMotion(SDL_FingerID id, const PointF& pos)
{
    const auto itFinger = fingers_.find(id);
    if(itFinger != fingers_.end())
        itFinger->second = pos;
    if(fingers_.size() < 2u)
        return false;

    // Only a 2-finger pinch zooms; 3 or more fingers only move their shared center (e.g. a 3-finger swipe)
    if(fingers_.size() == 2u)
    {
        const float newDistance = getDistance(fingers_);
        if(distance_ > 0 && newDistance > 0)
            pendingZoom_ += std::log(newDistance / distance_);
        distance_ = newDistance;
    }
    return true;
}

PointF TouchPinch::getCenter() const
{
    PointF sum(0, 0);
    for(const auto& finger : fingers_)
        sum += finger.second;
    return sum / static_cast<float>(fingers_.size());
}

int TouchPinch::takeZoomSteps()
{
    // Each zoom step changes the zoom by TOUCH_ZOOM_INCREMENT
    const float zoomPerStep = std::log1p(TOUCH_ZOOM_INCREMENT);
    int steps = 0;
    for(; pendingZoom_ >= zoomPerStep; pendingZoom_ -= zoomPerStep)
        ++steps;
    for(; pendingZoom_ <= -zoomPerStep; pendingZoom_ += zoomPerStep)
        --steps;
    return steps;
}

void TouchPinch::restart()
{
    distance_ = (fingers_.size() == 2u) ? getDistance(fingers_) : 0.f;
    pendingZoom_ = 0;
}

} // namespace touch
