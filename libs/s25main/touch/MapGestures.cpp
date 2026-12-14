// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/MapGestures.h"
#include "CollisionDetection.h"
#include "controls/ctrlButton.h"
#include "desktops/dskGameInterface.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "gameData/GuiConsts.h"
#include <algorithm>
#include <cmath>

namespace touch {

bool MapGestures::onLeftDown(const MouseCoords& mc)
{
    if(!VIDEODRIVER.isTouch())
        return false;
    hasPinchCenter_ = false;
    if(mc.num_tfingers < 2)
    {
        gi_.touchDuration = VIDEODRIVER.getTickCount();
        startPos_ = mc.pos;
        // Touching the map while it still moves only stops it
        isClick_ = scrollVelocity_ == PointF(0, 0);
        scrollVelocity_ = PointF(0, 0);
    } else
    {
        // 2 fingers down -> zoom mode. Do not click or scroll map
        isClick_ = false;
        if(gi_.isScrolling)
            gi_.stopScrolling();
    }
    return true;
}

void MapGestures::onLeftUp(const MouseCoords& mc)
{
    hasPinchCenter_ = false;
    if(mc.num_tfingers >= 2)
        isClick_ = false;
    // Lifting the finger while moving it continues the scrolling (fling)
    if(!gi_.isScrolling || mc.num_tfingers != 1 || scrollHistory_.size() < 2u)
        return;
    const auto now = VIDEODRIVER.getTickCount();
    const auto& first = scrollHistory_.front();
    const auto& last = scrollHistory_.back();
    // Only if the finger was still moving right before lifting it
    if(now - last.first < 50 && last.first > first.first)
    {
        scrollVelocity_ = PointF(last.second - first.second) / static_cast<float>(last.first - first.first);
        lastScrollMomentumTime_ = now;
    }
}

bool MapGestures::onMouseMove(const MouseCoords& mc)
{
    if(mc.num_tfingers == 0)
        return false;
    if(mc.num_tfingers >= 2)
    {
        // The driver reports the center between the fingers. The first position is only remembered, as the position of
        // the finger that was added last is not the center. Following centers drag the map, while the zoom keeps the
        // map point under the center
        if(hasPinchCenter_ && mc.pos != lastPinchCenter_)
        {
            gi_.gwv.moveBy(-(gi_.gwv.viewPosToMap(mc.pos) - gi_.gwv.viewPosToMap(lastPinchCenter_)));
            VIDEODRIVER.requestHighFramerate();
        }
        lastPinchCenter_ = mc.pos;
        hasPinchCenter_ = true;
        return true;
    }
    if(!gi_.isScrolling)
    {
        if(isClick_)
        {
            // Small movements are part of a click
            const Position diff = mc.pos - startPos_;
            constexpr auto threshold = static_cast<int>(TOUCH_SCROLL_THRESHOLD);
            if(diff.x * diff.x + diff.y * diff.y < threshold * threshold)
                return true;
            isClick_ = false;
            // Grab the map where the finger touched it, so it does not jump
            gi_.startScrolling(gi_.gwv.viewPosToMap(startPos_));
        } else // E.g. one finger left after zooming
            gi_.startScrolling(gi_.gwv.viewPosToMap(mc.pos));
        scrollHistory_.clear();
    }

    // Touch always drags the map with the finger, like a map app
    const auto now = VIDEODRIVER.getTickCount();
    scrollHistory_.emplace_back(now, mc.pos);
    while(now - scrollHistory_.front().first > 100)
        scrollHistory_.pop_front();

    const Position mapPos = gi_.gwv.viewPosToMap(mc.pos);
    gi_.gwv.moveBy(-(mapPos - gi_.startScrollPt));
    gi_.startScrollPt = mapPos;
    VIDEODRIVER.requestHighFramerate();
    return true;
}

bool MapGestures::onWheel(const MouseCoords& mc, const bool zoomIn)
{
    if(mc.num_tfingers < 2)
        return false;
    pinchZoom(mc.pos, zoomIn ? 1 + TOUCH_ZOOM_INCREMENT : 1 / (1 + TOUCH_ZOOM_INCREMENT));
    return true;
}

void MapGestures::update()
{
    if(scrollVelocity_ == PointF(0, 0))
        return;
    VIDEODRIVER.requestHighFramerate();
    const auto now = VIDEODRIVER.getTickCount();
    const auto elapsed = static_cast<float>(now - lastScrollMomentumTime_);
    lastScrollMomentumTime_ = now;

    // Moving the view by numPixels moves the map content by -numPixels / zoom
    GameWorldView& gwv = gi_.gwv;
    const PointF moved = scrollVelocity_ * elapsed;
    const Position zero = gwv.viewPosToMap(Position(0, 0));
    const PointF mapPerView = PointF(gwv.viewPosToMap(Position(1000, 1000)) - zero) / 1000.f;
    scrollRemainder_ -= PointF(moved.x * mapPerView.x, moved.y * mapPerView.y);
    const DrawPoint step(static_cast<int>(scrollRemainder_.x), static_cast<int>(scrollRemainder_.y));
    scrollRemainder_ -= PointF(step);
    gwv.moveBy(step);

    // Slow down like UIScrollView (factor 0.998 per ms)
    scrollVelocity_ *= std::pow(0.998f, elapsed);
    if(std::abs(scrollVelocity_.x) + std::abs(scrollVelocity_.y) < 0.02f)
    {
        scrollVelocity_ = PointF(0, 0);
        scrollRemainder_ = PointF(0, 0);
    }
}

void MapGestures::zoomAt(const Position& viewPos, float targetZoomFactor)
{
    GameWorldView& gwv = gi_.gwv;
    targetZoomFactor = std::clamp(targetZoomFactor, ZOOM_FACTORS.front(), ZOOM_FACTORS.back());
    // Keep the map point under viewPos at the same place
    const Position oldMapPos = gwv.viewPosToMap(viewPos);
    gwv.setZoomFactor(targetZoomFactor, false);
    gwv.moveBy(oldMapPos - gwv.viewPosToMap(viewPos));
}

void MapGestures::pinchZoom(const Position& viewPos, float factor)
{
    // The zoom snaps to 100% within 5%. Follow the fingers without snapping, otherwise the small steps would never
    // leave the snapping range again
    const unsigned now = VIDEODRIVER.getTickCount();
    if(now - lastPinchTime_ > 300) // New gesture
        pinchZoom_ = gi_.gwv.getCurrentTargetZoomFactor();
    lastPinchTime_ = now;
    pinchZoom_ = std::clamp(pinchZoom_ * factor, ZOOM_FACTORS.front(), ZOOM_FACTORS.back());
    constexpr float snapRange = 0.05f;
    zoomAt(viewPos, std::abs(pinchZoom_ - 1.f) <= snapRange ? 1.f : pinchZoom_);
}

void MapGestures::moveToLastPosition(Desktop& desktop)
{
    if(auto* gi = dynamic_cast<dskGameInterface*>(&desktop))
        gi->gwv.moveToLastPosition();
}

bool MapGestures::isEmptyGameField(const Desktop& desktop, const Position& pos1, const Position& pos2)
{
    const auto* gi = dynamic_cast<const dskGameInterface*>(&desktop);
    if(!gi)
        return false;
    if(gi->dock_.isInBar(pos1) || gi->dock_.isInBar(pos2))
        return false;
    for(const auto* button : gi->getCtrls<ctrlButton>())
    {
        if(!button->isVisible())
            continue;
        const Rect rect = button->getDrawRect();
        if(isPointInRect(pos1, rect) || isPointInRect(pos2, rect))
            return false;
    }
    return true;
}

} // namespace touch
