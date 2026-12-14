// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "driver/MouseCoords.h"
#include "touch/KineticScroll.h"
#include <optional>
#include <utility>
#include <vector>

class ctrlCheck;
class ctrlGroup;
class ctrlScrollBar;

namespace touch {

/// A viewport with content that scrolls pixel by pixel like a UIScrollView. Controls are added to Content(), the
/// scrollbar is a direct child of the panel (it must not be inside a ctrlGroup, which would swallow its messages).
/// The panel itself is no ctrlGroup, so the desktop layout algorithms do not treat it as a group.
class ScrollPanel : public Window
{
public:
    /// The scrollbar looks the same everywhere: as wide and with the same buttons as the one of every list, table,
    /// text and chat (ctrlList, ctrlTable, ctrlMultiline, ctrlChat make theirs 20 by 20)
    static constexpr unsigned scrollBarWidth = 20;
    static constexpr unsigned short scrollBarButtonHeight = 20;
    /// Margin on each side of the content that is kept free for the scrollbar. The content has the same margin on both
    /// sides (symmetric) and the bar, only visible if the content is higher than the panel, lies in the right margin:
    /// it never moves or narrows the content. The margin is at least the bar plus a small gap.
    static constexpr unsigned gutterWidth = scrollBarWidth + 4;
    /// A finger may touch this far left of the scrollbar and still grab it (the bar is only 20 px wide): the gap
    static constexpr unsigned scrollBarTouchExtraWidth = gutterWidth - scrollBarWidth;

    /// The inset for content that adds `innerMargin` px of its own margin to the left and right: together they make a
    /// margin of at least gutterWidth on both sides
    static constexpr unsigned insetFor(unsigned innerMargin)
    {
        return innerMargin < gutterWidth ? gutterWidth - innerMargin : 0;
    }

    /// A touch that begins on a slider is decided by its first movement of this many points: if it goes sideways at
    /// least half as far as it goes up or down (within about 60 degrees of the horizontal) the slider gets the touch
    /// and the page does not scroll, else the page scrolls. The decision holds until the finger is lifted. Without it
    /// every swipe that is not exactly horizontal would scroll the page.
    static constexpr float directionSlopPt = 8.f;
    /// The share of the vertical movement that the sideways movement must reach for the slider to get the touch
    static constexpr float sliderDirectionShare = 0.5f;

    ScrollPanel(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc);

    /// The panel and its content are placed in pixels, also inside a desktop that scales its controls (call after
    /// adding the panel to it)
    void disableScaling();

    /// Group inside the viewport that owns all scrolled child controls
    ctrlGroup& content();
    const ctrlGroup& content() const;

    /// Distance of the content from the left edge of the panel and, the same, from the right edge (default 0). The
    /// content starts at x = inset (relative to the panel) and is ContentWidth() wide; the scrollbar overlays the
    /// right inset. The viewport (clip, touch area) is the whole panel.
    void setSideInset(unsigned inset);
    unsigned getSideInset() const { return sideInset_; }
    /// Width of the content between the two insets
    unsigned contentWidth() const;

    /// Height of the whole content in px. The scrollbar is visible while it is higher than the viewport.
    void setContentHeight(unsigned height);
    unsigned getContentHeight() const { return contentHeight_; }
    /// Height of one row in px, used for the scroll wheel and the arrows of the scrollbar
    void setLineStep(unsigned step);
    unsigned getLineStep() const { return lineStep_; }

    /// Scroll by the given number of pixels (positive moves the content up)
    void scrollBy(int delta);
    /// Scroll so that the rect (relative to the content) is inside the viewport
    void ensureVisible(const Rect& contentRect, bool animated = false);
    /// Scroll so that the child control is inside the viewport
    void ensureVisible(const Window& child, bool animated = false);
    /// Scroll back to the start of the content
    void scrollToTop(bool animated = false) { scrollTo(0, animated); }
    /// Scroll to an explicit vertical offset in px
    void scrollTo(unsigned offset, bool animated = false);

    unsigned getScrollOffset() const;
    bool isScrolling() const { return dragging_; }
    /// The visible part of the content in absolute screen coordinates: the whole panel (the bar overlays its margin)
    Rect getViewport() const;
    ctrlScrollBar& getScrollBar();

    void resize(const Extent& newSize) override;

    void msgScrollChange(unsigned ctrl_id, unsigned short position) override;
    void msgGroupButtonClick(unsigned group_id, unsigned ctrl_id) override;
    void msgGroupEditEnter(unsigned group_id, unsigned ctrl_id) override;
    void msgGroupEditChange(unsigned group_id, unsigned ctrl_id) override;
    void msgGroupTabChange(unsigned group_id, unsigned ctrl_id, unsigned short) override;
    void msgGroupListSelectItem(unsigned group_id, unsigned ctrl_id, int) override;
    void msgGroupComboSelectItem(unsigned group_id, unsigned ctrl_id, unsigned) override;
    void msgGroupCheckboxChange(unsigned group_id, unsigned ctrl_id, bool) override;
    void msgGroupProgressChange(unsigned group_id, unsigned ctrl_id, unsigned short) override;
    void msgGroupScrollShow(unsigned group_id, unsigned ctrl_id, bool) override;
    void msgGroupOptionGroupChange(unsigned group_id, unsigned ctrl_id, unsigned) override;
    void msgGroupTimer(unsigned group_id, unsigned ctrl_id) override;
    void msgGroupTableSelectItem(unsigned group_id, unsigned ctrl_id, const std::optional<unsigned>&) override;
    void msgGroupTableRightButton(unsigned group_id, unsigned ctrl_id, const std::optional<unsigned>&) override;
    void msgGroupTableLeftButton(unsigned group_id, unsigned ctrl_id, const std::optional<unsigned>&) override;
    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgWheelUp(const MouseCoords& mc) override;
    bool msgWheelDown(const MouseCoords& mc) override;
    /// Keys go to the content: a text field in the panel gets the typed characters
    bool msgKeyDown(const KeyEvent& ke) override;
    bool isMessageRelayAllowed() const override;
    void msgPaintAfter() override;

protected:
    void drawImpl() override;

private:
    /// Sync the scrollbar range, page size and position with the current offset
    void updateScrollBar();
    /// Advance kinetic scrolling animation and re-sync the offset
    void updatePhysics();
    /// Apply the current scroll offset to the content group position
    void applyOffset();
    /// Send an off-screen release to cancel pressed child controls when scrolling starts
    void cancelInteractionWithChildren();
    /// Snapshot checkbox states when a touch starts so dragging does not toggle them
    void rememberCheckStates();
    /// Restore the snapshotted checkbox states after a drag starts
    void restoreCheckStates();
    /// True if pos lies inside the panel viewport
    bool isPointInViewport(const Position& pos) const;
    /// Give the press of the current touch to the content
    void deliverPress();
    /// Track of the scrollbar between its arrow buttons, widened for fingers. Empty if the bar is hidden
    Rect getScrollBarTouchTrack() const;
    /// Height of the scrollbar thumb in px
    float getSliderHeight() const;
    /// Move the scroll offset to match a finger drag at screen coordinate y
    void dragScrollBarTo(int y);

    ctrlGroup* content_;
    ctrlScrollBar* scrollBar_;
    KineticScroll scroll_;
    unsigned contentHeight_ = 0;
    unsigned sideInset_ = 0;
    unsigned lineStep_ = 40;
    /// A finger or the mouse is down in the viewport
    bool tracking_ = false;
    Position downPos_;
    Position lastPos_;
    unsigned downTime_ = 0;
    /// The touch scrolls the content
    bool dragging_ = false;
    /// The touch began on a control that is dragged sideways (a slider). The first movement decides who gets the
    /// touch: see directionSlopPt.
    bool horizontalTarget_ = false;
    bool directionDecided_ = false;
    /// The slider got the touch: the page does not scroll for the rest of it
    bool controlOwnsDrag_ = false;
    /// The press of a finger waits for pressDelayMs before the content gets it (empty once delivered or cancelled)
    std::optional<MouseCoords> pendingPress_;
    /// The content got the press of the current touch
    bool pressDelivered_ = false;
    /// The touch started on a running fling: it stops it but must not click
    bool suppressClick_ = false;
    /// A finger drags the scrollbar: distance of the finger from the top of the slider
    std::optional<float> scrollBarGrab_;
    /// State of the checkboxes when the touch began. A drag must not toggle the one under the finger.
    std::vector<std::pair<ctrlCheck*, bool>> checkStates_;
};

} // namespace touch
