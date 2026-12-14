// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DynamicFramerate.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "PointOutput.h"
#include "RectOutput.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/Desktop.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "ingameWindows/iwAddonPresets.h"
#include "ingameWindows/iwAddons.h"
#include "ingameWindows/iwChat.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "touch/AddonsLayout.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include "rttr/test/LogAccessor.hpp"
#include <boost/test/unit_test.hpp>
#include <chrono>
#include <thread>

namespace {
using SmallWorldFixture = WorldFixture<CreateEmptyWorld, 1, 10, 10>;

MouseCoords makeLeftDown(const Position pos)
{
    MouseCoords mc(pos);
    mc.ldown = true;
    return mc;
}

/// Runs a test with a given view size and restores the size of the test screen
struct ScreenSizeFixture : uiHelper::Fixture
{
    const Extent oldSize = VIDEODRIVER.getRenderSize();
    const unsigned oldScale = VIDEODRIVER.getGuiScale().percent();
    const ScreenInsets oldInsets = uiHelper::getVideoDriver()->screenInsets_;
    ~ScreenSizeFixture()
    {
        VIDEODRIVER.resizeScreen(VideoMode(oldSize.x, oldSize.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(oldScale);
        uiHelper::getVideoDriver()->screenInsets_ = oldInsets;
    }

    void resizeScreen(const Extent size)
    {
        VIDEODRIVER.resizeScreen(VideoMode(size.x, size.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(100);
    }

    void setScreenInsets(const ScreenInsets insets) { uiHelper::getVideoDriver()->screenInsets_ = insets; }
};

/// The first visible line that has a checkbox
ctrlCheck* findVisibleCheck(Window& content)
{
    for(ctrlGroup* row : content.getCtrls<ctrlGroup>())
    {
        if(!row->isVisible())
            continue;
        const auto checks = row->getCtrls<ctrlCheck>();
        if(!checks.empty())
            return checks.front();
    }
    return nullptr;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchWindows, uiHelper::Fixture)

BOOST_AUTO_TEST_CASE(TouchButtonsAndDragging)
{
    SETTINGS.interface.enableWindowPinning = false;
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    WINDOWMANAGER.show(
      std::make_unique<IngameWindow>(CGI_MINIMAP, DrawPoint(100, 100), Extent(200, 150), "Test Window", nullptr));
    auto* wnd = WINDOWMANAGER.getTopMostWindow();
    WINDOWMANAGER.draw();
    // Slightly above and left of the close button, outside of the window
    const Position nearClose = wnd->getPos() - DrawPoint(6, 6);

    BOOST_TEST_CONTEXT("Mouse needs to hit the button exactly")
    {
        BOOST_TEST(WINDOWMANAGER.findWindowAtPos(nearClose) == nullptr);
        BOOST_TEST(!wnd->msgLeftDown(makeLeftDown(wnd->getPos() + DrawPoint(50, 50))));
    }

    video->numTfinger_ = 1;
    BOOST_TEST_CONTEXT("Finger may be next to the button")
    {
        BOOST_TEST(WINDOWMANAGER.findWindowAtPos(nearClose) == wnd);
        wnd->msgLeftDown(makeLeftDown(nearClose));
        wnd->msgLeftUp(MouseCoords(nearClose));
        BOOST_TEST(wnd->shouldBeClosed());
    }
    BOOST_TEST_CONTEXT("Finger may be above the title bar to move the window")
    {
        // The window was closed above, a new one
        WINDOWMANAGER.show(
          std::make_unique<IngameWindow>(CGI_MINIMAP, DrawPoint(100, 100), Extent(200, 150), "Test Window", nullptr));
        wnd = WINDOWMANAGER.getTopMostWindow();
        WINDOWMANAGER.draw();
        const DrawPoint oldPos = wnd->getPos();
        const Position aboveTitle = oldPos + DrawPoint(100, -6);
        BOOST_TEST(WINDOWMANAGER.findWindowAtPos(aboveTitle) == wnd);
        BOOST_TEST(wnd->msgLeftDown(makeLeftDown(aboveTitle)));
        MouseCoords move(aboveTitle + DrawPoint(-10, 20));
        move.ldown = true;
        wnd->msgMouseMove(move);
        wnd->msgLeftUp(MouseCoords(move.pos));
        BOOST_TEST(wnd->getPos() == oldPos + DrawPoint(-10, 20));
    }
    BOOST_TEST_CONTEXT("Window can only be moved by the title bar, not at a free place of the content")
    {
        const DrawPoint oldPos = wnd->getPos();
        const Position start = oldPos + DrawPoint(50, 50);
        BOOST_TEST(!wnd->msgLeftDown(makeLeftDown(start)));
        MouseCoords move(start + DrawPoint(20, 10));
        move.ldown = true;
        wnd->msgMouseMove(move);
        wnd->msgLeftUp(MouseCoords(move.pos));
        BOOST_TEST(wnd->getPos() == oldPos);
    }
    video->numTfinger_ = 0;
    WINDOWMANAGER.closeNow(wnd);
}

BOOST_AUTO_TEST_CASE(DoubleTapClosesOnlyOnTitleBar)
{
    SETTINGS.interface.enableWindowPinning = false;
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    video->tickCount_ += 1000;
    video->numTfinger_ = 1;
    auto& wnd = WINDOWMANAGER.show(
      std::make_unique<IngameWindow>(CGI_MINIMAP, DrawPoint(100, 100), Extent(200, 150), "Test Window", nullptr));
    auto* slider = wnd.addProgress(0, DrawPoint(20, 40), Extent(160, 26), TextureColor::Grey, 0, 0, 10);
    WINDOWMANAGER.draw();
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));

    const auto doubleTap = [&](const Position& pos) {
        for(int i = 0; i < 2; ++i)
        {
            video->tickCount_ += 20;
            MouseCoords down = makeLeftDown(pos);
            down.num_tfingers = 1;
            WINDOWMANAGER.msgLeftDown(down);
            video->tickCount_ += 20;
            MouseCoords up(pos);
            up.num_tfingers = 1;
            WINDOWMANAGER.msgLeftUp(up);
        }
    };

    BOOST_TEST_CONTEXT("Double-tap on the green content area does not close the window")
    {
        doubleTap(wnd.getPos() + DrawPoint(100, 110));
        BOOST_TEST(!wnd.shouldBeClosed());
    }
    BOOST_TEST_CONTEXT("Double-tap on a progress bar inside the window does not close it")
    {
        const DrawPoint sliderCenter = slider->getDrawRect().getOrigin() + DrawPoint(slider->getSize() / 2u);
        doubleTap(sliderCenter);
        BOOST_TEST(!wnd.shouldBeClosed());
    }
    BOOST_TEST_CONTEXT("Pressing in the content area and releasing on the title bar does not close it")
    {
        video->tickCount_ += 1000;
        const Position contentPos = wnd.getPos() + DrawPoint(100, 40);
        const Position titlePos = wnd.getPos() + DrawPoint(100, 8);
        MouseCoords firstDown = makeLeftDown(titlePos);
        firstDown.num_tfingers = 1;
        WINDOWMANAGER.msgLeftDown(firstDown);
        MouseCoords firstUp(titlePos);
        firstUp.num_tfingers = 1;
        WINDOWMANAGER.msgLeftUp(firstUp);

        video->tickCount_ += 20;
        MouseCoords secondDown = makeLeftDown(contentPos);
        secondDown.num_tfingers = 1;
        WINDOWMANAGER.msgLeftDown(secondDown);
        MouseCoords secondUp(titlePos);
        secondUp.num_tfingers = 1;
        WINDOWMANAGER.msgLeftUp(secondUp);
        BOOST_TEST(!wnd.shouldBeClosed());
    }
    BOOST_TEST_CONTEXT("Double-tap on the title bar closes the window")
    {
        video->tickCount_ += 1000;
        doubleTap(wnd.getPos() + DrawPoint(100, 8));
        BOOST_TEST(wnd.shouldBeClosed());
    }
    BOOST_TEST_CONTEXT("Double-tap on the title bar also closes a modal window")
    {
        WINDOWMANAGER.closeNow(&wnd);
        video->tickCount_ += 1000;
        auto& modal = WINDOWMANAGER.show(
          std::make_unique<IngameWindow>(CGI_MINIMAP, DrawPoint(100, 100), Extent(200, 150), "Modal", nullptr, true));
        WINDOWMANAGER.draw();
        doubleTap(modal.getPos() + DrawPoint(100, 8));
        BOOST_TEST(modal.shouldBeClosed());
        WINDOWMANAGER.closeNow(&modal);
    }
    BOOST_TEST_CONTEXT("Skinned window also closes only on its title bar, not on the content")
    {
        const touch::TouchDeviceOverride touchDevice(true);
        video->tickCount_ += 1000;
        auto& skinned = WINDOWMANAGER.show(
          std::make_unique<IngameWindow>(CGI_MILITARY, DrawPoint(100, 100), Extent(168, 330), "Military", nullptr));
        WINDOWMANAGER.draw();
        const int centerX = static_cast<int>(skinned.getSize().x / 2u);
        // Just below the 30-px title bar is content, not title bar
        doubleTap(skinned.getPos() + DrawPoint(centerX, 35));
        BOOST_TEST(!skinned.shouldBeClosed());
        video->tickCount_ += 1000;
        doubleTap(skinned.getPos() + DrawPoint(centerX, 15));
        BOOST_TEST(skinned.shouldBeClosed());
        WINDOWMANAGER.closeNow(&skinned);
    }

    video->numTfinger_ = 0;
}

BOOST_AUTO_TEST_CASE(TapOnTitleMovesWindowAtTopEdgeDown)
{
    SETTINGS.interface.enableWindowPinning = false;
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    video->tickCount_ += 1000;
    video->numTfinger_ = 1;
    WINDOWMANAGER.show(
      std::make_unique<IngameWindow>(CGI_MINIMAP, DrawPoint(100, 100), Extent(200, 150), "Test Window", nullptr));
    auto* wnd = WINDOWMANAGER.getTopMostWindow();
    WINDOWMANAGER.draw();
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));
    BOOST_TEST_CONTEXT("A tap on the title bar of a window in the middle does not move it")
    {
        const Position title = wnd->getPos() + DrawPoint(100, 8);
        MouseCoords mc = makeLeftDown(title);
        mc.num_tfingers = 1;
        touch::updateInput(mc);
        wnd->msgLeftDown(mc);
        mc.ldown = false;
        wnd->msgLeftUp(mc);
        BOOST_TEST(wnd->getPos() == DrawPoint(100, 100));
    }
    BOOST_TEST_CONTEXT("Dragging a window to the top edge leaves it there")
    {
        const Position title = wnd->getPos() + DrawPoint(100, 8);
        MouseCoords mc = makeLeftDown(title);
        mc.num_tfingers = 1;
        touch::updateInput(mc);
        wnd->msgLeftDown(mc);
        mc.pos = title + DrawPoint(0, -500);
        wnd->msgMouseMove(mc);
        mc.ldown = false;
        wnd->msgLeftUp(mc);
        BOOST_TEST(wnd->getPos().y == 0);
    }
    BOOST_TEST_CONTEXT("A tap on its title bar moves it down a little, so it can be grabbed again")
    {
        const Position title = wnd->getPos() + DrawPoint(100, 8);
        MouseCoords mc = makeLeftDown(title);
        mc.num_tfingers = 1;
        touch::updateInput(mc);
        wnd->msgLeftDown(mc);
        mc.ldown = false;
        wnd->msgLeftUp(mc);
        BOOST_TEST(wnd->getPos().y > 8);
        BOOST_TEST(wnd->getPos().y < 100);
        BOOST_TEST(wnd->getPos().x == 100);
    }
    video->numTfinger_ = 0;
    WINDOWMANAGER.closeNow(wnd);
}

BOOST_AUTO_TEST_CASE(TouchInputStaysAfterDesktopSwitch)
{
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    WINDOWMANAGER.switchTo(std::make_unique<Desktop>(nullptr));
    WINDOWMANAGER.draw();
    // Tap with a finger
    MouseCoords mc(100, 100);
    mc.ldown = true;
    mc.num_tfingers = 1;
    WINDOWMANAGER.msgLeftDown(mc);
    mc.ldown = false;
    WINDOWMANAGER.msgLeftUp(mc);
    BOOST_TEST(touch::isTouchInput());
    // The stored cursor position is somewhere else, e.g. after the GUI scale changed. The dummy mouse move of the
    // desktop switch is no mouse input
    video->setMousePos(Position(300, 200));
    WINDOWMANAGER.switchTo(std::make_unique<Desktop>(nullptr));
    WINDOWMANAGER.draw();
    BOOST_TEST(touch::isTouchInput());
    // The driver moves the cursor to the same screen position in the new GUI coordinates when the GUI scale changes:
    // no mouse input either. Tap first, the driver also stores this as the cursor position
    video->setMousePos(Position(100, 100));
    mc.ldown = true;
    WINDOWMANAGER.msgLeftDown(mc);
    mc.ldown = false;
    WINDOWMANAGER.msgLeftUp(mc);
    const unsigned oldGuiScale = VIDEODRIVER.getGuiScale().percent();
    VIDEODRIVER.setGuiScalePercent(oldGuiScale * 2);
    BOOST_TEST(VIDEODRIVER.getMousePos() == Position(50, 50));
    BOOST_TEST(touch::isTouchInput());
    VIDEODRIVER.setGuiScalePercent(oldGuiScale);
    BOOST_TEST(touch::isTouchInput());
    // A real mouse movement switches to mouse input
    WINDOWMANAGER.msgMouseMove(MouseCoords(310, 210));
    BOOST_TEST(!touch::isTouchInput());
    BOOST_TEST(!touch::hidesCursor());
    // Clicking with a real mouse keeps the cursor visible
    MouseCoords mouseClick(310, 210);
    mouseClick.ldown = true;
    WINDOWMANAGER.msgLeftDown(mouseClick);
    BOOST_TEST(!touch::isTouchInput());
    BOOST_TEST(!touch::hidesCursor());
    mouseClick.ldown = false;
    WINDOWMANAGER.msgLeftUp(mouseClick);
    BOOST_TEST(!touch::isTouchInput());
    BOOST_TEST(!touch::hidesCursor());
    // Touching again hides the cursor immediately
    MouseCoords fingerTap(310, 210);
    fingerTap.ldown = true;
    fingerTap.num_tfingers = 1;
    WINDOWMANAGER.msgLeftDown(fingerTap);
    fingerTap.ldown = false;
    WINDOWMANAGER.msgLeftUp(fingerTap);
    BOOST_TEST(touch::isTouchInput());
    BOOST_TEST(touch::hidesCursor());
    // Even a mouse click at the exact last touch position switches back to mouse input
    mouseClick.ldown = true;
    WINDOWMANAGER.msgLeftDown(mouseClick);
    BOOST_TEST(!touch::isTouchInput());
    BOOST_TEST(!touch::hidesCursor());
    mouseClick.ldown = false;
    WINDOWMANAGER.msgLeftUp(mouseClick);
    BOOST_TEST(!touch::isTouchInput());
}

BOOST_AUTO_TEST_CASE(AddonWindowTouchScroll)
{
    GlobalGameSettings ggs;
    auto& wnd = static_cast<iwAddons&>(WINDOWMANAGER.show(std::make_unique<iwAddons>(ggs, nullptr)));
    WINDOWMANAGER.draw();
    auto* panel = wnd.getCtrls<touch::ScrollPanel>().at(0);
    auto& scrollbar = panel->getScrollBar();
    BOOST_TEST_REQUIRE(scrollbar.getScrollPos() == 0u);
    BOOST_TEST_REQUIRE(panel->getContentHeight() > panel->getSize().y);
    // The mouse is ignored right after showing a window until it is released
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));
    // Drag with a finger on a free place of the list (addon name, not the info button or option) by 3 lines upwards
    const unsigned lineHeight = touch::getAddonsMetrics().lineHeight;
    MouseCoords mc(panel->getDrawPos() + DrawPoint(150, 100));
    mc.num_tfingers = 1;
    mc.ldown = true;
    WINDOWMANAGER.msgLeftDown(mc);
    // The first movement leaves the touch slop, from then on the content follows the finger
    mc.pos.y -= 20;
    WINDOWMANAGER.msgMouseMove(mc);
    mc.pos.y -= 3 * static_cast<int>(lineHeight);
    WINDOWMANAGER.msgMouseMove(mc);
    mc.ldown = false;
    WINDOWMANAGER.msgLeftUp(mc);
    BOOST_TEST(panel->getScrollOffset() == 3 * lineHeight);
    BOOST_TEST(scrollbar.getScrollPos() == 3 * lineHeight);
    WINDOWMANAGER.closeNow(&wnd);
}

BOOST_AUTO_TEST_CASE(AddonWindowSecondSwipeStopsFlingAndScrolls)
{
    GlobalGameSettings ggs;
    auto& wnd = static_cast<iwAddons&>(WINDOWMANAGER.show(std::make_unique<iwAddons>(ggs, nullptr)));
    WINDOWMANAGER.draw();
    auto* panel = wnd.getCtrls<touch::ScrollPanel>().at(0);
    auto* video = uiHelper::getVideoDriver();
    BOOST_TEST_REQUIRE(panel->getContentHeight() > panel->getSize().y);
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));

    // A fast swipe starts a fling
    const Position start = panel->getDrawPos() + DrawPoint(150, 100);
    video->tickCount_ += 100;
    MouseCoords mc(start);
    mc.num_tfingers = 1;
    mc.ldown = true;
    panel->msgLeftDown(mc);
    video->tickCount_ += 16;
    mc.pos.y -= 20;
    panel->msgMouseMove(mc);
    video->tickCount_ += 16;
    mc.pos.y -= 40;
    panel->msgMouseMove(mc);
    video->tickCount_ += 16;
    panel->msgLeftUp(MouseCoords(mc.pos));
    BOOST_TEST(panel->getScrollOffset() >= 40u);

    // Let the fling run for one frame
    video->tickCount_ += 16;
    panel->draw();
    const unsigned offsetDuringFling = panel->getScrollOffset();
    BOOST_TEST(offsetDuringFling > 40u);

    // Touching again immediately stops the fling and still scrolls with the finger
    MouseCoords second(start);
    second.num_tfingers = 1;
    second.ldown = true;
    panel->msgLeftDown(second);
    video->tickCount_ += 16;
    MouseCoords secondMove = second;
    secondMove.pos.y -= 20;
    panel->msgMouseMove(secondMove);
    BOOST_TEST(panel->getScrollOffset() == offsetDuringFling);
    video->tickCount_ += 16;
    secondMove.pos.y -= 30;
    panel->msgMouseMove(secondMove);
    BOOST_TEST(panel->getScrollOffset() == offsetDuringFling + 30u);
    panel->msgLeftUp(MouseCoords(secondMove.pos));

    WINDOWMANAGER.closeNow(&wnd);
}

BOOST_AUTO_TEST_CASE(AddonScrollBarCanBeGrabbedWithFinger)
{
    GlobalGameSettings ggs;
    auto& wnd = static_cast<iwAddons&>(WINDOWMANAGER.show(std::make_unique<iwAddons>(ggs, nullptr)));
    WINDOWMANAGER.draw();
    auto* panel = wnd.getCtrls<touch::ScrollPanel>().at(0);
    auto& scrollbar = panel->getScrollBar();
    BOOST_TEST_REQUIRE(scrollbar.isVisible());
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));

    const DrawPoint barPos = scrollbar.getDrawPos();
    const int buttonHeight = static_cast<int>(touch::getAddonsMetrics().controlHeight);
    const int trackTop = barPos.y + buttonHeight;
    const int trackHeight = static_cast<int>(scrollbar.getSize().y) - 2 * buttonHeight;
    BOOST_TEST_REQUIRE(trackHeight > 0);
    // Two pixels left of the bar (in the gap of the margin): only the larger touch area reaches this point
    const Position tapPos(barPos.x - 2, trackTop + trackHeight / 2);
    MouseCoords mc(tapPos);
    mc.num_tfingers = 1;
    mc.ldown = true;
    panel->msgLeftDown(mc);

    // The tap puts the slider under the finger instead of jumping by half a slider
    const unsigned tappedPos = scrollbar.getScrollPos();
    BOOST_TEST(tappedPos > 0u);
    BOOST_TEST(panel->getScrollOffset() == tappedPos);

    // The finger keeps dragging the slider (down means later content)
    MouseCoords move = mc;
    move.pos.y += 30;
    panel->msgMouseMove(move);
    BOOST_TEST(scrollbar.getScrollPos() > tappedPos);
    BOOST_TEST(panel->getScrollOffset() == scrollbar.getScrollPos());
    panel->msgLeftUp(MouseCoords(move.pos));

    // Releasing the finger ends the drag
    const unsigned releasedPos = scrollbar.getScrollPos();
    uiHelper::getVideoDriver()->tickCount_ += 100;
    panel->draw();
    BOOST_TEST(scrollbar.getScrollPos() == releasedPos);

    WINDOWMANAGER.closeNow(&wnd);
}

BOOST_FIXTURE_TEST_CASE(AddonWindowFitsSmallScreenAndRotates, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    resizeScreen(Extent(375, 812));
    GlobalGameSettings ggs;
    auto& wnd = static_cast<iwAddons&>(WINDOWMANAGER.show(std::make_unique<iwAddons>(ggs, nullptr)));
    WINDOWMANAGER.draw();

    touch::AddonsMetrics metrics = touch::getAddonsMetrics();
    BOOST_TEST_REQUIRE(metrics.compactRows);
    // The window covers the screen without a frame and shows its title as a heading
    BOOST_TEST(touch::isFullScreenWindow(wnd));
    BOOST_TEST(wnd.getSize() == Extent(375, 812));
    BOOST_TEST(wnd.getPos() == DrawPoint(0, 0));
    BOOST_TEST(wnd.getCtrl<ctrlText>(0)->isVisible() == false);
    BOOST_TEST(metrics.showTitle);
    auto* panel = wnd.getCtrls<touch::ScrollPanel>().at(0);
    BOOST_TEST(panel->getPos() == metrics.listPos);
    BOOST_TEST(panel->getSize() == metrics.listSize);

    // Two rows of categories and two rows of footer buttons
    auto* optiongroup = wnd.getCtrls<ctrlOptionGroup>().at(0);
    BOOST_TEST(optiongroup->getButton(static_cast<unsigned>(AddonGroup::GamePlay))->getPos().y
               > optiongroup->getButton(static_cast<unsigned>(AddonGroup::All))->getPos().y);
    const auto footerButtons = wnd.getCtrls<ctrlButton>();
    BOOST_TEST_REQUIRE(footerButtons.size() == 5u);
    BOOST_TEST(footerButtons[0]->getPos().y != footerButtons[2]->getPos().y);

    // The compact line puts the name above the value and the info button
    ctrlGroup* row = nullptr;
    for(ctrlGroup* candidate : panel->content().getCtrls<ctrlGroup>())
    {
        if(candidate->isVisible())
        {
            row = candidate;
            break;
        }
    }
    BOOST_TEST_REQUIRE(row);
    BOOST_TEST(row->getSize() == Extent(metrics.rowWidth, metrics.lineHeight));
    Window* name = row->getCtrl<Window>(0);
    Window* info = row->getCtrl<Window>(1);
    Window* value = row->getCtrl<Window>(2);
    Window* lock = row->getCtrl<Window>(3);
    BOOST_TEST_REQUIRE(name);
    BOOST_TEST_REQUIRE(info);
    BOOST_TEST_REQUIRE(value);
    BOOST_TEST(name->getBoundaryRect().bottom <= value->getDrawRect().top);
    // The name is right above its value, so both read as one item
    BOOST_TEST(value->getDrawRect().top - name->getBoundaryRect().bottom <= 6);
    // The info button is on the left like in a wide line, the value right of it
    BOOST_TEST(info->getDrawRect().right <= value->getDrawRect().left);
    BOOST_TEST(info->getDrawRect().left == name->getDrawRect().left);
    BOOST_TEST(value->getDrawRect().right <= row->getDrawRect().right);
    // The value fills the space right of the info button, with only a small gap
    BOOST_TEST(value->getDrawRect().left - info->getDrawRect().right == 8);
    BOOST_TEST((lock ? lock : value)->getDrawRect().right <= row->getDrawRect().right);

    // Rotating keeps the window on the whole lower screen with one row of categories and footer buttons
    resizeScreen(Extent(812, 375));
    metrics = touch::getAddonsMetrics();
    BOOST_TEST(!metrics.compactRows);
    BOOST_TEST(!metrics.showTitle);
    BOOST_TEST(wnd.getSize() == Extent(812, 375));
    BOOST_TEST(wnd.getPos() == DrawPoint(0, 0));
    BOOST_TEST(panel->getSize() == metrics.listSize);
    BOOST_TEST(optiongroup->getButton(static_cast<unsigned>(AddonGroup::GamePlay))->getPos().y
               == optiongroup->getButton(static_cast<unsigned>(AddonGroup::All))->getPos().y);
    const auto footerButtonsRotated = wnd.getCtrls<ctrlButton>();
    BOOST_TEST_REQUIRE(footerButtonsRotated.size() == 5u);
    for(const ctrlButton* button : footerButtonsRotated)
        BOOST_TEST(button->getPos().y == footerButtonsRotated[0]->getPos().y);

    WINDOWMANAGER.closeNow(&wnd);
}

BOOST_FIXTURE_TEST_CASE(AddonWindowKeepsControlsOutOfScreenInsets, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    setScreenInsets(ScreenInsets{47, 0, 34, 0});
    resizeScreen(Extent(375, 812));
    GlobalGameSettings ggs;
    auto& wnd = static_cast<iwAddons&>(WINDOWMANAGER.show(std::make_unique<iwAddons>(ggs, nullptr)));
    WINDOWMANAGER.draw();

    // The window covers the whole screen, but no control is under the Dynamic Island or the home indicator
    BOOST_TEST(wnd.getPos() == DrawPoint(0, 0));
    BOOST_TEST(wnd.getSize() == Extent(375, 812));
    for(const ctrlButton* button : wnd.getCtrls<ctrlButton>())
    {
        BOOST_TEST(button->getDrawRect().top >= 47);
        BOOST_TEST(button->getDrawRect().bottom <= 778);
    }
    auto* panel = wnd.getCtrls<touch::ScrollPanel>().at(0);
    BOOST_TEST(panel->getDrawRect().top >= 47);
    BOOST_TEST(panel->getDrawRect().bottom <= 778);

    // In landscape the notch is left
    setScreenInsets(ScreenInsets{0, 50, 21, 50});
    resizeScreen(Extent(812, 375));
    BOOST_TEST(wnd.getPos() == DrawPoint(0, 0));
    BOOST_TEST(wnd.getSize() == Extent(812, 375));
    BOOST_TEST(panel->getDrawRect().left >= 50);
    BOOST_TEST(panel->getDrawRect().right <= 762);
    for(const ctrlButton* button : wnd.getCtrls<ctrlButton>())
    {
        BOOST_TEST(button->getDrawRect().left >= 50);
        BOOST_TEST(button->getDrawRect().right <= 762);
        BOOST_TEST(button->getDrawRect().bottom <= 354);
    }

    // The top of the screen is no title bar: it does not move the window
    MouseCoords mc(DrawPoint(200, 5));
    mc.ldown = true;
    mc.num_tfingers = 1;
    wnd.msgLeftDown(mc);
    mc.pos = DrawPoint(260, 80);
    wnd.msgMouseMove(mc);
    mc.ldown = false;
    wnd.msgLeftUp(mc);
    BOOST_TEST(wnd.getPos() == DrawPoint(0, 0));

    WINDOWMANAGER.closeNow(&wnd);
}

BOOST_FIXTURE_TEST_CASE(AddonTapChangesValueAndDragOnlyScrolls, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    resizeScreen(Extent(375, 812));
    GlobalGameSettings ggs;
    auto& wnd =
      static_cast<iwAddons&>(WINDOWMANAGER.show(std::make_unique<iwAddons>(ggs, nullptr, AddonChangeAllowed::All)));
    WINDOWMANAGER.draw();
    auto* panel = wnd.getCtrls<touch::ScrollPanel>().at(0);
    ctrlCheck* check = findVisibleCheck(panel->content());
    BOOST_TEST_REQUIRE(check);
    const bool oldState = check->isChecked();
    const DrawPoint center =
      check->getDrawRect().getOrigin() + DrawPoint(check->getSize().x / 2, check->getSize().y / 2);

    // A tap belongs to the value control
    MouseCoords mc(center);
    mc.ldown = true;
    mc.num_tfingers = 1;
    panel->msgLeftDown(mc);
    MouseCoords up(center);
    panel->msgLeftUp(up);
    BOOST_TEST(check->isChecked() != oldState);
    BOOST_TEST(panel->getScrollOffset() == 0u);

    // A drag over the same control only scrolls; the control keeps the state it had before
    const bool stateAfterTap = check->isChecked();
    uiHelper::getVideoDriver()->tickCount_ += 100;
    panel->msgLeftDown(mc);
    MouseCoords move(center - DrawPoint(0, 20));
    move.ldown = true;
    move.num_tfingers = 1;
    panel->msgMouseMove(move);
    move.pos.y -= 60;
    panel->msgMouseMove(move);
    panel->msgLeftUp(MouseCoords(move.pos));
    BOOST_TEST(check->isChecked() == stateAfterTap);
    BOOST_TEST(panel->getScrollOffset() == 60u);

    // A finger that holds still presses the control after a short time; scrolling then gives the state back
    uiHelper::getVideoDriver()->tickCount_ += 100;
    const unsigned scrolled = panel->getScrollOffset();
    // A checkbox that is completely inside the viewport now
    ctrlCheck* lowerCheck = nullptr;
    for(ctrlGroup* row : panel->content().getCtrls<ctrlGroup>())
    {
        for(ctrlCheck* candidate : row->getCtrls<ctrlCheck>())
        {
            const Rect rect = candidate->getDrawRect();
            if(!lowerCheck && row->isVisible() && rect.top >= panel->getViewport().top + 60
               && rect.bottom <= panel->getViewport().bottom)
                lowerCheck = candidate;
        }
    }
    BOOST_TEST_REQUIRE(lowerCheck);
    const bool lowerState = lowerCheck->isChecked();
    MouseCoords hold(lowerCheck->getDrawRect().getOrigin() + DrawPoint(5, 5));
    hold.ldown = true;
    hold.num_tfingers = 1;
    panel->msgLeftDown(hold);
    BOOST_TEST(lowerCheck->isChecked() == lowerState);
    uiHelper::getVideoDriver()->tickCount_ += touch::KineticScroll::pressDelayMs;
    panel->draw();
    BOOST_TEST(lowerCheck->isChecked() != lowerState);
    hold.pos.y -= 40;
    panel->msgMouseMove(hold);
    hold.pos.y -= 20;
    panel->msgMouseMove(hold);
    panel->msgLeftUp(MouseCoords(hold.pos));
    BOOST_TEST(lowerCheck->isChecked() == lowerState);
    BOOST_TEST(panel->getScrollOffset() == scrolled + 20u);

    WINDOWMANAGER.closeNow(&wnd);
}

BOOST_FIXTURE_TEST_CASE(AddonInfoTapShowsTooltip, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    resizeScreen(Extent(375, 812));
    GlobalGameSettings ggs;
    auto& wnd = static_cast<iwAddons&>(WINDOWMANAGER.show(std::make_unique<iwAddons>(ggs, nullptr)));
    WINDOWMANAGER.draw();
    auto* panel = wnd.getCtrls<touch::ScrollPanel>().at(0);
    ctrlGroup* row = nullptr;
    for(ctrlGroup* candidate : panel->content().getCtrls<ctrlGroup>())
    {
        if(!row && candidate->isVisible())
            row = candidate;
    }
    BOOST_TEST_REQUIRE(row);
    const Window* info = row->getCtrl<Window>(1);
    BOOST_TEST_REQUIRE(info);
    const DrawPoint center = info->getDrawRect().getOrigin() + DrawPoint(info->getSize() / 2u);

    // A tap on the info button shows the description as its tooltip next to it, no extra window
    MouseCoords mc(center);
    mc.ldown = true;
    mc.num_tfingers = 1;
    WINDOWMANAGER.msgLeftUp(MouseCoords(0, 0));
    WINDOWMANAGER.msgLeftDown(mc);
    mc.ldown = false;
    WINDOWMANAGER.msgLeftUp(mc);
    BOOST_TEST(WINDOWMANAGER.getTopMostWindow() == &wnd);
    BOOST_TEST(touch::isTooltipDue(VIDEODRIVER.getTickCount(), VIDEODRIVER.getTickCount()));

    WINDOWMANAGER.closeNow(&wnd);
}

BOOST_FIXTURE_TEST_CASE(WindowNearlyAsWideAsScreenKeepsItsWidth, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    resizeScreen(Extent(402, 874));
    auto& wnd = WINDOWMANAGER.show(std::make_unique<iwLoadAddonPreset>([](const auto&) {}));
    WINDOWMANAGER.draw();
    // The window keeps its own width instead of being stretched to fill the screen, and it is centered
    BOOST_TEST(wnd.getSize().x < 402u);
    BOOST_TEST(wnd.getPos().x == (402 - static_cast<int>(wnd.getSize().x)) / 2);
    // Dragged past the right edge it is pushed back so it stays on the screen
    wnd.setPos(DrawPoint(402, wnd.getPos().y));
    BOOST_TEST(wnd.getPos().x == 402 - static_cast<int>(wnd.getSize().x));

    // Rotated there is room at the sides: the window keeps its own width
    resizeScreen(Extent(874, 402));
    BOOST_TEST(wnd.getSize().x < 800u);
    WINDOWMANAGER.closeNow(&wnd);
}

BOOST_FIXTURE_TEST_CASE(AddonCategorySwitchResetsAndClampsScroll, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    resizeScreen(Extent(375, 812));
    GlobalGameSettings ggs;
    auto& wnd = static_cast<iwAddons&>(WINDOWMANAGER.show(std::make_unique<iwAddons>(ggs, nullptr)));
    WINDOWMANAGER.draw();
    auto* panel = wnd.getCtrls<touch::ScrollPanel>().at(0);
    auto* optiongroup = wnd.getCtrls<ctrlOptionGroup>().at(0);

    panel->scrollTo(panel->getContentHeight());
    BOOST_TEST(panel->getScrollOffset() > 0u);
    optiongroup->setSelection(static_cast<unsigned>(AddonGroup::Military), true);

    const touch::AddonsMetrics metrics = touch::getAddonsMetrics();
    unsigned visibleRows = 0;
    int expectedY = 0;
    for(ctrlGroup* row : panel->content().getCtrls<ctrlGroup>())
    {
        if(row->isVisible())
        {
            ++visibleRows;
            BOOST_TEST(row->getPos().y == expectedY);
            expectedY += static_cast<int>(metrics.lineHeight);
        }
    }
    BOOST_TEST(visibleRows > 0u);
    BOOST_TEST(panel->getContentHeight() == visibleRows * metrics.lineHeight);
    // The new category starts at the top, even if the old one was scrolled to its end
    BOOST_TEST(panel->getScrollOffset() == 0u);

    WINDOWMANAGER.closeNow(&wnd);
}

BOOST_FIXTURE_TEST_CASE(HouseLabelsStepThroughFourStates, SmallWorldFixture)
{
    uiHelper::Fixture f;
    touch::TouchDeviceOverride touchDevice(true);
    GameWorldViewer gwv(0, world);
    GameWorldView view(gwv, Position(0, 0), Extent(100, 100));
    // Bit 0: names, bit 1: productivity
    const auto state = [&view]() { return (view.isShowingNames() ? 1 : 0) + (view.isShowingProductivity() ? 2 : 0); };
    BOOST_TEST_REQUIRE(state() == 0);
    // Nothing -> names -> productivity -> both -> nothing
    for(const int expected : {1, 2, 3, 0, 1})
    {
        BOOST_TEST(touch::cycleHouseLabels(view));
        BOOST_TEST(state() == expected);
    }
}

BOOST_AUTO_TEST_CASE(ChatOpensKeyboardAndSendButtonClosesIt)
{
    const MockupVideoDriver* video = uiHelper::getVideoDriver();
    iwChat wnd(nullptr);
    BOOST_TEST_REQUIRE(wnd.getCtrls<ctrlEdit>().size() == 1u);
    BOOST_TEST_REQUIRE(wnd.getCtrls<ctrlTextButton>().size() >= 1u);
    const auto drawAndSwap = [&wnd]() {
        static_cast<Window&>(wnd).msgPaintBefore();
        wnd.draw();
        VIDEODRIVER.swapBuffers();
    };

    // The keyboard is shown without tapping the text field and keeps the whole window visible
    drawAndSwap();
    BOOST_TEST(video->textInputEnabled_);
    BOOST_TEST(video->textInputArea_ == Rect(wnd.getDrawPos(), wnd.getSize()));

    // The send button closes the window, so the keyboard is gone with the next frame
    BOOST_TEST(!wnd.shouldBeClosed());
    static_cast<Window&>(wnd).msgButtonClick(2);
    BOOST_TEST(wnd.shouldBeClosed());
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(!video->textInputEnabled_);
}

BOOST_AUTO_TEST_CASE(KeyboardKeepsFieldOfTallWindowVisible)
{
    const MockupVideoDriver* video = uiHelper::getVideoDriver();
    // Higher than the screen above the keyboard: showing all of it would push the field out of the screen
    const unsigned height = VIDEODRIVER.getRenderSize().y * 9 / 10;
    IngameWindow wnd(CGI_CHAT, IngameWindow::posCenter, Extent(300, height), "Test", nullptr, false,
                     CloseBehavior::Regular, nullptr);
    auto* edit = wnd.addEdit(0, DrawPoint(20, 30), Extent(260, 22), TextureColor::Grey, NormalFont);
    edit->setFocus();
    edit->showScreenKeyboard();
    wnd.draw();
    VIDEODRIVER.swapBuffers();
    BOOST_TEST_REQUIRE(video->textInputEnabled_);
    // The field is inside, the lower part of the window is left out
    BOOST_TEST(video->textInputArea_.bottom >= edit->getDrawRect().bottom);
    BOOST_TEST(video->textInputArea_.bottom < wnd.getDrawRect().bottom);
    BOOST_TEST(video->textInputArea_.left == wnd.getDrawRect().left);
}

BOOST_FIXTURE_TEST_CASE(WindowsStayOutOfTheNotchArea, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    SETTINGS.interface.enableWindowPinning = false;
    resizeScreen(Extent(402, 874));
    setScreenInsets(ScreenInsets{59, 0, 34, 0});
    // A window put at the very top (e.g. a position saved in another orientation) is moved below the Dynamic Island
    WINDOWMANAGER.show(std::make_unique<IngameWindow>(CGI_AI_DEBUG, DrawPoint(10, 0), Extent(200, 150), "A", nullptr));
    auto* wnd = WINDOWMANAGER.getTopMostWindow();
    BOOST_TEST(wnd->getPos().y == 59);
    // At the bottom as well
    WINDOWMANAGER.show(
      std::make_unique<IngameWindow>(CGI_MAP_DEBUG, DrawPoint(10, 5000), Extent(200, 150), "B", nullptr));
    auto* low = WINDOWMANAGER.getTopMostWindow();
    BOOST_TEST(low->getPos().y + static_cast<int>(low->getSize().y) == 874 - 34);
    // Afterwards the player may drag a window anywhere: to the very top (under the Dynamic Island) and the very bottom
    wnd->setPos(DrawPoint(10, 0));
    BOOST_TEST(wnd->getPos().y == 0);
    wnd->setPos(DrawPoint(10, 5000));
    BOOST_TEST(wnd->getPos().y + static_cast<int>(wnd->getSize().y) == 874);
}

BOOST_FIXTURE_TEST_CASE(WindowsKeepTheirRelativePlaceWhenTheDeviceIsTurned, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    SETTINGS.interface.enableWindowPinning = false;
    resizeScreen(Extent(1000, 600));
    // A window at the upper left and one at the lower right (no skin, so the size stays)
    WINDOWMANAGER.show(std::make_unique<IngameWindow>(CGI_AI_DEBUG, DrawPoint(0, 0), Extent(200, 150), "A", nullptr));
    auto* first = WINDOWMANAGER.getTopMostWindow();
    WINDOWMANAGER.show(
      std::make_unique<IngameWindow>(CGI_MAP_DEBUG, DrawPoint(800, 450), Extent(200, 150), "B", nullptr));
    auto* second = WINDOWMANAGER.getTopMostWindow();
    BOOST_TEST_REQUIRE(first != second);
    BOOST_TEST(first->getPos() == DrawPoint(0, 0));
    BOOST_TEST(second->getPos() == DrawPoint(800, 450));

    // Turned to portrait with a notch above and a home indicator below: the windows keep their corners, inside the
    // usable area, instead of being pushed to the left
    setScreenInsets(ScreenInsets{50, 0, 30, 0});
    resizeScreen(Extent(400, 700));
    BOOST_TEST(first->getPos() == DrawPoint(0, 50));
    BOOST_TEST(second->getPos() == DrawPoint(200, 700 - 30 - 150));

    // And back: no window stays stuck to the top or the left
    setScreenInsets(ScreenInsets{});
    resizeScreen(Extent(1000, 600));
    BOOST_TEST(first->getPos() == DrawPoint(0, 0));
    BOOST_TEST(second->getPos() == DrawPoint(800, 450));

    // A window in the middle stays in the middle
    first->setPos(DrawPoint(400, 225));
    resizeScreen(Extent(400, 700));
    BOOST_TEST(first->getPos().x == 100);
    BOOST_TEST(first->getPos().y == (700 - 150) / 2);
}

BOOST_FIXTURE_TEST_CASE(DraggingWindowOrSliderRequestsHighFramerateWhileTapsStayIdle, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    video->maxDisplayFramerate_ = 120;
    {
        rttr::test::LogAccessor logAcc;
        VIDEODRIVER.destroyScreen();
        VIDEODRIVER.createScreen(VideoMode(1000, 600), DisplayMode::Windowed);
        logAcc.clearLog();
    }
    VIDEODRIVER.setIdleFramerate(30);
    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    VIDEODRIVER.swapBuffers();
    BOOST_TEST_REQUIRE(video->displayFramerate_ == 30);

    auto wnd = std::make_unique<IngameWindow>(CGI_AI_DEBUG, DrawPoint(100, 100), Extent(260, 180), "Drag", nullptr);
    auto* slider = wnd->addProgress(1, DrawPoint(20, 60), Extent(200, 24), TextureColor::Green1, 139, 138, 10);
    auto* rawWnd = wnd.get();
    WINDOWMANAGER.show(std::move(wnd));
    WINDOWMANAGER.draw();

    // Tapping the title bar or slider without moving stays at idle framerate
    MouseCoords mc = makeLeftDown(rawWnd->getDrawPos() + DrawPoint(60, 8));
    mc.num_tfingers = 1;
    WINDOWMANAGER.msgLeftDown(mc);
    WINDOWMANAGER.msgMouseMove(mc);
    mc.ldown = false;
    mc.num_tfingers = 0;
    WINDOWMANAGER.msgLeftUp(mc);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 30);

    // Dragging the window by its title bar switches to 120 Hz and returns to 30 Hz once released
    mc = makeLeftDown(rawWnd->getDrawPos() + DrawPoint(60, 8));
    mc.num_tfingers = 1;
    WINDOWMANAGER.msgLeftDown(mc);
    mc.pos += Position(40, 25);
    WINDOWMANAGER.msgMouseMove(mc);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 120);
    BOOST_TEST(rawWnd->getPos() == DrawPoint(140, 125));

    mc.ldown = false;
    mc.num_tfingers = 0;
    WINDOWMANAGER.msgLeftUp(mc);
    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    VIDEODRIVER.swapBuffers();
    BOOST_TEST_REQUIRE(video->displayFramerate_ == 30);

    // Dragging a slider switches to 120 Hz as well
    mc = makeLeftDown(slider->getDrawPos() + DrawPoint(100, 12));
    mc.num_tfingers = 1;
    slider->msgLeftDown(mc);
    mc.pos += Position(50, 0);
    slider->msgMouseMove(mc);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 120);

    mc.ldown = false;
    mc.num_tfingers = 0;
    slider->msgLeftUp(mc);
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
