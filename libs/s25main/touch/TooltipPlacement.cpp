// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "drivers/VideoDriverWrapper.h"
#include "touch/TouchUi.h"
#include <algorithm>
#include <cmath>

namespace touch {
namespace {
    /// Space between the touched point and the tooltip in points: the radius of a fingertip (about 22 pt) plus a small
    /// gap, like the callouts of iOS (key previews, edit menu) above a touch
    constexpr float fingerClearancePt = 32.f;
    /// Time a finger has to stay on a control until its tooltip appears. Longer than a tap, so a tap shows nothing
    constexpr unsigned tooltipDelay = 400;
    /// A tooltip was shown during this touch: the tooltips of the next controls need no delay
    bool tooltipShownInTouch = false;
    /// A tooltip shown by a tap stays long enough to read it: a base time plus a time per character, within limits
    constexpr unsigned tappedTooltipBaseMs = 3000;
    constexpr unsigned tappedTooltipPerCharMs = 80;
    constexpr unsigned tappedTooltipMinMs = 6000;
    constexpr unsigned tappedTooltipMaxMs = 20000;
    /// Space between a control and the tooltip a tap on it showed
    constexpr int tappedTooltipGap = 6;
    /// The control whose tooltip a tap showed, and the one that showed it until the current touch began
    const void* tappedTooltipCtrl = nullptr;
    const void* tappedTooltipBeforeTouch = nullptr;
    unsigned tappedTooltipTime = 0;
    unsigned tappedTooltipDuration = tappedTooltipMinMs;
    Rect tappedTooltipAnchor;
    /// A touch began while a tooltip of a tap was shown: the window manager has to hide it
    bool tappedTooltipCancelled = false;

    /// The space between the touched point and the tooltip in the pixels of the view (the same size on every screen)
    int fingerClearance()
    {
        const float pixels = VIDEODRIVER.getGuiScale().screenToView(fingerClearancePt * VIDEODRIVER.getDpiScale());
        return std::max(1, static_cast<int>(std::lround(pixels)));
    }
} // namespace

bool placeTooltip(const Position& pointer, const Extent& tooltipSize, const Extent& screenSize, DrawPoint& pos)
{
    if(!isTouchInput())
        return false;
    const auto width = static_cast<int>(tooltipSize.x);
    const auto height = static_cast<int>(tooltipSize.y);
    const auto screenWidth = static_cast<int>(screenSize.x);
    const auto screenHeight = static_cast<int>(screenSize.y);

    const int clearance = fingerClearance();

    pos.x = std::clamp(pointer.x - width / 2, 0, std::max(0, screenWidth - width));
    pos.y = pointer.y - clearance - height;
    if(pos.y >= 0)
        return true;
    // No space above the finger (e.g. at the top edge): next to it, where the hand does not cover it. Not below the
    // finger: that is the place the hand is
    pos.y = std::clamp(pointer.y - height / 2, 0, std::max(0, screenHeight - height));
    if(pointer.x + clearance + width <= screenWidth)
        pos.x = pointer.x + clearance;
    else if(pointer.x - clearance - width >= 0)
        pos.x = pointer.x - clearance - width;
    else
    {
        // Neither side has space (very wide tooltip): below it, as far from the finger as the screen allows
        pos.x = std::clamp(pointer.x - width / 2, 0, std::max(0, screenWidth - width));
        pos.y = std::min(pointer.y + clearance, std::max(0, screenHeight - height));
    }
    return true;
}

bool isTooltipDue(const unsigned timeShown, const unsigned timeNow)
{
    if(!isTouchInput() || tooltipShownInTouch)
        return true;
    tooltipShownInTouch = timeNow - timeShown >= tooltipDelay;
    return tooltipShownInTouch;
}

void resetTooltipDelay()
{
    tooltipShownInTouch = false;
}

void showTooltipNow()
{
    tooltipShownInTouch = true;
}

bool toggleTappedTooltip(const void* ctrl, const Rect& anchor, const unsigned textLength, const unsigned timeNow)
{
    if(ctrl && ctrl == tappedTooltipBeforeTouch)
    {
        // The second tap on the same control hides its tooltip
        tappedTooltipBeforeTouch = nullptr;
        return false;
    }
    tappedTooltipCtrl = ctrl;
    tappedTooltipTime = timeNow;
    tappedTooltipAnchor = anchor;
    tappedTooltipDuration =
      std::clamp(tappedTooltipBaseMs + tappedTooltipPerCharMs * textLength, tappedTooltipMinMs, tappedTooltipMaxMs);
    tooltipShownInTouch = true;
    return true;
}

void onTooltipTouchDown()
{
    // Any touch hides the tooltip of a tap at once, before it could jump to the new touch
    tappedTooltipCancelled = tappedTooltipCtrl != nullptr;
    tappedTooltipBeforeTouch = tappedTooltipCtrl;
    tappedTooltipCtrl = nullptr;
}

bool consumeCancelledTappedTooltip()
{
    const bool cancelled = tappedTooltipCancelled;
    tappedTooltipCancelled = false;
    return cancelled;
}

bool isTooltipExpired(const void* ctrl, const unsigned timeNow)
{
    return ctrl && ctrl == tappedTooltipCtrl && timeNow - tappedTooltipTime >= tappedTooltipDuration;
}

bool placeTappedTooltip(const void* ctrl, const Extent& tooltipSize, const Extent& screenSize, DrawPoint& pos)
{
    if(!ctrl || ctrl != tappedTooltipCtrl)
        return false;
    const auto width = static_cast<int>(tooltipSize.x);
    const auto height = static_cast<int>(tooltipSize.y);
    const auto screenWidth = static_cast<int>(screenSize.x);
    const auto screenHeight = static_cast<int>(screenSize.y);
    // The finger is lifted, so the tooltip may be right next to the control. Above it like every other tooltip, below
    // it only if there is no space above
    pos.x = std::clamp(tappedTooltipAnchor.left, 0, std::max(0, screenWidth - width));
    pos.y = tappedTooltipAnchor.top - tappedTooltipGap - height;
    if(pos.y < 0)
        pos.y = std::min(tappedTooltipAnchor.bottom + tappedTooltipGap, std::max(0, screenHeight - height));
    return true;
}

} // namespace touch
