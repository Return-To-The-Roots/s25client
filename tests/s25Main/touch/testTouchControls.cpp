// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RectOutput.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlList.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlScrollBar.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "ogl/glFont.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/ArchivItem_Bitmap_Player.h"
#include "libsiedler2/ArchivItem_Font.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "rttr/test/random.hpp"
#include <turtle/mock.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <helpers/optional_io.h>

//-V:MOCK_METHOD:813
//-V:MOCK_EXPECT:807

using namespace rttr::test;

namespace {
MOCK_BASE_CLASS(TestWindow, Window)
{
public:
    TestWindow() : Window(nullptr, randomValue<unsigned>(), DrawPoint(0, 0)) {}
    MOCK_METHOD(msgComboSelectItem, 2)
    MOCK_METHOD(msgListSelectItem, 2)
    MOCK_METHOD(msgListChooseItem, 2)
    MOCK_METHOD(msgProgressChange, 2)
};

std::unique_ptr<glFont> createMockFont(const std::vector<char32_t>& chars)
{
    libsiedler2::ArchivItem_Font s2Font;
    s2Font.setDx(5);
    s2Font.setDy(9);
    libsiedler2::ArchivItem_Bitmap_Player glyph;
    libsiedler2::PixelBufferBGRA buffer(5, 9);
    libsiedler2::ArchivItem_Palette pal;
    glyph.create(buffer, &pal);
    const auto maxEl = *std::max_element(chars.begin(), chars.end());
    s2Font.alloc(maxEl + 1u);
    for(const auto c : chars)
        s2Font.setC(c, glyph);
    return std::make_unique<glFont>(s2Font);
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchControls, uiHelper::Fixture)

BOOST_AUTO_TEST_CASE(ListTouchScroll)
{
    TestWindow wnd;
    const touch::TouchDeviceOverride touchDevice(true);
    const int lineHeight = static_cast<int>(touch::rowHeight(NormalFont->getHeight()));
    auto list = std::make_unique<ctrlList>(&wnd, randomValue<unsigned>(), DrawPoint(0, 0),
                                           Extent(100, 4 + 5 * lineHeight), TextureColor::Green1, NormalFont);
    for(int i = 0; i < 20; i++)
        list->addItem(std::to_string(i));
    const auto* scrollbar = list->getCtrl<ctrlScrollBar>(0);
    BOOST_TEST_REQUIRE(scrollbar->isVisible());
    list->draw();

    // Finger on item 2 does not select it yet, it might start scrolling
    MouseCoords mc(DrawPoint(10, 2 + 2 * lineHeight + 1));
    mc.ldown = true;
    mc.num_tfingers = 1;
    list->msgLeftDown(mc);
    BOOST_TEST(!list->getSelection());
    // Moving less than the threshold keeps it a tap, which selects when lifting the finger
    mc.pos.y += 3;
    list->msgMouseMove(mc);
    list->draw();
    BOOST_TEST(scrollbar->getScrollPos() == 0u);
    mc.ldown = false;
    MOCK_EXPECT(wnd.msgListSelectItem).once().with(list->getID(), 2);
    list->msgLeftUp(mc);
    BOOST_TEST(list->getSelection() == 2u);

    // Swiping up by 3 lines shows later items, without changing the selection. The first movement beyond the touch
    // slop only starts the gesture, the content follows the finger from there.
    mc.pos.y = 2 + 4 * lineHeight;
    mc.ldown = true;
    list->msgLeftDown(mc);
    mc.pos.y -= 3 * lineHeight;
    list->msgMouseMove(mc);
    mc.pos.y -= 3 * lineHeight;
    list->msgMouseMove(mc);
    list->draw();
    BOOST_TEST(scrollbar->getScrollPos() == 3u);
    mc.ldown = false;
    list->msgLeftUp(mc);
    BOOST_TEST(list->getSelection() == 2u);

    // Swiping down further than possible stops at the first item (the content only stretches like a rubber band)
    mc.pos.y = 2 + lineHeight;
    mc.ldown = true;
    list->msgLeftDown(mc);
    mc.pos.y += 5 * lineHeight;
    list->msgMouseMove(mc);
    mc.pos.y += 10 * lineHeight;
    list->msgMouseMove(mc);
    list->draw();
    BOOST_TEST(scrollbar->getScrollPos() == 0u);
    mc.ldown = false;
    list->msgLeftUp(mc);
    // The stretched list springs back to rest first
    for(int i = 0; i < 100; ++i)
    {
        uiHelper::getVideoDriver()->tickCount_ += 16;
        list->draw();
    }

    // Mouse still selects on button down
    MouseCoords mouse(DrawPoint(10, 2 + lineHeight + 1));
    mouse.ldown = true;
    MOCK_EXPECT(wnd.msgListSelectItem).once().with(list->getID(), 1);
    list->msgLeftDown(mouse);
    BOOST_TEST(list->getSelection() == 1u);
}

BOOST_AUTO_TEST_CASE(ListEndsWhereTheScrollbarEnds)
{
    TestWindow wnd;
    const touch::TouchDeviceOverride touchDevice(true);
    const int rowHeight = static_cast<int>(touch::rowHeight(NormalFont->getHeight()));
    // Not a whole number of rows high, so a part of the next row shows while scrolling
    auto list =
      std::make_unique<ctrlList>(&wnd, randomValue<unsigned>(), DrawPoint(0, 0),
                                 Extent(100, 4 + 5 * rowHeight + rowHeight / 2), TextureColor::Green1, NormalFont);
    for(int i = 0; i < 20; i++)
        list->addItem(std::to_string(i));
    const auto* scrollbar = list->getCtrl<ctrlScrollBar>(0);
    const unsigned maxPos = 20u - scrollbar->getPageSize();
    list->draw();

    // Swipe up much farther than the content is long
    MouseCoords mc(DrawPoint(10, 2 + 4 * rowHeight));
    mc.ldown = true;
    mc.num_tfingers = 1;
    uiHelper::getVideoDriver()->tickCount_ = 0;
    list->msgLeftDown(mc);
    for(int i = 0; i < 12; ++i)
    {
        mc.pos.y -= 3 * rowHeight;
        uiHelper::getVideoDriver()->tickCount_ += 16;
        list->msgMouseMove(mc);
        list->draw();
    }
    // Dragged beyond the end: the scrollbar is at its end, the rows are pulled up by the rubber band
    BOOST_TEST(scrollbar->getScrollPos() == maxPos);
    mc.ldown = false;
    list->msgLeftUp(mc);

    // After the content came back it rests exactly at the end: last row at the bottom, slider at the end
    for(int i = 0; i < 200; ++i)
    {
        uiHelper::getVideoDriver()->tickCount_ += 16;
        list->draw();
    }
    BOOST_TEST(scrollbar->getScrollPos() == maxPos);
}

BOOST_AUTO_TEST_CASE(ListChoosesOnTapIfAsked)
{
    TestWindow wnd;
    const touch::TouchDeviceOverride touchDevice(true);
    const int rowHeight = static_cast<int>(touch::rowHeight(NormalFont->getHeight()));
    auto list = std::make_unique<ctrlList>(&wnd, randomValue<unsigned>(), DrawPoint(0, 0),
                                           Extent(100, 4 + 5 * rowHeight), TextureColor::Green1, NormalFont);
    for(int i = 0; i < 20; i++)
        list->addItem(std::to_string(i));
    list->draw();
    const auto tap = [&](const int y) {
        MouseCoords finger(DrawPoint(10, y));
        finger.ldown = true;
        finger.num_tfingers = 1;
        list->msgLeftDown(finger);
        finger.ldown = false;
        list->msgLeftUp(finger);
    };

    // By default a tap only selects, choosing needs a double click
    MOCK_EXPECT(wnd.msgListSelectItem).once().with(list->getID(), 1);
    tap(2 + rowHeight + 3);
    BOOST_TEST(list->getSelection() == 1u);
    mock::verify(wnd);

    // With the option one tap selects and chooses
    list->setChooseOnTap(true);
    MOCK_EXPECT(wnd.msgListSelectItem).once().with(list->getID(), 2);
    MOCK_EXPECT(wnd.msgListChooseItem).once().with(list->getID(), 2);
    tap(2 + 2 * rowHeight + 3);
    BOOST_TEST(list->getSelection() == 2u);
}

BOOST_AUTO_TEST_CASE(ListScrollsPixelByPixel)
{
    TestWindow wnd;
    const touch::TouchDeviceOverride touchDevice(true);
    const unsigned rowHeight = touch::rowHeight(NormalFont->getHeight());
    auto list =
      std::make_unique<ctrlList>(&wnd, randomValue<unsigned>(), DrawPoint(0, 0),
                                 Extent(100, 4 + 5 * rowHeight + rowHeight / 2), TextureColor::Green1, NormalFont);
    for(int i = 0; i < 20; i++)
        list->addItem(std::to_string(i));
    const auto* scrollbar = list->getCtrl<ctrlScrollBar>(0);
    list->draw();

    // Dragging by a part of a row moves the content by that part: the first row is cut off, the scrollbar still
    // names the first row that is visible
    MouseCoords mc(DrawPoint(10, 2 + 3 * rowHeight));
    mc.ldown = true;
    mc.num_tfingers = 1;
    list->msgLeftDown(mc);
    mc.pos.y -= 20;
    list->msgMouseMove(mc);
    mc.pos.y -= static_cast<int>(rowHeight) + rowHeight / 2;
    list->msgMouseMove(mc);
    list->draw();
    BOOST_TEST(scrollbar->getScrollPos() == 1u);
    mc.ldown = false;
    list->msgLeftUp(mc);

    // A tap selects the row under the finger, taking the shift of the rows into account
    const auto tap = [&](const int y) {
        MouseCoords finger(DrawPoint(10, y));
        finger.ldown = true;
        finger.num_tfingers = 1;
        list->msgLeftDown(finger);
        finger.ldown = false;
        list->msgLeftUp(finger);
    };
    MOCK_EXPECT(wnd.msgListSelectItem).once().with(list->getID(), 1);
    tap(2 + 3);
    BOOST_TEST(list->getSelection() == 1u);
    MOCK_EXPECT(wnd.msgListSelectItem).once().with(list->getID(), 2);
    tap(2 + static_cast<int>(rowHeight));
    BOOST_TEST(list->getSelection() == 2u);
}

BOOST_AUTO_TEST_CASE(SliderFollowsFinger)
{
    TestWindow wnd;
    std::vector<unsigned short> changes;
    MOCK_EXPECT(wnd.msgProgressChange).calls([&changes](unsigned, unsigned short pos) { changes.push_back(pos); });
    const touch::TouchDeviceOverride touchDevice(true);
    const unsigned id = randomValue<unsigned>();
    auto slider = std::make_unique<ctrlProgress>(&wnd, id, DrawPoint(0, 0), Extent(200, 40), TextureColor::Grey, 139,
                                                 138, 10, Extent(4, 4), 0, "Axe");
    // The minus and plus buttons are at the left and right end, square as in upstream
    const auto* minus = slider->getCtrl<Window>(0);
    const auto* plus = slider->getCtrl<Window>(1);
    BOOST_TEST_REQUIRE(minus);
    BOOST_TEST_REQUIRE(plus);
    BOOST_TEST(minus->getSize() == Extent(40, 40));
    BOOST_TEST(plus->getSize() == Extent(40, 40));
    BOOST_TEST(minus->getPos() == DrawPoint(0, 0));
    BOOST_TEST(plus->getPos() == DrawPoint(160, 0));
    // The bar is between the square buttons
    const int barLeft = 44;
    const int barWidth = 114;

    // A single finger tap anywhere in the height of the slider sets the value on release, not yet on down
    MouseCoords mc(DrawPoint(barLeft + barWidth / 2, 2));
    mc.ldown = true;
    mc.num_tfingers = 1;
    BOOST_TEST(slider->msgLeftDown(mc));
    BOOST_TEST(slider->getPosition() == 0u);
    mc.ldown = false;
    BOOST_TEST(slider->msgLeftUp(mc));
    BOOST_TEST(slider->getPosition() == 5u);

    // Swiping sideways starts dragging and keeps following even when the finger leaves the slider vertically
    mc.ldown = true;
    BOOST_TEST(slider->msgLeftDown(mc));
    mc.pos.x += 4;
    slider->msgMouseMove(mc);
    BOOST_TEST(slider->getPosition() == 5u);
    mc.pos.x = barLeft + barWidth * 8 / 10;
    BOOST_TEST(slider->msgMouseMove(mc));
    BOOST_TEST(slider->getPosition() == 8u);
    mc.pos.x = barLeft + barWidth * 9 / 10;
    mc.pos.y = 200; // The finger may leave the slider vertically
    BOOST_TEST(slider->msgMouseMove(mc));
    BOOST_TEST(slider->getPosition() == 9u);
    // Moving on the same value does not tell the window again
    mc.pos.x += 1;
    slider->msgMouseMove(mc);
    // Beyond the ends the value stops at them
    mc.pos.x = 1000;
    slider->msgMouseMove(mc);
    BOOST_TEST(slider->getPosition() == 10u);
    mc.pos.x = -1000;
    slider->msgMouseMove(mc);
    BOOST_TEST(slider->getPosition() == 0u);
    BOOST_TEST((changes == std::vector<unsigned short>{5, 8, 9, 10, 0}));

    // After lifting the finger moving does not change anything
    mc.ldown = false;
    slider->msgLeftUp(mc);
    mc.pos.x = barLeft + barWidth / 2;
    slider->msgMouseMove(mc);
    BOOST_TEST(slider->getPosition() == 0u);
    BOOST_TEST(changes.size() == 5u);
    mock::reset();
}

BOOST_AUTO_TEST_CASE(SliderIgnoresCancelledFingerTouch)
{
    TestWindow wnd;
    std::vector<unsigned short> changes;
    MOCK_EXPECT(wnd.msgProgressChange).calls([&changes](unsigned, unsigned short pos) { changes.push_back(pos); });
    const touch::TouchDeviceOverride touchDevice(true);
    auto slider = std::make_unique<ctrlProgress>(&wnd, randomValue<unsigned>(), DrawPoint(0, 0), Extent(200, 40),
                                                 TextureColor::Grey, 139, 138, 10, Extent(4, 4), 0, "Axe");
    slider->setPosition(3);

    // Finger goes down and wobbles slightly, then a second finger cancels the touch (release outside the bar)
    MouseCoords mc(DrawPoint(120, 20));
    mc.ldown = true;
    mc.num_tfingers = 1;
    BOOST_TEST(slider->msgLeftDown(mc));
    mc.pos += Position(4, 2);
    slider->msgMouseMove(mc);
    BOOST_TEST(slider->getPosition() == 3u);
    mc.pos = Position(-100000, -100000);
    mc.ldown = false;
    mc.num_tfingers = 2;
    slider->msgLeftUp(mc);
    BOOST_TEST(slider->getPosition() == 3u);
    BOOST_TEST(changes.empty());

    // A pointer without a finger (trackpad/mouse on a touch device) still sets immediately on down
    MouseCoords mouse(DrawPoint(120, 20));
    mouse.ldown = true;
    BOOST_TEST(slider->msgLeftDown(mouse));
    BOOST_TEST(slider->getPosition() > 3u);
    BOOST_TEST(changes.size() == 1u);
    mock::reset();
}

BOOST_AUTO_TEST_CASE(SliderOnlyClicksWithoutTouchDevice)
{
    TestWindow wnd;
    std::vector<unsigned short> changes;
    MOCK_EXPECT(wnd.msgProgressChange).calls([&changes](unsigned, unsigned short pos) { changes.push_back(pos); });
    const touch::TouchDeviceOverride touchDevice(false);
    auto slider = std::make_unique<ctrlProgress>(&wnd, 1, DrawPoint(0, 0), Extent(200, 40), TextureColor::Grey, 139,
                                                 138, 10, Extent(4, 4), 0, "Axe");
    // Click on the bar (thin: not at the top of the slider) sets the value, but the value does not follow the mouse
    MouseCoords mc(DrawPoint(100, 20));
    mc.ldown = true;
    BOOST_TEST(slider->msgLeftDown(mc));
    BOOST_TEST(slider->getPosition() > 0u);
    const auto position = slider->getPosition();
    mc.pos.x += 30;
    slider->msgMouseMove(mc);
    BOOST_TEST(slider->getPosition() == position);
    BOOST_TEST(changes.size() == 1u);
    mc.pos = DrawPoint(100, 2);
    BOOST_TEST(!slider->msgLeftDown(mc));
    mock::reset();
}

BOOST_AUTO_TEST_CASE(EditShowsScreenKeyboardOnTouch)
{
    const MockupVideoDriver* video = uiHelper::getVideoDriver();
    const auto font = createMockFont({'a', '?'});
    ctrlEdit edt(nullptr, 0, DrawPoint(10, 20), Extent(200, 15), TextureColor::Green1, font.get());
    const auto drawAndSwap = [&edt]() {
        edt.draw();
        VIDEODRIVER.swapBuffers();
    };

    // Mouse click: Text input is always enabled, no on-screen keyboard needed
    MouseCoords mc(edt.getPos() + DrawPoint(5, 5));
    mc.ldown = true;
    edt.msgLeftDown(mc);
    BOOST_TEST_REQUIRE(edt.hasFocus());
    drawAndSwap();
    BOOST_TEST(!video->textInputEnabled_);

    // Tap: Keyboard for the text field
    mc.num_tfingers = 1;
    edt.msgLeftDown(mc);
    drawAndSwap();
    BOOST_TEST(video->textInputEnabled_);
    BOOST_TEST(video->textInputArea_ == edt.getDrawRect());
    drawAndSwap();
    BOOST_TEST(video->textInputEnabled_);

    // Tap elsewhere: Focus and keyboard are gone
    MouseCoords mcOutside(DrawPoint(0, 0));
    mcOutside.num_tfingers = 1;
    edt.msgLeftDown(mcOutside);
    BOOST_TEST_REQUIRE(!edt.hasFocus());
    drawAndSwap();
    BOOST_TEST(!video->textInputEnabled_);

    // Text field not drawn anymore (e.g. window closed): keyboard is gone
    edt.msgLeftDown(mc);
    drawAndSwap();
    BOOST_TEST(video->textInputEnabled_);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(!video->textInputEnabled_);
}

BOOST_AUTO_TEST_SUITE_END()
