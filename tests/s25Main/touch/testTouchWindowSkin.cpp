// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "RectOutput.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlTab.h"
#include "driver/MouseCoords.h"
#include "ingameWindows/IngameWindow.h"
#include "ingameWindows/iwAction.h"
#include "integration/GameInterfaceFixture.h"
#include "touch/TouchUi.h"
#include "touch/WindowSkin.h"
#include "touch/ZoomedImageButton.h"
#include "gameData/const_gui_ids.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <vector>

namespace {
/// The game of a touch device, in which windows get the skin
struct SkinFixture : GameInterfaceFixture
{
    touch::TouchDeviceOverride touchDevice{true};

    iwAction& showActionWindow()
    {
        gameDesktop->showActionWindow(iwAction::Tabs{}, MapPoint(0, 1), DrawPoint(100, 100), false);
        WINDOWMANAGER.draw();
        BOOST_TEST_REQUIRE(gameDesktop->actionwindow);
        return *gameDesktop->actionwindow;
    }
};

/// Whether two rectangles share pixels
bool overlap(const Rect& a, const Rect& b)
{
    return std::max(a.left, b.left) < std::min(a.right, b.right)
           && std::max(a.top, b.top) < std::min(a.bottom, b.bottom);
}

/// All controls shown on the page of a tab control, also in the tab controls inside of it
void collectPageControls(ctrlTab& tab, std::vector<Window*>& result)
{
    ctrlGroup* page = tab.getCurrentGroup();
    BOOST_TEST_REQUIRE(page);
    for(Window* ctrl : page->getCtrls<Window>())
    {
        if(auto* innerTab = dynamic_cast<ctrlTab*>(ctrl))
        {
            collectPageControls(*innerTab, result);
            continue;
        }
        result.push_back(ctrl);
    }
}

/// Every control of every page of the action window is inside of the content area, no two buttons overlap
void checkLayoutOfAllPages(iwAction& wnd, const DrawPoint& contentOffset)
{
    auto* tabs = wnd.getCtrl<ctrlTab>(0);
    BOOST_TEST_REQUIRE(tabs);
    for(unsigned short page = 0; page < 8; ++page)
    {
        tabs->setSelection(page, true);
        const unsigned currentTab = tabs->getCurrentTab();
        // The build tab has pages of its own for huts, houses and castles
        std::vector<unsigned short> innerPages = {0};
        auto* buildTab = currentTab == 1 ? tabs->getCurrentGroup()->getCtrl<ctrlTab>(1) : nullptr;
        if(buildTab)
            innerPages = {0, 1, 2};
        for(const unsigned short innerPage : innerPages)
        {
            if(buildTab)
                buildTab->setSelection(innerPage, true);
            const Rect content(wnd.getDrawPos() + contentOffset, wnd.getIwSize());
            std::vector<Window*> controls;
            collectPageControls(*tabs, controls);
            for(const Window* ctrl : controls)
            {
                BOOST_TEST_CONTEXT("tab " << currentTab << " page " << innerPage << " control " << ctrl->getID())
                {
                    const Rect rect = ctrl->getDrawRect();
                    BOOST_TEST(rect.left >= content.left);
                    BOOST_TEST(rect.top >= content.top);
                    BOOST_TEST(rect.right <= content.right);
                    BOOST_TEST(rect.bottom <= content.bottom);
                }
            }
            for(unsigned i = 0; i < controls.size(); ++i)
            {
                for(unsigned j = i + 1; j < controls.size(); ++j)
                {
                    if(!dynamic_cast<ctrlButton*>(controls[i]) || !dynamic_cast<ctrlButton*>(controls[j]))
                        continue;
                    BOOST_TEST_CONTEXT("tab " << currentTab << " page " << innerPage << " controls "
                                              << controls[i]->getID() << " and " << controls[j]->getID())
                    BOOST_TEST(!overlap(controls[i]->getDrawRect(), controls[j]->getDrawRect()));
                }
            }
        }
    }
}

/// The action window with the given tabs and parameters, as dskGameInterface creates it
iwAction& createActionWindow(SkinFixture& fixture, const iwAction::Tabs& tabs, const iwAction::Params& params)
{
    auto& wnd =
      WINDOWMANAGER.show(std::make_unique<iwAction>(*fixture.gameDesktop, const_cast<GameWorldView&>(*fixture.view),
                                                    tabs, MapPoint(0, 1), DrawPoint(300, 200), params, true),
                         true);
    // Not drawn: the dummy graphics of the tests have no icons of the buildings
    return wnd;
}
} // namespace

// The tests use the dummy graphics of the test environment: All of them have 1x1 pixels, so the frame of the classic
// window is 2 pixels wide and high (the real one 20 and 31)

BOOST_AUTO_TEST_SUITE(TouchWindowSkin)

BOOST_AUTO_TEST_CASE(ZoomLengthRoundsHalvesUp)
{
    constexpr float zoom = touch::skinZoom;
    BOOST_TEST(zoom == 1.5f);
    BOOST_TEST(touch::zoomLength(36, zoom) == 54u);
    BOOST_TEST(touch::zoomLength(45, zoom) == 68u); // 67.5
    BOOST_TEST(touch::zoomLength(32, zoom) == 48u);
    BOOST_TEST(touch::zoomLength(13, zoom) == 20u); // 19.5
    BOOST_TEST(touch::zoomLength(20, zoom) == 30u);
    BOOST_TEST(touch::zoomLength(223, zoom) == 335u); // 334.5
    BOOST_TEST(touch::zoomLength(0, zoom) == 0u);
}

BOOST_AUTO_TEST_CASE(NoZoomChangesNothing)
{
    for(unsigned length = 0; length < 400; ++length)
        BOOST_TEST_REQUIRE(touch::zoomLength(length, 1.f) == length);
}

BOOST_AUTO_TEST_CASE(TabsAndStripAddUp)
{
    constexpr float zoom = touch::skinZoom;
    // The strip below the symbols of the tabs reaches to the end of the buttons
    BOOST_TEST(touch::zoomLength(32, zoom) + touch::zoomLength(13, zoom) == touch::zoomLength(45, zoom));
    // Five cells and tabs next to each other fill the content
    BOOST_TEST(5 * touch::zoomLength(36, zoom) == touch::zoomLength(180, zoom));
    BOOST_TEST(touch::zoomLength(180, zoom) == 270u);
}

BOOST_AUTO_TEST_CASE(FrameStaysThin)
{
    const touch::SkinMetrics metrics = touch::getSkinMetrics();
    // Only the upper bar with its buttons is larger
    BOOST_TEST(metrics.titleHeight == 30u);
    BOOST_TEST(metrics.sideBorder == 10u);
    BOOST_TEST(metrics.bottomBar == 11u);
}

BOOST_AUTO_TEST_CASE(SkinWindowSizeZoomsOnlyTheContent)
{
    constexpr float zoom = touch::skinZoom;
    const Extent classicFrame(20, 31);
    // The action window: 200x254 pixels, 180 wide inside
    BOOST_TEST(touch::getSkinWindowSize(Extent(200, 254), classicFrame, zoom) == Extent(290, 376));
    // Its build tabs with one to four rows of buildings, 36 pixels each
    BOOST_TEST(touch::getSkinWindowSize(Extent(200, 1 * 36 + 150), classicFrame, zoom).y == 274u);
    BOOST_TEST(touch::getSkinWindowSize(Extent(200, 2 * 36 + 150), classicFrame, zoom).y == 328u);
    BOOST_TEST(touch::getSkinWindowSize(Extent(200, 3 * 36 + 150), classicFrame, zoom).y == 382u);
    BOOST_TEST(touch::getSkinWindowSize(Extent(200, 4 * 36 + 150), classicFrame, zoom).y == 436u);
    // With the zoom 1 only the frame is different: the upper bar is 10 pixels higher
    BOOST_TEST(touch::getSkinWindowSize(Extent(200, 254), classicFrame, 1.f) == Extent(200, 264));
}

BOOST_FIXTURE_TEST_CASE(ActionWindowGetsTheSkin, SkinFixture)
{
    iwAction& wnd = showActionWindow();
    BOOST_TEST(touch::hasSkin(wnd));
    BOOST_TEST(touch::getSkinZoom(wnd) == touch::skinZoom);
    // The content (198x252 without the frame of the classic window) is larger, the frame is 10, 30, 10 and 11
    BOOST_TEST(wnd.getSize() == Extent(10 + 297 + 10, 30 + 378 + 11));
    BOOST_TEST(wnd.getIwSize() == Extent(297, 378));
}

BOOST_FIXTURE_TEST_CASE(ButtonsOfTheTitleBarAreFingerSized, SkinFixture)
{
    iwAction& wnd = showActionWindow();
    const DrawPoint origin = wnd.getDrawPos();
    // Squares as high as the title bar (30), where the classic buttons have 16 pixels: The mouse hits them at the
    // far corner as well
    wnd.msgLeftDown(MouseCoords(origin + DrawPoint(27, 27)));
    wnd.msgLeftUp(MouseCoords(origin + DrawPoint(27, 27)));
    BOOST_TEST(wnd.shouldBeClosed());
    WINDOWMANAGER.draw();

    iwAction& other = showActionWindow();
    const DrawPoint otherOrigin = other.getDrawPos();
    // The title bar is the whole upper bar between the buttons, also in its lower part
    BOOST_TEST(other.msgLeftDown(MouseCoords(otherOrigin + DrawPoint(100, 27))));
    BOOST_TEST(!other.shouldBeClosed());
    other.msgLeftUp(MouseCoords(otherOrigin + DrawPoint(100, 27)));
    // The right button minimizes: only the upper and lower bar stay
    const int right = static_cast<int>(other.getSize().x) - 3;
    other.msgLeftDown(MouseCoords(otherOrigin + DrawPoint(right, 27)));
    other.msgLeftUp(MouseCoords(otherOrigin + DrawPoint(right, 27)));
    BOOST_TEST(other.isMinimized());
    BOOST_TEST(other.getSize().y == 30u + 11u);
}

BOOST_AUTO_TEST_CASE(SkinNeedsSpaceForTheTallestWindow)
{
    constexpr float zoom = touch::skinZoom;
    const Extent classicFrame(20, 31);
    // The action window with four rows of buildings (294 high) is 290x436 with the skin
    const auto fits = [&](const Extent& screen) {
        return touch::skinFitsOnScreen(Extent(200, 254), 4 * 36 + 150, classicFrame, zoom, screen);
    };
    // iPad Pro 11" in landscape and portrait
    BOOST_TEST(fits(Extent(1194, 834)));
    BOOST_TEST(fits(Extent(834, 1194)));
    BOOST_TEST(fits(Extent(290, 436)));
    BOOST_TEST(!fits(Extent(289, 436)));
    BOOST_TEST(!fits(Extent(290, 435)));
    BOOST_TEST(!fits(Extent(1194, 400)));
}

BOOST_FIXTURE_TEST_CASE(AllPagesOfTheActionWindowFitInTheSkin, SkinFixture)
{
    // Frame of the skin: 10 pixels left, 30 above
    const DrawPoint contentOffset(10, 30);
    for(const auto flagType : {iwAction::FlagType::Normal, iwAction::FlagType::WaterFlag, iwAction::FlagType::HQ,
                               iwAction::FlagType::Storehouse})
    {
        BOOST_TEST_CONTEXT("flag type " << static_cast<int>(flagType))
        {
            iwAction::Tabs tabs;
            tabs.flag = tabs.setflag = tabs.cutroad = tabs.watch = true;
            checkLayoutOfAllPages(createActionWindow(*this, tabs, flagType), contentOffset);
        }
    }
    for(const auto buildTabs : {iwAction::BuildTab::Hut, iwAction::BuildTab::House, iwAction::BuildTab::Castle,
                                iwAction::BuildTab::Mine, iwAction::BuildTab::Harbor})
    {
        BOOST_TEST_CONTEXT("build tabs " << static_cast<int>(buildTabs))
        {
            iwAction::Tabs tabs;
            tabs.build = tabs.setflag = tabs.watch = true;
            tabs.build_tabs = buildTabs;
            checkLayoutOfAllPages(createActionWindow(*this, tabs, iwAction::FlagType::Normal), contentOffset);
        }
    }
    for(const unsigned soldiers : {0u, 1u, 2u, 3u, 4u, 9u})
    {
        BOOST_TEST_CONTEXT(soldiers << " soldiers for the attack")
        {
            iwAction::Tabs tabs;
            tabs.attack = tabs.sea_attack = tabs.watch = true;
            checkLayoutOfAllPages(createActionWindow(*this, tabs, iwAction::SoldierCount(soldiers)), contentOffset);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(NoSkinOnDesktopComputers, SkinFixture)
{
    touch::TouchDeviceOverride mouseOnly(false);
    iwAction& wnd = showActionWindow();
    BOOST_TEST(!touch::hasSkin(wnd));
    BOOST_TEST(wnd.getSize() == Extent(200, 254));
}

BOOST_AUTO_TEST_CASE(ZoomValueRoundsHalvesUpAlsoBelowZero)
{
    constexpr float zoom = touch::skinZoom;
    BOOST_TEST(touch::zoomValue(3, zoom) == 5);   // 4.5
    BOOST_TEST(touch::zoomValue(-3, zoom) == -4); // -4.5
    BOOST_TEST(touch::zoomValue(0, zoom) == 0);
    BOOST_TEST(touch::zoomValue(7, 1.f) == 7);
}

BOOST_AUTO_TEST_CASE(ZoomedRectanglesThatTouchStillTouch)
{
    constexpr float zoom = touch::skinZoom;
    // Buttons of the main menu: 53 wide with 3 pixels between them
    const Rect first(12, 22, 53, 44);
    const Rect second(68, 22, 53, 44);
    const Rect zoomedFirst = touch::zoomRect(first, zoom);
    const Rect zoomedSecond = touch::zoomRect(second, zoom);
    BOOST_TEST(zoomedFirst.getSize() == Extent(80, 66)); // 79.5
    // The gap is not lost or doubled by rounding
    BOOST_TEST(zoomedSecond.left - zoomedFirst.right == 102 - 98);
    // Rectangles without a gap stay without one
    const Rect left(0, 0, 5, 5);
    const Rect right(5, 0, 5, 5);
    BOOST_TEST(touch::zoomRect(left, zoom).right == touch::zoomRect(right, zoom).left);
}

BOOST_FIXTURE_TEST_CASE(WindowBuiltWithClassicSizesIsConvertedWhenShown, SkinFixture)
{
    auto window =
      std::make_unique<IngameWindow>(CGI_MILITARY, DrawPoint(100, 100), Extent(200, 150), "Test window", nullptr);
    // Frame of the classic window with the dummy graphics: 2 pixels in both directions
    const Extent classicFrame = window->getSize() - window->getIwSize();
    BOOST_TEST(classicFrame == Extent(2, 2));
    const DrawPoint classicOrigin(classicFrame / 2);
    ctrlButton* button = window->addColorButton(1, DrawPoint(20, 30), Extent(60, 40), TextureColor::Grey, 0xFF00FF00);
    ctrlButton* imageButton = window->addImageButton(2, DrawPoint(100, 30), Extent(30, 30), TextureColor::Grey,
                                                     static_cast<ITexture*>(nullptr));
    // The window is built as the classic one: sizes, and the image of the button gets its zoom when shown
    BOOST_TEST(touch::hasSkin(*window));
    BOOST_TEST(window->getSize() == Extent(200, 150));
    BOOST_TEST(button->getPos() == DrawPoint(20, 30));
    BOOST_TEST(dynamic_cast<touch::ZoomedImageButton*>(imageButton));

    IngameWindow& shown = WINDOWMANAGER.show(std::move(window), true);
    BOOST_TEST(touch::hasSkin(shown));
    // The frame is thin, the content is larger: 2 * 10 + 1.5 * 198 wide, 30 + 11 + 1.5 * 148 high
    BOOST_TEST(shown.getSize() == touch::getSkinWindowSize(Extent(200, 150), classicFrame, touch::skinZoom));
    BOOST_TEST(shown.getSize() == Extent(317, 263));
    BOOST_TEST(shown.getIwSize() == Extent(297, 222));
    // The controls have the zoomed place in the content, not in the whole window
    const Rect expected = touch::zoomRect(Rect(DrawPoint(20, 30) - classicOrigin, Extent(60, 40)), touch::skinZoom);
    BOOST_TEST(button->getPos() == DrawPoint(10, 30) + expected.getOrigin());
    BOOST_TEST(button->getSize() == Extent(90, 60));
    // Drawing with the classic coordinates ends in the same place
    BOOST_TEST(touch::skinPos(shown, DrawPoint(20, 30)) == button->getPos());
    BOOST_TEST(touch::skinLength(shown, 60) == 90u);
    shown.close();
    WINDOWMANAGER.draw();
}

BOOST_AUTO_TEST_CASE(WindowThatDoesNotFitGetsASmallerZoom)
{
    const Extent classicFrame(20, 31);
    // iPad Pro 11" in portrait
    const Extent ipad(834, 1194);
    BOOST_TEST(touch::chooseSkinZoom(Extent(200, 150), classicFrame, ipad) == 1.5f);
    // 562 wide with 1.5: 20 + 1.5 * 542 = 833
    BOOST_TEST(touch::chooseSkinZoom(Extent(562, 400), classicFrame, ipad) == 1.5f);
    // Only as much smaller as needed, in steps of 0.05
    BOOST_TEST(touch::chooseSkinZoom(Extent(563, 400), classicFrame, ipad) == 1.45f);
    BOOST_TEST(touch::chooseSkinZoom(Extent(700, 400), classicFrame, ipad) == 1.15f);
    // iPhone 13 mini in portrait: the main menu (190 wide) and the action window (200) keep large controls
    const Extent iphone(375, 812);
    BOOST_TEST(touch::chooseSkinZoom(Extent(190, 286), classicFrame, iphone) == 1.5f);
    BOOST_TEST(touch::chooseSkinZoom(Extent(200, 254), classicFrame, iphone) == 1.5f);
    // Too high
    BOOST_TEST(touch::chooseSkinZoom(Extent(200, 1200), classicFrame, ipad) == 0.95f);
    // Whatever the size, the window fits with the zoom, or the zoom is the smallest one
    for(const Extent& screen : {iphone, ipad, Extent(1194, 834)})
    {
        for(unsigned width = 40; width < 1500; width += 37)
        {
            const Extent size(width, 300 + width / 3);
            const float zoom = touch::chooseSkinZoom(size, classicFrame, screen);
            BOOST_TEST_CONTEXT("width " << width << " zoom " << zoom)
            {
                BOOST_TEST(zoom <= touch::skinZoom);
                BOOST_TEST(zoom >= touch::minSkinZoom);
                if(zoom > touch::minSkinZoom)
                    BOOST_TEST(touch::skinFitsOnScreen(size, size.y, classicFrame, zoom, screen));
            }
        }
    }
    // Nothing fits: the smallest zoom, the window is moved onto the screen
    BOOST_TEST(touch::chooseSkinZoom(Extent(2000, 150), classicFrame, iphone) == touch::minSkinZoom);
}

BOOST_FIXTURE_TEST_CASE(EveryWindowOnATouchDeviceGetsTheSkin, SkinFixture)
{
    auto window =
      std::make_unique<IngameWindow>(CGI_MSGBOX, DrawPoint(0, 0), Extent(2000, 150), "Test window", nullptr);
    BOOST_TEST(touch::hasSkin(*window));
    IngameWindow& shown = WINDOWMANAGER.show(std::move(window), true);
    // Too wide for any zoom: the smallest zoom, the frame is the one of the skin. (The dummy graphics of the tests have
    // a frame of 2 pixels, so the content is 1998 x 148)
    BOOST_TEST(touch::hasSkin(shown));
    BOOST_TEST(touch::getSkinZoom(shown) == touch::minSkinZoom);
    BOOST_TEST(shown.getSize() == Extent(10 + 1499 + 10, 30 + 111 + 11));
    shown.close();
    WINDOWMANAGER.draw();
}

BOOST_FIXTURE_TEST_CASE(DebugWindowsKeepTheClassicFrame, SkinFixture)
{
    auto window =
      std::make_unique<IngameWindow>(CGI_AI_DEBUG, DrawPoint(0, 0), Extent(200, 150), "Test window", nullptr);
    BOOST_TEST(!touch::hasSkin(*window));
    IngameWindow& shown = WINDOWMANAGER.show(std::move(window), true);
    BOOST_TEST(!touch::hasSkin(shown));
    BOOST_TEST(shown.getSize() == Extent(200, 150));
    shown.close();
    WINDOWMANAGER.draw();
}

BOOST_FIXTURE_TEST_CASE(ControlsOfWindowsWithoutTheSkinAreOrdinary, SkinFixture)
{
    auto window =
      std::make_unique<IngameWindow>(CGI_AI_DEBUG, DrawPoint(100, 100), Extent(200, 150), "Test window", nullptr);
    ctrlButton* imageButton = window->addImageButton(2, DrawPoint(100, 30), Extent(30, 30), TextureColor::Grey,
                                                     static_cast<ITexture*>(nullptr));
    BOOST_TEST(!dynamic_cast<touch::ZoomedImageButton*>(imageButton));
    BOOST_TEST(dynamic_cast<ctrlImageButton*>(imageButton));
}

BOOST_AUTO_TEST_SUITE_END()
