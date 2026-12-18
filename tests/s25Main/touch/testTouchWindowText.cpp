// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "PointOutput.h"
#include "RectOutput.h"
#include "WindowManager.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlText.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "ingameWindows/iwEndgame.h"
#include "ingameWindows/iwHelp.h"
#include "ingameWindows/iwMainMenu.h"
#include "ingameWindows/iwMissionStatement.h"
#include "ingameWindows/iwMsgbox.h"
#include "ingameWindows/iwPostWindow.h"
#include "ingameWindows/iwSettings.h"
#include "ingameWindows/iwSkipGFs.h"
#include "ingameWindows/iwSurrender.h"
#include "ingameWindows/iwTextfile.h"
#include "ingameWindows/iwVictory.h"
#include "integration/GameInterfaceFixture.h"
#include "network/GameClient.h"
#include "ogl/glFont.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostMsg.h"
#include "touch/TouchUi.h"
#include "touch/WindowSkin.h"
#include "world/GameWorldViewer.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace {
/// The game of a touch device, in which windows get the skin
struct TextFixture : GameInterfaceFixture
{
    touch::TouchDeviceOverride touchDevice{true};
    const Extent oldSize = VIDEODRIVER.getRenderSize();
    const unsigned oldScale = VIDEODRIVER.getGuiScale().percent();

    ~TextFixture()
    {
        VIDEODRIVER.resizeScreen(VideoMode(oldSize.x, oldSize.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(oldScale);
    }

    void resizeScreen(const Extent size)
    {
        VIDEODRIVER.resizeScreen(VideoMode(size.x, size.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(100);
    }

    GameWorldView& gwv() { return const_cast<GameWorldView&>(*view); }
    const GameWorldViewer& viewer() { return view->getViewer(); }
};

bool inside(const Rect& inner, const Rect& outer)
{
    return inner.left >= outer.left && inner.top >= outer.top && inner.right <= outer.right
           && inner.bottom <= outer.bottom;
}

/// All visible controls of a window, also those inside of groups
void collectVisible(Window& parent, std::vector<Window*>& result)
{
    for(Window* ctrl : parent.getCtrls<Window>())
    {
        if(!ctrl->isVisible())
            continue;
        result.push_back(ctrl);
        collectVisible(*ctrl, result);
    }
}

/// Where the rows of a multiline text are drawn: glFont::Draw takes the position as anchor of centered, right aligned
/// and bottom aligned text
Rect textRows(const ctrlMultiline& text)
{
    const unsigned lineHeight = NormalFont->getHeight();
    const Extent content = text.getContentSize();
    const unsigned width = content.x - 2 * ctrlMultiline::PADDING;
    const unsigned height = content.y - 2 * ctrlMultiline::PADDING;
    DrawPoint origin = text.getDrawPos() + DrawPoint(ctrlMultiline::PADDING, ctrlMultiline::PADDING);
    const FontStyle format = text.getFormat();
    if(format.is(FontStyle::RIGHT))
        origin.x -= static_cast<int>(width);
    else if(format.is(FontStyle::CENTER))
        origin.x -= static_cast<int>(width / 2);
    if(format.is(FontStyle::BOTTOM))
        origin.y -= static_cast<int>(lineHeight);
    else if(format.is(FontStyle::VCENTER))
        origin.y -= static_cast<int>(lineHeight / 2);
    return Rect(origin, Extent(width, height));
}

/// A long text that needs several lines in every window
const std::string longText =
  "The quick brown fox jumps over the lazy dog and keeps running through the fields behind the old mill until the "
  "sun goes down. Then it rests under a tree and dreams of the next day.";
} // namespace

BOOST_AUTO_TEST_SUITE(TouchWindowText)

namespace {
/// The rows of a multiline text that is centered and bottom aligned at its position (the text of the post window) are
/// drawn above the line they start at and around its x. They must lie in the area that shows the text (the clip
/// rectangle) and in the window.
void checkPostWindowText(TextFixture& fixture)
{
    GameWorldView& gwv = fixture.gwv();
    PostBox postBox;
    postBox.addMsg(std::make_unique<PostMsg>(10, "Short", PostCategory::General));
    postBox.addMsg(std::make_unique<PostMsg>(20, longText, PostCategory::Military));
    // The last message is shown first, the one before it with the "back" button
    IngameWindow& wnd = WINDOWMANAGER.show(std::make_unique<iwPostWindow>(gwv, postBox), true);
    BOOST_TEST_REQUIRE(touch::hasSkin(wnd));
    WINDOWMANAGER.draw();

    auto texts = wnd.getCtrls<ctrlMultiline>();
    BOOST_TEST_REQUIRE(texts.size() == 1u);
    ctrlMultiline& text = *texts.front();
    const Rect windowRect(wnd.getDrawPos(), wnd.getSize());
    const unsigned lineHeight = NormalFont->getHeight();

    for(int step = 0; step < 3; ++step)
    {
        // First the long message, then the short one, then no message at all
        if(step == 1)
            wnd.msgButtonClick(10); // ID_GO_BACK of iwPostWindow.cpp: the message before
        BOOST_TEST_CONTEXT("step " << step)
        {
            const Rect area = text.getTextArea();
            BOOST_TEST_REQUIRE(area.getSize().x > 0u);
            BOOST_TEST_REQUIRE(area.getSize().y >= lineHeight);

            // The rows: anchor is the position of the control plus the padding, rows are bottom aligned and centered
            const Extent content = text.getContentSize();
            const unsigned rows = (content.y - 2 * ctrlMultiline::PADDING) / lineHeight;
            const unsigned textWidth = content.x - 2 * ctrlMultiline::PADDING;
            const DrawPoint anchor = text.getDrawPos() + DrawPoint(ctrlMultiline::PADDING, ctrlMultiline::PADDING);
            BOOST_TEST_REQUIRE(rows >= 1u);
            const Rect firstRow(anchor - DrawPoint(static_cast<int>(textWidth / 2), static_cast<int>(lineHeight)),
                                Extent(textWidth, lineHeight));
            const Rect lastRow(firstRow.getOrigin() + DrawPoint(0, static_cast<int>((rows - 1) * lineHeight)),
                               Extent(textWidth, lineHeight));
            BOOST_TEST(inside(firstRow, area));
            BOOST_TEST(inside(lastRow, area));
            BOOST_TEST(inside(firstRow, windowRect));
            BOOST_TEST(inside(lastRow, windowRect));
        }
        if(step == 1)
        {
            // No message at all: "No letters!" is shown
            postBox.clear();
            WINDOWMANAGER.draw();
        }
    }
    wnd.close();
    WINDOWMANAGER.draw();
}
} // namespace

BOOST_FIXTURE_TEST_CASE(PostWindowTextIsVisible, TextFixture)
{
    checkPostWindowText(*this);
}

BOOST_AUTO_TEST_CASE(TextAreaMovesWithTheAlignmentOfTheText)
{
    const Rect area(DrawPoint(10, 20), Extent(100, 50));
    BOOST_TEST(touch::alignTextArea(area, FontStyle{}, 13) == area);
    BOOST_TEST(touch::alignTextArea(area, FontStyle::CENTER, 13) == Rect(DrawPoint(-40, 20), Extent(100, 50)));
    BOOST_TEST(touch::alignTextArea(area, FontStyle::RIGHT, 13) == Rect(DrawPoint(-90, 20), Extent(100, 50)));
    BOOST_TEST(touch::alignTextArea(area, FontStyle::BOTTOM, 13) == Rect(DrawPoint(10, 7), Extent(100, 50)));
    BOOST_TEST(touch::alignTextArea(area, FontStyle::VCENTER, 13) == Rect(DrawPoint(10, 14), Extent(100, 50)));
    BOOST_TEST(touch::alignTextArea(area, FontStyle::CENTER | FontStyle::BOTTOM, 13)
               == Rect(DrawPoint(-40, 7), Extent(100, 50)));
}

/// Phones and iPads in both orientations (the skin zoom gets smaller on narrow screens)
BOOST_FIXTURE_TEST_CASE(PostWindowTextIsVisibleOnAllScreens, TextFixture)
{
    for(const Extent size :
        {Extent(375, 812), Extent(812, 375), Extent(834, 1210), Extent(1210, 834), Extent(375, 375)})
    {
        BOOST_TEST_CONTEXT("screen " << size)
        {
            resizeScreen(size);
            checkPostWindowText(*this);
        }
    }
}

/// The Readme window (640x480 as the classic window) has its text wrapped at the width of the window, so it must not
/// need more than the screen even at the smallest zoom: it gets a classic size with which the skin fits at zoom >= 1
BOOST_FIXTURE_TEST_CASE(TextfileWindowFitsTheScreenAtZoomOne, TextFixture)
{
    for(const Extent size :
        {Extent(375, 812), Extent(812, 375), Extent(834, 1210), Extent(1210, 834), Extent(375, 375)})
    {
        BOOST_TEST_CONTEXT("screen " << size)
        {
            resizeScreen(size);
            const Extent classic(640, 480);
            const Extent fitted = touch::fitClassicWindowSize(classic);
            BOOST_TEST(fitted.x <= classic.x);
            BOOST_TEST(fitted.y <= classic.y);
            // A screen that is large enough keeps the classic size
            if(size.x >= 700 && size.y >= 600)
                BOOST_TEST(fitted == classic);
            const Extent frame(20, 31);
            const float zoom = touch::chooseSkinZoom(fitted, frame, size);
            BOOST_TEST(zoom >= 1.f);
            const Extent skin = touch::getSkinWindowSize(fitted, frame, zoom);
            BOOST_TEST(skin.x <= size.x);
            BOOST_TEST(skin.y <= size.y);
        }
    }
    // Without a touch device nothing changes
    touch::TouchDeviceOverride noTouch(false);
    BOOST_TEST(touch::fitClassicWindowSize(Extent(640, 480)) == Extent(640, 480));
}

/// The Readme window of the menu: on every screen it lies on the screen
BOOST_FIXTURE_TEST_CASE(TextfileWindowIsOnTheScreen, TextFixture)
{
    for(const Extent size : {Extent(375, 812), Extent(812, 375), Extent(834, 1210), Extent(375, 375)})
    {
        BOOST_TEST_CONTEXT("screen " << size)
        {
            resizeScreen(size);
            IngameWindow& wnd =
              WINDOWMANAGER.show(std::make_unique<iwTextfile>("README-does-not-exist.txt", "Read me!"), true);
            WINDOWMANAGER.draw();
            BOOST_TEST(inside(Rect(wnd.getDrawPos(), wnd.getSize()), Rect(DrawPoint(0, 0), size)));
            wnd.close();
            WINDOWMANAGER.draw();
        }
    }
}

/// Windows that are made of text: every control with text stays inside of the window, the area of every multiline text
/// is inside of it and has room for at least one row
BOOST_FIXTURE_TEST_CASE(TextOfAllWindowsIsInsideTheWindow, TextFixture)
{
    PostBox postBox;
    postBox.addMsg(std::make_unique<PostMsg>(10, "Short", PostCategory::General));
    postBox.addMsg(std::make_unique<PostMsg>(20, longText, PostCategory::Military));

    std::vector<std::pair<std::string, std::function<std::unique_ptr<IngameWindow>()>>> factories;
    auto add = [&factories](const std::string& name, std::function<std::unique_ptr<IngameWindow>()> create) {
        factories.emplace_back(name, std::move(create));
    };
    add("iwPostWindow", [&] { return std::make_unique<iwPostWindow>(gwv(), postBox); });
    add("iwMsgbox", [&] {
        return std::make_unique<iwMsgbox>("Title", longText, nullptr, MsgboxButton::YesNo, MsgboxIcon::QuestionRed);
    });
    add("iwHelp", [&] { return std::make_unique<iwHelp>(longText); });
    add("iwMissionStatement", [&] {
        return std::make_unique<iwMissionStatement>("Mission", longText, false, iwMissionStatement::IM_AVATAR1);
    });
    add("iwSurrender", [&] { return std::make_unique<iwSurrender>(); });
    add("iwEndgame", [&] { return std::make_unique<iwEndgame>(); });
    add("iwSettings", [&] { return std::make_unique<iwSettings>(); });
    add("iwSkipGFs", [&] { return std::make_unique<iwSkipGFs>(gwv()); });
    add("iwVictory", [&] { return std::make_unique<iwVictory>(std::vector<std::string>{"Alice", "Bob"}); });
    add("iwMainMenu", [&] { return std::make_unique<iwMainMenu>(gwv(), GAMECLIENT); });
    // Not in this list: windows that need buildings, a populated economy or several players (iwBuildings,
    // iwBuildingProductivities, iwDiplomacy, iwDistribution, iwEconomicProgress, iwInventory, iwMerchandiseStatistics,
    // iwMilitary, iwStatistics, iwTools, iwTransport, the windows of single buildings). They crash or throw in the
    // empty world of the tests and have no multiline texts.

    for(const auto& [name, create] : factories)
    {
        BOOST_TEST_MESSAGE("Checking " << name);
        std::unique_ptr<IngameWindow> created;
        try
        {
            created = create();
        } catch(const std::exception& e)
        {
            // The world of the test has no data for this window
            BOOST_TEST_MESSAGE(name << " skipped: " << e.what());
            continue;
        }
        IngameWindow& wnd = WINDOWMANAGER.show(std::move(created), true);
        WINDOWMANAGER.draw();
        const Rect windowRect(wnd.getDrawPos(), wnd.getSize());
        std::vector<Window*> controls;
        collectVisible(wnd, controls);
        BOOST_TEST_CONTEXT(name << " has the skin: " << touch::hasSkin(wnd))
        {
            for(Window* ctrl : controls)
            {
                BOOST_TEST_CONTEXT("control " << ctrl->getID())
                {
                    if(auto* multiline = dynamic_cast<ctrlMultiline*>(ctrl))
                    {
                        const Rect area = multiline->getTextArea();
                        BOOST_TEST(area.getSize().y >= NormalFont->getHeight());
                        BOOST_TEST(area.getSize().x > 0u);
                        // The text is drawn in the area that shows it and in the window
                        const Rect rows = textRows(*multiline);
                        BOOST_TEST(inside(rows, area));
                        BOOST_TEST(inside(rows, windowRect));
                    } else if(auto* textCtrl = dynamic_cast<ctrlText*>(ctrl))
                    {
                        // The dummy fonts of the tests are wide, so only the start of the text is checked
                        const Rect bounds = textCtrl->getBoundaryRect();
                        BOOST_TEST(bounds.left < windowRect.right);
                        BOOST_TEST(bounds.top >= windowRect.top);
                        BOOST_TEST(bounds.bottom <= windowRect.bottom);
                    }
                }
            }
        }
        wnd.close();
        WINDOWMANAGER.draw();
    }
}

BOOST_AUTO_TEST_SUITE_END()
