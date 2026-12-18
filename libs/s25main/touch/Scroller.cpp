// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/Scroller.h"
#include "CollisionDetection.h"
#include "Window.h"
#include "controls/ctrlScrollBar.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "touch/KineticScroll.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchUi.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace touch {
namespace {
    /// Minimum row height on touch devices in points (like UITableView)
    constexpr float minTouchRowHeightPt = 42.f;
} // namespace

unsigned rowHeight(const unsigned fontHeight)
{
    if(!isTouchDevice())
        return fontHeight;
    // Same size on the screen with every GUI scale: points -> pixels -> GUI pixels
    const float minHeight = VIDEODRIVER.getGuiScale().screenToView(minTouchRowHeightPt * VIDEODRIVER.getDpiScale());
    return std::max(fontHeight, static_cast<unsigned>(std::ceil(minHeight)));
}

Rect Scroller::getScrollBarTouchTrack(const ctrlScrollBar& scrollbar) const
{
    if(!scrollbar.isVisible())
        return Rect();
    const Rect bar = scrollbar.getDrawRect();
    const auto* upBtn = scrollbar.getCtrl<const Window>(0);
    const int buttonHeight = upBtn ? static_cast<int>(upBtn->getSize().y) : ScrollPanel::scrollBarButtonHeight;
    const int trackHeight = static_cast<int>(bar.getSize().y) - 2 * buttonHeight;
    if(trackHeight <= 0 || trackHeight <= static_cast<int>(scrollbar.getSliderHeight()))
        return Rect();
    return Rect(bar.left - static_cast<int>(ScrollPanel::scrollBarTouchExtraWidth), bar.top + buttonHeight,
                bar.getSize().x + ScrollPanel::scrollBarTouchExtraWidth, static_cast<unsigned>(trackHeight));
}

unsigned Scroller::applyOffsetToScrollbar(ctrlScrollBar& scrollbar, const unsigned rowHeight, const unsigned maxFirst)
{
    if(rowHeight == 0)
        return 0;
    const auto rowHeightF = static_cast<float>(rowHeight);
    const float offset = scroll_.getOffset();
    const float clamped = std::clamp(offset, 0.f, scroll_.getMaxOffset());
    const unsigned firstRow = std::min(static_cast<unsigned>(clamped / rowHeightF), maxFirst);
    shift_ = static_cast<int>(std::lround(offset - static_cast<float>(firstRow) * rowHeightF));

    scrollbar.setScrollPos(static_cast<unsigned short>(firstRow));
    // The slider moves by pixels like the rows do, not by whole rows. The end of the content is the end of the slider
    // (no stretch is shown there).
    const float fraction =
      clamped < scroll_.getMaxOffset() ? (clamped - static_cast<float>(firstRow) * rowHeightF) / rowHeightF : 0.f;
    scrollbar.setScrollFraction(fraction);
    syncedPos_ = scrollbar.getScrollPos();
    syncedFraction_ = scrollbar.getScrollFraction();
    return firstRow;
}

void Scroller::dragScrollBarTo(const int y, ctrlScrollBar& scrollbar, const unsigned lineHeight)
{
    const Rect track = getScrollBarTouchTrack(scrollbar);
    const float freeHeight = static_cast<float>(track.getSize().y) - static_cast<float>(scrollbar.getSliderHeight());
    if(!scrollBarGrab_ || freeHeight <= 0.f)
        return;
    // The slider follows the finger, the content moves by the ratio of the content to the track
    const float sliderPos = static_cast<float>(y - track.top) - *scrollBarGrab_;
    const float ratio = std::clamp(sliderPos / freeHeight, 0.f, 1.f);
    if(scroll_.getMaxOffset() > 0.f)
    {
        scroll_.scrollTo(ratio * scroll_.getMaxOffset());
        const unsigned activeRowHeight = lineHeight > 0 ? lineHeight : rowHeight_;
        if(activeRowHeight > 0)
        {
            const unsigned page = scrollbar.getPageSize();
            const unsigned maxFirst =
              scrollbar.getScrollRange() > page ?
                scrollbar.getScrollRange() - page :
                static_cast<unsigned>(
                  std::max(0L, std::lround(scroll_.getMaxOffset() / static_cast<float>(activeRowHeight))));
            applyOffsetToScrollbar(scrollbar, activeRowHeight, maxFirst);
        }
    } else if(scrollbar.getScrollRange() > scrollbar.getPageSize())
    {
        // Before the first Update() gave scroll_ its metrics, move the scrollbar directly
        const unsigned maxFirst = scrollbar.getScrollRange() - scrollbar.getPageSize();
        const float rowPos = ratio * static_cast<float>(maxFirst);
        const auto firstRow = std::min<unsigned>(static_cast<unsigned>(rowPos), maxFirst);
        const float fraction = firstRow < maxFirst ? rowPos - static_cast<float>(firstRow) : 0.f;
        scrollbar.setScrollPos(static_cast<unsigned short>(firstRow));
        scrollbar.setScrollFraction(fraction);
    }
}

bool Scroller::onDownInScrollBar(const MouseCoords& mc, ctrlScrollBar& scrollbar)
{
    const Rect track = getScrollBarTouchTrack(scrollbar);
    if(mc.num_tfingers != 1 || !isPointInRect(mc.pos, track))
        return false;
    scroll_.stop();
    tracking_ = true;
    stoppedByTouch_ = false;
    consumed_ = false;
    cancelled_ = false;
    downPos_ = mc.pos;
    lastPos_ = mc.pos;
    const auto sliderHeight = scrollbar.getSliderHeight();
    const int sliderTop = track.top + scrollbar.getSliderPos();
    if(mc.pos.y >= sliderTop && mc.pos.y < sliderTop + static_cast<int>(sliderHeight))
        scrollBarGrab_ = static_cast<float>(mc.pos.y - sliderTop);
    else
    {
        scrollBarGrab_ = static_cast<float>(sliderHeight) * 0.5f;
        dragScrollBarTo(mc.pos.y, scrollbar, 0);
    }
    return true;
}

bool Scroller::onDown(const MouseCoords& mc, ctrlScrollBar& /*scrollbar*/)
{
    tracking_ = false;
    scrollBarGrab_.reset();
    consumed_ = false;
    cancelled_ = false;
    if(mc.num_tfingers != 1)
        return false;
    scroll_.setTouchSlop(
      std::max(static_cast<float>(TOUCH_SCROLL_THRESHOLD),
               VIDEODRIVER.getGuiScale().screenToView(KineticScroll::touchSlopPt * VIDEODRIVER.getDpiScale())));
    scroll_.begin(mc.timestamp.value_or(VIDEODRIVER.getTickCount()));
    stoppedByTouch_ = scroll_.wasStoppedByTouch();
    tracking_ = true;
    downPos_ = mc.pos;
    lastPos_ = mc.pos;
    return true;
}

bool Scroller::onDownInArea(const MouseCoords& mc, ctrlScrollBar& scrollbar, const Rect& area)
{
    return isPointInRect(mc.pos, area) && onDown(mc, scrollbar);
}

bool Scroller::onDownInContent(const MouseCoords& mc, ctrlScrollBar& scrollbar, const Rect& contentArea)
{
    return scrollbar.isVisible() && !isPointInRect(mc.pos, scrollbar.getDrawRect())
           && onDownInArea(mc, scrollbar, contentArea);
}

bool Scroller::onMove(const MouseCoords& mc, ctrlScrollBar& scrollbar, const unsigned lineHeight)
{
    if(!tracking_)
        return false;
    if(mc.num_tfingers != 1)
    {
        // End tracking cleanly on multi-touch transitions
        tracking_ = false;
        scrollBarGrab_.reset();
        consumed_ = true;
        cancelled_ = true;
        scroll_.end(mc.timestamp.value_or(VIDEODRIVER.getTickCount()));
        if(scroll_.isAnimating())
            VIDEODRIVER.requestHighFramerate();
        return true;
    }
    if(scrollBarGrab_)
    {
        lastPos_ = mc.pos;
        dragScrollBarTo(mc.pos.y, scrollbar, lineHeight);
        VIDEODRIVER.requestHighFramerate();
        return true;
    }
    const Position delta = mc.pos - lastPos_;
    lastPos_ = mc.pos;
    const bool gesture = scroll_.drag(delta, mc.timestamp.value_or(VIDEODRIVER.getTickCount()));
    if(gesture)
    {
        if(lineHeight > 0 && scroll_.getMaxOffset() > 0.f)
        {
            const unsigned page = scrollbar.getPageSize();
            const unsigned maxFirst = scrollbar.getScrollRange() > page ?
                                        scrollbar.getScrollRange() - page :
                                        static_cast<unsigned>(std::max(
                                          0L, std::lround(scroll_.getMaxOffset() / static_cast<float>(lineHeight))));
            applyOffsetToScrollbar(scrollbar, lineHeight, maxFirst);
        }
        VIDEODRIVER.requestHighFramerate();
    }
    return gesture;
}

bool Scroller::onUp(const MouseCoords& mc)
{
    if(!tracking_)
    {
        consumed_ = std::exchange(cancelled_, false);
        return false;
    }
    cancelled_ = false;
    if(scrollBarGrab_)
    {
        scrollBarGrab_.reset();
        tracking_ = false;
        consumed_ = true;
        return false;
    }
    // A release outside the render area is a cancelled touch and must not feed a synthetic jump or count as a tap
    const bool validRelease = isPointInRect(mc.pos, Rect(Position(0, 0), VIDEODRIVER.getRenderSize()));
    const unsigned now = mc.timestamp.value_or(VIDEODRIVER.getTickCount());
    if(validRelease && mc.pos != lastPos_)
    {
        scroll_.drag(mc.pos - lastPos_, now);
        lastPos_ = mc.pos;
    }
    const Position total = mc.pos - downPos_;
    const bool withinSlop =
      std::hypot(static_cast<float>(total.x), static_cast<float>(total.y)) < scroll_.getTouchSlop();
    const bool isTap = validRelease && !scroll_.isGesture() && !stoppedByTouch_ && withinSlop;
    tracking_ = false;
    consumed_ = !isTap;
    scroll_.end(now);
    if(scroll_.isAnimating())
        VIDEODRIVER.requestHighFramerate();
    return isTap;
}

bool Scroller::onUp()
{
    const MouseCoords mc(lastPos_);
    return onUp(mc);
}

bool Scroller::endTracking(const MouseCoords& mc)
{
    const bool wasTracking = tracking_;
    onUp(mc);
    consumed_ = wasTracking;
    return wasTracking;
}

bool Scroller::endTracking()
{
    const bool wasTracking = tracking_;
    onUp();
    consumed_ = wasTracking;
    return wasTracking;
}

ScrollView Scroller::update(ctrlScrollBar& scrollbar, const unsigned rowHeight, const unsigned viewHeight,
                            const unsigned numRows)
{
    ScrollView view;
    const unsigned page = scrollbar.getPageSize();
    const unsigned maxFirst = numRows > page ? numRows - page : 0;
    if(rowHeight == 0)
        return view;
    rowHeight_ = rowHeight;

    // Without a finger on the screen (a mouse) the scrollbar alone scrolls, in whole rows
    if(!isTouchDevice())
    {
        shift_ = 0;
        view.firstRow = scrollbar.getScrollPos();
        view.numRows = numRows > view.firstRow ? std::min(page, numRows - view.firstRow) : 0;
        return view;
    }

    const auto rowHeightF = static_cast<float>(rowHeight);
    // The end of the content is where the scrollbar ends: the last row of the page is the last row of the list. So the
    // view counts whole rows, not the pixels (a partly visible row only shows while scrolling). Otherwise the content
    // would end between two scrollbar positions and the slider would stop short of the end.
    scroll_.setMetrics(static_cast<float>(numRows) * rowHeightF, static_cast<float>(page) * rowHeightF);
    // Something else moved the scrollbar (mouse wheel, scrollbar, the control itself): follow it
    if(!scroll_.isDragging()
       && (!syncedPos_ || *syncedPos_ != scrollbar.getScrollPos() || syncedFraction_ != scrollbar.getScrollFraction()))
        scroll_.scrollTo((static_cast<float>(scrollbar.getScrollPos()) + scrollbar.getScrollFraction()) * rowHeightF);

    const bool moving = scroll_.update(VIDEODRIVER.getTickCount());
    if(moving || (scroll_.isDragging() && scroll_.isGesture()) || scrollBarGrab_)
        VIDEODRIVER.requestHighFramerate();

    view.firstRow = applyOffsetToScrollbar(scrollbar, rowHeight, maxFirst);
    view.shift = shift_;
    const unsigned covered = viewHeight + static_cast<unsigned>(std::max(0, view.shift));
    view.numRows =
      std::min((covered + rowHeight - 1) / rowHeight, numRows > view.firstRow ? numRows - view.firstRow : 0);
    return view;
}

} // namespace touch
