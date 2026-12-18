// Copyright (C) 2005 - 2026 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CollisionDetection.h"
#include "DynamicFramerate.h"
#include "Loader.h"
#include "Window.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlChat.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlList.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlTable.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "ogl/glFont.h"
#include "touch/ClipScope.h"
#include "touch/ClipStack.h"
#include "touch/KineticScroll.h"
#include "touch/ScrollPanel.h"
#include "touch/Scroller.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {
/// Child that remembers presses and clicks, to test whether the panel relays events at the right time
class RecordingWindow : public Window
{
public:
    RecordingWindow(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size)
        : Window(parent, id, pos, size)
    {}

    bool msgLeftDown(const MouseCoords& mc) override
    {
        if(!isPointInRect(mc.pos, getDrawRect()))
            return false;
        pressed = true;
        ++downs;
        return true;
    }

    bool msgLeftUp(const MouseCoords& mc) override
    {
        if(!pressed)
            return false;
        pressed = false;
        ++ups;
        if(isPointInRect(mc.pos, getDrawRect()))
        {
            ++clicks;
            return true;
        }
        return false;
    }

    bool msgMouseMove(const MouseCoords&) override
    {
        ++moves;
        return false;
    }

    bool pressed = false;
    unsigned downs = 0;
    unsigned ups = 0;
    unsigned clicks = 0;
    unsigned moves = 0;
};

void setTime(const unsigned timeMs)
{
    uiHelper::getVideoDriver()->tickCount_ = timeMs;
}

unsigned getTime()
{
    return static_cast<unsigned>(uiHelper::getVideoDriver()->tickCount_);
}

struct PanelFixture
{
    PanelFixture() : panel(&parent, 1, DrawPoint(0, 0), Extent(200, 100), TextureColor::Green2)
    {
        panel.setActive(true);
        panel.setContentHeight(300);
        child = panel.content().addCtrl(
          std::make_unique<RecordingWindow>(&panel.content(), 42, DrawPoint(0, 0), Extent(100, 40)));
    }

    Window parent{nullptr, 100, DrawPoint(0, 0)};
    touch::ScrollPanel panel;
    RecordingWindow* child;
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchScroll, uiHelper::Fixture)

BOOST_AUTO_TEST_CASE(KineticScrollOffsets)
{
    touch::KineticScroll scroll;
    scroll.setMetrics(1000.f, 400.f);
    BOOST_TEST(scroll.getMaxOffset() == 600.f);

    scroll.scrollBy(300);
    BOOST_TEST(scroll.getOffset() == 300.f);
    scroll.scrollBy(1000);
    BOOST_TEST(scroll.getOffset() == 600.f);
    scroll.scrollBy(-1000);
    BOOST_TEST(scroll.getOffset() == 0.f);
}

BOOST_AUTO_TEST_CASE(KineticScrollEnsureVisible)
{
    touch::KineticScroll scroll;
    scroll.setMetrics(1000.f, 400.f);

    scroll.ensureVisible(500.f, 100.f);
    BOOST_TEST(scroll.getOffset() == 200.f);
    scroll.ensureVisible(100.f, 50.f);
    BOOST_TEST(scroll.getOffset() == 100.f);
    scroll.ensureVisible(0.f, 400.f);
    BOOST_TEST(scroll.getOffset() == 0.f);
}

BOOST_AUTO_TEST_CASE(KineticScrollTapAndDrag)
{
    touch::KineticScroll scroll;
    scroll.setMetrics(1000.f, 400.f);

    scroll.setTouchSlop(12.f);

    // A short movement, also back and forth, is still a tap and does not move the content
    scroll.begin(0);
    BOOST_TEST(!scroll.drag(Position(0, 8), 10));
    BOOST_TEST(!scroll.drag(Position(0, -8), 15));
    BOOST_TEST(!scroll.drag(Position(0, -8), 18));
    BOOST_TEST(!scroll.isGesture());
    BOOST_TEST(scroll.getOffset() == 0.f);
    scroll.end(20);
    BOOST_TEST(scroll.getOffset() == 0.f);

    // Leaving the slop starts the scroll without a jump, then the content follows the finger
    scroll.begin(100);
    BOOST_TEST(scroll.drag(Position(0, -30), 110));
    BOOST_TEST(scroll.isGesture());
    BOOST_TEST(scroll.getOffset() == 0.f);
    BOOST_TEST(scroll.drag(Position(0, -30), 120));
    scroll.end(130);
    BOOST_TEST(scroll.getOffset() == 30.f);

    // A sideways movement is no tap either, even though the list only scrolls vertically
    scroll.stop();
    scroll.begin(200);
    BOOST_TEST(scroll.drag(Position(9, 9), 210));
    BOOST_TEST(scroll.isGesture());
    scroll.end(220);
    BOOST_TEST(scroll.getOffset() == 30.f);
}

BOOST_AUTO_TEST_CASE(KineticScrollFlingIndependentOfFrameRate)
{
    const auto fling = []() {
        touch::KineticScroll scroll;
        scroll.setMetrics(5000.f, 400.f);
        scroll.begin(0);
        scroll.drag(Position(0, -30), 10);
        scroll.drag(Position(0, -30), 20);
        scroll.drag(Position(0, -30), 30);
        scroll.end(40);
        return scroll;
    };

    touch::KineticScroll shortSteps = fling();
    for(unsigned time = 48; time <= 160; time += 8)
        shortSteps.update(time);

    touch::KineticScroll oneStep = fling();
    oneStep.update(160);

    BOOST_TEST(std::abs(shortSteps.getOffset() - oneStep.getOffset()) <= 1.f);
    BOOST_TEST(shortSteps.getOffset() > 60.f);
}

BOOST_AUTO_TEST_CASE(KineticScrollRubberBand)
{
    touch::KineticScroll scroll;
    scroll.setMetrics(400.f, 400.f);

    scroll.begin(0);
    // Dragging up (negative delta) beyond the end. The first movement only leaves the touch slop
    scroll.drag(Position(0, -100), 10);
    scroll.drag(Position(0, -100), 20);
    scroll.drag(Position(0, -100), 30);
    // The rubber band: the content follows less and less, and never beyond the height of the view
    BOOST_TEST(scroll.getOffset() > 50.f);
    BOOST_TEST(scroll.getOffset() < 200.f);
    BOOST_TEST(scroll.isGesture());
    const float far = scroll.getOffset();
    scroll.drag(Position(0, -1000), 35);
    BOOST_TEST(scroll.getOffset() > far);
    BOOST_TEST(scroll.getOffset() < 400.f);
    // The same movement back brings the content back to where it was
    scroll.drag(Position(0, 1000), 36);
    BOOST_TEST(std::abs(scroll.getOffset() - far) < 0.01f);

    scroll.end(40);
    BOOST_TEST(scroll.isAnimating());
    // The spring is smooth: it starts slowly, is never faster than a rapid exponential and needs some time
    const float start = scroll.getOffset();
    unsigned time = 40;
    scroll.update(time);
    time += 16;
    scroll.update(time);
    BOOST_TEST(scroll.getOffset() > start - 0.1f * start);
    time += 16 * 10;
    scroll.update(time);
    BOOST_TEST(scroll.getOffset() > 0.f);
    for(unsigned i = 0; i < 200 && scroll.update(time); ++i)
        time += 16;
    BOOST_TEST(scroll.getOffset() == 0.f);
    BOOST_TEST(!scroll.isAnimating());
    // About half a second, not a snap
    BOOST_TEST(time - 40 > 300u);
    BOOST_TEST(time - 40 < 1500u);
}

BOOST_AUTO_TEST_CASE(KineticScrollFlingIntoEndOvershootsAndReturns)
{
    touch::KineticScroll scroll;
    scroll.setMetrics(1000.f, 400.f);
    scroll.begin(0);
    scroll.drag(Position(0, -20), 4);
    scroll.drag(Position(0, -120), 16);
    scroll.drag(Position(0, -120), 32);
    scroll.drag(Position(0, -120), 48);
    scroll.end(48);
    float maxSeen = 0.f;
    unsigned time = 48;
    for(unsigned i = 0; i < 600 && scroll.update(time); ++i)
    {
        time += 16;
        maxSeen = std::max(maxSeen, scroll.getOffset());
    }
    BOOST_TEST(maxSeen > scroll.getMaxOffset());
    BOOST_TEST(maxSeen < scroll.getMaxOffset() + 200.f);
    BOOST_TEST(scroll.getOffset() == scroll.getMaxOffset());
}

BOOST_AUTO_TEST_CASE(KineticScrollTapStopsFling)
{
    touch::KineticScroll scroll;
    scroll.setMetrics(5000.f, 400.f);
    scroll.begin(0);
    scroll.drag(Position(0, -30), 10);
    scroll.drag(Position(0, -30), 20);
    scroll.drag(Position(0, -30), 30);
    scroll.end(40);
    scroll.update(58);
    const float offset = scroll.getOffset();
    BOOST_TEST(offset > 60.f);

    // Touching the running fling stops it but is no click
    scroll.begin(64);
    BOOST_TEST(scroll.wasStoppedByTouch());
    BOOST_TEST(scroll.isDragging());
    BOOST_TEST(scroll.getOffset() == offset);

    // The same touch still scrolls, without waiting for the fling to stop
    BOOST_TEST(scroll.drag(Position(0, -20), 80));
    BOOST_TEST(scroll.isGesture());
    BOOST_TEST(scroll.drag(Position(0, -20), 96));
    BOOST_TEST(scroll.getOffset() == offset + 20.f);
}

BOOST_AUTO_TEST_CASE(ClipStackIntersection)
{
    touch::ClipStack stack;
    stack.push(Rect(10, 20, 100, 100));
    BOOST_TEST(stack.getCurrent().left == 10);
    BOOST_TEST(stack.getCurrent().bottom == 120);

    stack.push(Rect(50, 0, 100, 50));
    BOOST_TEST(stack.getCurrent().left == 50);
    BOOST_TEST(stack.getCurrent().top == 20);
    BOOST_TEST(stack.getCurrent().right == 110);
    BOOST_TEST(stack.getCurrent().bottom == 50);

    stack.pop();
    BOOST_TEST(stack.getCurrent().right == 110);
    BOOST_TEST(stack.getCurrent().bottom == 120);
    stack.pop();
    BOOST_TEST(stack.isEmpty());
}

BOOST_AUTO_TEST_CASE(ClipToScissorBox)
{
    // Scale 200 %: one view unit is two pixels
    const touch::ScissorBox box = touch::toScissorBox(touch::ClipRect{10, 20, 110, 70}, 2.f, 1000, 1000);
    BOOST_TEST(box.x == 20);
    BOOST_TEST(box.y == 860);
    BOOST_TEST(box.width == 200);
    BOOST_TEST(box.height == 100);

    // Scale 100 %: bounds round outwards, so a partly visible pixel is inside
    const touch::ScissorBox small = touch::toScissorBox(touch::ClipRect{5, 6, 12, 14}, 1.f, 100, 100);
    BOOST_TEST(small.x == 5);
    BOOST_TEST(small.y == 86);
    BOOST_TEST(small.width == 7);
    BOOST_TEST(small.height == 8);
}

BOOST_AUTO_TEST_CASE(ClipToScissorBoxAtIphoneScale)
{
    // iPhone 13 mini: 375x812 view units, 1080x2338 pixels, GUI scale 288 %
    const touch::ScissorBox box = touch::toScissorBox(touch::ClipRect{0, 0, 375, 812}, 2.88f, 1080, 2338);
    BOOST_TEST(box.x == 0);
    BOOST_TEST(box.y == 0);
    BOOST_TEST(box.width == 1080);
    BOOST_TEST(box.height == 2338);

    // A rect in the middle keeps its proportion and is mirrored
    const touch::ScissorBox middle = touch::toScissorBox(touch::ClipRect{0, 100, 100, 200}, 2.88f, 1080, 2338);
    BOOST_TEST(middle.x == 0);
    BOOST_TEST(middle.y == 2338 - 576);
    BOOST_TEST(middle.width == 288);
    BOOST_TEST(middle.height == 288);
}

BOOST_AUTO_TEST_CASE(ScrollPanelTapClicksChild)
{
    PanelFixture fixture;
    MouseCoords mc(DrawPoint(10, 10));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(0);

    // The finger could still start a swipe, so the child does not get the press yet
    BOOST_TEST(fixture.panel.msgLeftDown(mc));
    BOOST_TEST(fixture.child->downs == 0u);
    BOOST_TEST(!fixture.panel.isScrolling());

    // Lifting it a little away is still a tap: press and release
    mc.ldown = false;
    mc.pos.y += 5;
    setTime(16);
    BOOST_TEST(fixture.panel.msgLeftUp(mc));
    BOOST_TEST(fixture.child->downs == 1u);
    BOOST_TEST(fixture.child->clicks == 1u);
    BOOST_TEST(fixture.panel.getScrollOffset() == 0u);
}

BOOST_AUTO_TEST_CASE(ScrollPanelHoldPressesChild)
{
    PanelFixture fixture;
    MouseCoords mc(DrawPoint(10, 10));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(0);
    fixture.panel.msgLeftDown(mc);

    // A finger that holds still presses the child after a short time, also without moving
    setTime(touch::KineticScroll::pressDelayMs - 1);
    fixture.panel.draw();
    BOOST_TEST(!fixture.child->pressed);
    setTime(touch::KineticScroll::pressDelayMs);
    fixture.panel.draw();
    BOOST_TEST(fixture.child->pressed);

    mc.ldown = false;
    setTime(300);
    fixture.panel.msgLeftUp(mc);
    BOOST_TEST(fixture.child->downs == 1u);
    BOOST_TEST(fixture.child->clicks == 1u);
}

BOOST_AUTO_TEST_CASE(ScrollPanelSwipeNeverPressesChild)
{
    PanelFixture fixture;
    MouseCoords mc(DrawPoint(10, 30));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(0);
    fixture.panel.msgLeftDown(mc);

    // Within the slop nothing moves, beyond it the panel scrolls
    mc.pos.y = 20;
    setTime(16);
    BOOST_TEST(fixture.panel.msgMouseMove(mc));
    BOOST_TEST(!fixture.panel.isScrolling());
    BOOST_TEST(fixture.panel.getScrollOffset() == 0u);
    mc.pos.y = 10;
    setTime(32);
    fixture.panel.msgMouseMove(mc);
    BOOST_TEST(fixture.panel.isScrolling());
    BOOST_TEST(fixture.panel.getScrollOffset() == 0u);

    // No events reach the content while scrolling
    mc.pos.y = -30;
    setTime(48);
    const unsigned movesBefore = fixture.child->moves;
    fixture.panel.msgMouseMove(mc);
    BOOST_TEST(fixture.child->moves == movesBefore);
    BOOST_TEST(fixture.panel.getScrollOffset() == 40u);

    // The movement up to where the finger is lifted still counts. The finger ends over the child, but the swipe did not
    // press it
    mc.ldown = false;
    mc.pos.y = 5;
    setTime(400);
    fixture.panel.msgLeftUp(mc);
    BOOST_TEST(fixture.panel.getScrollOffset() == 5u);
    BOOST_TEST(fixture.child->downs == 0u);
    BOOST_TEST(fixture.child->clicks == 0u);
}

namespace {
/// A panel (content 300 high, viewport 100) with a slider at the top: buttons at x 0-40 and 150-190, bar from x 44 to
/// 148 (maximum 100, so the value is the share of the bar in percent)
struct SliderPanelFixture
{
    SliderPanelFixture() : panel(&parent, 1, DrawPoint(0, 0), Extent(200, 100), TextureColor::Green2)
    {
        panel.setActive(true);
        panel.setContentHeight(300);
        slider = panel.content().addCtrl(std::make_unique<ctrlProgress>(&panel.content(), 50, DrawPoint(0, 10),
                                                                        Extent(190, 40), TextureColor::Grey, 139, 138,
                                                                        100, Extent(4, 4), 0, "Slider"));
    }

    /// A finger that goes down at the first point and moves to the others (every step 16 ms apart, so it never holds
    /// still long enough to press), then is lifted at the last one
    void swipe(const std::vector<DrawPoint>& points)
    {
        MouseCoords mc(points.front());
        mc.ldown = true;
        mc.num_tfingers = 1;
        unsigned time = 1000;
        setTime(time);
        panel.msgLeftDown(mc);
        for(size_t i = 1; i < points.size(); ++i)
        {
            mc.pos = points[i];
            time += 16;
            setTime(time);
            panel.msgMouseMove(mc);
        }
        mc.ldown = false;
        time += 16;
        setTime(time);
        panel.msgLeftUp(mc);
    }

    unsigned expectedValueAt(const int x) const { return static_cast<unsigned>((x - 44) * 100 / 104); }

    Window parent{nullptr, 100, DrawPoint(0, 0)};
    touch::ScrollPanel panel;
    ctrlProgress* slider;
    touch::TouchDeviceOverride touchDevice{true};
};
} // namespace

BOOST_AUTO_TEST_CASE(ObliqueSwipeOverASliderMovesTheSliderNotThePage)
{
    // Up and down at 30 and 45 degrees from the horizontal and at 60 (dx = half of dy is the limit): the slider gets it
    const std::vector<std::pair<int, int>> directions = {{26, 15}, {26, -15}, {20, 20}, {20, -20}, {12, 24}, {-26, 15}};
    for(const auto& [dx, dy] : directions)
    {
        BOOST_TEST_CONTEXT("swipe " << dx << "," << dy)
        {
            SliderPanelFixture fixture;
            const int startX = 96;
            fixture.swipe({DrawPoint(startX, 30), DrawPoint(startX + dx / 2, 30 + dy / 2),
                           DrawPoint(startX + dx, 30 + dy), DrawPoint(startX + 2 * dx, 30 + 2 * dy)});
            // The page did not scroll, the value follows the finger to its last position
            BOOST_TEST(fixture.panel.getScrollOffset() == 0u);
            BOOST_TEST(!fixture.panel.isScrolling());
            BOOST_TEST(fixture.slider->getPosition() == fixture.expectedValueAt(startX + 2 * dx));
        }
    }
}

BOOST_AUTO_TEST_CASE(VerticalSwipeOverASliderScrollsThePageAndKeepsTheValue)
{
    // Steeper than 60 degrees: dx is less than half of dy
    const std::vector<std::pair<int, int>> directions = {{0, -30}, {5, -30}, {-8, -30}, {10, -30}};
    for(const auto& [dx, dy] : directions)
    {
        BOOST_TEST_CONTEXT("swipe " << dx << "," << dy)
        {
            SliderPanelFixture fixture;
            const unsigned before = fixture.slider->getPosition();
            fixture.swipe({DrawPoint(96, 40), DrawPoint(96 + dx / 3, 40 + dy / 3), DrawPoint(96 + dx, 40 + dy),
                           DrawPoint(96 + dx, 40 + 2 * dy)});
            BOOST_TEST(fixture.slider->getPosition() == before);
            BOOST_TEST(fixture.panel.getScrollOffset() > 0u);
        }
    }
}

BOOST_AUTO_TEST_CASE(TheFirstMovementDecidesAndItHoldsForTheTouch)
{
    {
        // Begins sideways: the slider keeps the touch although the finger later goes straight up
        SliderPanelFixture fixture;
        fixture.swipe({DrawPoint(96, 40), DrawPoint(110, 40), DrawPoint(110, 0), DrawPoint(110, -40)});
        BOOST_TEST(fixture.panel.getScrollOffset() == 0u);
        BOOST_TEST(fixture.slider->getPosition() == fixture.expectedValueAt(110));
    }
    {
        // Begins vertically: the page keeps the touch although the finger later goes sideways over the slider
        SliderPanelFixture fixture;
        const unsigned before = fixture.slider->getPosition();
        fixture.swipe({DrawPoint(96, 40), DrawPoint(96, 28), DrawPoint(96, 10), DrawPoint(150, 10), DrawPoint(60, 10)});
        BOOST_TEST(fixture.slider->getPosition() == before);
        BOOST_TEST(fixture.panel.isScrolling() == false);
        BOOST_TEST(fixture.panel.getScrollOffset() > 0u);
    }
}

BOOST_AUTO_TEST_CASE(SwipeThatBeginsOnAnAdditionButtonOfTheSliderMovesTheSlider)
{
    for(const int startX : {20, 170})
    {
        BOOST_TEST_CONTEXT("start at " << startX)
        {
            SliderPanelFixture fixture;
            fixture.slider->setPosition(50);
            // Obliquely (about 30 degrees) over the bar
            const int endX = startX == 20 ? 120 : 70;
            fixture.swipe({DrawPoint(startX, 30), DrawPoint(startX + (endX - startX) / 4, 30 + 6),
                           DrawPoint(startX + (endX - startX) / 2, 30 + 12), DrawPoint(endX, 30 + 20)});
            BOOST_TEST(fixture.panel.getScrollOffset() == 0u);
            // The value is where the finger is, not changed by a click of the button
            BOOST_TEST(fixture.slider->getPosition() == fixture.expectedValueAt(endX));
        }
    }
}

BOOST_AUTO_TEST_CASE(TapOnTheButtonsOfASliderStillClicks)
{
    SliderPanelFixture fixture;
    fixture.slider->setPosition(50);
    // A tap (no movement): the plus button adds one
    fixture.swipe({DrawPoint(170, 30), DrawPoint(170, 30)});
    BOOST_TEST(fixture.slider->getPosition() == 51u);
    fixture.swipe({DrawPoint(20, 30), DrawPoint(22, 31)});
    BOOST_TEST(fixture.slider->getPosition() == 50u);
    BOOST_TEST(fixture.panel.getScrollOffset() == 0u);
}

BOOST_AUTO_TEST_CASE(SwipeOutsideASliderStillScrollsAtAnyAngle)
{
    SliderPanelFixture fixture;
    // Below the slider (y 70): no slider there, a nearly horizontal swipe scrolls as before
    fixture.swipe({DrawPoint(96, 80), DrawPoint(86, 70), DrawPoint(80, 40)});
    BOOST_TEST(fixture.panel.getScrollOffset() > 0u);
}

BOOST_AUTO_TEST_CASE(ScrollPanelDragReleasesPressedChild)
{
    PanelFixture fixture;
    MouseCoords mc(DrawPoint(10, 10));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(0);
    fixture.panel.msgLeftDown(mc);
    setTime(200);
    fixture.panel.draw();
    BOOST_TEST(fixture.child->pressed);

    // Moving beyond the slop becomes a scroll: the control loses its press, no click
    mc.pos.y = -10;
    setTime(216);
    BOOST_TEST(fixture.panel.msgMouseMove(mc));
    BOOST_TEST(fixture.panel.isScrolling());
    BOOST_TEST(!fixture.child->pressed);
    mc.pos.y = -50;
    setTime(232);
    fixture.panel.msgMouseMove(mc);

    mc.ldown = false;
    setTime(248);
    BOOST_TEST(fixture.panel.msgLeftUp(mc));
    BOOST_TEST(fixture.panel.getScrollOffset() == 40u);
    BOOST_TEST(fixture.child->clicks == 0u);
}

BOOST_AUTO_TEST_CASE(ScrollPanelTapEndingFarAwayDoesNotClick)
{
    PanelFixture fixture;
    MouseCoords mc(DrawPoint(10, 10));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(0);
    fixture.panel.msgLeftDown(mc);

    // A second finger turns the touch into a window gesture: the window manager releases it far away
    MouseCoords release(DrawPoint(-100000, -100000));
    release.num_tfingers = 1;
    setTime(16);
    fixture.panel.msgLeftUp(release);
    BOOST_TEST(fixture.child->downs == 0u);
    BOOST_TEST(fixture.child->clicks == 0u);
}

BOOST_AUTO_TEST_CASE(ScrollPanelTapOnFlingOnlyStopsIt)
{
    PanelFixture fixture;
    MouseCoords mc(DrawPoint(10, 90));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(0);
    fixture.panel.msgLeftDown(mc);
    for(const int y : {70, 50, 30})
    {
        mc.pos.y = y;
        setTime(getTime() + 16);
        fixture.panel.msgMouseMove(mc);
    }
    mc.ldown = false;
    setTime(getTime() + 16);
    fixture.panel.msgLeftUp(mc);
    setTime(getTime() + 16);
    fixture.panel.draw();
    const unsigned offset = fixture.panel.getScrollOffset();
    BOOST_TEST_REQUIRE(offset > 40u);
    BOOST_TEST_REQUIRE(offset < 200u);

    // The tap stops the fling where it is and does not reach the child under the finger
    MouseCoords tap(DrawPoint(10, 10));
    tap.ldown = true;
    tap.num_tfingers = 1;
    fixture.panel.msgLeftDown(tap);
    tap.ldown = false;
    fixture.panel.msgLeftUp(tap);
    setTime(getTime() + 100);
    fixture.panel.draw();
    BOOST_TEST(fixture.panel.getScrollOffset() == offset);
    BOOST_TEST(fixture.child->downs == 0u);
}

BOOST_AUTO_TEST_CASE(ScrollPanelFingerDragsScrollBar)
{
    PanelFixture fixture;
    // Panel 200x100 with arrow buttons of 20: the track is y 20..80, the slider 60 * 100 / 300 = 20 high
    MouseCoords mc(DrawPoint(200 - 20 - 2, 50));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(0);

    // A finger in the gap left of the narrow bar still grabs it, and the slider jumps to be centered under the finger
    BOOST_TEST(fixture.panel.msgLeftDown(mc));
    BOOST_TEST(fixture.panel.getScrollOffset() == 100u);
    BOOST_TEST(fixture.panel.getScrollBar().getScrollPos() == 100u);
    BOOST_TEST(fixture.child->downs == 0u);

    // Dragging moves the slider with the finger: the end of the track is the end of the content
    mc.pos.y = 70;
    fixture.panel.msgMouseMove(mc);
    BOOST_TEST(fixture.panel.getScrollOffset() == 200u);
    mc.pos.y = 20;
    fixture.panel.msgMouseMove(mc);
    BOOST_TEST(fixture.panel.getScrollOffset() == 0u);

    mc.ldown = false;
    fixture.panel.msgLeftUp(mc);
    mc.pos.y = 70;
    fixture.panel.msgMouseMove(mc);
    BOOST_TEST(fixture.panel.getScrollOffset() == 0u);
}

BOOST_AUTO_TEST_CASE(ScrollPanelOnlyRelaysInsideViewport)
{
    PanelFixture fixture;
    MouseCoords mc(DrawPoint(195, 10));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(0);

    // In the scrollbar area inside the panel: the content does not get the event
    fixture.panel.msgLeftDown(mc);
    BOOST_TEST(fixture.child->downs == 0u);

    // Outside the panel nothing is relayed either
    mc.pos = Position(10, 300);
    fixture.panel.msgLeftDown(mc);
    BOOST_TEST(fixture.child->downs == 0u);
}

BOOST_AUTO_TEST_CASE(ScrollPanelComboClosesOnScroll)
{
    PanelFixture fixture;
    auto* combo =
      fixture.panel.content().addComboBox(7, DrawPoint(0, 0), Extent(100, 30), TextureColor::Green2, NormalFont, 100);
    combo->addItem("A");
    combo->addItem("B");
    auto* list = combo->getCtrl<ctrlList>(0);

    MouseCoords mc(DrawPoint(10, 10));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(0);
    fixture.panel.msgLeftDown(mc);
    // A swipe never opens it, a finger that holds still does
    BOOST_TEST(!list->isVisible());
    setTime(200);
    fixture.panel.draw();
    BOOST_TEST(list->isVisible());

    mc.pos.y = -30;
    setTime(216);
    fixture.panel.msgMouseMove(mc);
    BOOST_TEST(!list->isVisible());
}

BOOST_AUTO_TEST_CASE(ScrollPanelComboClosesOnWheel)
{
    PanelFixture fixture;
    auto* combo =
      fixture.panel.content().addComboBox(7, DrawPoint(0, 0), Extent(100, 30), TextureColor::Green2, NormalFont, 100);
    combo->addItem("A");
    auto* list = combo->getCtrl<ctrlList>(0);

    MouseCoords mc(DrawPoint(10, 10));
    mc.ldown = true;
    setTime(0);
    BOOST_TEST(fixture.panel.msgLeftDown(mc));
    BOOST_TEST(list->isVisible());
    mc.ldown = false;
    fixture.panel.msgLeftUp(mc);

    // Scrolling with the wheel would move the list away from its locked region
    BOOST_TEST(fixture.panel.msgWheelDown(mc));
    BOOST_TEST(!list->isVisible());
}

BOOST_AUTO_TEST_CASE(ScrollPanelDoesNotScrollWithAnOpenComboList)
{
    PanelFixture fixture;
    const touch::TouchDeviceOverride touchDevice(true);
    auto* combo =
      fixture.panel.content().addComboBox(7, DrawPoint(0, 0), Extent(100, 30), TextureColor::Green2, NormalFont, 100);
    for(int i = 0; i < 30; ++i)
        combo->addItem(std::to_string(i));
    auto* list = combo->getCtrl<ctrlList>(0);

    // The mouse opens the list
    MouseCoords open(DrawPoint(10, 10));
    open.ldown = true;
    setTime(0);
    fixture.panel.msgLeftDown(open);
    BOOST_TEST_REQUIRE(list->isVisible());
    open.ldown = false;
    fixture.panel.msgLeftUp(open);
    // The list is drawn before a finger touches it
    fixture.panel.msgPaintAfter();

    // A finger swiping in the open list scrolls the list, not the panel below it
    MouseCoords mc(DrawPoint(10, 90));
    mc.ldown = true;
    mc.num_tfingers = 1;
    setTime(100);
    fixture.panel.msgLeftDown(mc);
    for(int i = 0; i < 4; ++i)
    {
        mc.pos.y -= 20;
        setTime(116 + 16 * i);
        fixture.panel.msgMouseMove(mc);
    }
    fixture.panel.msgPaintAfter();
    BOOST_TEST(fixture.panel.getScrollOffset() == 0u);
    BOOST_TEST(list->isVisible());
    BOOST_TEST(list->getCtrl<ctrlScrollBar>(0)->getScrollPos() > 0u);
}

BOOST_AUTO_TEST_CASE(ScrollerStretchesBeyondTheEndsAndSpringsBackSmoothly)
{
    // The scroller of lists, tables and texts: it must keep the rubber band across the frames (it is told the sizes
    // every frame, which must not cut the stretch)
    const touch::TouchDeviceOverride touchDevice(true);
    Window parent(nullptr, 100, DrawPoint(0, 0));
    auto* bar = parent.addScrollBar(0, DrawPoint(0, 0), Extent(20, 200), 20, TextureColor::Green1, 5);
    bar->setRange(20);
    touch::Scroller scroller;
    constexpr unsigned rowHeight = 40;
    const auto update = [&] { return scroller.update(*bar, rowHeight, 200, 20); };

    setTime(0);
    update();
    MouseCoords mc(DrawPoint(10, 20));
    mc.ldown = true;
    mc.num_tfingers = 1;
    BOOST_TEST_REQUIRE(scroller.onDown(mc, *bar));
    // Swiping down at the first row stretches the content: it moves down (negative shift), frame after frame
    int stretch = 0;
    for(int i = 0; i < 10; ++i)
    {
        mc.pos.y += 30;
        setTime(getTime() + 16);
        scroller.onMove(mc, *bar, rowHeight);
        const auto view = update();
        BOOST_TEST(view.firstRow == 0u);
        BOOST_TEST(view.shift <= stretch);
        stretch = view.shift;
    }
    BOOST_TEST(stretch < -20);
    BOOST_TEST(stretch > -200);

    // Lifting the finger: it springs back without a jump, takes some time and rests exactly at the start
    scroller.onUp();
    int previous = stretch;
    unsigned elapsed = 0;
    int afterFiftyMs = 0;
    while(elapsed < 3000)
    {
        setTime(getTime() + 16);
        elapsed += 16;
        const auto view = update();
        // Never faster than a third of the stretch per frame and never past the start
        BOOST_TEST(view.shift >= previous);
        BOOST_TEST(view.shift <= 0);
        BOOST_TEST(view.shift - previous <= std::max(3, -stretch / 3));
        previous = view.shift;
        if(elapsed == 48)
            afterFiftyMs = view.shift;
        if(view.shift == 0 && elapsed > 100)
            break;
    }
    BOOST_TEST(afterFiftyMs < 0);
    BOOST_TEST(previous == 0);
    BOOST_TEST(elapsed > 250);
    BOOST_TEST(elapsed < 1500);
}

BOOST_AUTO_TEST_CASE(ListScrollbarHandleFollowsTheFingerPixelByPixel)
{
    // The handle of the scrollbar of a list (e.g. the music player) moves smoothly with the rows, not by a whole row
    // at a time, like the one of a scroll panel
    const touch::TouchDeviceOverride touchDevice(true);
    Window parent(nullptr, 100, DrawPoint(0, 0));
    const unsigned rowHeight = touch::rowHeight(NormalFont->getHeight());
    auto* list = parent.addList(7, DrawPoint(0, 0), Extent(200, 4 + 5 * rowHeight), TextureColor::Green1, NormalFont);
    for(int i = 0; i < 30; ++i)
        list->addItem("Song " + std::to_string(i));
    auto* bar = list->getCtrl<ctrlScrollBar>(0);
    BOOST_TEST_REQUIRE(bar->isVisible());

    setTime(0);
    list->draw();
    MouseCoords mc(DrawPoint(20, 120));
    mc.ldown = true;
    mc.num_tfingers = 1;
    list->msgLeftDown(mc);
    std::vector<unsigned> sliderPositions;
    constexpr int steps = 30;
    constexpr int stepPixels = 6;
    for(int i = 0; i < steps; ++i)
    {
        mc.pos.y -= stepPixels;
        setTime(getTime() + 16);
        list->msgMouseMove(mc);
        list->draw();
        sliderPositions.push_back(bar->getSliderPos());
    }
    // One row is several pixels of the handle: a handle that jumps by rows moves this much at once
    const unsigned rowStep = bar->getSliderHeight() / 5;
    BOOST_TEST_REQUIRE(rowStep >= 4u);
    unsigned maxJump = 0;
    for(size_t i = 1; i < sliderPositions.size(); ++i)
    {
        BOOST_TEST(sliderPositions[i] >= sliderPositions[i - 1]);
        maxJump = std::max(maxJump, sliderPositions[i] - sliderPositions[i - 1]);
    }
    BOOST_TEST(sliderPositions.back() > sliderPositions.front());
    BOOST_TEST(maxJump < rowStep / 2 + 1);
    std::sort(sliderPositions.begin(), sliderPositions.end());
    const auto distinct = std::unique(sliderPositions.begin(), sliderPositions.end()) - sliderPositions.begin();
    // Moving about four rows with whole-row steps would show four different positions
    BOOST_TEST(distinct >= 12);
}

BOOST_AUTO_TEST_CASE(ComboListIsPlacedOnTheScreen)
{
    const touch::TouchDeviceOverride touchDevice(true);
    const Rect safe = touch::getSafeArea();
    const unsigned row = 42;
    // Room below: the list opens below the box with the height it wants
    auto place = touch::placeComboList(300, row, safe.top + 10, safe.top + 50);
    BOOST_TEST(!place.above);
    BOOST_TEST(place.height == 300u);
    // Hardly any room below: it opens above the box
    place = touch::placeComboList(300, row, safe.bottom - 50, safe.bottom - 10);
    BOOST_TEST(place.above);
    BOOST_TEST(place.height == 300u);
    // More rows than fit anywhere: whole rows that fit, the list scrolls for the rest
    place = touch::placeComboList(100000, row, safe.top + 10, safe.top + 50);
    BOOST_TEST(!place.above);
    BOOST_TEST(place.height <= static_cast<unsigned>(safe.bottom - (safe.top + 50)));
    BOOST_TEST((place.height - 4u) % row == 0u);
    BOOST_TEST(place.height > row);
    // Not a touch device: as before
    const touch::TouchDeviceOverride mouse(false);
    place = touch::placeComboList(300, row, safe.bottom - 50, safe.bottom - 10);
    BOOST_TEST(!place.above);
    BOOST_TEST(place.height == 300u);
}

BOOST_AUTO_TEST_CASE(AllScrollbarsLookTheSame)
{
    // Pages, windows, lists, tables, texts, chats and the lists of combo boxes: one scrollbar, as wide as the one of
    // the scroll panel and with the same buttons
    const touch::TouchDeviceOverride touchDevice(true);
    Window parent(nullptr, 100, DrawPoint(0, 0));
    touch::ScrollPanel panel(&parent, 1, DrawPoint(0, 0), Extent(200, 100), TextureColor::Green2);
    std::vector<std::pair<std::string, ctrlScrollBar*>> bars = {{"panel", &panel.getScrollBar()}};
    const Extent size(200, 160);
    const auto add = [&](const std::string& name, Window* ctrl) {
        bars.emplace_back(name, ctrl->getCtrl<ctrlScrollBar>(0));
    };
    add("list", parent.addList(2, DrawPoint(0, 0), size, TextureColor::Green1, NormalFont));
    add("table", parent.addTable(3, DrawPoint(0, 0), size, TextureColor::Green1, NormalFont,
                                 {TableColumn{"Name", 1, TableSortType::String}}));
    add("multiline", parent.addMultiline(4, DrawPoint(0, 0), size, TextureColor::Green1, NormalFont));
    add("chat", parent.addChatCtrl(5, DrawPoint(0, 0), size, TextureColor::Green1, NormalFont));
    auto* combo = parent.addComboBox(6, DrawPoint(0, 0), Extent(100, 30), TextureColor::Green2, NormalFont, 100);
    add("combo list", combo->getCtrl<ctrlList>(0));
    for(const auto& [name, bar] : bars)
    {
        BOOST_TEST_CONTEXT(name)
        {
            BOOST_TEST_REQUIRE(bar);
            BOOST_TEST(bar->getSize().x == touch::ScrollPanel::scrollBarWidth);
            const auto* up = bar->getCtrl<ctrlButton>(0);
            BOOST_TEST_REQUIRE(up);
            BOOST_TEST(up->getSize().x == touch::ScrollPanel::scrollBarWidth);
            BOOST_TEST(up->getSize().y == touch::ScrollPanel::scrollBarButtonHeight);
        }
    }
}

BOOST_AUTO_TEST_CASE(ScrollbarDraggedByTheHandleScrollsRowsByPixels)
{
    const touch::TouchDeviceOverride touchDevice(true);
    Window parent(nullptr, 100, DrawPoint(0, 0));
    auto* bar = parent.addScrollBar(0, DrawPoint(0, 0), Extent(20, 200), 20, TextureColor::Green1, 5);
    bar->setRange(20);
    touch::Scroller scroller;
    constexpr unsigned rowHeight = 40;
    setTime(0);
    scroller.update(*bar, rowHeight, 200, 20);

    // Grab the handle and move it by 3 px: 3/160 of 20 rows, a part of a row
    MouseCoords mc(DrawPoint(10, 40));
    bar->msgMouseMove(mc);
    mc.ldown = true;
    bar->msgLeftDown(mc);
    mc.pos.y += 3;
    bar->msgMouseMove(mc);
    setTime(16);
    const auto view = scroller.update(*bar, rowHeight, 200, 20);
    BOOST_TEST(view.firstRow == 0u);
    BOOST_TEST(view.shift == 15);
    BOOST_TEST(bar->getSliderPos() == 3u);

    // At the end of the bar the content ends exactly
    mc.pos.y += 1000;
    bar->msgMouseMove(mc);
    setTime(32);
    const auto end = scroller.update(*bar, rowHeight, 200, 20);
    BOOST_TEST(end.firstRow == 15u);
    BOOST_TEST(end.shift == 0);
}

BOOST_AUTO_TEST_CASE(ScrollPanelClosesComboListOnTouchOutside)
{
    PanelFixture fixture;
    auto* combo =
      fixture.panel.content().addComboBox(7, DrawPoint(0, 0), Extent(100, 30), TextureColor::Green2, NormalFont, 100);
    combo->addItem("A");
    auto* list = combo->getCtrl<ctrlList>(0);

    MouseCoords mc(DrawPoint(10, 10));
    mc.ldown = true;
    fixture.panel.msgLeftDown(mc);
    BOOST_TEST_REQUIRE(list->isVisible());
    mc.ldown = false;
    fixture.panel.msgLeftUp(mc);

    // A touch somewhere else (e.g. the heading above the panel) closes the list
    mc.pos = Position(10, 400);
    mc.ldown = true;
    BOOST_TEST(!fixture.panel.msgLeftDown(mc));
    BOOST_TEST(!list->isVisible());
}

BOOST_AUTO_TEST_CASE(ScrollPanelScrollBarFollowsAndDrivesOffset)
{
    PanelFixture fixture;
    auto& bar = fixture.panel.getScrollBar();
    BOOST_TEST(bar.isVisible());

    fixture.panel.scrollTo(120);
    BOOST_TEST(fixture.panel.getScrollOffset() == 120u);
    BOOST_TEST(bar.getScrollPos() == 120u);

    // Dragging the bar tells the panel
    bar.scroll(-20);
    BOOST_TEST(fixture.panel.getScrollOffset() == 100u);

    // The arrows use the line step in pixels
    fixture.panel.setLineStep(40);
    bar.msgButtonClick(1);
    BOOST_TEST(fixture.panel.getScrollOffset() == 140u);
}

BOOST_AUTO_TEST_CASE(ScrollPanelWheelAndResize)
{
    PanelFixture fixture;
    MouseCoords mc(DrawPoint(10, 10));
    fixture.panel.setLineStep(50);

    BOOST_TEST(fixture.panel.msgWheelDown(mc));
    BOOST_TEST(fixture.panel.getScrollOffset() == 50u);
    BOOST_TEST(fixture.panel.msgWheelDown(mc));
    BOOST_TEST(fixture.panel.getScrollOffset() == 100u);
    BOOST_TEST(fixture.panel.msgWheelUp(mc));
    BOOST_TEST(fixture.panel.getScrollOffset() == 50u);

    // Larger viewport: the offset is clamped, or reset when everything fits
    fixture.panel.scrollTo(200);
    fixture.panel.resize(Extent(200, 200));
    BOOST_TEST(fixture.panel.getScrollOffset() == 100u);
    fixture.panel.resize(Extent(200, 400));
    BOOST_TEST(fixture.panel.getScrollOffset() == 0u);
    BOOST_TEST(!fixture.panel.getScrollBar().isVisible());
}

BOOST_AUTO_TEST_CASE(ScrollPanelPassesKeysToTheContent)
{
    // Window::Msg_KeyDown does not relay keys, a ctrlGroup does: the panel has to, or a text field in it stays dead
    PanelFixture fixture;
    auto* edit =
      fixture.panel.content().addEdit(7, DrawPoint(0, 60), Extent(150, 40), TextureColor::Green2, NormalFont);
    edit->setFocus(true);
    BOOST_TEST(fixture.panel.msgKeyDown(KeyEvent(U'a')));
    BOOST_TEST(fixture.panel.msgKeyDown(KeyEvent(U'b')));
    BOOST_TEST(edit->getText() == "ab");
    BOOST_TEST(fixture.panel.msgKeyDown(KeyEvent(KeyType::Backspace)));
    BOOST_TEST(edit->getText() == "a");
    // Without the focus the field takes nothing
    edit->setFocus(false);
    BOOST_TEST(!fixture.panel.msgKeyDown(KeyEvent(U'x')));
    BOOST_TEST(edit->getText() == "a");
    // No keys while the finger scrolls the content
    edit->setFocus(true);
    fixture.panel.setContentHeight(600);
    MouseCoords mc(DrawPoint(150, 80));
    mc.ldown = true;
    mc.num_tfingers = 1;
    fixture.panel.msgLeftDown(mc);
    mc.pos = DrawPoint(150, 20);
    for(int i = 0; i < 4; ++i)
    {
        setTime(getTime() + 20);
        fixture.panel.msgMouseMove(mc);
    }
    BOOST_TEST(fixture.panel.isScrolling());
    BOOST_TEST(!fixture.panel.msgKeyDown(KeyEvent(U'y')));
    BOOST_TEST(edit->getText() == "a");
    mc.ldown = false;
    fixture.panel.msgLeftUp(mc);
}

BOOST_AUTO_TEST_CASE(ScrollPanelEnsureVisible)
{
    PanelFixture fixture;
    fixture.panel.setContentHeight(500);
    auto* lower = fixture.panel.content().addCtrl(
      std::make_unique<RecordingWindow>(&fixture.panel.content(), 43, DrawPoint(0, 400), Extent(100, 40)));
    fixture.panel.ensureVisible(*lower);
    BOOST_TEST(fixture.panel.getScrollOffset() == 340u);

    auto* upper = fixture.panel.content().addCtrl(
      std::make_unique<RecordingWindow>(&fixture.panel.content(), 44, DrawPoint(0, 10), Extent(100, 40)));
    fixture.panel.ensureVisible(*upper);
    BOOST_TEST(fixture.panel.getScrollOffset() == 10u);
}

BOOST_AUTO_TEST_CASE(ReSwipeDuringFlingContinuesFling)
{
    const touch::TouchDeviceOverride touchDevice(true);
    Window parent(nullptr, 100, DrawPoint(0, 0));
    auto* bar = parent.addScrollBar(0, DrawPoint(0, 0), Extent(20, 200), 20, TextureColor::Green1, 5);
    bar->setRange(100);
    touch::Scroller scroller;
    constexpr unsigned rowHeight = 40;
    const auto update = [&] { return scroller.update(*bar, rowHeight, 200, 100); };

    setTime(0);
    update();
    MouseCoords mc(DrawPoint(10, 180));
    mc.ldown = true;
    mc.num_tfingers = 1;
    BOOST_TEST_REQUIRE(scroller.onDown(mc, *bar));
    for(int i = 0; i < 3; ++i)
    {
        setTime(getTime() + 16);
        mc.pos.y -= 40;
        scroller.onMove(mc, *bar, rowHeight);
    }
    mc.ldown = false;
    setTime(getTime() + 16);
    scroller.onUp(mc);

    setTime(getTime() + 16);
    const auto moving = update();
    const int posBefore = static_cast<int>(moving.firstRow * rowHeight) + moving.shift;
    BOOST_TEST_REQUIRE(posBefore > 80);

    // Re-swiping during the running fling responds quickly and keeps the fling moving
    MouseCoords reswipe(DrawPoint(10, 160));
    reswipe.ldown = true;
    reswipe.num_tfingers = 1;
    BOOST_TEST_REQUIRE(scroller.onDown(reswipe, *bar));
    const auto paused = update();
    const int posAtCatch = static_cast<int>(paused.firstRow * rowHeight) + paused.shift;
    BOOST_TEST(posAtCatch == posBefore);

    setTime(getTime() + 12);
    reswipe.pos.y -= 25;
    BOOST_TEST(scroller.onMove(reswipe, *bar, rowHeight));
    reswipe.ldown = false;
    setTime(getTime() + 12);
    reswipe.pos.y -= 25;
    BOOST_TEST(!scroller.onUp(reswipe));
    BOOST_TEST(scroller.wasConsumed());

    setTime(getTime() + 16);
    const auto afterReswipe1 = update();
    const int pos1 = static_cast<int>(afterReswipe1.firstRow * rowHeight) + afterReswipe1.shift;
    setTime(getTime() + 32);
    const auto afterReswipe2 = update();
    const int pos2 = static_cast<int>(afterReswipe2.firstRow * rowHeight) + afterReswipe2.shift;
    BOOST_TEST(pos1 > posAtCatch);
    BOOST_TEST(pos2 > pos1);
}

BOOST_AUTO_TEST_CASE(QuickDirectionReversalFlingsInNewDirection)
{
    touch::KineticScroll scroll;
    scroll.setMetrics(5000.f, 400.f);
    scroll.begin(0);
    scroll.drag(Position(0, -40), 10);
    scroll.drag(Position(0, -60), 20);
    scroll.drag(Position(0, -60), 30);
    const float peak = scroll.getOffset();
    BOOST_TEST_REQUIRE(peak > 100.f);

    // Rapid reversal within velocityWindowMs clears the old direction and flings in the new one
    scroll.drag(Position(0, 30), 40);
    scroll.drag(Position(0, 40), 50);
    scroll.end(55);

    scroll.update(55);
    const float atRelease = scroll.getOffset();
    scroll.update(80);
    const float afterFling = scroll.getOffset();
    BOOST_TEST(scroll.isAnimating());
    BOOST_TEST(afterFling < atRelease);
}

BOOST_AUTO_TEST_CASE(StoppingTableFlingDoesNotSelectOrChooseRow)
{
    struct TableParent : public Window
    {
        TableParent() : Window(nullptr, 100, DrawPoint(0, 0)) {}
        void msgTableSelectItem(unsigned, const std::optional<unsigned>& selection) override
        {
            ++selectCalls;
            lastSelection = selection;
        }
        void msgTableChooseItem(unsigned, unsigned) override { ++chooseCalls; }
        unsigned selectCalls = 0;
        unsigned chooseCalls = 0;
        std::optional<unsigned> lastSelection;
    };

    const touch::TouchDeviceOverride touchDevice(true);
    TableParent parent;
    auto* table = parent.addTable(1, DrawPoint(0, 0), Extent(200, 200), TextureColor::Green1, NormalFont,
                                  {TableColumn{"Map", 1, TableSortType::String}});
    for(int i = 0; i < 30; ++i)
        table->addRow({"Map " + std::to_string(i)});
    const auto initialSelection = table->getSelection();

    setTime(0);
    table->draw();
    MouseCoords mc(DrawPoint(50, 160));
    mc.ldown = true;
    mc.num_tfingers = 1;
    table->msgLeftDown(mc);
    for(const int y : {120, 80, 40})
    {
        setTime(getTime() + 16);
        mc.pos.y = y;
        table->msgMouseMove(mc);
    }
    mc.ldown = false;
    setTime(getTime() + 16);
    table->msgLeftUp(mc);

    setTime(getTime() + 16);
    table->draw();
    BOOST_TEST_REQUIRE(table->getCtrl<ctrlScrollBar>(0)->getScrollPos() > 0u);
    parent.selectCalls = 0;
    parent.chooseCalls = 0;

    // A tap stopping a running fling (even if marked dbl_click on lift) must not select or choose a row
    MouseCoords stopTap(DrawPoint(50, 100));
    stopTap.ldown = true;
    stopTap.num_tfingers = 1;
    table->msgLeftDown(stopTap);
    stopTap.ldown = false;
    stopTap.dbl_click = true;
    stopTap.num_tfingers = 0;
    setTime(getTime() + 16);
    table->msgLeftUp(stopTap);
    BOOST_TEST(parent.selectCalls == 0u);
    BOOST_TEST(parent.chooseCalls == 0u);
    BOOST_TEST((table->getSelection() == initialSelection));

    // A subsequent quick swipe (also with dbl_click set on lift) must scroll without selecting or choosing
    MouseCoords reswipe(DrawPoint(50, 140));
    reswipe.ldown = true;
    reswipe.num_tfingers = 1;
    table->msgLeftDown(reswipe);
    setTime(getTime() + 16);
    reswipe.pos.y = 100;
    table->msgMouseMove(reswipe);
    reswipe.ldown = false;
    reswipe.dbl_click = true;
    reswipe.num_tfingers = 0;
    setTime(getTime() + 16);
    reswipe.pos.y = 60;
    table->msgLeftUp(reswipe);
    BOOST_TEST(parent.selectCalls == 0u);
    BOOST_TEST(parent.chooseCalls == 0u);
}

BOOST_AUTO_TEST_CASE(TinyPeelOffJitterBeforeLiftPreservesFling)
{
    touch::KineticScroll scroll;
    scroll.setMetrics(2000.f, 200.f);
    scroll.setTouchSlop(5.f);

    scroll.begin(0);
    scroll.drag(Position(0, -30), 16);
    scroll.drag(Position(0, -30), 32);
    scroll.drag(Position(0, -30), 48);
    // 2 px opposite lift-off wobble must not reset swipe velocity
    scroll.drag(Position(0, 2), 56);
    scroll.end(60);

    scroll.update(60);
    const float atRelease = scroll.getOffset();
    scroll.update(90);
    const float afterFling = scroll.getOffset();
    BOOST_TEST(scroll.isAnimating());
    BOOST_TEST(afterFling > atRelease + 10.f);
}

BOOST_AUTO_TEST_CASE(SlowFrameIntervalsStillPreserveFling)
{
    touch::KineticScroll scroll;
    scroll.setMetrics(2000.f, 200.f);
    scroll.setTouchSlop(5.f);

    scroll.begin(0);
    scroll.drag(Position(0, -40), 60);
    scroll.drag(Position(0, -40), 120);
    // Release arrives 45 ms after the last Drag so > velocityWindowMs elapsed since the earlier sample
    scroll.end(165);

    scroll.update(165);
    const float atRelease = scroll.getOffset();
    scroll.update(200);
    const float afterFling = scroll.getOffset();
    BOOST_TEST(scroll.isAnimating());
    BOOST_TEST(afterFling > atRelease + 5.f);

    // A genuine pause > velocityWindowMs before release still cancels the fling
    touch::KineticScroll paused;
    paused.setMetrics(2000.f, 200.f);
    paused.setTouchSlop(5.f);
    paused.begin(0);
    paused.drag(Position(0, -40), 16);
    paused.drag(Position(0, -40), 32);
    paused.end(200);
    BOOST_TEST(!paused.isAnimating());

    // Resuming with a swipe after a pause keeps a fling from the new drag
    touch::KineticScroll resumed;
    resumed.setMetrics(2000.f, 200.f);
    resumed.setTouchSlop(5.f);
    resumed.begin(0);
    resumed.drag(Position(0, -40), 150);
    resumed.end(166);
    resumed.update(166);
    const float resumedRelease = resumed.getOffset();
    resumed.update(200);
    BOOST_TEST(resumed.isAnimating());
    BOOST_TEST(resumed.getOffset() > resumedRelease);
}

struct ScrollTableParent : public Window
{
    ScrollTableParent() : Window(nullptr, 100, DrawPoint(0, 0)) {}
    void msgTableSelectItem(unsigned, const std::optional<unsigned>& selection) override
    {
        ++selectCalls;
        lastSelection = selection;
    }
    void msgTableChooseItem(unsigned, unsigned) override { ++chooseCalls; }
    unsigned selectCalls = 0;
    unsigned chooseCalls = 0;
    std::optional<unsigned> lastSelection;
};

BOOST_AUTO_TEST_CASE(TouchScrollbarOnTableDragsWithoutGapsOrRowSelection)
{
    const touch::TouchDeviceOverride touchDevice(true);
    ScrollTableParent parent;
    auto* table = parent.addTable(1, DrawPoint(0, 0), Extent(200, 200), TextureColor::Green1, NormalFont,
                                  {TableColumn{"Map", 1, TableSortType::String}});
    for(int i = 0; i < 30; ++i)
        table->addRow({"Map " + std::to_string(i)});
    const auto initialSelection = table->getSelection();

    setTime(0);
    table->draw();
    auto* bar = table->getCtrl<ctrlScrollBar>(0);
    BOOST_TEST_REQUIRE(bar->isVisible());
    const Rect barRect = bar->getDrawRect();
    const int trackTop = barRect.top + static_cast<int>(bar->getCtrl<Window>(0)->getSize().y);

    // Grab the scrollbar through its 4 px left touch gutter
    MouseCoords mc(DrawPoint(barRect.left - 2, trackTop + 5));
    mc.ldown = true;
    mc.num_tfingers = 1;
    table->msgLeftDown(mc);

    setTime(16);
    mc.pos.y = trackTop + 60;
    table->msgMouseMove(mc);
    const unsigned posAt60 = bar->getScrollPos();
    const unsigned sliderAt60 = bar->getSliderPos();
    BOOST_TEST_REQUIRE(posAt60 > 0u);

    // Overshooting past the bottom and moving back must keep thumb and finger aligned without drift
    setTime(32);
    mc.pos.y = barRect.bottom + 120;
    table->msgMouseMove(mc);
    BOOST_TEST(bar->getScrollPos() > posAt60);

    setTime(48);
    mc.pos.y = trackTop + 60;
    table->msgMouseMove(mc);
    BOOST_TEST(std::abs(static_cast<int>(bar->getSliderPos()) - static_cast<int>(sliderAt60)) <= 1);

    // Lifting over the table content must end the grab cleanly and never select a row
    mc.pos = DrawPoint(50, 90);
    mc.ldown = false;
    mc.num_tfingers = 0;
    setTime(64);
    table->msgLeftUp(mc);
    BOOST_TEST(parent.selectCalls == 0u);
    BOOST_TEST(parent.chooseCalls == 0u);
    BOOST_TEST((table->getSelection() == initialSelection));

    // Subsequent movement without holding the finger must not drag the scrollbar ("invisible mouse")
    const unsigned settledPos = bar->getScrollPos();
    const unsigned settledSlider = bar->getSliderPos();
    mc.pos = DrawPoint(barRect.left + 5, trackTop + 10);
    table->msgMouseMove(mc);
    BOOST_TEST(bar->getScrollPos() == settledPos);
    BOOST_TEST(bar->getSliderPos() == settledSlider);

    // A multi-finger touch on content must also not select on down
    MouseCoords twoFingers(DrawPoint(50, 90));
    twoFingers.ldown = true;
    twoFingers.num_tfingers = 2;
    table->msgLeftDown(twoFingers);
    BOOST_TEST(parent.selectCalls == 0u);
    BOOST_TEST((table->getSelection() == initialSelection));
}

BOOST_AUTO_TEST_CASE(TappingPartiallyVisibleBottomRowInTableDoesNotSnapScroll)
{
    const touch::TouchDeviceOverride touchDevice(true);
    ScrollTableParent parent;
    auto* table = parent.addTable(1, DrawPoint(0, 0), Extent(200, 200), TextureColor::Green1, NormalFont,
                                  {TableColumn{"Map", 1, TableSortType::String}});
    for(int i = 0; i < 30; ++i)
        table->addRow({"Map " + std::to_string(i)});

    const unsigned headerHeight = NormalFont->getHeight() + 10u;
    const unsigned rowHeight = touch::rowHeight(NormalFont->getHeight());
    table->resize(Extent(200, headerHeight + 3u * rowHeight + rowHeight / 2u + 2u));

    setTime(0);
    table->draw();
    auto* bar = table->getCtrl<ctrlScrollBar>(0);
    BOOST_TEST_REQUIRE(bar->getPageSize() == 3u);
    BOOST_TEST_REQUIRE(bar->getScrollPos() == 0u);
    parent.selectCalls = 0;

    const int contentTop = table->getDrawPos().y + static_cast<int>(headerHeight);
    const int partialRowY = contentTop + static_cast<int>(3u * rowHeight + rowHeight / 4u);
    BOOST_TEST_REQUIRE(partialRowY < table->getDrawPos().y + static_cast<int>(table->getSize().y));

    MouseCoords tap(DrawPoint(50, partialRowY));
    tap.ldown = true;
    tap.num_tfingers = 1;
    table->msgLeftDown(tap);
    BOOST_TEST(parent.selectCalls == 0u);

    tap.ldown = false;
    tap.num_tfingers = 0;
    setTime(16);
    table->msgLeftUp(tap);
    BOOST_TEST(parent.selectCalls == 1u);
    BOOST_TEST((table->getSelection() == std::optional<unsigned>(3u)));
    BOOST_TEST(bar->getScrollPos() == 0u);

    setTime(32);
    table->draw();
    BOOST_TEST(bar->getScrollPos() == 0u);
}

BOOST_AUTO_TEST_CASE(BatchedTouchTimestampsPreserveFling)
{
    const touch::TouchDeviceOverride touchDevice(true);
    Window parent(nullptr, 100, DrawPoint(0, 0));
    auto* bar = parent.addScrollBar(0, DrawPoint(180, 0), Extent(20, 200), 20, TextureColor::Green1, 5);
    bar->setRange(100);
    touch::Scroller scroller;

    // Seed initial metrics and scrollbar state
    setTime(4600);
    scroller.update(*bar, 20, 100, 100);

    // Simulate SDL_PollEvent draining an entire touch gesture in one frame (GetTickCount stays at 4755),
    // while each touch event carries its own driver timestamp.
    setTime(4755);
    MouseCoords mc(DrawPoint(50, 180));
    mc.ldown = true;
    mc.num_tfingers = 1;
    mc.timestamp = 4700;
    BOOST_TEST(scroller.onDown(mc, *bar));

    mc.pos = DrawPoint(50, 145);
    mc.timestamp = 4720;
    BOOST_TEST(scroller.onMove(mc, *bar, 20));

    mc.pos = DrawPoint(50, 75);
    mc.timestamp = 4740;
    BOOST_TEST(scroller.onMove(mc, *bar, 20));

    mc.ldown = false;
    mc.num_tfingers = 0;
    mc.timestamp = 4755;
    BOOST_TEST(!scroller.onUp(mc));

    const auto atRelease = scroller.update(*bar, 20, 100, 100);
    setTime(4800);
    const auto afterFling = scroller.update(*bar, 20, 100, 100);
    const float releaseOffset = static_cast<float>(atRelease.firstRow * 20) + static_cast<float>(atRelease.shift);
    const float flingOffset = static_cast<float>(afterFling.firstRow * 20) + static_cast<float>(afterFling.shift);
    BOOST_TEST(flingOffset > releaseOffset);
}

BOOST_AUTO_TEST_CASE(TapsDoNotTriggerHighFramerateButScrollingDoes)
{
    const touch::TouchDeviceOverride touchDevice(true);
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    video->maxDisplayFramerate_ = 120;
    {
        rttr::test::LogAccessor logAcc;
        VIDEODRIVER.destroyScreen();
        VIDEODRIVER.createScreen(VideoMode(800, 600), DisplayMode::Windowed);
        logAcc.clearLog();
    }
    VIDEODRIVER.setIdleFramerate(30);
    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    VIDEODRIVER.swapBuffers();
    BOOST_TEST_REQUIRE(video->displayFramerate_ == 30);

    // Tapping a Scroller-backed list (including sub-threshold jitter) stays at 30 Hz
    Window parent(nullptr, 200, DrawPoint(0, 0));
    auto* bar = parent.addScrollBar(0, DrawPoint(180, 0), Extent(20, 200), 20, TextureColor::Green1, 5);
    bar->setRange(100);
    touch::Scroller scroller;
    setTime(5000);
    scroller.update(*bar, 20, 100, 100);

    MouseCoords tap(DrawPoint(50, 100));
    tap.ldown = true;
    tap.num_tfingers = 1;
    scroller.onDown(tap, *bar);
    tap.pos = DrawPoint(50, 98);
    scroller.onMove(tap, *bar, 20);
    scroller.update(*bar, 20, 100, 100);
    tap.ldown = false;
    tap.num_tfingers = 0;
    scroller.onUp(tap);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 30);

    // Tapping inside a ScrollPanel (including sub-threshold jitter) stays at 30 Hz
    touch::ScrollPanel panel(nullptr, 201, DrawPoint(0, 0), Extent(200, 200), TextureColor::Green1);
    panel.content().addTextButton(1, DrawPoint(10, 10), Extent(120, 40), TextureColor::Green1, "Btn", NormalFont);
    panel.content().addTextButton(2, DrawPoint(10, 500), Extent(120, 40), TextureColor::Green1, "End", NormalFont);
    panel.setContentHeight(600);
    MouseCoords panelTap(DrawPoint(60, 25));
    panelTap.ldown = true;
    panelTap.num_tfingers = 1;
    panel.msgLeftDown(panelTap);
    panelTap.pos = DrawPoint(60, 24);
    panel.msgMouseMove(panelTap);
    panel.draw();
    panelTap.ldown = false;
    panelTap.num_tfingers = 0;
    panel.msgLeftUp(panelTap);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 30);

    // Dragging the ScrollPanel beyond the threshold triggers 120 Hz
    panelTap = MouseCoords(DrawPoint(60, 150));
    panelTap.ldown = true;
    panelTap.num_tfingers = 1;
    panel.msgLeftDown(panelTap);
    panelTap.pos = DrawPoint(60, 100);
    panel.msgMouseMove(panelTap);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 120);

    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    VIDEODRIVER.swapBuffers();
    BOOST_TEST_REQUIRE(video->displayFramerate_ == 30);

    // Dragging the list Scroller beyond the threshold triggers 120 Hz, and releasing returns to 30 Hz once idle
    MouseCoords listDrag(DrawPoint(50, 160));
    listDrag.ldown = true;
    listDrag.num_tfingers = 1;
    setTime(5200);
    scroller.onDown(listDrag, *bar);
    listDrag.pos = DrawPoint(50, 100);
    setTime(5300);
    BOOST_TEST(scroller.onMove(listDrag, *bar, 20));
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 120);

    listDrag.ldown = false;
    listDrag.num_tfingers = 0;
    setTime(5500);
    scroller.onUp(listDrag);
    setTime(7000);
    scroller.update(*bar, 20, 100, 100);
    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    scroller.update(*bar, 20, 100, 100);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 30);

    // Releasing the ScrollPanel returns to 30 Hz as well
    panelTap.ldown = false;
    panelTap.num_tfingers = 0;
    panel.msgLeftUp(panelTap);
    setTime(9000);
    panel.draw();
    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    panel.draw();
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 30);

    video->maxDisplayFramerate_ = 0;
    video->displayFramerate_ = 0;
    {
        rttr::test::LogAccessor logAcc;
        VIDEODRIVER.destroyScreen();
        VIDEODRIVER.createScreen(VideoMode(800, 600), DisplayMode::Windowed);
        logAcc.clearLog();
    }
}

BOOST_AUTO_TEST_SUITE_END()
