// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/ScrollPanel.h"
#include "CollisionDetection.h"
#include "WindowManager.h"
#include "controls/ctrlChat.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlList.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlTable.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "touch/ClipScope.h"
#include "touch/TouchUi.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace touch {
namespace {
    constexpr unsigned contentId = 0;
    constexpr unsigned scrollBarId = 1;

    /// The content group passes the messages of its groups (e.g. the lines of a list, the pages of a menu) on with the
    /// id of that group, so the window of the panel knows where they come from. A plain ctrlGroup would replace it with
    /// its own id.
    class ContentGroup : public ctrlGroup
    {
    public:
        using ctrlGroup::ctrlGroup;
        void msgGroupButtonClick(const unsigned group_id, const unsigned ctrl_id) override
        {
            getParent()->msgGroupButtonClick(group_id, ctrl_id);
        }
        void msgGroupEditEnter(const unsigned group_id, const unsigned ctrl_id) override
        {
            getParent()->msgGroupEditEnter(group_id, ctrl_id);
        }
        void msgGroupEditChange(const unsigned group_id, const unsigned ctrl_id) override
        {
            getParent()->msgGroupEditChange(group_id, ctrl_id);
        }
        void msgGroupTabChange(const unsigned group_id, const unsigned ctrl_id, const unsigned short tab_id) override
        {
            getParent()->msgGroupTabChange(group_id, ctrl_id, tab_id);
        }
        void msgGroupListSelectItem(const unsigned group_id, const unsigned ctrl_id, const int selection) override
        {
            getParent()->msgGroupListSelectItem(group_id, ctrl_id, selection);
        }
        void msgGroupComboSelectItem(const unsigned group_id, const unsigned ctrl_id, const unsigned selection) override
        {
            getParent()->msgGroupComboSelectItem(group_id, ctrl_id, selection);
        }
        void msgGroupCheckboxChange(const unsigned group_id, const unsigned ctrl_id, const bool checked) override
        {
            getParent()->msgGroupCheckboxChange(group_id, ctrl_id, checked);
        }
        void msgGroupProgressChange(const unsigned group_id, const unsigned ctrl_id,
                                    const unsigned short position) override
        {
            getParent()->msgGroupProgressChange(group_id, ctrl_id, position);
        }
        void msgGroupScrollShow(const unsigned group_id, const unsigned ctrl_id, const bool visible) override
        {
            getParent()->msgGroupScrollShow(group_id, ctrl_id, visible);
        }
        void msgGroupOptionGroupChange(const unsigned group_id, const unsigned ctrl_id,
                                       const unsigned selection) override
        {
            getParent()->msgGroupOptionGroupChange(group_id, ctrl_id, selection);
        }
        void msgGroupTimer(const unsigned group_id, const unsigned ctrl_id) override
        {
            getParent()->msgGroupTimer(group_id, ctrl_id);
        }
        void msgGroupTableSelectItem(const unsigned group_id, const unsigned ctrl_id,
                                     const std::optional<unsigned>& selection) override
        {
            getParent()->msgGroupTableSelectItem(group_id, ctrl_id, selection);
        }
        void msgGroupTableRightButton(const unsigned group_id, const unsigned ctrl_id,
                                      const std::optional<unsigned>& selection) override
        {
            getParent()->msgGroupTableRightButton(group_id, ctrl_id, selection);
        }
        void msgGroupTableLeftButton(const unsigned group_id, const unsigned ctrl_id,
                                     const std::optional<unsigned>& selection) override
        {
            getParent()->msgGroupTableLeftButton(group_id, ctrl_id, selection);
        }
    };

    /// The scrollbar uses unsigned short positions. Content higher than this (px) would need a different mapping, which
    /// no current use case needs.
    constexpr unsigned maxScrollBarRange = std::numeric_limits<unsigned short>::max();

    /// Length in points as px of the GUI, the same size on the screen with every GUI scale
    float pointsToView(const float points)
    {
        return VIDEODRIVER.getGuiScale().screenToView(points * VIDEODRIVER.getDpiScale());
    }

    /// Is there a control at pos in the content (also inside of groups) that scrolls itself and has more content than
    /// it shows? A table, list, multiline text or chat does, while its scroll bar is visible. The panel must not take
    /// such a swipe for itself.
    bool scrollsItselfAt(const Window& content, const Position& pos)
    {
        for(const Window* child : content.getCtrls<Window>())
        {
            if(!child->isVisible() || !isPointInRect(pos, child->getDrawRect()))
                continue;
            if(dynamic_cast<const ctrlGroup*>(child))
            {
                if(scrollsItselfAt(*child, pos))
                    return true;
                continue;
            }
            if(dynamic_cast<const ctrlTable*>(child) || dynamic_cast<const ctrlList*>(child)
               || dynamic_cast<const ctrlMultiline*>(child) || dynamic_cast<const ctrlChat*>(child))
            {
                const auto* scrollBar = child->getCtrl<ctrlScrollBar>(0);
                if(scrollBar && scrollBar->isVisible())
                    return true;
            }
        }
        return false;
    }

    /// Is there a control at pos in the content (also inside of groups) that is dragged sideways? A slider is: its bar
    /// and also its two buttons, which hand a sideways swipe to the bar.
    bool dragsSidewaysAt(const Window& content, const Position& pos)
    {
        for(const Window* child : content.getCtrls<Window>())
        {
            if(!child->isVisible() || !isPointInRect(pos, child->getDrawRect()))
                continue;
            if(dynamic_cast<const ctrlGroup*>(child))
            {
                if(dragsSidewaysAt(*child, pos))
                    return true;
                continue;
            }
            if(dynamic_cast<const ctrlProgress*>(child))
                return true;
        }
        return false;
    }

    void collectCheckStates(Window& wnd, std::vector<std::pair<ctrlCheck*, bool>>& states)
    {
        for(ctrlCheck* check : wnd.getCtrls<ctrlCheck>())
            states.emplace_back(check, check->isChecked());
        for(ctrlGroup* group : wnd.getCtrls<ctrlGroup>())
            collectCheckStates(*group, states);
    }
} // namespace

ScrollPanel::ScrollPanel(Window* parent, const unsigned id, const DrawPoint& pos, const Extent& size,
                         const TextureColor tc)
    : Window(parent, id, pos, size)
{
    content_ = addCtrl(std::make_unique<ContentGroup>(this, contentId));
    scrollBar_ = addScrollBar(scrollBarId, DrawPoint(size.x - scrollBarWidth, 0), Extent(scrollBarWidth, size.y),
                              scrollBarButtonHeight, tc,
                              static_cast<unsigned short>(std::max(1u, std::min(maxScrollBarRange, size.y))));
    scrollBar_->setStep(lineStep_);
    updateScrollBar();
}

void ScrollPanel::disableScaling()
{
    // The content was created before the panel was added, so it was never scaled
    setScale(false);
}

ctrlGroup& ScrollPanel::content()
{
    return *content_;
}

const ctrlGroup& ScrollPanel::content() const
{
    return *content_;
}

ctrlScrollBar& ScrollPanel::getScrollBar()
{
    return *scrollBar_;
}

void ScrollPanel::setContentHeight(const unsigned height)
{
    contentHeight_ = height;
    updateScrollBar();
}

void ScrollPanel::setLineStep(const unsigned step)
{
    lineStep_ = std::max(1u, step);
    scrollBar_->setStep(lineStep_);
}

void ScrollPanel::scrollBy(const int delta)
{
    scroll_.scrollBy(delta);
    applyOffset();
}

void ScrollPanel::ensureVisible(const Rect& contentRect, const bool animated)
{
    scroll_.ensureVisible(static_cast<float>(contentRect.top), static_cast<float>(contentRect.getSize().y), animated);
    applyOffset();
}

void ScrollPanel::ensureVisible(const Window& child, const bool animated)
{
    Rect rect = child.getDrawRect();
    rect.move(-content_->getDrawPos());
    ensureVisible(rect, animated);
}

void ScrollPanel::scrollTo(const unsigned offset, const bool animated)
{
    scroll_.scrollTo(static_cast<float>(offset), animated);
    applyOffset();
}

unsigned ScrollPanel::getScrollOffset() const
{
    return static_cast<unsigned>(std::lround(std::max(0.f, scroll_.getOffset())));
}

Rect ScrollPanel::getViewport() const
{
    return Rect(getDrawPos(), getSize());
}

void ScrollPanel::setSideInset(const unsigned inset)
{
    sideInset_ = inset;
    applyOffset();
}

unsigned ScrollPanel::contentWidth() const
{
    return getSize().x > 2 * sideInset_ ? getSize().x - 2 * sideInset_ : 1u;
}

void ScrollPanel::resize(const Extent& newSize)
{
    Window::resize(newSize);
    scrollBar_->setPos(DrawPoint(newSize.x - scrollBarWidth, 0));
    scrollBar_->resize(Extent(scrollBarWidth, newSize.y));
    updateScrollBar();
}

void ScrollPanel::updateScrollBar()
{
    const unsigned viewHeight = getSize().y;
    scroll_.setMetrics(static_cast<float>(contentHeight_), static_cast<float>(viewHeight));

    const auto range = static_cast<unsigned short>(std::max(1u, std::min(maxScrollBarRange, contentHeight_)));
    const auto page = static_cast<unsigned short>(std::max(1u, std::min(maxScrollBarRange, viewHeight)));
    scrollBar_->setPageSize(page);
    scrollBar_->setRange(range);
    applyOffset();
}

void ScrollPanel::updatePhysics()
{
    const bool animating = scroll_.update(VIDEODRIVER.getTickCount());
    applyOffset();
    if(animating)
        VIDEODRIVER.requestHighFramerate();
}

void ScrollPanel::applyOffset()
{
    const float offset = scroll_.getOffset();
    content_->setPos(DrawPoint(static_cast<int>(sideInset_), -static_cast<int>(std::lround(offset))));

    const float clamped = std::clamp(offset, 0.f, scroll_.getMaxOffset());
    scrollBar_->setScrollPos(static_cast<unsigned short>(std::lround(clamped)));
    // The panel scrolls in whole pixels, which the bar counts in
    scrollBar_->setScrollFraction(0.f);
}

bool ScrollPanel::isPointInViewport(const Position& pos) const
{
    return isPointInRect(pos, getViewport());
}

void ScrollPanel::drawImpl()
{
    // A finger that holds still presses the control under it, also without any movement events
    if(pendingPress_ && VIDEODRIVER.getTickCount() - downTime_ >= KineticScroll::pressDelayMs)
        deliverPress();
    updatePhysics();
    {
        ClipScope clip(getViewport());
        content_->draw();
    }
    scrollBar_->draw();
}

void ScrollPanel::msgPaintAfter()
{
    // Combo boxes draw their open list here. It lies on top of everything and is not clipped to the viewport: it is
    // placed on the screen and may reach beyond the panel (see touch::PlaceComboList).
    content_->msgPaintAfter();
    scrollBar_->msgPaintAfter();
}

void ScrollPanel::deliverPress()
{
    if(!pendingPress_)
        return;
    const MouseCoords press = *pendingPress_;
    pendingPress_.reset();
    pressDelivered_ = true;
    // A checkbox toggles on the press. Remember its state in case the finger starts scrolling.
    rememberCheckStates();
    Window::relayMouseMessage(&Window::msgLeftDown, press);
}

bool ScrollPanel::msgLeftDown(const MouseCoords& mc)
{
    // An open combo list may reach beyond the panel (it is placed on the screen, not in the viewport)
    if(!isPointInRect(mc.pos, getDrawRect()) && !isInLockedRegion(mc.pos))
    {
        // A touch outside of the panel closes the combo lists of its content, like a click elsewhere does
        MouseCoords outside(DrawPoint(-100000, -100000));
        outside.ldown = true;
        Window::relayMouseMessage(&Window::msgLeftDown, outside);
        return false;
    }
    // The scrollbar can be grabbed with a finger, including a wider area left of the bar
    if(isFinger(mc) && isPointInRect(mc.pos, getScrollBarTouchTrack()))
    {
        cancelInteractionWithChildren();
        scroll_.stop();
        const Rect track = getScrollBarTouchTrack();
        const float sliderHeight = getSliderHeight();
        const float maxOffset = scroll_.getMaxOffset();
        const float sliderTop =
          static_cast<float>(track.top)
          + (static_cast<float>(track.getSize().y) - sliderHeight) * scroll_.getOffset() / maxOffset;
        const float fingerY = static_cast<float>(mc.pos.y);
        // On the slider the finger keeps its place on it, on the track the slider jumps to be centered under it
        if(fingerY >= sliderTop && fingerY < sliderTop + sliderHeight)
            scrollBarGrab_ = fingerY - sliderTop;
        else
            scrollBarGrab_ = sliderHeight / 2.f;
        dragScrollBarTo(mc.pos.y);
        return true;
    }
    // Nothing to scroll: the controls get the touch directly, e.g. a slider can be swiped sideways. The same holds for
    // an open combo list: it scrolls itself, the panel below it must not scroll with it. Likewise a table or list
    // in the content that has more rows than it shows.
    if(!isPointInViewport(mc.pos) || scroll_.getMaxOffset() <= 0.f || isInLockedRegion(mc.pos)
       || scrollsItselfAt(*content_, mc.pos))
        return Window::relayMouseMessage(&Window::msgLeftDown, mc);

    const unsigned now = mc.timestamp.value_or(VIDEODRIVER.getTickCount());
    scroll_.setTouchSlop(
      std::max(static_cast<float>(TOUCH_SCROLL_THRESHOLD), pointsToView(KineticScroll::touchSlopPt)));
    scroll_.begin(now);
    tracking_ = true;
    downPos_ = lastPos_ = mc.pos;
    downTime_ = now;
    dragging_ = false;
    horizontalTarget_ = dragsSidewaysAt(*content_, mc.pos);
    directionDecided_ = false;
    controlOwnsDrag_ = false;
    pressDelivered_ = false;
    pendingPress_.reset();
    checkStates_.clear();
    suppressClick_ = scroll_.wasStoppedByTouch();
    if(!suppressClick_)
    {
        // A finger may still become a swipe, so the content gets its press only after a short time or when it is
        // lifted. The mouse presses at once.
        pendingPress_ = mc;
        if(!isFinger(mc))
            deliverPress();
    }
    return true;
}

bool ScrollPanel::msgMouseMove(const MouseCoords& mc)
{
    if(scrollBarGrab_)
    {
        dragScrollBarTo(mc.pos.y);
        VIDEODRIVER.requestHighFramerate();
        return true;
    }
    if(!tracking_)
        return Window::relayMouseMessage(&Window::msgMouseMove, mc);

    // A touch on a slider: the first movement decides if it is the slider's or the page's
    if(horizontalTarget_ && !directionDecided_ && !dragging_ && !suppressClick_)
    {
        const Position total = mc.pos - downPos_;
        if(std::hypot(static_cast<float>(total.x), static_cast<float>(total.y)) >= pointsToView(directionSlopPt))
        {
            directionDecided_ = true;
            controlOwnsDrag_ =
              std::abs(static_cast<float>(total.x)) >= sliderDirectionShare * std::abs(static_cast<float>(total.y));
            if(controlOwnsDrag_)
            {
                // The page does not scroll anymore. The slider gets the press where the finger went down and then
                // follows the finger.
                scroll_.stop();
                deliverPress();
            }
        }
    }
    if(controlOwnsDrag_)
    {
        lastPos_ = mc.pos;
        return Window::relayMouseMessage(&Window::msgMouseMove, mc);
    }

    const unsigned now = mc.timestamp.value_or(VIDEODRIVER.getTickCount());
    const Position delta = mc.pos - lastPos_;
    lastPos_ = mc.pos;
    const bool gesture = scroll_.drag(delta, now);
    if(gesture && !dragging_)
    {
        // The finger scrolls now: the content does not get the press anymore. If it already got it, release what the
        // finger pressed, close open combo lists and undo a toggled checkbox
        pendingPress_.reset();
        if(pressDelivered_)
        {
            cancelInteractionWithChildren();
            restoreCheckStates();
        }
        checkStates_.clear();
        dragging_ = true;
    }
    applyOffset();

    if(dragging_)
    {
        VIDEODRIVER.requestHighFramerate();
        return true;
    }
    if(pendingPress_ && VIDEODRIVER.getTickCount() - downTime_ >= KineticScroll::pressDelayMs)
        deliverPress();
    if(pressDelivered_)
        return Window::relayMouseMessage(&Window::msgMouseMove, mc);
    return true;
}

bool ScrollPanel::msgLeftUp(const MouseCoords& mc)
{
    if(scrollBarGrab_)
    {
        scrollBarGrab_.reset();
        return true;
    }
    if(!tracking_)
        return Window::relayMouseMessage(&Window::msgLeftUp, mc);

    tracking_ = false;
    if(controlOwnsDrag_)
    {
        // The slider had the touch: it gets the release, the page stays where it is
        controlOwnsDrag_ = false;
        horizontalTarget_ = false;
        pendingPress_.reset();
        pressDelivered_ = false;
        suppressClick_ = false;
        return Window::relayMouseMessage(&Window::msgLeftUp, mc);
    }
    // The finger may have moved since the last movement event. A release outside of the screen is no real finger
    // position (the window manager cancels a touch that way)
    const unsigned now = mc.timestamp.value_or(VIDEODRIVER.getTickCount());
    if(isPointInRect(mc.pos, Rect(Position(0, 0), VIDEODRIVER.getRenderSize())) && mc.pos != lastPos_)
    {
        if(scroll_.drag(mc.pos - lastPos_, now) && !dragging_)
        {
            pendingPress_.reset();
            if(pressDelivered_)
            {
                cancelInteractionWithChildren();
                restoreCheckStates();
            }
            dragging_ = true;
        }
        lastPos_ = mc.pos;
    }
    const bool wasGesture = dragging_ || scroll_.isGesture();
    dragging_ = false;
    checkStates_.clear();
    scroll_.end(now);
    applyOffset();

    bool handled = true;
    if(!wasGesture && !suppressClick_)
    {
        // A quick tap presses now and releases at once. The finger has to be lifted where it touched: a release far
        // away (e.g. a second finger turned the touch into a window gesture) must not click.
        const Position diff = mc.pos - downPos_;
        const bool liftedAtTouch =
          std::hypot(static_cast<float>(diff.x), static_cast<float>(diff.y)) < scroll_.getTouchSlop();
        if(pendingPress_ && liftedAtTouch)
        {
            deliverPress();
            // The pressed control asks for its tooltip, but the finger is lifted right away: no tooltip for a tap
            WINDOWMANAGER.setToolTip(nullptr, "");
        }
        if(pressDelivered_)
            handled = Window::relayMouseMessage(&Window::msgLeftUp, mc);
    }
    pendingPress_.reset();
    pressDelivered_ = false;
    suppressClick_ = false;
    return handled;
}

Rect ScrollPanel::getScrollBarTouchTrack() const
{
    if(!scrollBar_->isVisible() || scroll_.getMaxOffset() <= 0.f)
        return Rect();
    const Rect bar = scrollBar_->getDrawRect();
    const int buttonHeight = scrollBarButtonHeight;
    const int trackHeight = static_cast<int>(bar.getSize().y) - 2 * buttonHeight;
    if(trackHeight <= 0)
        return Rect();
    return Rect(bar.left - static_cast<int>(scrollBarTouchExtraWidth), bar.top + buttonHeight,
                bar.getSize().x + scrollBarTouchExtraWidth, static_cast<unsigned>(trackHeight));
}

float ScrollPanel::getSliderHeight() const
{
    // Same size as the slider that ctrlScrollBar draws: track height * page / range
    const float trackHeight = static_cast<float>(getScrollBarTouchTrack().getSize().y);
    if(contentHeight_ == 0)
        return trackHeight;
    return std::min(trackHeight, trackHeight * static_cast<float>(getSize().y) / static_cast<float>(contentHeight_));
}

void ScrollPanel::dragScrollBarTo(const int y)
{
    const Rect track = getScrollBarTouchTrack();
    const float freeHeight = static_cast<float>(track.getSize().y) - getSliderHeight();
    if(!scrollBarGrab_ || freeHeight <= 0.f)
        return;
    // The slider follows the finger, the content moves by the ratio of the content to the track
    const float sliderPos = static_cast<float>(y - track.top) - *scrollBarGrab_;
    const float ratio = std::clamp(sliderPos / freeHeight, 0.f, 1.f);
    scroll_.scrollTo(ratio * scroll_.getMaxOffset());
    applyOffset();
}

bool ScrollPanel::msgWheelUp(const MouseCoords& mc)
{
    // The wheel scrolls an open combo list, not the panel below it. The list may reach beyond the viewport.
    if(isInLockedRegion(mc.pos))
        return Window::relayMouseMessage(&Window::msgWheelUp, mc);
    if(!isPointInViewport(mc.pos))
        return false;
    cancelInteractionWithChildren();
    scrollBy(-static_cast<int>(lineStep_));
    return true;
}

bool ScrollPanel::msgWheelDown(const MouseCoords& mc)
{
    if(isInLockedRegion(mc.pos))
        return Window::relayMouseMessage(&Window::msgWheelDown, mc);
    if(!isPointInViewport(mc.pos))
        return false;
    cancelInteractionWithChildren();
    scrollBy(static_cast<int>(lineStep_));
    return true;
}

bool ScrollPanel::msgKeyDown(const KeyEvent& ke)
{
    // Window::Msg_KeyDown does not pass keys on (a ctrlGroup does), so without this the text fields in the content
    // would never see a key
    return Window::relayKeyboardMessage(&Window::msgKeyDown, ke);
}

void ScrollPanel::msgScrollChange(const unsigned ctrl_id, const unsigned short position)
{
    if(ctrl_id != scrollBarId)
    {
        Window::msgScrollChange(ctrl_id, position);
        return;
    }
    // An open combo list would keep its locked region at the old place while the content moves
    cancelInteractionWithChildren();
    scroll_.stop();
    scroll_.scrollTo(static_cast<float>(position));
    applyOffset();
}

// The panel is invisible to the window: it gets the messages of the groups in the content as if they were its own

void ScrollPanel::msgGroupButtonClick(const unsigned group_id, const unsigned ctrl_id)
{
    getParent()->msgGroupButtonClick(group_id, ctrl_id);
}

void ScrollPanel::msgGroupEditEnter(const unsigned group_id, const unsigned ctrl_id)
{
    getParent()->msgGroupEditEnter(group_id, ctrl_id);
}

void ScrollPanel::msgGroupEditChange(const unsigned group_id, const unsigned ctrl_id)
{
    getParent()->msgGroupEditChange(group_id, ctrl_id);
}

void ScrollPanel::msgGroupTabChange(const unsigned group_id, const unsigned ctrl_id, const unsigned short tab_id)
{
    getParent()->msgGroupTabChange(group_id, ctrl_id, tab_id);
}

void ScrollPanel::msgGroupListSelectItem(const unsigned group_id, const unsigned ctrl_id, const int selection)
{
    getParent()->msgGroupListSelectItem(group_id, ctrl_id, selection);
}

void ScrollPanel::msgGroupComboSelectItem(const unsigned group_id, const unsigned ctrl_id, const unsigned selection)
{
    getParent()->msgGroupComboSelectItem(group_id, ctrl_id, selection);
}

void ScrollPanel::msgGroupCheckboxChange(const unsigned group_id, const unsigned ctrl_id, const bool checked)
{
    getParent()->msgGroupCheckboxChange(group_id, ctrl_id, checked);
}

void ScrollPanel::msgGroupProgressChange(const unsigned group_id, const unsigned ctrl_id, const unsigned short position)
{
    getParent()->msgGroupProgressChange(group_id, ctrl_id, position);
}

void ScrollPanel::msgGroupScrollShow(const unsigned group_id, const unsigned ctrl_id, const bool visible)
{
    getParent()->msgGroupScrollShow(group_id, ctrl_id, visible);
}

void ScrollPanel::msgGroupOptionGroupChange(const unsigned group_id, const unsigned ctrl_id, const unsigned selection)
{
    getParent()->msgGroupOptionGroupChange(group_id, ctrl_id, selection);
}

void ScrollPanel::msgGroupTimer(const unsigned group_id, const unsigned ctrl_id)
{
    getParent()->msgGroupTimer(group_id, ctrl_id);
}

void ScrollPanel::msgGroupTableSelectItem(const unsigned group_id, const unsigned ctrl_id,
                                          const std::optional<unsigned>& selection)
{
    getParent()->msgGroupTableSelectItem(group_id, ctrl_id, selection);
}

void ScrollPanel::msgGroupTableRightButton(const unsigned group_id, const unsigned ctrl_id,
                                           const std::optional<unsigned>& selection)
{
    getParent()->msgGroupTableRightButton(group_id, ctrl_id, selection);
}

void ScrollPanel::msgGroupTableLeftButton(const unsigned group_id, const unsigned ctrl_id,
                                          const std::optional<unsigned>& selection)
{
    getParent()->msgGroupTableLeftButton(group_id, ctrl_id, selection);
}

bool ScrollPanel::isMessageRelayAllowed() const
{
    // While the finger scrolls, the content must not receive any events
    return !dragging_ && !scrollBarGrab_ && Window::isMessageRelayAllowed();
}

void ScrollPanel::rememberCheckStates()
{
    checkStates_.clear();
    collectCheckStates(*content_, checkStates_);
}

void ScrollPanel::restoreCheckStates()
{
    for(const auto& [check, checked] : checkStates_)
        check->setChecked(checked);
}

void ScrollPanel::cancelInteractionWithChildren()
{
    const DrawPoint outsidePos(-100000, -100000);

    // Close combo lists, whose locked region would otherwise stay at the old place
    MouseCoords outside(outsidePos);
    outside.ldown = true;
    Window::relayMouseMessage(&Window::msgLeftDown, outside);

    // Release buttons and checks that were pressed when the touch began
    MouseCoords release(outsidePos);
    release.num_tfingers = 1;
    Window::relayMouseMessage(&Window::msgLeftUp, release);

    // Hide the tooltip a pressed control may have shown on touch down
    MouseCoords move(outsidePos);
    Window::relayMouseMessage(&Window::msgMouseMove, move);
}

} // namespace touch
