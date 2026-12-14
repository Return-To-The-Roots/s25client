// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "driver/MouseCoords.h"
#include "touch/MapGestures.h"
#include "touch/TouchUi.h"
#include <cstdlib>

namespace touch {
namespace {
    /// Maximum time from the first finger touching the screen until the last one is lifted for a tap with 2 fingers.
    /// Longer than for 1 finger, as 2 fingers rarely touch the screen at the same time
    constexpr unsigned maxTapTime = 600;
    /// Maximum time from the second finger touching the screen until the last one is lifted
    constexpr unsigned maxTapTimeSecondFinger = 400;
    /// The 2 fingers (their center) may move this far (pixels of the view), as they never hold perfectly still
    constexpr unsigned maxTapMove = 2 * TOUCH_SCROLL_THRESHOLD;
    /// Maximum time between the end of the first 2-finger tap and the end of the second one for a 2-finger double tap
    constexpr unsigned maxDoubleTapInterval = DOUBLE_CLICK_INTERVAL;
    /// Maximum distance between the centers of two consecutive 2-finger taps to count as a double tap
    constexpr unsigned maxDoubleTapMove = 2 * TOUCH_MAX_DOUBLE_CLICK_DISTANCE;
    /// Minimum horizontal movement of the center of 3 fingers to trigger jumping to the last map position
    constexpr int threeFingerSwipeDistance = 3 * static_cast<int>(TOUCH_SCROLL_THRESHOLD);
    /// A pinch of this many zoom steps (1% of the distance between the fingers each) is still a tap
    constexpr int maxTapZoomSteps = 6;

    struct TapState
    {
        /// Both fingers are on the screen and none has moved much or was lifted yet. False once the touch is no tap
        bool isTap = false;
        /// The fingers perform a gesture (2 fingers on the same window, or 3 fingers anywhere): Events are held back
        /// until all fingers are lifted
        bool isWindowGesture = false;
        /// Three fingers are on the screen and may swipe horizontally to jump to the last map position
        bool isThreeFingerSwipe = false;
        unsigned downTime = 0;
        unsigned secondDownTime = 0;
        int zoomSteps = 0;
        Position firstPos = Position(0, 0);
        Position secondPos = Position(0, 0);
        /// Latest position of 1 finger or the center of 2 fingers before a third finger touches the screen
        Position currentCenter = Position(0, 0);
        bool twoFingersMoved = false;
        /// Center of the 3 fingers when the third finger touched the screen
        Position swipeStartPos = Position(0, 0);
        unsigned numFingers = 0;
        /// One of the fingers was lifted: the remaining one reports its own position then, not the center
        bool oneLifted = false;
    };

    struct DoubleTapState
    {
        bool hasFirstTap = false;
        const Desktop* desktop = nullptr;
        unsigned upTime = 0;
        Position center = Position(0, 0);
    };

    TapState& state()
    {
        static TapState value;
        return value;
    }

    DoubleTapState& doubleTapState()
    {
        static DoubleTapState value;
        return value;
    }

    unsigned square(int x) { return static_cast<unsigned>(x * x); }

    bool isFar(const Position& a, const Position& b)
    {
        const Position diff = a - b;
        return square(diff.x) + square(diff.y) >= square(static_cast<int>(maxTapMove));
    }

    bool isFarDoubleTap(const Position& a, const Position& b)
    {
        const Position diff = a - b;
        return square(diff.x) + square(diff.y) > square(static_cast<int>(maxDoubleTapMove));
    }
} // namespace

bool onTapFingerDown(const MouseCoords& mc, const unsigned timeNow, Position& firstPos)
{
    TapState& st = state();
    if(mc.num_tfingers <= 1)
    {
        st = TapState{};
        st.isTap = true;
        st.downTime = timeNow;
        st.firstPos = mc.pos;
        st.currentCenter = mc.pos;
        st.numFingers = 1;
        return false;
    }
    if(!st.oneLifted && st.numFingers == 1 && mc.num_tfingers == 2)
    {
        st.secondPos = mc.pos;
        st.currentCenter = (st.currentCenter + mc.pos) / 2;
        st.numFingers = 2;
        if(!st.isTap)
            return false;
        st.secondDownTime = timeNow;
        firstPos = st.firstPos;
        return true;
    }
    if(!st.oneLifted && st.numFingers == 2 && mc.num_tfingers == 3)
    {
        st.isTap = false;
        st.isWindowGesture = true;
        st.isThreeFingerSwipe = true;
        st.swipeStartPos =
          st.twoFingersMoved ? (st.currentCenter * 2 + mc.pos) / 3 : (st.currentCenter + st.secondPos + mc.pos) / 3;
        st.numFingers = 3;
        return false;
    }
    // A fourth finger or a finger put down again after one was lifted: Neither a tap nor a 3-finger swipe anymore
    st.numFingers = mc.num_tfingers;
    st.isTap = false;
    st.isThreeFingerSwipe = false;
    return false;
}

bool onTapFingerMoved(const MouseCoords& mc)
{
    TapState& st = state();
    if(!st.oneLifted)
    {
        if(mc.num_tfingers == 1)
            st.currentCenter = mc.pos;
        else if(mc.num_tfingers == 2)
        {
            st.currentCenter = mc.pos;
            st.twoFingersMoved = true;
        }
    }
    if(st.isThreeFingerSwipe)
    {
        if(st.oneLifted || mc.num_tfingers != 3)
        {
            st.isThreeFingerSwipe = false;
            return false;
        }
        const Position diff = mc.pos - st.swipeStartPos;
        // Moving steeper vertically than horizontally cancels the horizontal swipe
        if(std::abs(diff.y) >= threeFingerSwipeDistance && std::abs(diff.y) > std::abs(diff.x))
        {
            st.isThreeFingerSwipe = false;
            return false;
        }
        if(std::abs(diff.x) >= threeFingerSwipeDistance && std::abs(diff.y) <= std::abs(diff.x))
        {
            st.isThreeFingerSwipe = false;
            return true;
        }
        return false;
    }
    if(!st.isTap)
        return false;
    if(st.numFingers >= 2 && st.oneLifted)
    {
        // The finger that is left reports its own position, far from the center between both fingers. It stays near
        // where it was put down
        if(isFar(mc.pos, st.firstPos) && isFar(mc.pos, st.secondPos))
            st.isTap = false;
        return false;
    }
    // One finger: it moves itself. Two fingers: The driver reports the center between them
    const Position origin = (st.numFingers >= 2) ? (st.firstPos + st.secondPos) / 2 : st.firstPos;
    if(isFar(mc.pos, origin))
        st.isTap = false;
    return false;
}

void moveToLastPosition(Desktop& desktop)
{
    MapGestures::moveToLastPosition(desktop);
}

bool isEmptyGameField(const Desktop& desktop, const Position& firstPos, const Position& secondPos)
{
    return MapGestures::isEmptyGameField(desktop, firstPos, secondPos);
}

bool onEmptyFieldTwoFingerTap(const Desktop& desktop, const bool onEmptyField, const unsigned timeNow,
                              const Position& center)
{
    DoubleTapState& dt = doubleTapState();
    if(!onEmptyField)
    {
        dt = DoubleTapState{};
        return false;
    }
    if(dt.hasFirstTap && dt.desktop == &desktop && timeNow >= dt.upTime && timeNow - dt.upTime < maxDoubleTapInterval
       && !isFarDoubleTap(center, dt.center))
    {
        dt = DoubleTapState{};
        return true;
    }
    dt.hasFirstTap = true;
    dt.desktop = &desktop;
    dt.upTime = timeNow;
    dt.center = center;
    return false;
}

void cancelTap()
{
    state().isTap = false;
}

void onTapPinchStep()
{
    TapState& st = state();
    if(++st.zoomSteps > maxTapZoomSteps)
        st.isTap = false;
}

void startWindowGesture()
{
    state().isWindowGesture = true;
}

bool inWindowGesture()
{
    return state().isWindowGesture;
}

TwoFingerTapResult onTapFingerUp(const MouseCoords& mc, const unsigned timeNow, Position& firstPos, Position& secondPos)
{
    TapState& st = state();
    // The touch ends with the last finger. Before that the first one is lifted, which does not end the tap
    if(mc.num_tfingers > 1)
    {
        st.oneLifted = true;
        return TwoFingerTapResult::None;
    }
    const bool isTap = st.isTap && st.numFingers == 2 && timeNow - st.downTime < maxTapTime
                       && timeNow - st.secondDownTime < maxTapTimeSecondFinger;
    const bool isWindowGesture = st.isWindowGesture;
    firstPos = st.firstPos;
    secondPos = st.secondPos;
    st = TapState{};
    if(!isTap)
    {
        doubleTapState() = DoubleTapState{};
        return TwoFingerTapResult::None;
    }
    if(isWindowGesture)
    {
        doubleTapState() = DoubleTapState{};
        return TwoFingerTapResult::WindowTap;
    }
    return TwoFingerTapResult::FieldTap;
}

} // namespace touch
