// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "WindowManager.h"
#include "desktops/Desktop.h"
#include "drivers/VideoDriverWrapper.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include <boost/test/unit_test.hpp>
#include <ostream>

static std::ostream& operator<<(std::ostream& os, const VideoMode mode)
{
    return os << mode.width << "x" << mode.height;
}

namespace {
class TestDesktop : public Desktop
{
public:
    TestDesktop() : Desktop(nullptr) {}
};

/// Starts and ends every test with a known desktop size and GUI scale
struct ResizeFixture : uiHelper::Fixture
{
    ResizeFixture()
    {
        const touch::TouchDeviceOverride desktopDevice(false);
        VIDEODRIVER.resizeScreen(VideoMode(800, 600), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(100);
    }
    ~ResizeFixture()
    {
        const touch::TouchDeviceOverride desktopDevice(false);
        VIDEODRIVER.resizeScreen(VideoMode(800, 600), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(100);
    }
};
} // namespace

BOOST_AUTO_TEST_SUITE(TouchResize)

BOOST_FIXTURE_TEST_CASE(TouchDeviceUsesRealViewSize, ResizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    auto* desktop = WINDOWMANAGER.getCurrentDesktop();
    BOOST_TEST_REQUIRE(desktop);

    // A phone in portrait is narrower than the desktop minimum window size
    WINDOWMANAGER.msgScreenResize(Extent(375, 812));
    BOOST_TEST(desktop->getSize() == Extent(375, 812));

    // Rotating exchanges width and height; the desktop follows without a leftover minimum
    WINDOWMANAGER.msgScreenResize(Extent(812, 375));
    BOOST_TEST(desktop->getSize() == Extent(812, 375));

    WINDOWMANAGER.msgScreenResize(Extent(375, 812));
    BOOST_TEST(desktop->getSize() == Extent(375, 812));
}

BOOST_FIXTURE_TEST_CASE(DesktopKeepsMinimumViewSize, ResizeFixture)
{
    const touch::TouchDeviceOverride desktopDevice(false);
    auto* desktop = WINDOWMANAGER.getCurrentDesktop();
    BOOST_TEST_REQUIRE(desktop);

    WINDOWMANAGER.msgScreenResize(Extent(375, 812));
    BOOST_TEST(desktop->getSize() == Extent(800, 812));

    WINDOWMANAGER.msgScreenResize(Extent(812, 375));
    BOOST_TEST(desktop->getSize() == Extent(812, 600));
}

BOOST_FIXTURE_TEST_CASE(TouchDeviceReportsRealWindowSize, ResizeFixture)
{
    {
        // The desktop keeps the minimum window size
        const touch::TouchDeviceOverride desktopDevice(false);
        VIDEODRIVER.resizeScreen(VideoMode(375, 812), DisplayMode::Windowed);
        BOOST_TEST(VIDEODRIVER.getWindowSize() == VideoMode(800, 812));
        BOOST_TEST(VIDEODRIVER.getFramebufferSize() == Extent(800, 812));
    }

    // A touch device reports the real surface, which is the size of the viewport and scissor
    const touch::TouchDeviceOverride touchDevice(true);
    BOOST_TEST(VIDEODRIVER.getWindowSize() == VideoMode(375, 812));
    BOOST_TEST(VIDEODRIVER.getFramebufferSize() == Extent(375, 812));
}

BOOST_FIXTURE_TEST_CASE(NewDesktopCatchesUpMissedResize, ResizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);

    // Created for the current size, but shown only after the next resize
    auto* next = WINDOWMANAGER.switchTo(std::make_unique<TestDesktop>());
    BOOST_TEST_REQUIRE(next);
    BOOST_TEST(next->getSize() == Extent(800, 600));

    VIDEODRIVER.resizeScreen(VideoMode(812, 375), DisplayMode::Windowed);
    BOOST_TEST(WINDOWMANAGER.getCurrentDesktop()->getSize() == Extent(812, 375));
    BOOST_TEST(next->getSize() == Extent(800, 600));

    WINDOWMANAGER.draw();
    BOOST_TEST(WINDOWMANAGER.getCurrentDesktop() == next);
    BOOST_TEST(next->getSize() == Extent(812, 375));
}

BOOST_FIXTURE_TEST_CASE(AutoGuiScaleKeepsRecommendedPercentWhenRotating, ResizeFixture)
{
    auto* driver = uiHelper::getVideoDriver();
    driver->setGuiScalePercent(0);

    driver->setNewSize(VideoMode(375, 812), Extent(1080, 2338));
    BOOST_TEST(driver->getGuiScaleRange().recommendedPercent == 288u);
    BOOST_TEST(driver->getGuiScale().percent() == 288u);

    driver->setNewSize(VideoMode(812, 375), Extent(2338, 1080));
    BOOST_TEST(driver->getGuiScaleRange().recommendedPercent == 288u);
    BOOST_TEST(driver->getGuiScale().percent() == 288u);
}

BOOST_AUTO_TEST_SUITE_END()
