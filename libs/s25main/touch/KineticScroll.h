// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <deque>
#include <optional>
#include <utility>

namespace touch {

/// Pixel precise vertical scrolling with the feel of a UIScrollView: the content follows the finger, keeps moving
/// after a fast swipe and springs back when it is dragged beyond its ends. Pure logic, no drawing and no windows.
class KineticScroll
{
public:
    /// Speed is multiplied by this factor per millisecond (UIScrollView.DecelerationRate.normal is 0.998)
    static constexpr float decelerationPerMs = 0.998f;
    /// Below this speed (px per ms) the fling stops
    static constexpr float minVelocity = 0.02f;
    /// A fast swipe is not faster than this (px per ms)
    static constexpr float maxVelocity = 6.f;
    /// Rubber band while dragging beyond the content ends (the formula of UIScrollView): the content follows the finger
    /// with this initial share, the more it is dragged the less it follows, and it never gets farther than the height
    /// of the view
    static constexpr float overscrollResistance = 0.55f;
    /// Natural frequency of the critically damped spring that brings the content back (1/ms). The content needs about
    /// half a second to settle, like the bounce of a UIScrollView
    static constexpr float springOmegaPerMs = 0.013f;
    /// A fling that hits an end carries this share of its speed into the overshoot
    static constexpr float flingOvershootShare = 0.4f;
    /// The spring stops when it is this close to its target (px) and slower than springStopVelocity (px per ms)
    static constexpr float springStopDistance = 0.5f;
    static constexpr float springStopVelocity = 0.01f;
    /// Only the movements of this many milliseconds before the end of a drag count for its speed
    static constexpr unsigned velocityWindowMs = 100;
    /// A finger has to move this far (points) from where it touched before the touch scrolls. Until then it is a tap.
    static constexpr float touchSlopPt = 12.f;
    /// A finger that holds still this long presses the control under it (like UIScrollView.delaysContentTouches).
    /// A faster swipe never reaches the controls.
    static constexpr unsigned pressDelayMs = 150;

    KineticScroll();

    /// Update total content height and visible viewport height, clamping the current offset
    void setMetrics(float contentHeight, float viewHeight);
    /// Distance in px the finger has to move before the touch scrolls (default TOUCH_SCROLL_THRESHOLD)
    void setTouchSlop(float px) { touchSlop_ = px; }
    float getTouchSlop() const { return touchSlop_; }
    float getOffset() const { return offset_; }
    float getMaxOffset() const;
    bool isDragging() const { return dragging_; }
    bool isAnimating() const { return animating_ || springing_; }
    /// True if the last Begin() stopped a fling or a spring: that touch must not click
    bool wasStoppedByTouch() const { return stoppedByTouch_; }
    /// True once the finger moved far enough to be a scroll gesture, not a tap
    bool isGesture() const { return gesture_; }

    /// Start a touch at timeMs. A running fling or spring is stopped, but the touch still starts a drag. Use
    /// WasStoppedByTouch() to check whether the touch only stopped an animation and must not be handled as a click.
    void begin(unsigned timeMs);
    /// Move the finger by delta. The content does not move until the finger left the touch slop in any direction, then
    /// it follows the vertical movement. Returns true if this is a scroll gesture.
    bool drag(const Position& delta, unsigned timeMs);
    /// Lift the finger: starts the fling or springs back.
    void end(unsigned timeMs);
    /// Stop any animation and dragging, keeping the current offset.
    void stop();
    /// Scroll immediately by deltaPx, clamping to the content bounds
    void scrollBy(int deltaPx);
    /// Scroll to offset, optionally animating with a spring
    void scrollTo(float offset, bool animated = false);
    /// Scroll so that the rect (in content coordinates) is inside the viewport
    void ensureVisible(float top, float height, bool animated = false);
    /// Advance the animation to timeMs. Returns true while something still moves (request a high framerate then).
    bool update(unsigned timeMs);

private:
    /// Clamp offset into [0, getMaxOffset()]
    float clampOffset(float offset) const;
    /// Start a critically damped spring toward target with initial velocity
    void startSpring(float target, float velocity = 0.f);
    /// Offset after moving by the (unresisted) distance of the finger, with the rubber band beyond the ends
    float moveWithRubberBand(float movement) const;
    /// Estimate fling velocity (px/ms) from recent touch movement samples
    float velocityFromSamples() const;

    float offset_ = 0.f;
    float contentHeight_ = 0.f;
    float viewHeight_ = 0.f;
    bool dragging_ = false;
    bool animating_ = false;
    bool springing_ = false;
    bool stoppedByTouch_ = false;
    bool gesture_ = false;
    float touchSlop_;
    float velocity_ = 0.f;
    float springTarget_ = 0.f;
    float springVelocity_ = 0.f;
    /// Movement of the finger since it touched
    Position fingerDistance_{0, 0};
    /// Cumulative vertical finger travel for unbiased velocity sampling across slop and overscroll
    float fingerTrack_ = 0.f;
    std::optional<unsigned> lastTime_;
    std::deque<std::pair<unsigned, float>> samples_;
};

} // namespace touch
