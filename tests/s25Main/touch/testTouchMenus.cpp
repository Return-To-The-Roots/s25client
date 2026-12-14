// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "PointOutput.h"
#include "RectOutput.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskMenuBase.h"
#include "desktops/dskOptions.h"
#include "drivers/VideoDriverWrapper.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "stubLogo.h"
#include "touch/AddonsLayout.h"
#include "touch/OptionsLayout.h"
#include "touch/PageTools.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchUi.h"
#include "touch/ZoomedImageButton.h"
#include "uiHelper/uiHelpers.hpp"
#include "s25util/colors.h"
#include <boost/test/unit_test.hpp>
#include <limits>
#include <vector>

namespace {
/// Menu with the buttons of the main menus
struct MenuMock : dskMenuBase
{
    MenuMock()
    {
        addMenuButton(10, 180, TextureColor::Green2, "First");
        addMenuButton(11, 210, TextureColor::Green2, "Second");
    }
};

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
} // namespace

BOOST_AUTO_TEST_SUITE(TouchMenus)

BOOST_FIXTURE_TEST_CASE(OptionsMetricsForFingers, uiHelper::Fixture)
{
    int rowHeight = 30;
    DrawPoint optionRowsStart(80, 75), tabButtonsStart(80, 540);
    {
        const touch::TouchDeviceOverride desktop(false);
        touch::adaptOptionsMetrics(rowHeight, optionRowsStart, tabButtonsStart);
        BOOST_TEST(rowHeight == 30);
        BOOST_TEST(optionRowsStart == DrawPoint(80, 75));
        BOOST_TEST(tabButtonsStart == DrawPoint(80, 540));
    }
    const touch::TouchDeviceOverride touchDevice(true);
    touch::adaptOptionsMetrics(rowHeight, optionRowsStart, tabButtonsStart);
    BOOST_TEST(rowHeight == 32);
    BOOST_TEST(optionRowsStart == DrawPoint(80, 38));
    BOOST_TEST(tabButtonsStart == DrawPoint(80, 532));
}

BOOST_FIXTURE_TEST_CASE(AddonsWindowMetrics, ScreenSizeFixture)
{
    {
        const touch::TouchDeviceOverride desktop(false);
        const touch::AddonsMetrics metrics = touch::getAddonsMetrics();
        // The desktop layout is unchanged
        BOOST_TEST(metrics.windowWidth == 700u);
        BOOST_TEST(metrics.windowHeight == 530u);
        BOOST_TEST(metrics.lineHeight == 30u);
        BOOST_TEST(metrics.controlHeight == 22u);
        BOOST_TEST(metrics.categoryWidth == 120u);
        BOOST_TEST(metrics.categoryPos[0] == DrawPoint(20, 50));
        BOOST_TEST(metrics.categoryPos[4] == DrawPoint(560, 50));
        BOOST_TEST(metrics.listTop == 90);
        BOOST_TEST(metrics.bottomSpace == 80u);
        BOOST_TEST(metrics.footerWidth == 200u);
        BOOST_TEST(metrics.footerPos[0] == DrawPoint(20, 460));
        BOOST_TEST(metrics.footerPos[3] == DrawPoint(20, 490));
        BOOST_TEST(metrics.footerPos[4] == DrawPoint(250, 490));
        BOOST_TEST(!metrics.compactRows);
    }

    const touch::TouchDeviceOverride touchDevice(true);
    const auto checkMetrics = [this](const Extent screen, const unsigned expectedWidth, const unsigned expectedHeight,
                                     const bool compact, const unsigned expectedListTop, const bool twoCategoryRows,
                                     const bool twoFooterRows) {
        resizeScreen(screen);
        const touch::AddonsMetrics metrics = touch::getAddonsMetrics();
        BOOST_TEST_CONTEXT(screen.x << "x" << screen.y)
        {
            BOOST_TEST(metrics.windowWidth == expectedWidth);
            BOOST_TEST(metrics.windowHeight == expectedHeight);
            BOOST_TEST(metrics.controlHeight == 40u);
            BOOST_TEST(metrics.compactRows == compact);
            // A compact row is the name above the value, as high as a line of the options page
            BOOST_TEST(metrics.lineHeight == (compact ? NormalFont->getHeight() + 4u + 40u + 10u : 44u));
            BOOST_TEST(metrics.listTop == static_cast<int>(expectedListTop));
            BOOST_TEST(metrics.lineHeight > metrics.controlHeight);
            BOOST_TEST(metrics.listTop + 3 * static_cast<int>(metrics.lineHeight)
                       <= static_cast<int>(metrics.windowHeight));
            BOOST_TEST(metrics.listTop + static_cast<int>(metrics.bottomSpace)
                       < static_cast<int>(metrics.windowHeight));

            // All categories and footer buttons are inside the window
            for(unsigned i = 0; i < 5; ++i)
            {
                BOOST_TEST(metrics.categoryPos[i].x >= 0);
                BOOST_TEST(metrics.categoryPos[i].y >= 0);
                BOOST_TEST(metrics.categoryPos[i].x + static_cast<int>(metrics.categoryWidth)
                           <= static_cast<int>(metrics.windowWidth));
                BOOST_TEST(metrics.categoryPos[i].y + static_cast<int>(metrics.controlHeight) <= metrics.listTop);
                BOOST_TEST(metrics.footerPos[i].x >= 0);
                BOOST_TEST(metrics.footerPos[i].y >= 0);
                BOOST_TEST(metrics.footerPos[i].x + static_cast<int>(metrics.footerWidth)
                           <= static_cast<int>(metrics.windowWidth));
                BOOST_TEST(metrics.footerPos[i].y + static_cast<int>(metrics.controlHeight)
                           <= static_cast<int>(metrics.windowHeight));
            }
            // The list is between the categories and the footer
            BOOST_TEST(metrics.listPos.y == metrics.listTop);
            BOOST_TEST(metrics.listPos.y + static_cast<int>(metrics.listSize.y) + static_cast<int>(metrics.bottomSpace)
                       == static_cast<int>(metrics.windowHeight));
            // The same margin left and right of the rows, wide enough for the scrollbar that overlays the right one
            BOOST_TEST(metrics.rowWidth + 2 * metrics.listInset == metrics.listSize.x);
            BOOST_TEST(metrics.listInset >= 4u);
            // Narrow screens use three categories and then two centered below them
            BOOST_TEST((metrics.categoryPos[3].y > metrics.categoryPos[0].y) == twoCategoryRows);
            // Save/Load/Default and Apply/Abort, or all five in one row
            BOOST_TEST((metrics.footerPos[3].y > metrics.footerPos[0].y) == twoFooterRows);
        }
    };

    // The window covers the screen. Below the heading come the categories, the low landscape screen has no heading
    checkMetrics(Extent(375, 812), 375u, 812u, true, 148u, true, true);
    checkMetrics(Extent(812, 375), 812u, 375u, false, 64u, false, false);
    checkMetrics(Extent(834, 1194), 834u, 1194u, false, 104u, false, true);
    checkMetrics(Extent(560, 700), 560u, 700u, false, 104u, false, true);

    // Without Save/Load/Default only Abort is shown, centered at the bottom
    resizeScreen(Extent(375, 812));
    const touch::AddonsMetrics abortOnly = touch::getAddonsMetrics(false);
    BOOST_TEST(abortOnly.bottomSpace == 60u);
    BOOST_TEST(abortOnly.footerWidth == 200u);
    BOOST_TEST(abortOnly.footerPos[4].x == (375 - 200) / 2);
    BOOST_TEST(abortOnly.footerPos[4].y + static_cast<int>(abortOnly.controlHeight) < 812);
}

BOOST_FIXTURE_TEST_CASE(AddonsWindowKeepsControlsOutOfScreenInsets, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);

    // Portrait: the Dynamic Island at the top, the home indicator at the bottom. The window still covers the screen.
    setScreenInsets(ScreenInsets{47, 0, 34, 0});
    resizeScreen(Extent(375, 812));
    touch::AddonsMetrics metrics = touch::getAddonsMetrics();
    BOOST_TEST(metrics.windowWidth == 375u);
    BOOST_TEST(metrics.windowHeight == 812u);
    BOOST_TEST(metrics.compactRows);
    BOOST_TEST(metrics.showTitle);
    BOOST_TEST(metrics.titlePos.y >= 47);
    BOOST_TEST(metrics.bottomSpace >= 34u + 2 * metrics.controlHeight);
    for(unsigned i = 0; i < 5; ++i)
    {
        BOOST_TEST(metrics.categoryPos[i].y >= 47);
        BOOST_TEST(metrics.footerPos[i].y + static_cast<int>(metrics.controlHeight) <= 812 - 34);
    }

    // Landscape: the notch on the left, the home indicator at the bottom
    setScreenInsets(ScreenInsets{0, 50, 21, 50});
    resizeScreen(Extent(812, 375));
    metrics = touch::getAddonsMetrics();
    BOOST_TEST(metrics.windowWidth == 812u);
    BOOST_TEST(metrics.windowHeight == 375u);
    BOOST_TEST(!metrics.compactRows);
    BOOST_TEST(metrics.listPos.x >= 50);
    BOOST_TEST(metrics.listPos.x + static_cast<int>(metrics.listSize.x) <= 812 - 50);
    for(unsigned i = 0; i < 5; ++i)
    {
        BOOST_TEST(metrics.categoryPos[i].x >= 50);
        BOOST_TEST(metrics.categoryPos[i].x + static_cast<int>(metrics.categoryWidth) <= 812 - 50);
        BOOST_TEST(metrics.footerPos[i].x >= 50);
        BOOST_TEST(metrics.footerPos[i].x + static_cast<int>(metrics.footerWidth) <= 812 - 50);
        BOOST_TEST(metrics.footerPos[i].y + static_cast<int>(metrics.controlHeight) <= 375 - 21);
    }

    // A large screen keeps the controls in a column in the middle
    setScreenInsets(ScreenInsets{});
    resizeScreen(Extent(1194, 834));
    metrics = touch::getAddonsMetrics();
    BOOST_TEST(metrics.listSize.x == 760u);
    BOOST_TEST(metrics.listPos.x == (1194 - 760) / 2);
}

namespace {
/// A settings menu like the options: lines of labels and controls on two pages, a heading and a footer
struct OptionsMock : Desktop
{
    touch::OptionsPage page;
    StubPortrait portraitImage;
    OptionsMock() : Desktop(nullptr)
    {
        auto* title = addText(1, DrawPoint(400, 10), "Options", COLOR_YELLOW, FontStyle::CENTER, LargeFont);
        auto* tabs = addOptionGroup(2, GroupSelectType::Check);
        tabs->addTextButton(3, DrawPoint(80, 532), Extent(200, 22), TextureColor::Green2, "Common", NormalFont);
        tabs->addTextButton(4, DrawPoint(300, 532), Extent(200, 22), TextureColor::Green2, "Sound/Music", NormalFont);
        auto* back = addTextButton(5, DrawPoint(300, 562), Extent(200, 22), TextureColor::Red1, "Back", NormalFont);
        Window& pages = page.createBody(*this, 6);
        page.setHeader(title);
        page.setFooter({{tabs->getCtrl<Window>(3), tabs->getCtrl<Window>(4)}, {back}});

        ctrlGroup* common = pages.addGroup(10);
        int y = 38;
        for(unsigned i = 0; i < 12; ++i, y += 32)
        {
            common->addText(100 + i, DrawPoint(80, y), "Show GameFrame Info:", COLOR_YELLOW, FontStyle{}, NormalFont);
            auto* onOff = common->addOptionGroup(200 + i, GroupSelectType::Check);
            onOff->addTextButton(0, DrawPoint(280, y - 5), Extent(190, 22), TextureColor::Grey, "On", NormalFont);
            onOff->addTextButton(1, DrawPoint(480, y - 5), Extent(190, 22), TextureColor::Grey, "Ask always",
                                 NormalFont);
        }
        common->addImageButton(300, DrawPoint(500, 33), Extent(40, 64), TextureColor::Grey, &portraitImage);

        ctrlGroup* sound = pages.addGroup(11);
        sound->addText(400, DrawPoint(80, 38), "Effects", COLOR_YELLOW, FontStyle{}, NormalFont);
        auto* effects = sound->addOptionGroup(401, GroupSelectType::Check);
        effects->addTextButton(0, DrawPoint(280, 33), Extent(90, 22), TextureColor::Grey, "On", NormalFont);
        effects->addTextButton(1, DrawPoint(380, 33), Extent(90, 22), TextureColor::Grey, "Off", NormalFont);
        sound->addProgress(402, DrawPoint(480, 33), Extent(190, 22), TextureColor::Grey, 139, 138, 100);
        sound->setVisible(false);
        page.layout();
    }
    void showPage(const unsigned id)
    {
        for(ctrlGroup* group : page.body(*this).getCtrls<ctrlGroup>())
            group->setVisible(group->getID() == id);
        page.showPage();
    }
};

/// The leaf controls (no groups) of the window that are visible
void collectVisibleControls(Window& wnd, std::vector<Window*>& result)
{
    for(Window* child : wnd.getCtrls<Window>())
    {
        if(!child->isVisible())
            continue;
        // The frame rate display of the desktop (debug information) is not part of the layout
        if(child->getID() == std::numeric_limits<unsigned>::max())
            continue;
        if(dynamic_cast<ctrlGroup*>(child) || dynamic_cast<touch::ScrollPanel*>(child))
            collectVisibleControls(*child, result);
        else
            result.push_back(child);
    }
}

bool overlap(const Rect& lhs, const Rect& rhs)
{
    return lhs.left < rhs.right && rhs.left < lhs.right && lhs.top < rhs.bottom && rhs.top < lhs.bottom;
}

/// The visible page on the current screen: inside the usable screen and nothing overlaps
void checkOptionsLayout(OptionsMock& dsk, const Rect& safe)
{
    auto* panel = dsk.getCtrls<touch::ScrollPanel>().at(0);
    const Rect viewport = panel->getViewport();
    BOOST_TEST(viewport.left >= safe.left);
    BOOST_TEST(viewport.top >= safe.top);
    BOOST_TEST(panel->getDrawRect().right <= safe.right);

    std::vector<Window*> controls;
    collectVisibleControls(dsk, controls);
    std::vector<Rect> rects;
    for(Window* ctrl : controls)
    {
        const Rect rect = ctrl->getBoundaryRect();
        bool inPanel = false;
        for(const Window* parent = ctrl->getParent(); parent; parent = parent->getParent())
            inPanel = inPanel || parent == &panel->content();
        // Lines scrolled (partly) out of the viewport are clipped by it
        if(inPanel
           && (rect.top < viewport.top || rect.bottom > viewport.bottom || rect.left < viewport.left
               || rect.right > viewport.right))
            continue;
        BOOST_TEST_INFO("control " << ctrl->getID() << " at " << rect.getOrigin());
        BOOST_TEST(rect.left >= safe.left);
        BOOST_TEST(rect.right <= safe.right);
        BOOST_TEST(rect.top >= safe.top);
        BOOST_TEST(rect.bottom <= safe.bottom);
        rects.push_back(rect);
    }
    BOOST_TEST(rects.size() > 4u);
    for(std::size_t i = 0; i < rects.size(); ++i)
    {
        for(std::size_t j = i + 1; j < rects.size(); ++j)
        {
            BOOST_TEST_INFO("rects " << rects[i].getOrigin() << " and " << rects[j].getOrigin());
            BOOST_TEST(!overlap(rects[i], rects[j]));
        }
    }
}
} // namespace

BOOST_FIXTURE_TEST_CASE(OptionsFitTheUsableScreen, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    // iPhone 17 Pro in portrait: Dynamic Island at the top, home indicator at the bottom
    setScreenInsets(ScreenInsets{59, 0, 34, 0});
    resizeScreen(Extent(402, 874));
    OptionsMock dsk;
    const Rect portrait(DrawPoint(0, 59), Extent(402, 874 - 59 - 34));
    checkOptionsLayout(dsk, portrait);
    auto* panel = dsk.getCtrls<touch::ScrollPanel>().at(0);
    // The long page scrolls, the labels are above their controls and fully readable
    BOOST_TEST(panel->getContentHeight() > panel->getSize().y);
    const auto* label = panel->content().getCtrl<ctrlGroup>(10)->getCtrl<ctrlText>(100);
    const auto* onButton = panel->content().getCtrl<ctrlGroup>(10)->getCtrl<ctrlGroup>(200)->getCtrl<Window>(0);
    BOOST_TEST(label->getBoundaryRect().bottom <= onButton->getDrawRect().top);
    // The portrait is a square, as large as its image at its own size plus a margin
    const auto* portraitButton = panel->content().getCtrl<ctrlGroup>(10)->getCtrl<Window>(300);
    const unsigned portraitSide = touch::portraitButtonSide(&dsk.portraitImage);
    BOOST_TEST(portraitSide == 47u + 8u);
    BOOST_TEST(portraitButton->getSize() == Extent(portraitSide, portraitSide));

    // The slider gets its own line on the sound page
    dsk.showPage(11);
    checkOptionsLayout(dsk, portrait);
    const auto* slider = panel->content().getCtrl<ctrlGroup>(11)->getCtrl<Window>(402);
    const auto* effectsOn = panel->content().getCtrl<ctrlGroup>(11)->getCtrl<ctrlGroup>(401)->getCtrl<Window>(0);
    BOOST_TEST(slider->getDrawRect().top >= effectsOn->getDrawRect().bottom);

    // Rotated: the notch is on the left, the footer is one row
    dsk.showPage(10);
    setScreenInsets(ScreenInsets{0, 59, 21, 59});
    resizeScreen(Extent(874, 402));
    dsk.page.layout();
    checkOptionsLayout(dsk, Rect(DrawPoint(59, 0), Extent(874 - 2 * 59, 402 - 21)));

    // A large iPad window: a column in the middle
    setScreenInsets(ScreenInsets{});
    resizeScreen(Extent(1194, 834));
    dsk.page.layout();
    checkOptionsLayout(dsk, Rect(DrawPoint(0, 0), Extent(1194, 834)));
    BOOST_TEST(panel->getSize().x == 760u);
}

namespace {
/// The portrait button of the options: the only zoomed image button in the pages
touch::ZoomedImageButton* findPortraitButton(Window& wnd)
{
    for(Window* child : wnd.getCtrls<Window>())
    {
        if(auto* button = dynamic_cast<touch::ZoomedImageButton*>(child))
            return button;
        if(dynamic_cast<ctrlGroup*>(child) || dynamic_cast<touch::ScrollPanel*>(child))
        {
            Window& inner =
              dynamic_cast<touch::ScrollPanel*>(child) ? static_cast<touch::ScrollPanel*>(child)->content() : *child;
            if(auto* found = findPortraitButton(inner))
                return found;
        }
    }
    return nullptr;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(PortraitIsDrawnAtItsOwnSize, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    setScreenInsets(ScreenInsets{});
    resizeScreen(Extent(834, 1194));
    dskOptions dsk;
    auto* button = findPortraitButton(dsk);
    BOOST_TEST_REQUIRE(button);
    // Zoom 1: one image pixel is one GUI pixel, so the image is as sharp as the other menu images
    BOOST_TEST(button->getZoom() == 1.f);
    // A square, as large as the image needs (at least a control height) and not larger
    BOOST_TEST(button->getSize().x == button->getSize().y);
    BOOST_TEST(button->getSize().x == touch::portraitButtonSide(button->getImage()));
    BOOST_TEST(button->getSize().x >= 40u);
    // (the test setup has no game files: the image is a tiny stand-in, so the control height decides)
    unsigned expected = touch::pageControlHeight();
    if(const ITexture* image = button->getImage())
        expected = std::max(expected, std::max(image->getSize().x, image->getSize().y) + 8u);
    BOOST_TEST(button->getSize().y == expected);
}

BOOST_AUTO_TEST_CASE(PortraitButtonSideFollowsTheImage)
{
    const touch::TouchDeviceOverride touchDevice(true);
    StubPortrait portrait;
    // 47 pixels high image plus 4 pixels margin on each side
    BOOST_TEST(touch::portraitButtonSide(&portrait) == 55u);
    // No image: the height of other controls
    BOOST_TEST(touch::portraitButtonSide(nullptr) == touch::pageControlHeight());
}

BOOST_FIXTURE_TEST_CASE(OptionsFooterFitsAt375, ScreenSizeFixture)
{
    const touch::TouchDeviceOverride touchDevice(true);
    setScreenInsets(ScreenInsets{});
    for(const Extent size : {Extent(375, 812), Extent(375, 375)})
    {
        resizeScreen(size);
        dskOptions dsk;
        auto* panel = dsk.getCtrls<touch::ScrollPanel>().at(0);
        const int footerTop = static_cast<int>(panel->getDrawRect().bottom);
        unsigned footerButtons = 0;
        std::vector<Window*> controls;
        collectVisibleControls(dsk, controls);
        for(Window* ctrl : controls)
        {
            const auto* button = dynamic_cast<const ctrlTextButton*>(ctrl);
            if(!button || button->getDrawRect().top < footerTop)
                continue;
            // Buttons of the scrolling pages are clipped by the panel
            bool inPanel = false;
            for(const Window* parent = button->getParent(); parent; parent = parent->getParent())
                inPanel = inPanel || parent == &panel->content();
            if(inPanel)
                continue;
            ++footerButtons;
            BOOST_TEST_INFO("button " << button->getText() << " at " << size);
            const Rect rect = button->getBoundaryRect();
            BOOST_TEST(rect.left >= 0);
            BOOST_TEST(rect.right <= static_cast<int>(size.x));
            BOOST_TEST(rect.bottom <= static_cast<int>(size.y));
            BOOST_TEST(button->getFont()->getWidth(button->getText()) + 4 <= button->getSize().x);
        }
        BOOST_TEST(footerButtons >= 3u);
    }
}

BOOST_FIXTURE_TEST_CASE(MenuButtonsKeepTheirSizeOnTouchDevices, uiHelper::Fixture)
{
    {
        const touch::TouchDeviceOverride desktop(false);
        MenuMock menu;
        const auto* button = menu.getCtrl<ctrlButton>(10);
        BOOST_TEST_REQUIRE(button);
        BOOST_TEST(button->getSize() == Extent(220, 22));
        BOOST_TEST(menu.getCtrl<ctrlText>(dskMenuBase::ID_txtURL)->isVisible());
    }
    const touch::TouchDeviceOverride touchDevice(true);
    MenuMock menu;
    const auto* first = menu.getCtrl<ctrlButton>(10);
    const auto* second = menu.getCtrl<ctrlButton>(11);
    BOOST_TEST_REQUIRE(first);
    BOOST_TEST_REQUIRE(second);
    BOOST_TEST(first->getSize() == Extent(330, 42));
    BOOST_TEST(second->getSize() == Extent(330, 42));
    // The distances grow with the buttons: 30 pixels in the design of 22 pixel high buttons
    BOOST_TEST(second->getPos().y - first->getPos().y == 30 * 42 / 22);
    BOOST_TEST(menu.getCtrl<ctrlText>(dskMenuBase::ID_txtURL)->isVisible() == (menu.getSize().x >= 760u));
}

/// The credits keep the positions of the design on wide screens; on a narrow one everything lies in the safe area,
/// below the headings, and the picture comes below the text if it has room
BOOST_AUTO_TEST_CASE(CreditsAreLaidOutForNarrowScreens)
{
    touch::TouchDeviceOverride touchDevice(true);
    const Extent wideScreen(812, 375);
    const touch::CreditsMetrics wide = touch::computeCreditsMetrics(wideScreen, Rect(DrawPoint(0, 0), wideScreen), 24);
    BOOST_TEST(!wide.compact);
    BOOST_TEST(wide.titleX == 40);
    BOOST_TEST(wide.titleY == 100);
    BOOST_TEST(wide.columnX[0] == 60);
    BOOST_TEST(wide.columnX[1] == 410);
    BOOST_TEST(wide.lineY == 150);
    const auto designPicture = touch::placeCreditsPicture(wide, wideScreen, 200, Extent(200, 240));
    BOOST_TEST_REQUIRE(designPicture.has_value());
    BOOST_TEST(*designPicture == DrawPoint(512, 70));

    const Extent phone(375, 812);
    const Rect safe(DrawPoint(0, 47), Extent(375, 731));
    const touch::CreditsMetrics narrow = touch::computeCreditsMetrics(phone, safe, 24);
    BOOST_TEST(narrow.compact);
    BOOST_TEST(narrow.titleX >= safe.left);
    // Below the two headings (which start 6 points below the notch, 23 apart)
    BOOST_TEST(narrow.titleY >= safe.top + 6 + 23 + 24);
    BOOST_TEST(narrow.lineY > narrow.titleY);
    BOOST_TEST(narrow.columnX[0] >= safe.left);
    BOOST_TEST(narrow.columnX[1] > narrow.columnX[0]);
    BOOST_TEST(narrow.columnX[1] < narrow.right);
    BOOST_TEST(narrow.right <= safe.right);
    BOOST_TEST(narrow.bottom < safe.bottom);
    const auto below = touch::placeCreditsPicture(narrow, phone, 250, Extent(200, 240));
    BOOST_TEST_REQUIRE(below.has_value());
    BOOST_TEST(below->y >= 250);
    BOOST_TEST(below->y + 240 <= narrow.bottom);
    BOOST_TEST(below->x == (375 - 200) / 2);
    // No room above the "Back" button: no picture (it would cover the text or the button)
    BOOST_TEST(!touch::placeCreditsPicture(narrow, phone, 600, Extent(200, 240)).has_value());
}

BOOST_AUTO_TEST_SUITE_END()
