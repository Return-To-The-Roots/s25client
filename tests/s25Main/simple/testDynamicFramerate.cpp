// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DynamicFramerate.h"
#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(DynamicFramerateSuite)

BOOST_AUTO_TEST_CASE(IdleAndHighRate)
{
    using namespace std::chrono;
    const DynamicFramerate::clock::time_point start{};
    DynamicFramerate framerate(120);
    BOOST_TEST(framerate.getMaxFramerate() == 120);
    // Without an idle rate always the maximum
    BOOST_TEST(framerate.getTargetFramerate(start) == 120);
    framerate.setIdleFramerate(30);
    BOOST_TEST(framerate.getTargetFramerate(start) == 30);
    framerate.setIdleFramerate(60);
    BOOST_TEST(framerate.getTargetFramerate(start) == 60);

    // Request keeps the maximum for the hold time
    framerate.requestHigh(start);
    BOOST_TEST(framerate.getTargetFramerate(start) == 120);
    BOOST_TEST(framerate.getTargetFramerate(start + DynamicFramerate::holdTime - milliseconds(1)) == 120);
    BOOST_TEST(framerate.getTargetFramerate(start + DynamicFramerate::holdTime) == 60);
    // Each request extends it
    framerate.requestHigh(start + milliseconds(200));
    BOOST_TEST(framerate.getTargetFramerate(start + milliseconds(300)) == 120);
    BOOST_TEST(framerate.getTargetFramerate(start + milliseconds(200) + DynamicFramerate::holdTime) == 60);
    // Changing the idle rate (e.g. switching to a menu) does not end the high rate
    framerate.requestHigh(start + seconds(1));
    framerate.setIdleFramerate(30);
    BOOST_TEST(framerate.getTargetFramerate(start + seconds(1)) == 120);
    BOOST_TEST(framerate.getTargetFramerate(start + seconds(2)) == 30);
}

BOOST_AUTO_TEST_CASE(IdleRateLimitedToMaximum)
{
    const DynamicFramerate::clock::time_point start{};
    // Display with 60 Hz: The game runs at 60, scrolling can't be faster
    DynamicFramerate framerate(60);
    framerate.setIdleFramerate(120);
    BOOST_TEST(framerate.getTargetFramerate(start) == 60);
    framerate.setIdleFramerate(30);
    BOOST_TEST(framerate.getTargetFramerate(start) == 30);
    framerate.requestHigh(start);
    BOOST_TEST(framerate.getTargetFramerate(start) == 60);
    framerate.setIdleFramerate(0);
    BOOST_TEST(framerate.getTargetFramerate(start + std::chrono::seconds(1)) == 1);
}

BOOST_AUTO_TEST_SUITE_END()
