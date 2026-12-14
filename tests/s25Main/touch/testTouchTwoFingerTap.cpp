// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "WindowManager.h"
#include "controls/ctrlProgress.h"
#include "driver/MouseCoords.h"
#include "ingameWindows/IngameWindow.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include "gameData/const_gui_ids.h"
#include <boost/test/unit_test.hpp>

namespace {
/// A window with 2 fingers that are put on the screen and lifted again
struct TapFixture : uiHelper::Fixture
{
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    IngameWindow* wnd;
    Position inside1, inside2;

    TapFixture()
    {
        // Not a double click with the release of a previous test
        video->tickCount_ += 1000;
        WINDOWMANAGER.show(
          std::make_unique<IngameWindow>(CGI_MINIMAP, DrawPoint(100, 100), Extent(200, 150), "Test Window", nullptr));
        wnd = WINDOWMANAGER.getTopMostWindow();
        WINDOWMANAGER.draw();
        // The mouse is ignored right after showing a window until it is released
        WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));
        video->numTfinger_ = 1;
        inside1 = Position(wnd->getPos() + DrawPoint(60, 70));
        inside2 = Position(wnd->getPos() + DrawPoint(120, 90));
    }
    ~TapFixture()
    {
        video->numTfinger_ = 0;
        WINDOWMANAGER.closeNow(wnd);
    }

    static MouseCoords finger(const Position& pos, unsigned numFingers, bool down)
    {
        MouseCoords mc(pos);
        mc.ldown = down;
        mc.num_tfingers = numFingers;
        return mc;
    }
    void down(const Position& pos, unsigned numFingers) { WINDOWMANAGER.msgLeftDown(finger(pos, numFingers, true)); }
    /// numFingers is the count before lifting this finger
    void up(const Position& pos, unsigned numFingers) { WINDOWMANAGER.msgLeftUp(finger(pos, numFingers, false)); }
    /// Both fingers touch and leave the screen after the given time
    void tap(const Position& pos1, const Position& pos2, unsigned duration)
    {
        down(pos1, 1);
        down(pos2, 2);
        video->tickCount_ += duration;
        up(pos1, 2);
        up(pos2, 1);
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchTwoFingerTap, TapFixture)

BOOST_AUTO_TEST_CASE(TapOnWindowClosesIt)
{
    tap(inside1, inside2, 120);
    BOOST_TEST(wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(SlowTouchDoesNotClose)
{
    tap(inside1, inside2, 700);
    BOOST_TEST(!wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(MovingFingersDoesNotClose)
{
    down(inside1, 1);
    down(inside2, 2);
    // The center between the fingers moves
    const Position center = (inside1 + inside2) / 2;
    WINDOWMANAGER.msgMouseMove(finger(center + Position(4, 0), 2, true));
    BOOST_TEST(touch::inWindowGesture());
    WINDOWMANAGER.msgMouseMove(finger(center + Position(40, 0), 2, true));
    video->tickCount_ += 100;
    up(inside1, 2);
    up(inside2, 1);
    BOOST_TEST(!wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(ZoomDoesNotClose)
{
    down(inside1, 1);
    down(inside2, 2);
    for(int i = 0; i < 10; i++)
        WINDOWMANAGER.msgWheelUp(finger((inside1 + inside2) / 2, 2, true));
    video->tickCount_ += 100;
    up(inside1, 2);
    up(inside2, 1);
    BOOST_TEST(!wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(FewZoomStepsStillClose)
{
    // The fingers never land and leave at exactly the same distance
    down(inside1, 1);
    down(inside2, 2);
    for(int i = 0; i < 3; i++)
        WINDOWMANAGER.msgWheelDown(finger((inside1 + inside2) / 2, 2, true));
    video->tickCount_ += 100;
    up(inside1, 2);
    up(inside2, 1);
    BOOST_TEST(wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(FirstFingerMayRestForAWhile)
{
    // The second finger taps shortly, the first one was already on the screen
    down(inside1, 1);
    video->tickCount_ += 300;
    down(inside2, 2);
    video->tickCount_ += 100;
    up(inside1, 2);
    up(inside2, 1);
    BOOST_TEST(wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(RemainingFingerMayMoveALittleAfterTheOtherIsLifted)
{
    down(inside1, 1);
    down(inside2, 2);
    video->tickCount_ += 80;
    up(inside1, 2);
    // The finger that is left reports its own position, which is far from the center between both fingers
    WINDOWMANAGER.msgMouseMove(finger(inside2 + Position(4, 3), 1, true));
    video->tickCount_ += 40;
    up(inside2 + Position(4, 3), 1);
    BOOST_TEST(wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(RemainingFingerMovingFarDoesNotClose)
{
    down(inside1, 1);
    down(inside2, 2);
    up(inside1, 2);
    WINDOWMANAGER.msgMouseMove(finger(inside2 + Position(60, 0), 1, true));
    video->tickCount_ += 40;
    up(inside2, 1);
    BOOST_TEST(!wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(SmallMovementStillCloses)
{
    down(inside1, 1);
    down(inside2, 2);
    const Position center = (inside1 + inside2) / 2;
    WINDOWMANAGER.msgMouseMove(finger(center + Position(12, 5), 2, true));
    video->tickCount_ += 100;
    up(inside1, 2);
    up(inside2, 1);
    BOOST_TEST(wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(FingerOutsideDoesNotClose)
{
    tap(inside1, Position(900, 700), 100);
    BOOST_TEST(!wnd->shouldBeClosed());
    // Not in the window gesture afterwards either
    BOOST_TEST(!touch::inWindowGesture());
}

BOOST_AUTO_TEST_CASE(OneFingerDoesNotClose)
{
    down(inside1, 1);
    video->tickCount_ += 50;
    up(inside1, 1);
    BOOST_TEST(!wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(ThirdFingerDoesNotClose)
{
    down(inside1, 1);
    down(inside2, 2);
    down(inside1 + Position(10, 10), 3);
    video->tickCount_ += 100;
    up(inside1 + Position(10, 10), 3);
    up(inside1, 2);
    up(inside2, 1);
    BOOST_TEST(!wnd->shouldBeClosed());
}

BOOST_AUTO_TEST_CASE(PinnedWindowStaysOpen)
{
    wnd->setPinned(true);
    tap(inside1, inside2, 100);
    BOOST_TEST(!wnd->shouldBeClosed());
    wnd->setPinned(false);
}

BOOST_AUTO_TEST_CASE(GestureEndsWithLastFinger)
{
    tap(inside1, inside2, 100);
    BOOST_TEST(!touch::inWindowGesture());
}

BOOST_AUTO_TEST_CASE(TwoFingerTapOnSliderClosesWithoutChangingValue)
{
    const touch::TouchDeviceOverride touchDevice(true);
    auto* slider = wnd->addProgress(1, DrawPoint(10, 50), Extent(180, 40), TextureColor::Grey, 139, 138, 10, "");
    slider->setPosition(2);
    const DrawPoint barRight(wnd->getPos() + DrawPoint(130, 70));

    // A single-finger tap on the slider changes its value and keeps the window open
    down(barRight, 1);
    video->tickCount_ += 50;
    up(barRight, 1);
    BOOST_TEST(!wnd->shouldBeClosed());
    BOOST_TEST(slider->getPosition() > 2u);

    // A two-finger tap starting on the slider closes the window without moving the slider
    slider->setPosition(2);
    down(barRight, 1);
    WINDOWMANAGER.msgMouseMove(finger(barRight + Position(3, 1), 1, true));
    down(inside2, 2);
    video->tickCount_ += 80;
    up(barRight, 2);
    up(inside2, 1);
    BOOST_TEST(wnd->shouldBeClosed());
    BOOST_TEST(slider->getPosition() == 2u);
}

BOOST_AUTO_TEST_SUITE_END()
