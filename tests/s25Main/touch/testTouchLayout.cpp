// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "PointOutput.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextDeepening.h"
#include "desktops/Desktop.h"
#include "driver/ScreenInsets.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace {
/// A menu on a touch device
struct TouchLayoutFixture : uiHelper::Fixture
{
    touch::TouchDeviceOverride touchDevice{true};
    Desktop dsk{nullptr};
    const unsigned minHeight = touch::minControlHeight();

    ctrlButton* addButton(Window& parent, unsigned id, int y)
    {
        return parent.addTextButton(id, DrawPoint(100, y), Extent(200, 22), TextureColor::Green2, "Button", NormalFont);
    }
};

/// Vertical distance between two controls on the screen
int gap(const Window& upper, const Window& lower)
{
    return lower.getDrawPos().y - (upper.getDrawPos().y + static_cast<int>(upper.getSize().y));
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchLayout, TouchLayoutFixture)

BOOST_AUTO_TEST_CASE(ControlsGetMinHeight)
{
    BOOST_TEST_REQUIRE(minHeight > 22u);
    const ctrlButton* bt = addButton(dsk, 1, 100);
    // Grown around its center
    BOOST_TEST(bt->getSize().y == minHeight);
    BOOST_TEST(bt->getPos().y == 100 - static_cast<int>(minHeight - 22u) / 2);
    BOOST_TEST(touch::getExtraHeight(*bt) == minHeight - 22u);

    // Texts keep their size, unless they have to be as high as the buttons next to them
    auto* deepening =
      dsk.addTextDeepening(2, DrawPoint(10, 200), Extent(80, 22), TextureColor::Grey, "Text", NormalFont, COLOR_YELLOW);
    BOOST_TEST(deepening->getSize().y == 22u);
    touch::forceMinHeight(*deepening);
    BOOST_TEST(deepening->getSize().y == minHeight);

    // Without a touch device everything stays as designed
    touch::TouchDeviceOverride noTouchDevice(false);
    BOOST_TEST(touch::minControlHeight() == 0u);
    BOOST_TEST(addButton(dsk, 3, 300)->getSize().y == 22u);
}

BOOST_AUTO_TEST_CASE(ControlTypes)
{
    BOOST_TEST(touch::wantsMinHeight(*addButton(dsk, 1, 100)));
    BOOST_TEST(touch::wantsMinHeight(
      *dsk.addCheckBox(2, DrawPoint(100, 200), Extent(200, 22), TextureColor::Grey, "Check", NormalFont)));
    BOOST_TEST(
      !touch::wantsMinHeight(*dsk.addText(3, DrawPoint(100, 300), "Text", COLOR_YELLOW, FontStyle{}, NormalFont)));
    // Menus and groups in them enlarge their controls, not scaled windows don't
    BOOST_TEST(touch::appliesMinHeights(dsk));
    BOOST_TEST(touch::appliesMinHeights(*dsk.addGroup(4)));
    const Window notScaled(nullptr, 0, DrawPoint(0, 0));
    BOOST_TEST(!touch::appliesMinHeights(notScaled));
    // Desktops that do not place their controls themselves are arranged
    BOOST_TEST(!touch::arrangesControls(dsk));
}

BOOST_AUTO_TEST_CASE(EnlargedControlsKeepApart)
{
    // 3 pixels apart in the design, overlapping after growing
    const ctrlButton* bt1 = addButton(dsk, 1, 100);
    const ctrlButton* bt2 = addButton(dsk, 2, 125);
    BOOST_TEST_REQUIRE(gap(*bt1, *bt2) < 0);
    touch::arrange(dsk, 600);
    BOOST_TEST(gap(*bt1, *bt2) >= 6);
    // Idempotent
    const DrawPoint pos2 = bt2->getPos();
    touch::arrange(dsk, 600);
    BOOST_TEST(bt2->getPos() == pos2);
}

BOOST_AUTO_TEST_CASE(LineMovesTogether)
{
    const ctrlButton* bt1 = addButton(dsk, 1, 100);
    // A label next to the second button
    const auto* label = dsk.addTextDeepening(2, DrawPoint(10, 125), Extent(80, 22), TextureColor::Grey, "Label",
                                             NormalFont, COLOR_YELLOW);
    const ctrlButton* bt2 = addButton(dsk, 3, 125);
    const DrawPoint labelPos = label->getPos(), bt2Pos = bt2->getPos();
    touch::arrange(dsk, 600);
    BOOST_TEST(gap(*bt1, *bt2) >= 6);
    BOOST_TEST(bt2->getPos().y > bt2Pos.y);
    BOOST_TEST(label->getPos().y - labelPos.y == bt2->getPos().y - bt2Pos.y);
}

BOOST_AUTO_TEST_CASE(GroupIsArrangedAsUnit)
{
    const ctrlButton* top = addButton(dsk, 1, 75);
    ctrlGroup* group = dsk.addGroup(2);
    const ctrlButton* bt1 = addButton(*group, 1, 100);
    const ctrlButton* bt2 = addButton(*group, 2, 125);
    BOOST_TEST_REQUIRE(bt1->getSize().y == minHeight);
    touch::arrange(dsk, 600);
    // Inside of the group and the group as a whole below the other button
    BOOST_TEST(gap(*bt1, *bt2) >= 6);
    BOOST_TEST(gap(*top, *bt1) >= 6);
    BOOST_TEST(group->getPos().y > 0);
}

BOOST_AUTO_TEST_CASE(GapsShrinkWithoutSpace)
{
    std::vector<const ctrlButton*> buttons;
    for(unsigned i = 0; i < 10; i++)
        buttons.push_back(addButton(dsk, i, 20 + static_cast<int>(i) * 30));
    // Enough space: The distances grow with the buttons
    touch::arrange(dsk, 800);
    const int largeGap = gap(*buttons[0], *buttons[1]);
    BOOST_TEST(largeGap > 8);
    // Less space: smaller distances, but everything stays on the screen without overlapping
    constexpr int screenHeight = 500;
    touch::arrange(dsk, screenHeight);
    BOOST_TEST(gap(*buttons[0], *buttons[1]) < largeGap);
    BOOST_TEST(buttons.front()->getPos().y >= 0);
    BOOST_TEST(buttons.back()->getPos().y + static_cast<int>(minHeight) <= screenHeight);
    for(unsigned i = 1; i < buttons.size(); i++)
        BOOST_TEST(gap(*buttons[i - 1], *buttons[i]) >= 0);
}

BOOST_AUTO_TEST_CASE(FpsDisplayStaysInTopBorderAndClearsRoundedCorners)
{
    auto* fpsDisplay = dsk.getCtrl<ctrlText>(Desktop::fpsDisplayId);
    BOOST_TEST_REQUIRE(fpsDisplay != nullptr);
    auto* video = uiHelper::getVideoDriver();
    const ScreenInsets oldInsets = video->screenInsets_;
    const Extent screen = video->getRenderSize();

    // iPad: no top/right safe-area inset -> small margin inside the 12 px top frame
    video->screenInsets_ = {};
    touch::onDesktopDraw(dsk);
    BOOST_TEST(fpsDisplay->getPos().y == 2);
    BOOST_TEST(fpsDisplay->getPos().x == static_cast<int>(screen.x) - 8);

    // iPhone portrait (top inset) and landscape (right inset): stays inside the top frame, shifted left
    video->screenInsets_ = {59, 0, 34, 0, 0};
    touch::onDesktopDraw(dsk);
    BOOST_TEST(fpsDisplay->getPos().y == 2);
    BOOST_TEST(fpsDisplay->getPos().x == static_cast<int>(screen.x) - 67);

    video->screenInsets_ = {0, 59, 21, 59, 0};
    touch::onDesktopResized(dsk);
    BOOST_TEST(fpsDisplay->getPos().y == 2);
    BOOST_TEST(fpsDisplay->getPos().x == static_cast<int>(screen.x) - 67);

    video->screenInsets_ = oldInsets;
}

BOOST_AUTO_TEST_SUITE_END()
