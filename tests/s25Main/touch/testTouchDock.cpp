// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// The lower bar (dock) of the game on all standard screen sizes: with the 4 buttons of single player and with the chat
// button of network games (5)

#include "Loader.h"
#include "PointOutput.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "integration/GameInterfaceFixture.h"
#include "layoutSizes.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "ogl/glArchivItem_Bitmap_RLE.h"
#include "touch/Dock.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include <libsiedler2/Archiv.h>
#include <libsiedler2/PixelBufferBGRA.h>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

namespace {
constexpr int minFingerSize = 40;
constexpr int largeZoomWidth = 56, largeZoomHeight = 48;

/// Screen size and insets are restored after the test
struct DockScreenBase : uiHelper::Fixture
{
    touch::TouchDeviceOverride touchDevice{true};
    const Extent oldSize = VIDEODRIVER.getRenderSize();
    const unsigned oldScale = VIDEODRIVER.getGuiScale().percent();
    const ScreenInsets oldInsets = uiHelper::getVideoDriver()->screenInsets_;

    /// The test files have a bar of 1x1, the real graphic of the original game is 236x40
    static void setBarImageSize(const unsigned width, const unsigned height)
    {
        auto bmp = std::make_unique<glArchivItem_Bitmap_RLE>();
        libsiedler2::PixelBufferBGRA buffer(width, height);
        bmp->create(buffer);
        LOADER.getArchive("resource").set(29, std::move(bmp));
    }
    DockScreenBase() { setBarImageSize(236, 40); }

    ~DockScreenBase()
    {
        setBarImageSize(1, 1);
        VIDEODRIVER.resizeScreen(VideoMode(oldSize.x, oldSize.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(oldScale);
        uiHelper::getVideoDriver()->screenInsets_ = oldInsets;
    }

    void setScreen(const Extent size, const ScreenInsets& insets)
    {
        uiHelper::getVideoDriver()->screenInsets_ = insets;
        VIDEODRIVER.resizeScreen(VideoMode(size.x, size.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(100);
    }
};

/// Network game (2 players): the dock has the chat button
struct DockNetworkFixture : DockScreenBase
{
    WorldFixture<CreateEmptyWorld, 2> worldFixture;
};
/// Single player game: only the 4 buttons of upstream
struct DockSingleFixture : DockScreenBase
{
    WorldFixture<CreateEmptyWorld, 1> worldFixture;
};

dskGameInterfaceMock& showGame(std::shared_ptr<Game> game)
{
    auto* desktop =
      static_cast<dskGameInterfaceMock*>(WINDOWMANAGER.switchTo(std::make_unique<dskGameInterfaceMock>(game)));
    WINDOWMANAGER.draw();
    return *desktop;
}

std::vector<const ctrlButton*> visibleButtons(const Window& wnd)
{
    std::vector<const ctrlButton*> result;
    for(const auto* button : wnd.getCtrls<ctrlButton>())
    {
        if(button->isVisible())
            result.push_back(button);
    }
    std::sort(result.begin(), result.end(),
              [](const ctrlButton* a, const ctrlButton* b) { return a->getDrawPos().x < b->getDrawPos().x; });
    return result;
}

/// Checks one dock: visible, all buttons in the safe area side by side without overlap, big enough for a finger and
/// not hit by touches that would otherwise go to the map. Returns the problems found (empty if none)
std::string checkDock(dskGameInterfaceMock& desktop, const unsigned expectedButtons)
{
    std::ostringstream problems;
    const auto buttons = visibleButtons(desktop);
    if(buttons.size() != expectedButtons)
    {
        problems << "expected " << expectedButtons << " buttons, found " << buttons.size() << "; ";
        return problems.str();
    }
    const Rect safe = touch::getSafeArea();
    for(unsigned i = 0; i < buttons.size(); i++)
    {
        const Rect rect = buttons[i]->getDrawRect();
        // The lower safe area is ignored on purpose: the dock sits at the very bottom
        if(rect.left < safe.left || rect.right > safe.right || rect.top < safe.top)
            problems << "button " << i << " outside of the safe area (" << rect.left << "," << rect.top << " - "
                     << rect.right << "," << rect.bottom << "); ";
        if(static_cast<int>(rect.getSize().y) < minFingerSize)
            problems << "button " << i << " lower than " << minFingerSize << " (" << rect.getSize().y << "); ";
        if(rect.top != buttons[0]->getDrawRect().top)
            problems << "button " << i << " not in one row; ";
        if(i > 0 && rect.left < buttons[i - 1]->getDrawRect().right)
            problems << "button " << i << " overlaps its left neighbor; ";
        // Touching the middle of the button does not touch the map
        const DrawPoint center = rect.getOrigin() + DrawPoint(rect.getSize() / 2u);
        if(desktop.msgLeftDown(MouseCoords(center)))
            problems << "touch in the middle of button " << i << " reaches the map; ";
    }
    return problems.str();
}

std::string describe(const layoutSizes::Size& size)
{
    std::ostringstream os;
    os << size.name << " " << size.x << "x" << size.y;
    return os.str();
}

/// All standard sizes, with and without insets
std::vector<layoutSizes::InsetCase> allCases()
{
    std::vector<layoutSizes::InsetCase> result;
    for(const auto& size : layoutSizes::sizes)
        result.push_back({size, ScreenInsets{}});
    result.insert(result.end(), layoutSizes::insetCases.begin(), layoutSizes::insetCases.end());
    return result;
}

Extent largeZoomSize()
{
    return Extent(largeZoomWidth, largeZoomHeight);
}
} // namespace

BOOST_AUTO_TEST_SUITE(TouchDock)

BOOST_FIXTURE_TEST_CASE(DockWithChatIsVisibleOnAllSizes, DockNetworkFixture)
{
    for(const auto& c : allCases())
    {
        setScreen(Extent(c.size.x, c.size.y), c.insets);
        auto& desktop = showGame(worldFixture.game);
        BOOST_TEST_CONTEXT(describe(c.size)) BOOST_TEST(checkDock(desktop, 5) == std::string());
    }
}

BOOST_FIXTURE_TEST_CASE(DockWithoutChatIsVisibleOnAllSizes, DockSingleFixture)
{
    for(const auto& c : allCases())
    {
        setScreen(Extent(c.size.x, c.size.y), c.insets);
        auto& desktop = showGame(worldFixture.game);
        BOOST_TEST_CONTEXT(describe(c.size)) BOOST_TEST(checkDock(desktop, 4) == std::string());
    }
}

BOOST_FIXTURE_TEST_CASE(DockFollowsTheScreenWhenItIsResizedOrRotated, DockNetworkFixture)
{
    setScreen(Extent(834, 1194), ScreenInsets{24, 0, 20, 0});
    auto& desktop = showGame(worldFixture.game);
    // Rotating and dragging the window to a narrow size and back: the same desktop keeps its dock all the time
    for(const auto& c : allCases())
    {
        setScreen(Extent(c.size.x, c.size.y), c.insets);
        WINDOWMANAGER.msgScreenResize(Extent(c.size.x, c.size.y));
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT(describe(c.size)) BOOST_TEST(checkDock(desktop, 5) == std::string());
    }
}

BOOST_FIXTURE_TEST_CASE(DockKeepsLargeSizeWhereThereIsRoom, DockNetworkFixture)
{
    // Wide enough for the bar of 5 buttons at 1.5 times the original (410 wide)
    const std::vector<layoutSizes::Size> wide = {{1194, 834, "iPad landscape"}, {834, 1194, "iPad portrait"},
                                                 {1194, 375, "flat 1194"},      {600, 375, "flat 600"},
                                                 {520, 700, "mid portrait"},    {1194, 1668, "iPad tall"}};
    for(const auto& size : wide)
    {
        setScreen(Extent(size.x, size.y), ScreenInsets{});
        auto& desktop = showGame(worldFixture.game);
        const auto buttons = visibleButtons(desktop);
        BOOST_TEST_REQUIRE(buttons.size() == 5u, describe(size));
        for(const auto* button : buttons)
            BOOST_TEST(button->getSize() == largeZoomSize(), describe(size));
    }
}

BOOST_FIXTURE_TEST_CASE(DockIsCenteredAndIgnoresTheHomeIndicator, DockNetworkFixture)
{
    setScreen(Extent(834, 1194), ScreenInsets{});
    auto buttons = visibleButtons(showGame(worldFixture.game));
    BOOST_TEST_REQUIRE(buttons.size() == 5u);
    const Rect first = buttons.front()->getDrawRect(), last = buttons.back()->getDrawRect();
    // Centered on the screen
    BOOST_TEST(static_cast<int>(834 - last.right) - first.left <= 1);
    BOOST_TEST(static_cast<int>(834 - last.right) - first.left >= -1);
    const int bottomWithoutInset = first.bottom;

    // The home indicator covers the lowest 20: the dock ignores it and stays at the very bottom
    setScreen(Extent(834, 1194), ScreenInsets{24, 0, 20, 0});
    buttons = visibleButtons(showGame(worldFixture.game));
    BOOST_TEST_REQUIRE(buttons.size() == 5u);
    BOOST_TEST(buttons.front()->getDrawRect().bottom == bottomWithoutInset);
}

BOOST_AUTO_TEST_CASE(DockLayoutStaysAtLargeZoomOnWideScreens)
{
    const Extent screen(1194, 834);
    const touch::DockLayout layout = touch::computeDockLayout(Rect(DrawPoint(0, 0), screen), screen, 5);
    BOOST_TEST(layout.zoom == 1.5f);
    BOOST_TEST(layout.buttonSize == largeZoomSize());
    // 5 buttons side by side with the stone ends left and right (66 each), centered
    BOOST_TEST(layout.bar.getSize() == Extent(66 + 5 * 56 + 66, 60));
    BOOST_TEST(layout.bar.left == (1194 - 412) / 2);
    BOOST_TEST(layout.buttons.getSize() == Extent(5 * 56, 48));
    BOOST_TEST(layout.buttons.left == layout.bar.left + 66);
    // At the lower edge of the screen
    BOOST_TEST(layout.bar.bottom == 834);
}

BOOST_AUTO_TEST_CASE(DockLayoutShrinksInStepsOnlyAsFarAsNeeded)
{
    float lastZoom = 1.5f;
    for(unsigned width = 700; width >= 250; width -= 5)
    {
        const Extent screen(width, 812);
        const touch::DockLayout layout = touch::computeDockLayout(Rect(DrawPoint(0, 0), screen), screen, 5);
        // The buttons are always on the screen, the whole bar too unless the zoom is at finger size, where parts of the
        // stone ends may be cut off. Never larger than before for a narrower screen
        BOOST_TEST_CONTEXT("width " << width)
        {
            BOOST_TEST(layout.buttons.left >= 0);
            BOOST_TEST(layout.buttons.right <= static_cast<int>(width));
            if(layout.buttonSize.y > 40u)
            {
                BOOST_TEST(layout.bar.left >= 0);
                BOOST_TEST(layout.bar.right <= static_cast<int>(width));
            }
            BOOST_TEST(layout.zoom <= lastZoom);
            BOOST_TEST(layout.zoom <= 1.5f);
            BOOST_TEST(layout.zoom >= 0.25f);
            // Buttons are as large as a finger needs where there is room for them
            if(width >= 300)
                BOOST_TEST(layout.buttonSize.y >= 40u);
        }
        lastZoom = layout.zoom;
    }
}

BOOST_AUTO_TEST_CASE(DockLayoutFitsTheNarrowestStandardScreenWithFingerSizedButtons)
{
    // iPhone 13 mini portrait with the 6 buttons at most
    for(unsigned numButtons : {4u, 5u, 6u})
    {
        const Extent screen(375, 812);
        const touch::DockLayout layout = touch::computeDockLayout(Rect(DrawPoint(0, 0), screen), screen, numButtons);
        BOOST_TEST_CONTEXT(numButtons << " buttons")
        {
            BOOST_TEST(layout.buttons.left >= 0);
            BOOST_TEST(layout.buttons.right <= 375);
            BOOST_TEST(layout.buttonSize.y >= 40u);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
