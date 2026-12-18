// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "controls/ctrlScrollBar.h"
#include "ogl/FontStyle.h"
#include <algorithm>
#ifdef RTTR_TOUCH_UI
#    include "touch/ClipScope.h"
#    include "touch/KineticScroll.h"
#    include <optional>
#endif

struct MouseCoords;
class Window;

namespace touch {

#ifdef RTTR_TOUCH_UI

/// Height of a row in lists and tables with the given font height. On touch devices larger, so a row can be tapped
/// with a finger. Depends on the current GUI scale
unsigned rowHeight(unsigned fontHeight);

/// Which rows of a scrollable control are visible and where they are drawn
struct ScrollView
{
    /// Index of the first row that is (partly) visible
    unsigned firstRow = 0;
    /// Number of rows to draw from firstRow on (the last one may be cut off by the clip rectangle)
    unsigned numRows = 0;
    /// Pixels by which the rows are drawn higher than at rest (negative when dragged beyond the start)
    int shift = 0;
};

/// Lets a finger drag the content of a scrollable control (list, table, text, chat) pixel by pixel, with the feel of a
/// UIScrollView. It uses KineticScroll for the physics, the same as ScrollPanel, so every scrollable thing of the app
/// behaves the same. The control keeps its scrollbar in rows: the scrollbar position is the first visible row, the
/// control draws its rows shifted by ScrollView::shift and clipped (ScrollClip).
/// A touch starts as a tap. Only after moving the touch slop it scrolls the content and must not be treated as a click
/// anymore. Mouse input is ignored.
class Scroller
{
public:
    /// Start tracking if the event comes from a finger. Return true if the touch is tracked.
    bool onDown(const MouseCoords& mc, ctrlScrollBar& scrollbar);
    /// Start tracking only if a finger touches the scrollbar touch track (including its touch gutter).
    bool onDownInScrollBar(const MouseCoords& mc, ctrlScrollBar& scrollbar);
    /// Like OnDown, but only for a finger inside the area
    bool onDownInArea(const MouseCoords& mc, ctrlScrollBar& scrollbar, const Rect& area);
    /// Like OnDown, but only for a visible scrollbar and a finger inside the content area and not on the scrollbar
    bool onDownInContent(const MouseCoords& mc, ctrlScrollBar& scrollbar, const Rect& contentArea);
    /// Scroll if the tracked finger moved far enough (or drag the scrollbar). Return true while scrolling.
    bool onMove(const MouseCoords& mc, ctrlScrollBar& scrollbar, unsigned lineHeight);
    /// Stop tracking and start the fling, feeding a final finger movement from mc. Return true if the tracked touch
    /// was a tap (no scrolling, it did not stop a fling) and should be handled as a click.
    bool onUp(const MouseCoords& mc);
    /// Stop tracking without a release coordinate.
    bool onUp();
    /// Stop tracking using the final release coordinate mc (never counted as a click). Return true if a touch was
    /// tracked.
    bool endTracking(const MouseCoords& mc);
    /// Stop tracking. Return true if a touch was tracked, which must then not be handled as a click.
    bool endTracking();

    /// Advance the scrolling to now and apply it to the scrollbar. Call it first in Draw_(). The rows are numRows rows
    /// of rowHeight px each, the view is viewHeight px high.
    ScrollView update(ctrlScrollBar& scrollbar, unsigned rowHeight, unsigned viewHeight, unsigned numRows);
    /// Shift of the rows at the last Update(), for finding the row under a point
    int getShift() const { return shift_; }

    bool isTracking() const { return tracking_; }
    bool isScrolling() const { return tracking_ && (scrollBarGrab_ || scroll_.isGesture()); }
    /// True if the last OnUp() / EndTracking() consumed the touch (scrolling, stopped fling or cancelled release)
    bool wasConsumed() const { return consumed_; }

private:
    /// Scrollbar track widened for finger touches between its arrow buttons (empty if hidden)
    Rect getScrollBarTouchTrack(const ctrlScrollBar& scrollbar) const;
    /// Move the scrollbar to match a finger drag at screen coordinate y
    void dragScrollBarTo(int y, ctrlScrollBar& scrollbar, unsigned lineHeight);
    /// Sync the kinetic offset onto the scrollbar and return the sub-row shift in pixels
    unsigned applyOffsetToScrollbar(ctrlScrollBar& scrollbar, unsigned rowHeight, unsigned maxFirst);

    KineticScroll scroll_;
    bool tracking_ = false;
    bool stoppedByTouch_ = false;
    bool consumed_ = false;
    bool cancelled_ = false;
    std::optional<float> scrollBarGrab_;
    unsigned rowHeight_ = 0;
    Position downPos_{0, 0};
    Position lastPos_;
    /// Scrollbar position set by Update(). A different one means something else scrolled (wheel, scrollbar, control)
    std::optional<unsigned short> syncedPos_;
    /// Part of a row that the slider showed in addition at the last Update() (see ctrlScrollBar::SetScrollFraction)
    float syncedFraction_ = 0.f;
    int shift_ = 0;
};

/// Cuts the drawing of the rows of a scrolled control to its area
using ScrollClip = ClipScope;

#else

constexpr unsigned rowHeight(unsigned fontHeight)
{
    return fontHeight;
}

struct ScrollView
{
    unsigned firstRow = 0;
    unsigned numRows = 0;
    int shift = 0;
};

class Scroller
{
public:
    static constexpr bool onDown(const MouseCoords&, ctrlScrollBar&) { return false; }
    static constexpr bool onDownInScrollBar(const MouseCoords&, ctrlScrollBar&) { return false; }
    static constexpr bool onDownInArea(const MouseCoords&, ctrlScrollBar&, const Rect&) { return false; }
    static constexpr bool onDownInContent(const MouseCoords&, ctrlScrollBar&, const Rect&) { return false; }
    static constexpr bool onMove(const MouseCoords&, ctrlScrollBar&, unsigned) { return false; }
    static constexpr bool onUp(const MouseCoords&) { return false; }
    static constexpr bool onUp() { return false; }
    static constexpr bool endTracking(const MouseCoords&) { return false; }
    static constexpr bool endTracking() { return false; }
    static constexpr bool isTracking() { return false; }
    static constexpr bool isScrolling() { return false; }
    static constexpr bool wasConsumed() { return false; }
    static constexpr int getShift() { return 0; }
    /// Without the touch module the scrollbar alone decides which rows are visible
    static ScrollView update(const ctrlScrollBar& scrollbar, unsigned, unsigned, unsigned numRows)
    {
        ScrollView view;
        view.firstRow = scrollbar.getScrollPos();
        view.numRows =
          numRows > view.firstRow ? std::min<unsigned>(scrollbar.getPageSize(), numRows - view.firstRow) : 0;
        return view;
    }
};

/// No-op clip guard when RTTR_TOUCH_UI is disabled
struct ScrollClip
{
    explicit ScrollClip(const Rect&) {}
};

#endif

/// The area in which text is drawn, for text that does not start at the top left corner of its control: centered or
/// right aligned text is drawn around the left edge of the area, bottom aligned or vertically centered text above the
/// top edge (glFont::Draw takes the position as the anchor). A clip rectangle that cuts the rows of a scrolled control
/// must cover that area, not the control, or the text is cut off (windows like the post window position text this way)
inline Rect alignTextArea(Rect area, const FontStyle format, const unsigned lineHeight)
{
    const int width = static_cast<int>(area.getSize().x);
    int shiftX = 0;
    if(format.is(FontStyle::RIGHT))
        shiftX = -width;
    else if(format.is(FontStyle::CENTER))
        shiftX = -width / 2;
    int shiftY = 0;
    if(format.is(FontStyle::BOTTOM))
        shiftY = -static_cast<int>(lineHeight);
    else if(format.is(FontStyle::VCENTER))
        shiftY = -static_cast<int>(lineHeight / 2);
    area.move(DrawPoint(shiftX, shiftY));
    return area;
}

} // namespace touch
