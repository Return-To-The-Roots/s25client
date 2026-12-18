// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DynamicFramerate.h"
#include "PlatformFeatures.h"
#include "PointOutput.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlIngameMinimap.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/iwAction.h"
#include "integration/GameInterfaceFixture.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include <boost/test/unit_test.hpp>
#include <chrono>
#include <cmath>
#include <thread>

namespace {
/// One finger on the touchscreen
struct TouchFixture : GameInterfaceFixture
{
    MockupVideoDriver* video;
    TouchFixture() : video(uiHelper::getVideoDriver())
    {
        video->tickCount_ += 1000;
        video->numTfinger_ = 1;
    }
    ~TouchFixture() { video->numTfinger_ = 0; }
    static MouseCoords touch(Position pos, bool down = true, unsigned numFingers = 1)
    {
        MouseCoords mc(pos);
        mc.ldown = down;
        mc.num_tfingers = numFingers;
        return mc;
    }
    /// Swipes 3 fingers from start to start + delta and lifts them again
    void swipeThreeFingers(Position start, Position delta)
    {
        WINDOWMANAGER.msgLeftDown(touch(start + Position(-20, 0), true, 1));
        WINDOWMANAGER.msgLeftDown(touch(start, true, 2));
        WINDOWMANAGER.msgLeftDown(touch(start + Position(20, 0), true, 3));
        WINDOWMANAGER.msgMouseMove(touch(start + delta / 2, true, 3));
        WINDOWMANAGER.msgMouseMove(touch(start + delta, true, 3));
        WINDOWMANAGER.msgLeftUp(touch(start + delta, false, 3));
        WINDOWMANAGER.msgLeftUp(touch(start + delta, false, 2));
        WINDOWMANAGER.msgLeftUp(touch(start + delta, false, 1));
    }
    /// Taps 2 fingers simultaneously and lifts them after the given duration
    void tapTwoFingers(Position pos1, Position pos2, unsigned duration = 60)
    {
        WINDOWMANAGER.msgLeftDown(touch(pos1, true, 1));
        WINDOWMANAGER.msgLeftDown(touch(pos2, true, 2));
        video->tickCount_ += duration;
        WINDOWMANAGER.msgLeftUp(touch(pos1, false, 2));
        WINDOWMANAGER.msgLeftUp(touch(pos2, false, 1));
    }
};

/// The game desktop of a touch device
struct DockFixture
{
    touch::TouchDeviceOverride touchDevice{true};
};
struct DockGameFixture : DockFixture, GameInterfaceFixture
{};

std::vector<const ctrlButton*> getVisibleButtons(const Window& wnd)
{
    std::vector<const ctrlButton*> result;
    for(const auto* button : wnd.getCtrls<ctrlButton>())
    {
        if(button->isVisible())
            result.push_back(button);
    }
    return result;
}
} // namespace

BOOST_AUTO_TEST_SUITE(TouchGameInterface)

BOOST_FIXTURE_TEST_CASE(DockIsLargerThanOnDesktop, DockGameFixture)
{
    // Single player: Only map, main selection, construction aid and post
    const auto buttons = getVisibleButtons(*gameDesktop);
    BOOST_TEST_REQUIRE(buttons.size() == 4u);
    // 1.5 times the original size, side by side at the bottom
    const Extent buttonSize(56, 48);
    for(unsigned i = 0; i < buttons.size(); i++)
    {
        BOOST_TEST(buttons[i]->getSize() == buttonSize);
        BOOST_TEST(buttons[i]->getPos().x == buttons[0]->getPos().x + static_cast<int>(i * buttonSize.x));
        BOOST_TEST(buttons[i]->getPos().y == buttons[0]->getPos().y);
        // Touching a button does not touch the map
        BOOST_TEST(!gameDesktop->msgLeftDown(MouseCoords(buttons[i]->getDrawPos() + DrawPoint(20, 20))));
    }
    // The map above is touched as usual
    BOOST_TEST(gameDesktop->msgLeftDown(MouseCoords(buttons[0]->getDrawPos() - DrawPoint(0, 100))));
    WINDOWMANAGER.msgLeftUp(MouseCoords(buttons[0]->getDrawPos() - DrawPoint(0, 100)));
}

BOOST_FIXTURE_TEST_CASE(TouchScrolling, TouchFixture)
{
    // Touch always drags the map with the finger
    SETTINGS.interface.mapScrollMode = MapScrollMode::ScrollOpposite;
    const Position startPos(100, 100);
    const DrawPoint pos = view->getOffset();
    WINDOWMANAGER.msgLeftDown(touch(startPos));
    // Small movements are not scrolling
    WINDOWMANAGER.msgMouseMove(touch(startPos + Position(TOUCH_SCROLL_THRESHOLD - 1, 0)));
    BOOST_TEST(WINDOWMANAGER.getCursor() == Cursor::Hand);
    BOOST_TEST(view->getOffset() == pos);
    // Moving further scrolls, starting where the finger touched the map
    WINDOWMANAGER.msgMouseMove(touch(startPos + Position(20, 15)));
    BOOST_TEST(WINDOWMANAGER.getCursor() == Cursor::Scroll);
    BOOST_TEST(view->getOffset() == pos - Position(20, 15));
    WINDOWMANAGER.msgMouseMove(touch(startPos + Position(-5, 30)));
    BOOST_TEST(view->getOffset() == pos - Position(-5, 30));
    // Lifting the finger after holding it still neither clicks nor continues scrolling
    video->tickCount_ += 100;
    WINDOWMANAGER.msgLeftUp(touch(startPos + Position(-5, 30), false));
    WINDOWMANAGER.draw();
    BOOST_TEST(WINDOWMANAGER.getCursor() == Cursor::Hand);
    BOOST_TEST(!WINDOWMANAGER.getTopMostWindow());
    video->tickCount_ += 20;
    gameDesktop->updateScrollMomentum();
    BOOST_TEST(view->getOffset() == pos - Position(-5, 30));
}

BOOST_FIXTURE_TEST_CASE(MouseAndTouchScrollingSwitchCleanly, TouchFixture)
{
    SETTINGS.interface.mapScrollMode = MapScrollMode::ScrollOpposite;
    const Position startPos(100, 100);

    // 1. Touch drag always grabs and drags 1:1
    DrawPoint pos = view->getOffset();
    WINDOWMANAGER.msgLeftDown(touch(startPos));
    WINDOWMANAGER.msgMouseMove(touch(startPos + Position(20, 10)));
    BOOST_TEST(view->getOffset() == pos - Position(20, 10));
    video->tickCount_ += 100;
    WINDOWMANAGER.msgLeftUp(touch(startPos + Position(20, 10), false));
    BOOST_TEST(WINDOWMANAGER.getCursor() == Cursor::Hand);

    // 2. Switch to right-click mouse scrolling: uses ScrollOpposite, not touch grab-and-drag
    video->numTfinger_ = 0;
    pos = view->getOffset();
    MouseCoords rightDown(startPos);
    rightDown.rdown = true;
    WINDOWMANAGER.msgRightDown(rightDown);
    BOOST_TEST(WINDOWMANAGER.getCursor() == Cursor::Scroll);

    const int expectedAccel = (SETTINGS.global.smartCursor && platform::canWarpMouseCursor) ? 2 : 3;
    MouseCoords rightMove(startPos + Position(15, -10));
    rightMove.rdown = true;
    WINDOWMANAGER.msgMouseMove(rightMove);
    BOOST_TEST(view->getOffset() == pos + Position(15, -10) * expectedAccel);

    MouseCoords rightUp(startPos + Position(15, -10));
    WINDOWMANAGER.msgRightUp(rightUp);
    BOOST_TEST(WINDOWMANAGER.getCursor() == Cursor::Hand);

    // 3. Switch back to touch: still grabs and drags 1:1
    video->numTfinger_ = 1;
    pos = view->getOffset();
    WINDOWMANAGER.msgLeftDown(touch(startPos));
    WINDOWMANAGER.msgMouseMove(touch(startPos + Position(-15, 20)));
    BOOST_TEST(view->getOffset() == pos - Position(-15, 20));
    video->tickCount_ += 100;
    WINDOWMANAGER.msgLeftUp(touch(startPos + Position(-15, 20), false));
    BOOST_TEST(WINDOWMANAGER.getCursor() == Cursor::Hand);
}

BOOST_FIXTURE_TEST_CASE(TouchClick, TouchFixture)
{
    // A slightly moving finger still clicks
    const Position startPos(100, 100);
    const DrawPoint pos = view->getOffset();
    WINDOWMANAGER.msgLeftDown(touch(startPos));
    WINDOWMANAGER.msgMouseMove(touch(startPos + Position(3, -4)));
    video->tickCount_ += 100;
    WINDOWMANAGER.msgLeftUp(touch(startPos + Position(3, -4), false));
    // Not drawn: the dummy GUI files lack the building icons of the action window
    BOOST_TEST(view->getOffset() == pos);
    BOOST_TEST_REQUIRE(gameDesktop->actionwindow);
    BOOST_TEST(WINDOWMANAGER.getTopMostWindow() == gameDesktop->actionwindow);
}

BOOST_FIXTURE_TEST_CASE(TouchFling, TouchFixture)
{
    const Position startPos(100, 100);
    WINDOWMANAGER.msgLeftDown(touch(startPos));
    for(int i = 1; i <= 3; i++)
    {
        video->tickCount_ += 10;
        WINDOWMANAGER.msgMouseMove(touch(startPos + Position(20 * i, 0)));
    }
    WINDOWMANAGER.msgLeftUp(touch(startPos + Position(60, 0), false));
    // The map keeps moving with the finger direction and slows down
    DrawPoint pos = view->getOffset();
    video->tickCount_ += 16;
    gameDesktop->updateScrollMomentum();
    const int firstStep = pos.x - view->getOffset().x;
    BOOST_TEST(firstStep > 0);
    BOOST_TEST(view->getOffset().y == pos.y);
    pos = view->getOffset();
    video->tickCount_ += 16;
    gameDesktop->updateScrollMomentum();
    const int secondStep = pos.x - view->getOffset().x;
    BOOST_TEST(secondStep > 0);
    BOOST_TEST(secondStep <= firstStep);
    // Touching the map stops it without clicking
    WINDOWMANAGER.msgLeftDown(touch(startPos));
    WINDOWMANAGER.msgLeftUp(touch(startPos, false));
    WINDOWMANAGER.draw();
    BOOST_TEST(!WINDOWMANAGER.getTopMostWindow());
    pos = view->getOffset();
    video->tickCount_ += 16;
    gameDesktop->updateScrollMomentum();
    BOOST_TEST(view->getOffset() == pos);
}

BOOST_FIXTURE_TEST_CASE(TouchPinchZoom, TouchFixture)
{
    MouseCoords pinch(Position(300, 200));
    pinch.num_tfingers = 2;
    const auto mapPosAt = [this](Position viewPos) { return view->getOffset() + view->viewPosToMap(viewPos); };
    const Position mapPos = mapPosAt(pinch.pos);
    // Zoom in small steps, the map point between the fingers stays in place
    for(int i = 0; i < 20; i++)
        gameDesktop->msgWheelUp(pinch);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == std::pow(1 + TOUCH_ZOOM_INCREMENT, 20.f),
               boost::test_tools::tolerance(0.001f));
    Position diff = mapPosAt(pinch.pos) - mapPos;
    BOOST_TEST(std::abs(diff.x) + std::abs(diff.y) <= 4);
    for(int i = 0; i < 20; i++)
        gameDesktop->msgWheelDown(pinch);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == 1.f, boost::test_tools::tolerance(0.001f));
    diff = mapPosAt(pinch.pos) - mapPos;
    BOOST_TEST(std::abs(diff.x) + std::abs(diff.y) <= 4);
}

BOOST_FIXTURE_TEST_CASE(TouchPinchDragsMap, TouchFixture)
{
    // The map point under the center between the fingers stays under it while zooming and moving the center
    const auto pinch = [](Position center) {
        MouseCoords mc(center);
        mc.ldown = true;
        mc.num_tfingers = 2;
        return mc;
    };
    const auto mapPosAt = [this](Position viewPos) { return view->getOffset() + view->viewPosToMap(viewPos); };
    WINDOWMANAGER.msgLeftDown(touch(Position(280, 200)));
    // The second finger is not at the center
    WINDOWMANAGER.msgLeftDown(pinch(Position(320, 200)));
    // The first movement only remembers the center, so the map does not jump
    const Position start(300, 200);
    const Position mapPos = mapPosAt(start);
    DrawPoint offset = view->getOffset();
    WINDOWMANAGER.msgMouseMove(pinch(start));
    BOOST_TEST(view->getOffset() == offset);

    // Moving the center drags the map without zooming
    Position center = start + Position(30, -20);
    WINDOWMANAGER.msgMouseMove(pinch(center));
    BOOST_TEST(view->getOffset() == offset - DrawPoint(30, -20));
    BOOST_TEST(mapPosAt(center) == mapPos);

    // Zooming and moving at the same time
    for(int i = 0; i < 10; i++)
    {
        center += Position(5, 3);
        WINDOWMANAGER.msgMouseMove(pinch(center));
        gameDesktop->msgWheelUp(pinch(center));
        const Position diff = mapPosAt(center) - mapPos;
        BOOST_TEST(std::abs(diff.x) + std::abs(diff.y) <= 4);
    }
    BOOST_TEST(view->getCurrentTargetZoomFactor() > 1.f);

    // After lifting a finger and putting it back, the center does not jump
    WINDOWMANAGER.msgLeftUp(pinch(center));
    WINDOWMANAGER.msgLeftDown(pinch(center + Position(40, 0)));
    offset = view->getOffset();
    WINDOWMANAGER.msgMouseMove(pinch(center + Position(20, 0)));
    BOOST_TEST(view->getOffset() == offset);
}

BOOST_FIXTURE_TEST_CASE(NarrowViewKeepsBorders, TouchFixture)
{
    // A phone in portrait is narrower than the 640 pixels the borders can be built for: They are built for 640x480 and
    // not skipped, as drawing the game needs them
    BOOST_TEST(touch::getBorderBuildSize(Extent(400, 800)) == Extent(640, 800));
    BOOST_TEST(touch::getBorderBuildSize(Extent(900, 300)) == Extent(900, 480));
    BOOST_TEST(touch::getBorderBuildSize(Extent(900, 700)) == Extent(900, 700));
}

BOOST_FIXTURE_TEST_CASE(TouchMovesWindowInsteadOfCursor, TouchFixture)
{
    // Desktop: The cursor is moved to the default button
    video->numTfinger_ = 0;
    gameDesktop->showActionWindow(iwAction::Tabs{}, MapPoint(0, 1), DrawPoint(100, 100), false);
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(gameDesktop->actionwindow);
    BOOST_TEST(video->getMousePos() == gameDesktop->actionwindow->getPos() + DrawPoint(20, 75));
    gameDesktop->actionwindow->close();
    WINDOWMANAGER.draw();

    // Touch: The window is moved so the default button is under the finger
    video->numTfinger_ = 1;
    video->setMousePos(Position(100, 100));
    gameDesktop->showActionWindow(iwAction::Tabs{}, MapPoint(0, 1), DrawPoint(100, 100), false);
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(gameDesktop->actionwindow);
    BOOST_TEST(gameDesktop->actionwindow->getPos() == DrawPoint(100, 100) - DrawPoint(20, 75));
    BOOST_TEST(video->getMousePos() == Position(100, 100));
    // Closing it does not move the cursor back
    video->setMousePos(Position(110, 90));
    gameDesktop->actionwindow->close();
    BOOST_TEST(video->getMousePos() == Position(110, 90));
}

BOOST_FIXTURE_TEST_CASE(ThreeFingerHorizontalSwipeJumpsToLastPosition, TouchFixture)
{
    gameDesktop->msgKeyDown(KeyEvent(KeyType::Right));
    const DrawPoint firstOffset = view->getOffset();
    gameDesktop->msgKeyDown(KeyEvent('b'));
    const DrawPoint secondOffset = view->getOffset();
    BOOST_TEST_REQUIRE(firstOffset != secondOffset);

    // Swiping left with 3 fingers jumps back to the previous map position (like pressing B), without dragging the map
    // or opening the action window
    swipeThreeFingers(Position(300, 200), Position(-60, 10));
    BOOST_TEST(view->getOffset() == firstOffset);
    BOOST_TEST(!gameDesktop->actionwindow);

    // Swiping right with 3 fingers triggers the same action and jumps back to the second position
    swipeThreeFingers(Position(300, 200), Position(50, -5));
    BOOST_TEST(view->getOffset() == secondOffset);
    BOOST_TEST(!gameDesktop->actionwindow);
}

BOOST_FIXTURE_TEST_CASE(ThreeFingerVerticalOrShortSwipeDoesNotJump, TouchFixture)
{
    gameDesktop->msgKeyDown(KeyEvent(KeyType::Right));
    const DrawPoint firstOffset = view->getOffset();
    gameDesktop->msgKeyDown(KeyEvent('b'));
    const DrawPoint secondOffset = view->getOffset();
    BOOST_TEST_REQUIRE(firstOffset != secondOffset);

    // Up, down or a short horizontal movement with 3 fingers neither jumps nor scrolls the map
    for(const Position delta : {Position(0, -60), Position(0, 60), Position(-10, 0), Position(10, 0)})
    {
        swipeThreeFingers(Position(300, 200), delta);
        BOOST_TEST(view->getOffset() == secondOffset);
        BOOST_TEST(!gameDesktop->actionwindow);
    }
}

BOOST_FIXTURE_TEST_CASE(ThreeFingerSwipeWorksWithOpenWindow, TouchFixture)
{
    gameDesktop->msgKeyDown(KeyEvent(KeyType::Right));
    const DrawPoint firstOffset = view->getOffset();
    gameDesktop->msgKeyDown(KeyEvent('b'));
    const DrawPoint secondOffset = view->getOffset();
    BOOST_TEST_REQUIRE(firstOffset != secondOffset);

    gameDesktop->showActionWindow(iwAction::Tabs{}, MapPoint(0, 1), DrawPoint(300, 200), false);
    WINDOWMANAGER.draw();
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));
    BOOST_TEST_REQUIRE(gameDesktop->actionwindow);
    const DrawPoint wndPos = gameDesktop->actionwindow->getPos();
    const Position inside = Position(wndPos + DrawPoint(40, 20));

    // Swiping 3 fingers across the open window jumps to the last position without closing or moving the window
    swipeThreeFingers(inside, Position(-60, 0));
    BOOST_TEST(view->getOffset() == firstOffset);
    BOOST_TEST(!gameDesktop->actionwindow->shouldBeClosed());
    BOOST_TEST(gameDesktop->actionwindow->getPos() == wndPos);

    swipeThreeFingers(inside, Position(60, 0));
    BOOST_TEST(view->getOffset() == secondOffset);
    BOOST_TEST(!gameDesktop->actionwindow->shouldBeClosed());
    BOOST_TEST(gameDesktop->actionwindow->getPos() == wndPos);
}

BOOST_FIXTURE_TEST_CASE(TwoFingerDoubleTapOnEmptyFieldJumpsToLastPosition, TouchFixture)
{
    gameDesktop->msgKeyDown(KeyEvent(KeyType::Right));
    const DrawPoint firstOffset = view->getOffset();
    gameDesktop->msgKeyDown(KeyEvent('b'));
    const DrawPoint secondOffset = view->getOffset();
    BOOST_TEST_REQUIRE(firstOffset != secondOffset);

    const Position pos1(250, 200);
    const Position pos2(310, 210);
    // Single 2-finger tap does not jump and does not click the map
    tapTwoFingers(pos1, pos2);
    BOOST_TEST(view->getOffset() == secondOffset);
    BOOST_TEST(!gameDesktop->actionwindow);

    // Second 2-finger tap shortly after jumps back to the previous position
    video->tickCount_ += 150;
    tapTwoFingers(pos1 + Position(5, -5), pos2 + Position(5, -5));
    BOOST_TEST(view->getOffset() == firstOffset);
    BOOST_TEST(!gameDesktop->actionwindow);

    // A third tap right after does not trigger another jump by itself
    video->tickCount_ += 150;
    tapTwoFingers(pos1, pos2);
    BOOST_TEST(view->getOffset() == firstOffset);

    // A fourth tap pairs with the third and jumps back to the second position
    video->tickCount_ += 150;
    tapTwoFingers(pos1, pos2);
    BOOST_TEST(view->getOffset() == secondOffset);
}

BOOST_FIXTURE_TEST_CASE(TwoFingerSlowFarOrInterruptedDoubleTapDoesNotJump, TouchFixture)
{
    gameDesktop->msgKeyDown(KeyEvent(KeyType::Right));
    const DrawPoint firstOffset = view->getOffset();
    gameDesktop->msgKeyDown(KeyEvent('b'));
    const DrawPoint secondOffset = view->getOffset();
    BOOST_TEST_REQUIRE(firstOffset != secondOffset);

    const Position pos1(250, 200);
    const Position pos2(310, 200);

    // Too far apart
    tapTwoFingers(pos1, pos2);
    video->tickCount_ += 150;
    tapTwoFingers(pos1 + Position(120, 0), pos2 + Position(120, 0));
    BOOST_TEST(view->getOffset() == secondOffset);

    // Interrupted by a 1-finger tap (at another spot so actionwindow does not cover pos1)
    video->tickCount_ += 1000;
    tapTwoFingers(pos1, pos2);
    video->tickCount_ += 100;
    WINDOWMANAGER.msgLeftDown(touch(Position(50, 50), true, 1));
    video->tickCount_ += 40;
    WINDOWMANAGER.msgLeftUp(touch(Position(50, 50), false, 1));
    if(gameDesktop->actionwindow)
    {
        gameDesktop->actionwindow->close();
        WINDOWMANAGER.draw();
    }
    video->tickCount_ += 100;
    tapTwoFingers(pos1, pos2);
    BOOST_TEST(view->getOffset() == secondOffset);

    // Moving the second tap cancels it
    video->tickCount_ += 1000;
    tapTwoFingers(pos1, pos2);
    video->tickCount_ += 150;
    WINDOWMANAGER.msgLeftDown(touch(pos1, true, 1));
    WINDOWMANAGER.msgLeftDown(touch(pos2, true, 2));
    WINDOWMANAGER.msgMouseMove(touch((pos1 + pos2) / 2 + Position(40, 0), true, 2));
    video->tickCount_ += 60;
    WINDOWMANAGER.msgLeftUp(touch(pos1 + Position(40, 0), false, 2));
    WINDOWMANAGER.msgLeftUp(touch(pos2 + Position(40, 0), false, 1));
    BOOST_TEST(view->getOffset() == secondOffset);

    // Too slow between the two taps does not jump, but the second tap starts a new pair
    video->tickCount_ += 1000;
    tapTwoFingers(pos1, pos2);
    video->tickCount_ += DOUBLE_CLICK_INTERVAL + 50;
    tapTwoFingers(pos1, pos2);
    BOOST_TEST(view->getOffset() == secondOffset);
    video->tickCount_ += 150;
    tapTwoFingers(pos1, pos2);
    BOOST_TEST(view->getOffset() == firstOffset);
}

BOOST_FIXTURE_TEST_CASE(TwoFingerDoubleTapRespectsWindowsAndDock, TouchFixture)
{
    // A started game avoids re-queuing persistent windows onto the next desktop when dskGameInterface regains focus
    worldFixture.game->start(false);
    gameDesktop->msgKeyDown(KeyEvent(KeyType::Right));
    const DrawPoint firstOffset = view->getOffset();
    gameDesktop->msgKeyDown(KeyEvent('b'));
    const DrawPoint secondOffset = view->getOffset();
    BOOST_TEST_REQUIRE(firstOffset != secondOffset);

    // Double tap on a regular window: 1st tap closes it, 2nd tap on the now-empty field does not jump
    gameDesktop->showActionWindow(iwAction::Tabs{}, MapPoint(0, 1), DrawPoint(300, 200), false);
    WINDOWMANAGER.draw();
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));
    BOOST_TEST_REQUIRE(gameDesktop->actionwindow);
    const Position inside(gameDesktop->actionwindow->getPos() + DrawPoint(40, 20));
    tapTwoFingers(inside, inside + Position(20, 0));
    BOOST_TEST(gameDesktop->actionwindow->shouldBeClosed());
    WINDOWMANAGER.draw();
    BOOST_TEST(!gameDesktop->actionwindow);
    video->tickCount_ += 150;
    tapTwoFingers(inside, inside + Position(20, 0));
    BOOST_TEST(view->getOffset() == secondOffset);

    // Double tap on a pinned window neither closes it nor jumps
    gameDesktop->showActionWindow(iwAction::Tabs{}, MapPoint(0, 1), DrawPoint(300, 200), false);
    WINDOWMANAGER.draw();
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));
    BOOST_TEST_REQUIRE(gameDesktop->actionwindow);
    gameDesktop->actionwindow->setPinned(true);
    tapTwoFingers(inside, inside + Position(20, 0));
    video->tickCount_ += 150;
    tapTwoFingers(inside, inside + Position(20, 0));
    BOOST_TEST(!gameDesktop->actionwindow->shouldBeClosed());
    BOOST_TEST(view->getOffset() == secondOffset);

    // Double tap on the empty field next to the open pinned window jumps without closing the window
    const Position empty1(600, 100);
    const Position empty2(650, 100);
    BOOST_TEST_REQUIRE(!WINDOWMANAGER.findWindowAtPos(empty1));
    BOOST_TEST_REQUIRE(!WINDOWMANAGER.findWindowAtPos(empty2));
    tapTwoFingers(empty1, empty2);
    video->tickCount_ += 150;
    tapTwoFingers(empty1, empty2);
    BOOST_TEST(view->getOffset() == firstOffset);
    BOOST_TEST(!gameDesktop->actionwindow->shouldBeClosed());

    // Double tap on a dock button does not jump
    const auto buttons = getVisibleButtons(*gameDesktop);
    BOOST_TEST_REQUIRE(!buttons.empty());
    const Position onDock(buttons.front()->getDrawPos() + DrawPoint(10, 10));
    tapTwoFingers(onDock, onDock + Position(20, 0));
    video->tickCount_ += 150;
    tapTwoFingers(onDock, onDock + Position(20, 0));
    BOOST_TEST(view->getOffset() == firstOffset);
}

BOOST_FIXTURE_TEST_CASE(MapTapStaysAtIdleFramerateWhileScrollRaisesIt, TouchFixture)
{
    video->maxDisplayFramerate_ = 120;
    {
        rttr::test::LogAccessor logAcc;
        VIDEODRIVER.destroyScreen();
        VIDEODRIVER.createScreen(VideoMode(800, 600), DisplayMode::Windowed);
        logAcc.clearLog();
    }
    WINDOWMANAGER.switchTo(std::make_unique<dskGameInterfaceMock>(worldFixture.game));
    WINDOWMANAGER.draw();
    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    VIDEODRIVER.swapBuffers();
    BOOST_TEST_REQUIRE(video->displayFramerate_ == 60);

    // A tap with slight finger jitter stays at 60 Hz instead of pulsing 120 Hz
    MouseCoords mc(Position(400, 300));
    mc.ldown = true;
    mc.num_tfingers = 1;
    WINDOWMANAGER.msgLeftDown(mc);
    mc.pos = Position(402, 301);
    WINDOWMANAGER.msgMouseMove(mc);
    mc.ldown = false;
    mc.num_tfingers = 0;
    WINDOWMANAGER.msgLeftUp(mc);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 60);

    // Dragging past the scroll threshold starts scrolling the map at 120 Hz
    mc = MouseCoords(Position(400, 300));
    mc.ldown = true;
    mc.num_tfingers = 1;
    WINDOWMANAGER.msgLeftDown(mc);
    mc.pos = Position(400 + static_cast<int>(TOUCH_SCROLL_THRESHOLD) + 10, 300);
    WINDOWMANAGER.msgMouseMove(mc);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 120);

    mc.ldown = false;
    mc.num_tfingers = 0;
    WINDOWMANAGER.msgLeftUp(mc);
    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    WINDOWMANAGER.draw();
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 60);

    video->maxDisplayFramerate_ = 0;
    video->displayFramerate_ = 0;
    {
        rttr::test::LogAccessor logAcc;
        VIDEODRIVER.destroyScreen();
        VIDEODRIVER.createScreen(VideoMode(800, 600), DisplayMode::Windowed);
        logAcc.clearLog();
    }
}

BOOST_FIXTURE_TEST_CASE(TwoFingerTapOnMinimapClosesWithoutJumping, TouchFixture)
{
    KeyEvent openMap;
    openMap.kt = KeyType::Char;
    openMap.c = 'l';
    WINDOWMANAGER.msgKeyDown(openMap);
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));

    IngameWindow* minimapWnd = WINDOWMANAGER.getTopMostWindow();
    BOOST_TEST_REQUIRE(minimapWnd != nullptr);
    auto* minimap = minimapWnd->getCtrl<ctrlIngameMinimap>(0);
    BOOST_TEST_REQUIRE(minimap != nullptr);

    const Rect mapArea = minimap->getMapDrawArea();
    const Position tapPos1 = mapArea.getOrigin() + DrawPoint(mapArea.getSize().x / 4, mapArea.getSize().y / 4);
    const Position tapPos2 =
      mapArea.getOrigin() + DrawPoint(mapArea.getSize().x * 3 / 4, mapArea.getSize().y * 3 / 4);

    // A single-finger tap on the minimap defers the jump until release
    const Position initialOffset = view->getOffset();
    WINDOWMANAGER.msgLeftDown(touch(tapPos1, true, 1));
    BOOST_TEST(view->getOffset() == initialOffset);
    WINDOWMANAGER.msgLeftUp(touch(tapPos1, false, 1));
    const Position tappedOffset = view->getOffset();
    BOOST_TEST(tappedOffset != initialOffset);
    BOOST_TEST(!minimapWnd->shouldBeClosed());

    // Dragging a single finger past the scroll threshold pans the map immediately
    WINDOWMANAGER.msgLeftDown(touch(tapPos1, true, 1));
    BOOST_TEST(view->getOffset() == tappedOffset);
    WINDOWMANAGER.msgMouseMove(touch(tapPos2, true, 1));
    const Position draggedOffset = view->getOffset();
    BOOST_TEST(draggedOffset != tappedOffset);
    WINDOWMANAGER.msgLeftUp(touch(tapPos2, false, 1));
    BOOST_TEST(view->getOffset() == draggedOffset);

    // A mouse click still jumps immediately on mouse down
    MouseCoords mouseDown(tapPos1);
    mouseDown.ldown = true;
    mouseDown.num_tfingers = 0;
    WINDOWMANAGER.msgLeftDown(mouseDown);
    const Position mouseOffset = view->getOffset();
    BOOST_TEST(mouseOffset != draggedOffset);
    mouseDown.ldown = false;
    WINDOWMANAGER.msgLeftUp(mouseDown);

    // A two-finger tap starting on the minimap closes the window without jumping the map
    WINDOWMANAGER.msgLeftDown(touch(tapPos2, true, 1));
    WINDOWMANAGER.msgMouseMove(touch(tapPos2 + Position(2, 1), true, 1));
    BOOST_TEST(view->getOffset() == mouseOffset);
    WINDOWMANAGER.msgLeftDown(touch(tapPos1, true, 2));
    video->tickCount_ += 80;
    WINDOWMANAGER.msgLeftUp(touch(tapPos2, false, 2));
    WINDOWMANAGER.msgLeftUp(touch(tapPos1, false, 1));
    BOOST_TEST(minimapWnd->shouldBeClosed());
    BOOST_TEST(view->getOffset() == mouseOffset);
}

BOOST_AUTO_TEST_SUITE_END()
