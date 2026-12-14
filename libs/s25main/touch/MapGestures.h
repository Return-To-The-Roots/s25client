// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#ifdef RTTR_TOUCH_UI
#    include <deque>
#    include <utility>
#endif

class Desktop;
class dskGameInterface;
struct MouseCoords;

namespace touch {

#ifdef RTTR_TOUCH_UI

/// Map gestures for fingers in the game: dragging the map from where the finger touched it after a small threshold,
/// continuing to move after a fling, and pinch zooming that snaps to 100%.
/// Called at the start of the mouse handlers of dskGameInterface. A handler returning true consumed the event.
class MapGestures
{
public:
    explicit MapGestures(dskGameInterface& gameDesktop) : gi_(gameDesktop) {}

    /// Begin a touch drag if the event comes from a finger on the map
    bool onLeftDown(const MouseCoords& mc);
    /// Called before the game handles lifting the finger: starts a fling
    void onLeftUp(const MouseCoords& mc);
    /// Drag the map with the tracked finger or follow a moving pinch center
    bool onMouseMove(const MouseCoords& mc);
    /// Pinch gesture (wheel events with 2 fingers): zoom continuously at the center between the fingers
    bool onWheel(const MouseCoords& mc, bool zoomIn);
    /// Continue scrolling after a fling and slow down. Called every frame
    void update();
    /// May lifting the finger click the map? Not after moving it or after stopping the moving map
    bool allowsClick() const { return isClick_; }
    /// Jumps to the last map position if the desktop is the game interface (3-finger swipe left, like key B)
    static void moveToLastPosition(Desktop& desktop);
    /// True if desktop is the game interface and neither position hits a desktop control or dock bar
    static bool isEmptyGameField(const Desktop& desktop, const Position& pos1, const Position& pos2);

private:
    /// Zoom the map while keeping the map point at viewPos fixed on screen
    void zoomAt(const Position& viewPos, float targetZoomFactor);
    /// Apply a continuous pinch factor around viewPos, snapping near 100%
    void pinchZoom(const Position& viewPos, float factor);

    dskGameInterface& gi_;
    /// Position where the finger touched the screen
    Position startPos_ = Position(0, 0);
    /// Finger has not moved further than TOUCH_SCROLL_THRESHOLD yet, so lifting it is a click
    bool isClick_ = false;
    /// Recent positions (time, position) while scrolling by touch to calculate the fling velocity
    std::deque<std::pair<unsigned, Position>> scrollHistory_;
    /// Map scrolling after the finger was lifted, in view pixels per ms
    PointF scrollVelocity_ = PointF(0, 0);
    /// Sub-pixel part of the scrolling not yet applied
    PointF scrollRemainder_ = PointF(0, 0);
    unsigned lastScrollMomentumTime_ = 0;
    /// Zoom of the current pinch gesture without snapping
    float pinchZoom_ = 1.f;
    unsigned lastPinchTime_ = 0;
    /// Center between the fingers at the last movement of a pinch gesture, which also drags the map
    Position lastPinchCenter_ = Position(0, 0);
    bool hasPinchCenter_ = false;
};

#else

class MapGestures
{
public:
    explicit MapGestures(dskGameInterface&) {}
    static constexpr bool onLeftDown(const MouseCoords&) { return false; }
    static void onLeftUp(const MouseCoords&) {}
    static constexpr bool onMouseMove(const MouseCoords&) { return false; }
    static constexpr bool onWheel(const MouseCoords&, bool) { return false; }
    static void update() {}
    static constexpr bool allowsClick() { return true; }
    static void moveToLastPosition(Desktop&) {}
    static constexpr bool isEmptyGameField(const Desktop&, const Position&, const Position&) { return false; }
};

#endif

} // namespace touch
