// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Tables as cards on narrow screens (ctrlTable::SetCardColumns, touch/TableCards.h) and the dropdown of the categories
// of the map selection

#include "Loader.h"
#include "PointOutput.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlList.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlTextButton.h"
#include "desktops/Desktop.h"
#include "desktops/dskCampaignSelection.h"
#include "desktops/dskLAN.h"
#include "desktops/dskLobby.h"
#include "desktops/dskSelectMap.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "ingameWindows/iwPlayReplay.h"
#include "ingameWindows/iwSave.h"
#include "layoutSizes.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "network/CreateServerInfo.h"
#include "ogl/glFont.h"
#include "stubLogo.h"
#include "touch/LanPage.h"
#include "touch/LobbyPage.h"
#include "touch/MenuPage.h"
#include "touch/PagePlayReplay.h"
#include "touch/PageSaveLoad.h"
#include "touch/PageSelectMap.h"
#include "touch/PageTools.h"
#include "touch/ScrollPanel.h"
#include "touch/SortDirectionButton.h"
#include "touch/TableCards.h"
#include "touch/TableSort.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include <boost/test/unit_test.hpp>
#include <memory>
#include <string>
#include <vector>

namespace {
/// An empty desktop to switch to at the end, so the menus are destroyed before the screen changes back
class EmptyDesktop : public Desktop
{
public:
    EmptyDesktop() : Desktop(nullptr) {}
};

const CreateServerInfo serverInfo(ServerType::Local, 3665, "Unlimited Play");

struct CardFixture : uiHelper::Fixture
{
    touch::TouchDeviceOverride touchDevice{true};
    StubLogoScope stubLogo;
    const Extent oldSize = VIDEODRIVER.getRenderSize();
    const unsigned oldScale = VIDEODRIVER.getGuiScale().percent();
    const ScreenInsets oldInsets = uiHelper::getVideoDriver()->screenInsets_;
    /// Windows remember their place, which is restored afterwards
    const decltype(SETTINGS.windows.persistentSettings) oldWindowSettings = SETTINGS.windows.persistentSettings;

    ~CardFixture()
    {
        WINDOWMANAGER.switchTo(std::make_unique<EmptyDesktop>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.draw();
        SETTINGS.windows.persistentSettings = oldWindowSettings;
        uiHelper::getVideoDriver()->screenInsets_ = oldInsets;
        VIDEODRIVER.resizeScreen(VideoMode(oldSize.x, oldSize.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(oldScale);
    }

    static void setScreen(const layoutSizes::Size& size, const ScreenInsets& insets = ScreenInsets{})
    {
        uiHelper::getVideoDriver()->screenInsets_ = insets;
        VIDEODRIVER.resizeScreen(VideoMode(size.x, size.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(100);
    }

    template<class D, class... Args>
    D* showDesktop(const layoutSizes::Size& size, Args&&... args)
    {
        setScreen(size);
        auto* desktop = static_cast<D*>(WINDOWMANAGER.switchTo(std::make_unique<D>(std::forward<Args>(args)...)));
        WINDOWMANAGER.draw();
        return desktop;
    }

    template<class W, class... Args>
    W& showWindow(const layoutSizes::Size& size, Args&&... args)
    {
        setScreen(size);
        WINDOWMANAGER.switchTo(std::make_unique<EmptyDesktop>());
        WINDOWMANAGER.draw();
        auto& wnd = WINDOWMANAGER.show(std::make_unique<W>(std::forward<Args>(args)...));
        WINDOWMANAGER.draw();
        return wnd;
    }

    static void click(const DrawPoint& pos)
    {
        MouseCoords mc(pos);
        mc.ldown = true;
        WINDOWMANAGER.msgLeftDown(mc);
        mc.ldown = false;
        WINDOWMANAGER.msgLeftUp(mc);
    }

    static DrawPoint center(const Window& wnd)
    {
        const Rect rect = wnd.getDrawRect();
        return DrawPoint((rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2);
    }
};

const layoutSizes::Size iPadLandscape{1194, 834, "iPad landscape"};
const layoutSizes::Size iPadPortrait{834, 1194, "iPad portrait"};
const layoutSizes::Size iPhonePortrait{375, 812, "iPhone portrait"};
const layoutSizes::Size iPhoneLandscape{812, 375, "iPhone landscape"};
const layoutSizes::Size smallestWindow{375, 375, "smallest window"};
/// Sizes whose width is certainly too small for the columns (the iPhone in landscape is wide enough for them in some
/// menus, so it is not in this list)
const std::vector<layoutSizes::Size> narrowSizes = {iPhonePortrait, smallestWindow};
const std::vector<layoutSizes::Size> wideSizes = {iPadLandscape, iPadPortrait};

/// Rows with long values (the heading still fits a phone)
void fillRows(ctrlTable& table, const std::vector<std::string>& row, const unsigned count = 12)
{
    table.deleteAllItems();
    for(unsigned i = 0; i < count; ++i)
    {
        std::vector<std::string> copy = row;
        copy[0] += " " + std::to_string(i);
        table.addRow(copy);
    }
    WINDOWMANAGER.draw();
}

/// Cards (no header, every line fits its space, rows for fingers) or columns (headers) as expected
void checkTable(ctrlTable& table, const bool expectCards)
{
    BOOST_TEST_REQUIRE(table.getCardColumns().has_value() == expectCards);
    const auto* header = table.getCtrl<ctrlButton>(1);
    BOOST_TEST_REQUIRE(header);
    // Cards have no column headers (which were cut to "Pla..." on a phone), columns keep theirs
    BOOST_TEST(header->isVisible() == !expectCards);
    if(!expectCards)
        return;
    const unsigned width = table.getCardTextWidth();
    BOOST_TEST_REQUIRE(table.getNumRows() > 0u);
    for(unsigned row = 0; row < table.getNumRows(); ++row)
    {
        const touch::CardText text = table.getCardText(row);
        BOOST_TEST_REQUIRE(text.headingFont);
        BOOST_TEST(text.headingFont->getWidth(text.heading) <= width);
        BOOST_TEST(!text.details.empty());
        BOOST_TEST(text.details.size() <= touch::maxCardDetailLines);
        for(const std::string& line : text.details)
            BOOST_TEST(text.detailFont->getWidth(line) <= width);
    }
    // A row is as high as a finger needs (at least 40 points; the test screen has one pixel per point)
    BOOST_TEST(touch::cardRowHeight(*table.getCardColumns(), *NormalFont, *SmallFont) >= 40u);
}

const std::vector<std::string> mapRow = {
  "A Long Map Name", "An Author With A Long Name", "3", "Greenland", "256x256", ""};
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchTableCards, CardFixture)

BOOST_AUTO_TEST_CASE(CardTextFitsItsWidthAndLeavesNothingHalf)
{
    const std::vector<touch::CardDetail> details = {
      {"Player", "3"}, {"Size", "256x256"}, {"Type", "Greenland"}, {"Author", "An Author With A Long Name"}};
    for(const unsigned width : {80u, 150u, 200u, 300u, 400u, 800u})
    {
        const touch::CardText text = touch::makeCardText(*NormalFont, *SmallFont, "Map", details, width);
        BOOST_TEST_CONTEXT("width " << width)
        {
            BOOST_TEST(text.details.size() <= touch::maxCardDetailLines);
            for(const std::string& line : text.details)
                BOOST_TEST(text.detailFont->getWidth(line) <= width);
        }
    }
    // Wide: everything in one line, in the order of the columns, with the labels
    const touch::CardText wide = touch::makeCardText(*NormalFont, *SmallFont, "Map", details, 4000);
    BOOST_TEST_REQUIRE(wide.details.size() == 1u);
    BOOST_TEST(wide.details[0].find("Player: 3") == 0u);
    BOOST_TEST(wide.details[0].find("Author: An Author With A Long Name") != std::string::npos);
    BOOST_TEST(wide.heading == "Map");
}

BOOST_AUTO_TEST_CASE(CardTextLeavesOutEmptyValuesAndDropsTheLabelOfAnItemThatDoesNotFit)
{
    const touch::CardText empty =
      touch::makeCardText(*NormalFont, *SmallFont, "Map", {{"Player", ""}, {"Size", "5"}}, 4000);
    BOOST_TEST_REQUIRE(empty.details.size() == 1u);
    BOOST_TEST(empty.details[0] == "Size: 5");
    // The value fits alone, but not with its label
    const std::string value = "Some Value";
    const unsigned width = SmallFont->getWidth(value) + 2;
    const touch::CardText text = touch::makeCardText(*NormalFont, *SmallFont, "Map", {{"Description", value}}, width);
    BOOST_TEST_REQUIRE(text.details.size() == 1u);
    BOOST_TEST(text.details[0] == value);
    // Not even the value fits: it is left out instead of being cut
    const touch::CardText none = touch::makeCardText(*NormalFont, *SmallFont, "Map", {{"Description", value}}, 8);
    BOOST_TEST(none.details.empty());
}

BOOST_AUTO_TEST_CASE(CardTextUsesTheSmallFontForAHeadingThatDoesNotFit)
{
    const std::string heading = "A Rather Long Heading";
    const unsigned normal = NormalFont->getWidth(heading);
    const unsigned small = SmallFont->getWidth(heading);
    if(small >= normal)
        return;
    const touch::CardText text = touch::makeCardText(*NormalFont, *SmallFont, heading, {}, (normal + small) / 2);
    BOOST_TEST(text.headingFont == SmallFont);
    const touch::CardText fits = touch::makeCardText(*NormalFont, *SmallFont, heading, {}, normal);
    BOOST_TEST(fits.headingFont == NormalFont);
}

BOOST_AUTO_TEST_CASE(CardRowIsHighEnoughForFingersAndForItsLines)
{
    touch::CardColumns columns;
    BOOST_TEST(touch::cardRowHeight(columns, *NormalFont, *SmallFont) >= 56u);
    columns.rowHeightPt = 10.f;
    // Never lower than its three lines need
    BOOST_TEST(touch::cardRowHeight(columns, *NormalFont, *SmallFont)
               >= NormalFont->getHeight() + 2u * SmallFont->getHeight());
}

BOOST_AUTO_TEST_CASE(MapTableShowsCardsOnNarrowScreensAndColumnsOnWideOnes)
{
    for(const bool narrow : {true, false})
    {
        for(const auto& size : narrow ? narrowSizes : wideSizes)
        {
            BOOST_TEST_CONTEXT(size.name)
            {
                auto* desktop = showDesktop<dskSelectMap>(size, serverInfo);
                auto* table = desktop->getCtrl<ctrlTable>(1);
                BOOST_TEST_REQUIRE(table);
                fillRows(*table, mapRow);
                checkTable(*table, narrow);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(MapCardShowsThePlayersWithoutALabelAndTheOthersWithOne)
{
    auto* desktop = showDesktop<dskSelectMap>(iPhonePortrait, serverInfo);
    auto* table = desktop->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE(table);
    // The real cells say "3 Player" already
    fillRows(*table, {"A Map", "Author", "3 Player", "Greenland", "64x64", ""});
    BOOST_TEST_REQUIRE(table->getCardColumns().has_value());
    const touch::CardText text = table->getCardText(0);
    BOOST_TEST_REQUIRE(!text.details.empty());
    BOOST_TEST(text.details[0].rfind("3 Player", 0) == 0u);
    BOOST_TEST(text.details[0].find("Size: 64x64") != std::string::npos);
}

BOOST_AUTO_TEST_CASE(MapSelectionDoesNotScrollWhereTheTableHasRoom)
{
    // The table takes the room that is left, so the page itself has nothing to scroll
    for(const auto& size : {iPhonePortrait, iPhoneLandscape, iPadLandscape, iPadPortrait})
    {
        BOOST_TEST_CONTEXT(size.name)
        {
            auto* desktop = showDesktop<dskSelectMap>(size, serverInfo);
            const auto* panel = desktop->getCtrl<touch::ScrollPanel>(touch::pageBodyId);
            BOOST_TEST_REQUIRE(panel);
            BOOST_TEST(panel->getContentHeight() <= panel->getViewport().getSize().y);
        }
    }
}

BOOST_AUTO_TEST_CASE(MapTableModeFollowsItsWidthAtEverySize)
{
    for(const auto& size : layoutSizes::sizes)
    {
        BOOST_TEST_CONTEXT(size.name << " " << size.x << "x" << size.y)
        {
            auto* desktop = showDesktop<dskSelectMap>(size, serverInfo);
            auto* table = desktop->getCtrl<ctrlTable>(1);
            BOOST_TEST_REQUIRE(table);
            fillRows(*table, mapRow);
            // Cards exactly where the columns would not fit; both are readable
            const bool narrow = static_cast<int>(table->getSize().x) < touch::cardRowsBelowWidth;
            checkTable(*table, narrow);
            // The table is never too small for a few rows (it scrolls itself); cards are rows of the height of a finger
            BOOST_TEST(table->getSize().y >= 40u);
        }
    }
}

BOOST_AUTO_TEST_CASE(MapTableSwitchesBetweenCardsAndColumnsWhileTheScreenIsDragged)
{
    auto* desktop = showDesktop<dskSelectMap>(iPadLandscape, serverInfo);
    auto* table = desktop->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE(table);
    fillRows(*table, mapRow);
    checkTable(*table, false);
    setScreen(iPhonePortrait);
    WINDOWMANAGER.draw();
    checkTable(*table, true);
    setScreen(iPadLandscape);
    WINDOWMANAGER.draw();
    checkTable(*table, false);
}

BOOST_AUTO_TEST_CASE(CardsAreSelectedAtTheRowUnderTheFinger)
{
    auto* desktop = showDesktop<dskSelectMap>(iPhonePortrait, serverInfo);
    auto* table = desktop->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE(table);
    fillRows(*table, mapRow);
    BOOST_TEST_REQUIRE(table->getCardColumns().has_value());
    const unsigned rowHeight = touch::cardRowHeight(*table->getCardColumns(), *NormalFont, *SmallFont);
    const Rect rect = table->getDrawRect();
    for(const unsigned row : {0u, 1u, 3u})
    {
        click(DrawPoint(rect.left + 20, rect.top + 2 + static_cast<int>(row * rowHeight + rowHeight / 2)));
        BOOST_TEST_REQUIRE(table->getSelection().has_value());
        BOOST_TEST(*table->getSelection() == row);
        // Drawing a selected card works
        WINDOWMANAGER.draw();
    }
}

BOOST_AUTO_TEST_CASE(SaveLoadAndReplayListsAreCardsInFullScreenOnly)
{
    const std::vector<std::string> saveRow = {"My Long Savegame", "A Long Map Name", "07.11.2026 - 10:20", "01:23:45",
                                              ""};
    const std::vector<std::string> replayRow = {"A Long Replay Name", "07.11.2026 - 10:20", "Player One, Computer",
                                                "01:23:45", ""};
    // A full screen page shows cards, a window (as large as the classic one) keeps its columns
    for(const auto& size : {iPhonePortrait, iPhoneLandscape, smallestWindow, iPadPortrait, iPadLandscape})
    {
        const bool phonePortrait = size.x <= 400;
        BOOST_TEST_CONTEXT(size.name << " load")
        {
            auto& wnd = showWindow<iwLoad>(size, serverInfo);
            auto* table = wnd.getCtrl<ctrlTable>(touch::saveLoadTableId);
            BOOST_TEST_REQUIRE(table);
            const bool fullScreen = touch::isFullScreenWindow(wnd);
            BOOST_TEST(fullScreen == (phonePortrait || size.y <= 400));
            fillRows(*table, saveRow);
            checkTable(*table, fullScreen);
        }
        BOOST_TEST_CONTEXT(size.name << " save")
        {
            auto& wnd = showWindow<iwSave>(size);
            auto* table = wnd.getCtrl<ctrlTable>(touch::saveLoadTableId);
            BOOST_TEST_REQUIRE(table);
            fillRows(*table, saveRow);
            checkTable(*table, touch::isFullScreenWindow(wnd));
        }
        BOOST_TEST_CONTEXT(size.name << " replay")
        {
            auto& wnd = showWindow<iwPlayReplay>(size);
            auto* table = wnd.getCtrl<ctrlTable>(touch::replayTableId);
            BOOST_TEST_REQUIRE(table);
            const bool fullScreen = touch::isFullScreenWindow(wnd);
            BOOST_TEST((fullScreen || !phonePortrait));
            fillRows(*table, replayRow);
            checkTable(*table, fullScreen);
        }
    }
}

BOOST_AUTO_TEST_CASE(LanAndLobbyGamesAreCardsOnNarrowScreens)
{
    const std::vector<std::string> gameRow = {"1", "A Long Game Name", "A Long Map Name", "1/3", "0.9.5"};
    const std::vector<std::string> lobbyRow = {"1", "A Long Game Name", "A Long Map Name", "1/3", "0.9.5", "35"};
    for(const bool narrow : {true, false})
    {
        for(const auto& size : narrow ? narrowSizes : wideSizes)
        {
            BOOST_TEST_CONTEXT(size.name << " LAN")
            {
                auto* desktop = showDesktop<dskLAN>(size);
                auto* table = desktop->getCtrl<ctrlTable>(touch::lanServerTableId);
                BOOST_TEST_REQUIRE(table);
                table->deleteAllItems();
                for(unsigned i = 0; i < 8; ++i)
                {
                    std::vector<std::string> row = gameRow;
                    row[1] += " " + std::to_string(i);
                    table->addRow(row);
                }
                WINDOWMANAGER.draw();
                checkTable(*table, narrow);
            }
            BOOST_TEST_CONTEXT(size.name << " lobby")
            {
                auto* desktop = showDesktop<dskLobby>(size);
                auto* table = desktop->getCtrl<ctrlTable>(touch::lobbyGamesTableId);
                BOOST_TEST_REQUIRE(table);
                table->deleteAllItems();
                for(unsigned i = 0; i < 8; ++i)
                {
                    std::vector<std::string> row = lobbyRow;
                    row[1] += " " + std::to_string(i);
                    table->addRow(row);
                }
                WINDOWMANAGER.draw();
                // The heading is the name of the game, the second column
                checkTable(*table, narrow);
                // The list of players stays a table
                const auto* players = desktop->getCtrl<ctrlTable>(touch::lobbyPlayersTableId);
                BOOST_TEST_REQUIRE(players);
                BOOST_TEST(!players->getCardColumns().has_value());
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(CampaignTableIsCardsOnNarrowScreens)
{
    const CreateServerInfo csi(ServerType::Local, 3665, "Campaign");
    for(const bool narrow : {true, false})
    {
        for(const auto& size : narrow ? narrowSizes : std::vector<layoutSizes::Size>{iPadLandscape})
        {
            BOOST_TEST_CONTEXT(size.name)
            {
                setScreen(size);
                auto* desktop = static_cast<dskCampaignSelection*>(
                  WINDOWMANAGER.switchTo(std::make_unique<dskCampaignSelection>(csi)));
                // The table is filled by a timer
                WINDOWMANAGER.draw();
                WINDOWMANAGER.draw();
                auto* table = desktop->getCtrl<ctrlTable>(1);
                BOOST_TEST_REQUIRE(table);
                BOOST_TEST(table->getCardColumns().has_value() == narrow);
                BOOST_TEST(table->getCtrl<ctrlButton>(1)->isVisible() == !narrow);
                // A campaign with a long description (the campaigns of the test setup may be none)
                table->addRow(
                  {"A Campaign Title", "A rather long description of this campaign", "An Author", "12", "Medium", ""});
                WINDOWMANAGER.draw();
                if(narrow)
                {
                    BOOST_TEST_REQUIRE(table->getNumRows() > 0u);
                    const unsigned width = table->getCardTextWidth();
                    for(unsigned row = 0; row < table->getNumRows(); ++row)
                    {
                        const touch::CardText text = table->getCardText(row);
                        for(const std::string& line : text.details)
                            BOOST_TEST(text.detailFont->getWidth(line) <= width);
                    }
                }
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(CategoryDropdownReplacesTheButtonsOnNarrowAndLowScreens)
{
    for(const auto& size : {iPhonePortrait, iPhoneLandscape, smallestWindow, layoutSizes::Size{1194, 480, "low 1194"}})
    {
        BOOST_TEST_CONTEXT(size.name)
        {
            auto* desktop = showDesktop<dskSelectMap>(size, serverInfo);
            const auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
            BOOST_TEST_REQUIRE(page);
            const ctrlComboBox* combo = page->categoryCombo();
            BOOST_TEST_REQUIRE(combo);
            BOOST_TEST(combo->isVisible());
            BOOST_TEST(combo->getDrawRect().getSize().y >= 40u);
            BOOST_TEST(combo->getNumItems() == 9u);
            const auto* group = desktop->getCtrl<ctrlOptionGroup>(10);
            BOOST_TEST_REQUIRE(group);
            BOOST_TEST(!group->isVisible());
            // The dropdown is above the table or left of the preview, never over the table
            const auto* table = desktop->getCtrl<ctrlTable>(1);
            BOOST_TEST_REQUIRE(table);
            BOOST_TEST(combo->getDrawRect().bottom <= table->getDrawRect().top);
        }
    }
    for(const auto& size : wideSizes)
    {
        BOOST_TEST_CONTEXT(size.name)
        {
            auto* desktop = showDesktop<dskSelectMap>(size, serverInfo);
            const auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
            BOOST_TEST_REQUIRE(page);
            BOOST_TEST(!page->categoryCombo()->isVisible());
            BOOST_TEST(desktop->getCtrl<ctrlOptionGroup>(10)->isVisible());
        }
    }
}

BOOST_AUTO_TEST_CASE(CategoryDropdownChoosesTheCategories)
{
    auto* desktop = showDesktop<dskSelectMap>(iPhonePortrait, serverInfo);
    auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
    BOOST_TEST_REQUIRE(page);
    ctrlComboBox* combo = page->categoryCombo();
    BOOST_TEST_REQUIRE(combo);
    auto* group = desktop->getCtrl<ctrlOptionGroup>(10);
    auto* table = desktop->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE((group && table));
    // The dropdown starts with the category of the buttons (RTTR)
    BOOST_TEST(combo->getSelection().value_or(99u) == group->getSelection());
    for(unsigned category = 0; category < 9; ++category)
    {
        // The same texts as the buttons
        const auto* button = group->getCtrl<ctrlTextButton>(category);
        BOOST_TEST_REQUIRE(button);
        BOOST_TEST(combo->getText(category) == button->getText());
        const unsigned other = (category + 4) % 9;
        // A table that would not be refilled by the category: remember a row only the category can remove
        table->addRow({"Marker " + std::to_string(category), "", "", "", "", ""});
        combo->setSelection(other);
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT("category " << other)
        {
            BOOST_TEST(group->getSelection() == other);
            // Choosing a category empties and fills the table (the marker row is gone)
            for(unsigned row = 0; row < table->getNumRows(); ++row)
                BOOST_TEST(table->getItemText(row, 0).rfind("Marker", 0) != 0u);
            BOOST_TEST(combo->getSelection().value_or(99u) == other);
        }
    }
}

BOOST_AUTO_TEST_CASE(CategoryDropdownCanBeTapped)
{
    auto* desktop = showDesktop<dskSelectMap>(iPhonePortrait, serverInfo);
    auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
    BOOST_TEST_REQUIRE(page);
    ctrlComboBox* combo = page->categoryCombo();
    BOOST_TEST_REQUIRE(combo);
    auto* group = desktop->getCtrl<ctrlOptionGroup>(10);
    BOOST_TEST_REQUIRE(group);
    BOOST_TEST_REQUIRE(group->getSelection() != 1u);
    click(center(*combo));
    auto* list = combo->getCtrl<ctrlList>(0);
    BOOST_TEST_REQUIRE(list->isVisible());
    WINDOWMANAGER.draw();
    const Rect listRect = list->getDrawRect();
    const auto rowHeight = static_cast<int>(list->getRowHeight());
    // The second entry ("New maps")
    click(DrawPoint(listRect.left + 10, listRect.top + 2 + rowHeight + rowHeight / 2));
    WINDOWMANAGER.draw();
    BOOST_TEST(!list->isVisible());
    BOOST_TEST(group->getSelection() == 1u);
    BOOST_TEST(combo->getSelection().value_or(99u) == 1u);
}

namespace {
/// Three maps in an order that matches no column
void fillSortRows(ctrlTable& table)
{
    table.deleteAllItems();
    table.addRow({"Charlie", "Zed", "3 Player", "Greenland", "64x64", ""});
    table.addRow({"alpha", "Amy", "2 Player", "Winter", "128x128", ""});
    table.addRow({"Bravo", "Max", "4 Player", "Greenland", "32x32", ""});
    WINDOWMANAGER.draw();
}

std::vector<std::string> names(const ctrlTable& table)
{
    std::vector<std::string> result;
    for(unsigned row = 0; row < table.getNumRows(); ++row)
        result.push_back(table.getItemText(row, 0));
    return result;
}

/// Choose an entry of the dropdown as a tap on it does
void chooseSortEntry(touch::SelectMapPage& page, const unsigned item)
{
    page.sortBar().combo()->getCtrl<ctrlList>(0)->setSelection(item);
    WINDOWMANAGER.draw();
}
} // namespace

BOOST_AUTO_TEST_CASE(SortBarIsThereExactlyWhileTheTableShowsCards)
{
    for(const auto& size : layoutSizes::sizes)
    {
        BOOST_TEST_CONTEXT(size.name << " " << size.x << "x" << size.y)
        {
            auto* desktop = showDesktop<dskSelectMap>(size, serverInfo);
            auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
            const auto* table = desktop->getCtrl<ctrlTable>(1);
            BOOST_TEST_REQUIRE((page && table));
            const touch::SortDirectionButton* button = page->sortBar().button();
            const ctrlComboBox* combo = page->sortBar().combo();
            BOOST_TEST_REQUIRE((combo && button));
            BOOST_TEST(combo->isVisible() == table->getCardColumns().has_value());
            BOOST_TEST(button->isVisible() == combo->isVisible());
            if(!combo->isVisible())
                continue;
            // The titles of the columns that exist (no invented text), one per visible column
            BOOST_TEST(combo->getNumItems() == 5u);
            BOOST_TEST(combo->getText(0) == table->getColumn(0).title);
            const Rect comboRect = combo->getDrawRect();
            const Rect buttonRect = button->getDrawRect();
            const Rect tableRect = table->getDrawRect();
            // Fingers: both are at least 40 high, the button is square, a title is whole in the box
            BOOST_TEST(comboRect.getSize().y >= 40u);
            BOOST_TEST(buttonRect.getSize().x == buttonRect.getSize().y);
            BOOST_TEST(buttonRect.getSize().y == comboRect.getSize().y);
            BOOST_TEST(comboRect.getSize().x >= page->sortBar().minComboWidth() + comboRect.getSize().y);
            // Above the table, the same left and right edge as the table, no overlap
            BOOST_TEST(buttonRect.bottom <= tableRect.top);
            BOOST_TEST(comboRect.right <= buttonRect.left);
            BOOST_TEST(buttonRect.right == tableRect.right);
            BOOST_TEST(comboRect.left >= tableRect.left);
            // The category dropdown does not overlap the sort bar (if it is shown)
            const ctrlComboBox* categories = page->categoryCombo();
            if(categories && categories->isVisible())
            {
                const Rect categoryRect = categories->getDrawRect();
                const bool apart = categoryRect.right <= comboRect.left || categoryRect.bottom <= comboRect.top;
                BOOST_TEST(apart);
                BOOST_TEST(categoryRect.left == tableRect.left);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(MapSelectionFooterIsFlushWithTheContent)
{
    // Where the table spans the width (not beside the preview)
    for(const auto& size : {iPhonePortrait, smallestWindow, layoutSizes::Size{420, 834, "iPad narrow"}})
    {
        BOOST_TEST_CONTEXT(size.name)
        {
            auto* desktop = showDesktop<dskSelectMap>(size, serverInfo);
            const auto* table = desktop->getCtrl<ctrlTable>(1);
            BOOST_TEST_REQUIRE(table);
            const Rect tableRect = table->getDrawRect();
            int left = 100000, right = -100000;
            for(const unsigned id : {3u, 4u, 5u, 6u, 7u})
            {
                const auto* button = desktop->getCtrl<ctrlButton>(id);
                if(!button || !button->isVisible())
                    continue;
                left = std::min(left, button->getDrawRect().left);
                right = std::max(right, button->getDrawRect().right);
            }
            // The scroll bar lies inside the table, so the table has the same margins as the footer
            BOOST_TEST(left == tableRect.left);
            BOOST_TEST(right == tableRect.right);
        }
    }
}

BOOST_AUTO_TEST_CASE(SortDropdownSortsLikeATapOnTheHeader)
{
    auto* desktop = showDesktop<dskSelectMap>(iPhonePortrait, serverInfo);
    auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
    auto* table = desktop->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE((page && table));
    fillSortRows(*table);
    // The map selection sorts by name when it is created; the bar shows that (no empty box)
    BOOST_TEST(table->getSortColumn() == 0);
    BOOST_TEST(page->sortBar().sortedColumn() == 0);
    BOOST_TEST(page->sortBar().combo()->getSelection().value_or(99u) == 0u);
    BOOST_TEST(page->sortBar().button()->getEnabled());

    chooseSortEntry(*page, 2);
    BOOST_TEST((names(*table) == std::vector<std::string>{"alpha", "Charlie", "Bravo"}));
    chooseSortEntry(*page, 0);
    BOOST_TEST(table->getSortColumn() == 0);
    BOOST_TEST((table->getSortDirection() == TableSortDir::Ascending));
    BOOST_TEST((names(*table) == std::vector<std::string>{"alpha", "Bravo", "Charlie"}));
    BOOST_TEST(page->sortBar().button()->getEnabled());

    // The size column sorts by area, not by text
    chooseSortEntry(*page, 4);
    BOOST_TEST(table->getSortColumn() == 4);
    BOOST_TEST((names(*table) == std::vector<std::string>{"Bravo", "Charlie", "alpha"}));

    // The same result as the tap on the header of a table that is wide enough
    const std::vector<std::string> bySortBar = names(*table);
    auto* wideDesktop = showDesktop<dskSelectMap>(iPadLandscape, serverInfo);
    auto* wideTable = wideDesktop->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE(wideTable);
    fillSortRows(*wideTable);
    wideTable->msgButtonClick(5);
    BOOST_TEST((names(*wideTable) == bySortBar));
}

BOOST_AUTO_TEST_CASE(SortDirectionButtonReversesTheOrder)
{
    auto* desktop = showDesktop<dskSelectMap>(iPhonePortrait, serverInfo);
    auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
    auto* table = desktop->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE((page && table));
    fillSortRows(*table);
    BOOST_TEST((names(*table) == std::vector<std::string>{"alpha", "Bravo", "Charlie"}));
    click(center(*page->sortBar().button()));
    WINDOWMANAGER.draw();
    BOOST_TEST((table->getSortDirection() == TableSortDir::Descending));
    BOOST_TEST((names(*table) == std::vector<std::string>{"Charlie", "Bravo", "alpha"}));
    BOOST_TEST((page->sortBar().button()->getDirection() == TableSortDir::Descending));
    click(center(*page->sortBar().button()));
    WINDOWMANAGER.draw();
    BOOST_TEST((table->getSortDirection() == TableSortDir::Ascending));
    BOOST_TEST((names(*table) == std::vector<std::string>{"alpha", "Bravo", "Charlie"}));
    // Choosing another column starts ascending again
    click(center(*page->sortBar().button()));
    chooseSortEntry(*page, 2);
    BOOST_TEST(table->getSortColumn() == 2);
    BOOST_TEST((table->getSortDirection() == TableSortDir::Ascending));
    BOOST_TEST((names(*table) == std::vector<std::string>{"alpha", "Charlie", "Bravo"}));
}

BOOST_AUTO_TEST_CASE(SortSurvivesFillingTheTableAgainAndNewRows)
{
    auto* desktop = showDesktop<dskSelectMap>(iPhonePortrait, serverInfo);
    auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
    auto* table = desktop->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE((page && table));
    fillSortRows(*table);
    chooseSortEntry(*page, 0);
    // Another category empties and fills the table: the order is applied again
    fillSortRows(*table);
    BOOST_TEST((names(*table) == std::vector<std::string>{"alpha", "Bravo", "Charlie"}));
    // A row that comes later (a LAN game) takes its place
    table->addRow({"Aaron", "Q", "2 Player", "Winter", "64x64", ""});
    WINDOWMANAGER.draw();
    BOOST_TEST((names(*table) == std::vector<std::string>{"Aaron", "alpha", "Bravo", "Charlie"}));
    BOOST_TEST(page->sortBar().sortedColumn() == 0);
}

namespace {
/// The sort bar is above the table with the same left and right edge, the controls are fingers high and nothing
/// overlaps; `shown` says whether the table shows cards (and so has the bar)
void checkSortBarPlace(const touch::TableSortBar& bar, const ctrlTable& table, const unsigned titles)
{
    const bool shown = table.getCardColumns().has_value();
    BOOST_TEST_REQUIRE((bar.combo() && bar.button()));
    BOOST_TEST(bar.combo()->isVisible() == shown);
    BOOST_TEST(bar.button()->isVisible() == shown);
    if(!shown)
        return;
    BOOST_TEST(bar.combo()->getNumItems() == titles);
    const Rect comboRect = bar.combo()->getDrawRect();
    const Rect buttonRect = bar.button()->getDrawRect();
    const Rect tableRect = table.getDrawRect();
    BOOST_TEST(comboRect.getSize().y >= 40u);
    BOOST_TEST(buttonRect.getSize().x == buttonRect.getSize().y);
    BOOST_TEST(buttonRect.bottom <= tableRect.top);
    BOOST_TEST(comboRect.right <= buttonRect.left);
    BOOST_TEST(comboRect.left == tableRect.left);
    BOOST_TEST(buttonRect.right == tableRect.right);
}
} // namespace

BOOST_AUTO_TEST_CASE(LanAndLobbyGameListsHaveNoSortBar)
{
    // There are only a few servers, so the lists of games are not sortable by a bar (it only confuses)
    for(const auto& size : layoutSizes::sizes)
    {
        BOOST_TEST_CONTEXT(size.name)
        {
            auto* lan = showDesktop<dskLAN>(size);
            BOOST_TEST(lan->getCtrl<Window>(touch::sortComboId) == nullptr);
            BOOST_TEST(lan->getCtrl<Window>(touch::sortButtonId) == nullptr);
            auto* lobby = showDesktop<dskLobby>(size);
            BOOST_TEST(lobby->getCtrl<Window>(touch::sortComboId) == nullptr);
            BOOST_TEST(lobby->getCtrl<Window>(touch::sortButtonId) == nullptr);
        }
    }
}

BOOST_AUTO_TEST_CASE(SortBarOfSaveLoadAndReplayIsThereInFullScreenOnly)
{
    for(const auto& size : layoutSizes::sizes)
    {
        BOOST_TEST_CONTEXT(size.name << " load")
        {
            auto& wnd = showWindow<iwLoad>(size, serverInfo);
            auto* table = wnd.getCtrl<ctrlTable>(touch::saveLoadTableId);
            auto* bar = touch::findSortBar(wnd);
            BOOST_TEST_REQUIRE((table && bar));
            // Filename, Map, Time, Game Time
            checkSortBarPlace(*bar, *table, 4);
            BOOST_TEST(table->getCardColumns().has_value() == touch::isFullScreenWindow(wnd));
        }
        BOOST_TEST_CONTEXT(size.name << " save")
        {
            auto& wnd = showWindow<iwSave>(size);
            auto* table = wnd.getCtrl<ctrlTable>(touch::saveLoadTableId);
            auto* bar = touch::findSortBar(wnd);
            BOOST_TEST_REQUIRE((table && bar));
            checkSortBarPlace(*bar, *table, 4);
        }
        BOOST_TEST_CONTEXT(size.name << " replay")
        {
            auto& wnd = showWindow<iwPlayReplay>(size);
            auto* table = wnd.getCtrl<ctrlTable>(touch::replayTableId);
            auto* bar = touch::findSortBar(wnd);
            BOOST_TEST_REQUIRE((table && bar));
            // Filename, Stocktaking date, Player, Length
            checkSortBarPlace(*bar, *table, 4);
        }
    }
}

BOOST_AUTO_TEST_CASE(SortBarOfAFullScreenListSortsAndKeepsTheOrderWhenFilledAgain)
{
    auto& wnd = showWindow<iwPlayReplay>(iPhonePortrait);
    auto* table = wnd.getCtrl<ctrlTable>(touch::replayTableId);
    auto* bar = touch::findSortBar(wnd);
    BOOST_TEST_REQUIRE((table && bar));
    BOOST_TEST_REQUIRE(table->getCardColumns().has_value());
    // The window sorts the replays by their date, newest first, and the bar shows it
    WINDOWMANAGER.draw();
    BOOST_TEST(bar->sortedColumn() == 1);
    table->deleteAllItems();
    table->addRow({"b", "01.01.2026 - 10:00", "X", "00:10:00", ""});
    table->addRow({"a", "02.01.2026 - 10:00", "Y", "00:20:00", ""});
    table->addRow({"c", "03.01.2026 - 10:00", "Z", "00:05:00", ""});
    WINDOWMANAGER.draw();
    // Newest first
    BOOST_TEST(table->getItemText(0, 0) == "c");
    bar->combo()->getCtrl<ctrlList>(0)->setSelection(0);
    WINDOWMANAGER.draw();
    BOOST_TEST(table->getItemText(0, 0) == "a");
    BOOST_TEST(table->getItemText(2, 0) == "c");
}

BOOST_AUTO_TEST_CASE(SortBarFollowsASortByHeader)
{
    auto* desktop = showDesktop<dskSelectMap>(iPadLandscape, serverInfo);
    auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
    auto* table = desktop->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE((page && table));
    fillSortRows(*table);
    // The table is wide: the header sorts (descending after two taps), the bar is hidden
    table->msgButtonClick(3);
    table->msgButtonClick(3);
    BOOST_TEST((table->getSortDirection() == TableSortDir::Descending));
    setScreen(iPhonePortrait);
    WINDOWMANAGER.draw();
    BOOST_TEST(page->sortBar().combo()->isVisible());
    BOOST_TEST(page->sortBar().sortedColumn() == 2);
    BOOST_TEST(page->sortBar().combo()->getSelection().value_or(99u) == 2u);
    BOOST_TEST((page->sortBar().button()->getDirection() == TableSortDir::Descending));
    BOOST_TEST((table->getSortDirection() == TableSortDir::Descending));
}

BOOST_AUTO_TEST_CASE(CategoryButtonsStillChooseAndTheDropdownFollows)
{
    auto* desktop = showDesktop<dskSelectMap>(iPadLandscape, serverInfo);
    auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*desktop));
    BOOST_TEST_REQUIRE(page);
    auto* group = desktop->getCtrl<ctrlOptionGroup>(10);
    BOOST_TEST_REQUIRE(group);
    // A tap on the button of a category, as on the iPad
    click(center(*group->getCtrl<ctrlButton>(2)));
    WINDOWMANAGER.draw();
    BOOST_TEST(group->getSelection() == 2u);
    // On a narrow screen the dropdown shows it
    setScreen(iPhonePortrait);
    WINDOWMANAGER.draw();
    BOOST_TEST(page->categoryCombo()->isVisible());
    BOOST_TEST(page->categoryCombo()->getSelection().value_or(99u) == 2u);
    BOOST_TEST(group->getSelection() == 2u);
}

BOOST_AUTO_TEST_SUITE_END()
