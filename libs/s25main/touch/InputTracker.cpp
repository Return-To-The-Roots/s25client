// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "touch/TouchUi.h"
#include <cstdlib>

namespace touch {
namespace {
    /// Touch or mouse input: which one was used last
    struct InputState
    {
        // Devices operated by touch start without cursor until a mouse is used. Generated events are at the initial
        // position
        bool isTouchInput = isTouchDevice();
        /// Screen position of the last touch
        Position lastTouchScreenPos = Position(0, 0);
        /// A finger is down that has not moved further than TOUCH_SCROLL_THRESHOLD, so lifting it is a tap
        bool isTap = false;
        unsigned tapDownTime = 0;
        Position tapDownPos = Position(0, 0);
    };

    InputState& state()
    {
        static InputState value;
        return value;
    }

    unsigned square(int x) { return static_cast<unsigned>(x * x); }
} // namespace

bool isTouchInput()
{
    return state().isTouchInput;
}

bool isFinger(const MouseCoords& mc)
{
    return mc.num_tfingers > 0;
}

void updateInput(const MouseCoords& mc)
{
    InputState& st = state();
    // Compare in screen pixels: Generated events at the last touch position (e.g. when the GUI scale changes) have
    // other GUI coordinates
    const auto& guiScale = VIDEODRIVER.getGuiScale();
    const auto screenPos = guiScale.viewToScreen<Position>(mc.pos);
    if(mc.num_tfingers > 0)
    {
        st.isTouchInput = true;
        st.lastTouchScreenPos = screenPos;
    } else
    {
        // Rounding to GUI pixels may move the position by up to one GUI pixel. Real mouse button presses always switch
        // to mouse input even if they happen at the last touch position
        const int tolerance = static_cast<int>(guiScale.viewToScreen(1.f)) + 1;
        const Position diff = screenPos - st.lastTouchScreenPos;
        if(mc.ldown || mc.rdown || mc.mdown || std::abs(diff.x) > tolerance || std::abs(diff.y) > tolerance)
            st.isTouchInput = false;
    }
}

bool clickSoundOnDown(const MouseCoords& mc)
{
    if(!VIDEODRIVER.isTouch())
        return true;
    // A finger down can still become a swipe, a pinch or a dragged window. Only a tap should click, so the click sound
    // is played when the finger is lifted again (see TakeTapClick) and not right away
    onTooltipTouchDown();
    InputState& st = state();
    st.isTap = mc.num_tfingers == 1;
    st.tapDownTime = VIDEODRIVER.getTickCount();
    st.tapDownPos = mc.pos;
    return false;
}

void onPointerMoved(const MouseCoords& mc)
{
    // A finger that moves enough is a swipe, not a tap, so it must not click when lifted
    InputState& st = state();
    if(st.isTap && mc.num_tfingers > 0)
    {
        const Position diff = mc.pos - st.tapDownPos;
        if(square(diff.x) + square(diff.y) >= square(static_cast<int>(TOUCH_SCROLL_THRESHOLD)))
            st.isTap = false;
    }
}

bool takeTapClick(const MouseCoords& mc, const unsigned timeNow)
{
    // Only a short tap clicks, swiping and pinching stays silent. Same criteria as the map click in dskGameInterface
    InputState& st = state();
    const bool isClick = st.isTap && mc.num_tfingers == 1 && timeNow - st.tapDownTime < TOUCH_MAX_CLICK_INTERVAL;
    st.isTap = false;
    return isClick;
}

void keepTouchInput(const MouseCoords& mc)
{
    // Not a real mouse: Keep touch input (no cursor) even if the position does not match the last touch exactly
    InputState& st = state();
    if(st.isTouchInput)
        st.lastTouchScreenPos = VIDEODRIVER.getGuiScale().viewToScreen<Position>(mc.pos);
}

bool hidesCursor()
{
    // The cursor can still be shown for debugging touch input
    static const bool showTouchCursor = std::getenv("RTTR_SHOW_TOUCH_CURSOR") != nullptr;
    return state().isTouchInput && !showTouchCursor;
}

} // namespace touch
