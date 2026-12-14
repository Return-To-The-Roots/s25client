// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "driver/MouseCoords.h"
#include "touch/TouchUi.h"
#include <boost/test/unit_test.hpp>

namespace {
/// The last input came from a finger or from the mouse
struct InputFixture
{
    static void useFinger()
    {
        MouseCoords mc(Position(100, 100));
        mc.num_tfingers = 1;
        touch::updateInput(mc);
        touch::resetTooltipDelay();
        // Forget the tooltip of a tap of an earlier test: two touches in a row leave no control behind
        touch::onTooltipTouchDown();
        touch::onTooltipTouchDown();
        touch::consumeCancelledTappedTooltip();
    }
    static void useMouse(const Position& pos)
    {
        // Far away from the last touch, so it counts as mouse input
        touch::updateInput(MouseCoords(pos));
    }
    ~InputFixture() { useMouse(Position(5000, 5000)); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchTooltip, InputFixture)

BOOST_AUTO_TEST_CASE(TooltipIsCenteredAboveFinger)
{
    useFinger();
    DrawPoint pos(0, 0);
    BOOST_TEST_REQUIRE(touch::placeTooltip(Position(400, 300), Extent(100, 20), Extent(1000, 700), pos));
    // Centered above the finger, not covered by it
    BOOST_TEST(pos.x == 350);
    BOOST_TEST(pos.y + 20 < 300);
    BOOST_TEST(pos.y > 0);
}

BOOST_AUTO_TEST_CASE(TooltipStaysOnScreen)
{
    useFinger();
    DrawPoint pos(0, 0);
    const Extent screen(1000, 700);
    const Extent size(100, 20);
    BOOST_TEST_REQUIRE(touch::placeTooltip(Position(10, 300), size, screen, pos));
    BOOST_TEST(pos.x == 0);
    BOOST_TEST_REQUIRE(touch::placeTooltip(Position(995, 300), size, screen, pos));
    BOOST_TEST(pos.x == 900);
}

BOOST_AUTO_TEST_CASE(TooltipKeepsDistanceAboveFinger)
{
    useFinger();
    DrawPoint pos(0, 0);
    BOOST_TEST_REQUIRE(touch::placeTooltip(Position(400, 300), Extent(100, 20), Extent(1000, 700), pos));
    // The hand does not cover it: a good part of a finger above the touched point
    BOOST_TEST(300 - (pos.y + 20) >= 30);
}

BOOST_AUTO_TEST_CASE(TooltipGoesNextToFingerAtTopEdge)
{
    useFinger();
    DrawPoint pos(0, 0);
    const Extent screen(1000, 700);
    BOOST_TEST_REQUIRE(touch::placeTooltip(Position(400, 10), Extent(100, 20), screen, pos));
    // Not below the finger, where the hand is, but at the side, beyond the finger and on the screen
    BOOST_TEST(pos.x >= 400 + 30);
    BOOST_TEST(pos.y >= 0);
    BOOST_TEST(pos.y <= 10);
    // Close to the right edge: left of the finger
    BOOST_TEST_REQUIRE(touch::placeTooltip(Position(950, 10), Extent(100, 20), screen, pos));
    BOOST_TEST(pos.x + 100 <= 950 - 30);
    // A tall tooltip also stays on the screen
    BOOST_TEST_REQUIRE(touch::placeTooltip(Position(400, 10), Extent(100, 690), screen, pos));
    BOOST_TEST(pos.y >= 0);
    BOOST_TEST(pos.y + 690 <= 700);
}

BOOST_AUTO_TEST_CASE(WideTooltipAtTopEdgeFallsBackBelowFinger)
{
    useFinger();
    DrawPoint pos(0, 0);
    // Neither side of the finger has space for it
    BOOST_TEST_REQUIRE(touch::placeTooltip(Position(250, 10), Extent(400, 20), Extent(500, 700), pos));
    BOOST_TEST(pos.x >= 0);
    BOOST_TEST(pos.x + 400 <= 500);
    BOOST_TEST(pos.y > 10);
}

BOOST_AUTO_TEST_CASE(FingerShowsTooltipAfterDelay)
{
    useFinger();
    // A tap (up to 250 ms) must not make it flash
    BOOST_TEST(!touch::isTooltipDue(1000, 1000));
    BOOST_TEST(!touch::isTooltipDue(1000, 1250));
    // Held for a moment
    BOOST_TEST(touch::isTooltipDue(1000, 1400));
    BOOST_TEST(touch::isTooltipDue(1000, 3000));
}

BOOST_AUTO_TEST_CASE(NextControlShowsTooltipAtOnce)
{
    useFinger();
    BOOST_TEST(!touch::isTooltipDue(1000, 1100));
    BOOST_TEST(touch::isTooltipDue(1000, 1400));
    // The finger moves on to another control: Its tooltip does not wait again
    BOOST_TEST(touch::isTooltipDue(2000, 2000));
    // After lifting the finger it does
    touch::resetTooltipDelay();
    BOOST_TEST(!touch::isTooltipDue(3000, 3000));
}

BOOST_AUTO_TEST_CASE(ShowTooltipNowSkipsTheDelay)
{
    useFinger();
    BOOST_TEST(!touch::isTooltipDue(1000, 1000));
    // E.g. the value of a slider that is swiped
    touch::showTooltipNow();
    BOOST_TEST(touch::isTooltipDue(1000, 1000));
    touch::resetTooltipDelay();
    BOOST_TEST(!touch::isTooltipDue(1000, 1000));
}

BOOST_AUTO_TEST_CASE(MouseShowsTooltipAtOnce)
{
    useMouse(Position(4000, 4000));
    BOOST_TEST(touch::isTooltipDue(1000, 1000));
}

BOOST_AUTO_TEST_CASE(MouseKeepsTooltipNextToCursor)
{
    useMouse(Position(4000, 4000));
    DrawPoint pos(1, 2);
    BOOST_TEST(!touch::placeTooltip(Position(400, 300), Extent(100, 20), Extent(1000, 700), pos));
    BOOST_TEST(pos == DrawPoint(1, 2));
}

BOOST_AUTO_TEST_CASE(TappedTooltipStaysNextToItsControl)
{
    useFinger();
    const int dummy = 0;
    const Rect anchor(Position(300, 200), Extent(40, 40));
    BOOST_TEST_REQUIRE(touch::toggleTappedTooltip(&dummy, anchor, 100, 1000));
    DrawPoint pos(0, 0);
    // Just above the control like every tooltip, not where the finger was
    BOOST_TEST_REQUIRE(touch::placeTappedTooltip(&dummy, Extent(120, 30), Extent(1000, 700), pos));
    BOOST_TEST(pos.x == 300);
    BOOST_TEST(pos.y + 30 <= 200);
    BOOST_TEST(pos.y + 30 > 160);
    // At the top edge there is no space above: below the control
    const Rect high(Position(300, 10), Extent(40, 20));
    BOOST_TEST_REQUIRE(touch::toggleTappedTooltip(&dummy, high, 100, 1000));
    BOOST_TEST_REQUIRE(touch::placeTappedTooltip(&dummy, Extent(120, 30), Extent(1000, 700), pos));
    BOOST_TEST(pos.y >= 30);
    BOOST_TEST(pos.y + 30 <= 700);
    // Near the right edge it stays on the screen
    const Rect right(Position(980, 100), Extent(20, 20));
    BOOST_TEST_REQUIRE(touch::toggleTappedTooltip(&dummy, right, 100, 1000));
    BOOST_TEST_REQUIRE(touch::placeTappedTooltip(&dummy, Extent(120, 30), Extent(1000, 700), pos));
    BOOST_TEST(pos.x + 120 <= 1000);
    // Not for another control
    const int other = 0;
    BOOST_TEST(!touch::placeTappedTooltip(&other, Extent(120, 30), Extent(1000, 700), pos));
    touch::onTooltipTouchDown();
    touch::consumeCancelledTappedTooltip();
}

BOOST_AUTO_TEST_CASE(TappedTooltipStaysLongEnoughToRead)
{
    useFinger();
    const int dummy = 0;
    const Rect anchor(Position(0, 0), Extent(10, 10));
    // A short text stays at least a few seconds, a long one longer, within a limit
    BOOST_TEST_REQUIRE(touch::toggleTappedTooltip(&dummy, anchor, 10, 0));
    BOOST_TEST(!touch::isTooltipExpired(&dummy, 5000));
    BOOST_TEST(touch::isTooltipExpired(&dummy, 6000));
    BOOST_TEST_REQUIRE(touch::toggleTappedTooltip(&dummy, anchor, 150, 0));
    BOOST_TEST(!touch::isTooltipExpired(&dummy, 10000));
    BOOST_TEST(touch::isTooltipExpired(&dummy, 15000));
    BOOST_TEST_REQUIRE(touch::toggleTappedTooltip(&dummy, anchor, 5000, 0));
    BOOST_TEST(!touch::isTooltipExpired(&dummy, 19000));
    BOOST_TEST(touch::isTooltipExpired(&dummy, 20000));
    touch::onTooltipTouchDown();
    touch::consumeCancelledTappedTooltip();
}

BOOST_AUTO_TEST_CASE(NextTouchHidesTappedTooltipAtOnce)
{
    useFinger();
    const int dummy = 0;
    const Rect anchor(Position(0, 0), Extent(10, 10));
    BOOST_TEST_REQUIRE(touch::toggleTappedTooltip(&dummy, anchor, 20, 0));
    // The next touch asks the window manager to hide it once, so it does not jump to the new touch point
    touch::onTooltipTouchDown();
    BOOST_TEST(touch::consumeCancelledTappedTooltip());
    BOOST_TEST(!touch::consumeCancelledTappedTooltip());
    DrawPoint pos(0, 0);
    BOOST_TEST(!touch::placeTappedTooltip(&dummy, Extent(100, 20), Extent(1000, 700), pos));
    // A second tap on the same control hides its tooltip, a tap on it later shows it again
    BOOST_TEST(!touch::toggleTappedTooltip(&dummy, anchor, 20, 100));
    touch::onTooltipTouchDown();
    BOOST_TEST(touch::toggleTappedTooltip(&dummy, anchor, 20, 200));
    touch::onTooltipTouchDown();
    touch::consumeCancelledTappedTooltip();
}

BOOST_AUTO_TEST_SUITE_END()
