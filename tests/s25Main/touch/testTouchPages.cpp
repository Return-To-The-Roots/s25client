// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GameLobby.h"
#include "ILobbyClient.hpp"
#include "JoinPlayerInfo.h"
#include "Loader.h"
#include "PointOutput.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlBaseImage.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlChat.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlList.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlPreviewMinimap.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/Desktop.h"
#include "desktops/dskDirectIP.h"
#include "desktops/dskGameLobby.h"
#include "desktops/dskMainMenu.h"
#include "desktops/dskMultiPlayer.h"
#include "desktops/dskSelectMap.h"
#include "desktops/dskSinglePlayer.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "ingameWindows/iwDirectIPConnect.h"
#include "ingameWindows/iwDirectIPCreate.h"
#include "ingameWindows/iwLobbyConnect.h"
#include "ingameWindows/iwMapGenerator.h"
#include "ingameWindows/iwPlayReplay.h"
#include "ingameWindows/iwSave.h"
#include "layoutSizes.h"
#include "mapGenerator/MapSettings.h"
#include "mapGenerator/RandomMap.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "network/ClientInterface.h"
#include "network/CreateServerInfo.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "stubLogo.h"
#include "touch/Adopt.h"
#include "touch/MenuPage.h"
#include "touch/PageConnect.h"
#include "touch/PageGameLobby.h"
#include "touch/PageMapGenerator.h"
#include "touch/PagePlayReplay.h"
#include "touch/PageSaveLoad.h"
#include "touch/PageSelectMap.h"
#include "touch/PageTools.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "touch/WindowSkin.h"
#include "touch/ZoomedImage.h"
#include "uiHelper/uiHelpers.hpp"
#include "gameTypes/AIInfo.h"
#include "gameData/const_gui_ids.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "rttr/test/TmpFolder.hpp"
#include "s25util/colors.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
/// Desktop with a button, a group with a button and a table. Remembers the clicks it gets.
class PageMock : public Desktop
{
public:
    PageMock() : Desktop(nullptr)
    {
        addTextButton(10, DrawPoint(20, 20), Extent(100, 22), TextureColor::Green2, "Button", NormalFont);
        ctrlGroup* group = addGroup(11);
        group->addTextButton(0, DrawPoint(200, 20), Extent(100, 22), TextureColor::Green2, "Inner", NormalFont);
        addTable(12, DrawPoint(20, 200), Extent(300, 150), TextureColor::Green2, NormalFont,
                 {TableColumn{"Name", 1, TableSortType::String}});
    }

    void msgButtonClick(unsigned id) override { clicked.push_back(id); }

    std::vector<unsigned> clicked;
};

struct PageFixture : uiHelper::Fixture
{
    touch::TouchDeviceOverride touchDevice{true};
    PageMock dsk;

    /// A scroll panel as a control of the desktop (like PageBody does it)
    touch::ScrollPanel* addPanel(Window& owner, const Rect& rect, const unsigned contentHeight)
    {
        auto* panel = owner.addCtrl(std::make_unique<touch::ScrollPanel>(&owner, touch::pageBodyId, rect.getOrigin(),
                                                                         rect.getSize(), TextureColor::Green2));
        panel->disableScaling();
        panel->setContentHeight(contentHeight);
        panel->setActive(owner.isActive());
        return panel;
    }

    /// Button with a text in the desktop
    ctrlButton* addButton(const unsigned id, const std::string& text)
    {
        return dsk.addTextButton(id, DrawPoint(0, 0), Extent(100, 22), TextureColor::Green2, text, NormalFont);
    }
};

/// Make the desktop the current one (so it is active and gets the mouse messages of the window manager)
PageMock* showDesktop()
{
    auto* desktop = static_cast<PageMock*>(WINDOWMANAGER.switchTo(std::make_unique<PageMock>()));
    WINDOWMANAGER.draw();
    return desktop;
}

DrawPoint center(const Window& wnd)
{
    const Rect rect = wnd.getDrawRect();
    return DrawPoint((rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2);
}

bool overlap(const Rect& a, const Rect& b)
{
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

/// Page that only counts its calls
class CountingPage : public touch::MenuPage
{
public:
    void layout(Desktop&) override { ++calls; }
    unsigned calls = 0;
};

/// Shows menus at any size and screen insets; restores the test screen afterwards
struct MenuScreenFixture : PageFixture
{
    StubLogoScope stubLogo;
    const Extent oldSize = VIDEODRIVER.getRenderSize();
    const unsigned oldScale = VIDEODRIVER.getGuiScale().percent();
    const ScreenInsets oldInsets = uiHelper::getVideoDriver()->screenInsets_;
    ~MenuScreenFixture()
    {
        // The menu is replaced before the screen changes back
        WINDOWMANAGER.switchTo(std::make_unique<PageMock>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.draw();
        uiHelper::getVideoDriver()->screenInsets_ = oldInsets;
        VIDEODRIVER.resizeScreen(VideoMode(oldSize.x, oldSize.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(oldScale);
    }

    void setScreen(const layoutSizes::Size& size, const ScreenInsets& insets = ScreenInsets{},
                   const unsigned scalePercent = 100)
    {
        uiHelper::getVideoDriver()->screenInsets_ = insets;
        VIDEODRIVER.resizeScreen(VideoMode(size.x, size.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(scalePercent);
    }

    template<class D>
    D* showMenu(const layoutSizes::Size& size, const ScreenInsets& insets = ScreenInsets{},
                const unsigned scalePercent = 100)
    {
        setScreen(size, insets, scalePercent);
        auto* desktop = static_cast<D*>(WINDOWMANAGER.switchTo(std::make_unique<D>()));
        WINDOWMANAGER.draw();
        return desktop;
    }
};

/// The three texts at the bottom of every menu that are visible
std::vector<const Window*> footerTexts(const Desktop& desktop)
{
    std::vector<const Window*> texts;
    for(const unsigned id :
        {static_cast<unsigned>(dskMenuBase::ID_txtVersion), static_cast<unsigned>(dskMenuBase::ID_txtURL),
         static_cast<unsigned>(dskMenuBase::ID_txtCopyright)})
    {
        const auto* text = desktop.getCtrl<Window>(id);
        if(text && text->isVisible())
            texts.push_back(text);
    }
    return texts;
}

/// The visible buttons of a desktop (also the ones in a scroll panel)
std::vector<const ctrlButton*> menuButtons(const Desktop& desktop)
{
    std::vector<const ctrlButton*> result;
    for(const ctrlButton* button : desktop.getCtrls<ctrlButton>())
    {
        if(button->isVisible())
            result.push_back(button);
    }
    return result;
}

/// The screens that a menu page is tested at: all sizes without insets and the ones with insets
struct MenuCase
{
    layoutSizes::Size size;
    ScreenInsets insets;
};
std::vector<MenuCase> allMenuCases()
{
    std::vector<MenuCase> cases;
    for(const auto& size : layoutSizes::sizes)
        cases.push_back({size, ScreenInsets{}});
    for(const auto& inset : layoutSizes::insetCases)
        cases.push_back({inset.size, inset.insets});
    return cases;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchPages, PageFixture)

BOOST_AUTO_TEST_CASE(AdoptedControlKeepsItsScreenPosition)
{
    auto* panel = addPanel(dsk, Rect(50, 30, 400, 300), 1000);
    Window* button = dsk.getCtrl<Window>(10);
    BOOST_TEST_REQUIRE(button);
    const DrawPoint before = button->getDrawPos();
    BOOST_TEST(touch::adopt(dsk, 10, panel->content()) == button);
    BOOST_TEST(button->getDrawPos() == before);
    // The owner is still its parent
    BOOST_TEST(button->getParent() == &dsk);
    // A control that does not exist is not adopted
    BOOST_TEST(touch::adopt(dsk, 99, panel->content()) == nullptr);
}

BOOST_AUTO_TEST_CASE(AdoptedControlIsFoundByItsOwner)
{
    auto* panel = addPanel(dsk, Rect(0, 0, 400, 300), 1000);
    auto* button = dsk.getCtrl<ctrlButton>(10);
    BOOST_TEST_REQUIRE(button);
    touch::adopt(dsk, 10, panel->content());
    BOOST_TEST(dsk.getCtrl<ctrlButton>(10) == button);
    const auto buttons = dsk.getCtrls<ctrlButton>();
    const bool listed = std::find(buttons.begin(), buttons.end(), button) != buttons.end();
    BOOST_TEST(listed);
    const Desktop& constDesktop = dsk;
    BOOST_TEST(constDesktop.getCtrl<ctrlButton>(10) == button);
    // Not as a direct child of the panel content under another type
    BOOST_TEST(dsk.getCtrl<ctrlTable>(10) == nullptr);
}

BOOST_AUTO_TEST_CASE(ClickOnAdoptedButtonReachesTheOwner)
{
    PageMock* desktop = showDesktop();
    auto* panel = addPanel(*desktop, Rect(0, 0, 800, 600), 600);
    auto* button = desktop->getCtrl<ctrlButton>(10);
    touch::adopt(*desktop, 10, panel->content());

    // The mouse presses at once
    MouseCoords mc(center(*button));
    mc.ldown = true;
    WINDOWMANAGER.msgLeftDown(mc);
    mc.ldown = false;
    WINDOWMANAGER.msgLeftUp(mc);
    BOOST_TEST_REQUIRE(desktop->clicked.size() == 1u);
    BOOST_TEST(desktop->clicked[0] == 10u);
}

BOOST_AUTO_TEST_CASE(AdoptedControlScrollsWithThePanel)
{
    auto* panel = addPanel(dsk, Rect(0, 0, 800, 300), 2000);
    Window* button = dsk.getCtrl<Window>(10);
    touch::adopt(dsk, 10, panel->content());
    const int before = button->getDrawPos().y;
    panel->scrollTo(100);
    BOOST_TEST(button->getDrawPos().y == before - 100);
}

BOOST_AUTO_TEST_CASE(AdoptedControlOutsideTheViewportGetsNoClick)
{
    PageMock* desktop = showDesktop();
    auto* panel = addPanel(*desktop, Rect(0, 0, 800, 100), 1000);
    auto* button = desktop->getCtrl<ctrlButton>(10);
    touch::adopt(*desktop, 10, panel->content());
    // Far below the end of the viewport, but inside of the content
    button->setPos(DrawPoint(20, 300));
    BOOST_TEST_REQUIRE(button->getDrawPos().y >= 300);

    MouseCoords mc(center(*button));
    mc.ldown = true;
    WINDOWMANAGER.msgLeftDown(mc);
    mc.ldown = false;
    WINDOWMANAGER.msgLeftUp(mc);
    BOOST_TEST(desktop->clicked.empty());
}

BOOST_AUTO_TEST_CASE(DeleteCtrlRemovesAnAdoptedControl)
{
    auto* panel = addPanel(dsk, Rect(0, 0, 800, 300), 1000);
    touch::adopt(dsk, 10, panel->content());
    BOOST_TEST_REQUIRE(dsk.getCtrl<Window>(10));
    dsk.deleteCtrl(10);
    BOOST_TEST(dsk.getCtrl<Window>(10) == nullptr);
    BOOST_TEST(panel->content().getCtrl<Window>(10) == nullptr);
    BOOST_TEST(dsk.getCtrls<ctrlButton>().empty());
}

BOOST_AUTO_TEST_CASE(AutoAdoptTakesNewControls)
{
    auto* panel = addPanel(dsk, Rect(0, 0, 800, 300), 1000);
    touch::setAutoAdopt(dsk, panel->content(), [](unsigned id) { return id >= 20 && id < 100; });
    // The existing controls and the panel itself stay
    BOOST_TEST(panel->content().getCtrl<Window>(10) == nullptr);
    BOOST_TEST(dsk.getCtrl<Window>(touch::pageBodyId) == panel);

    ctrlButton* added =
      dsk.addTextButton(21, DrawPoint(10, 10), Extent(100, 22), TextureColor::Green2, "New", NormalFont);
    BOOST_TEST(panel->content().getCtrl<ctrlButton>(21) == added);
    // The owner finds it as always
    BOOST_TEST(dsk.getCtrl<ctrlButton>(21) == added);
    // An id the filter rejects stays at the owner
    ctrlButton* other =
      dsk.addTextButton(5, DrawPoint(10, 10), Extent(100, 22), TextureColor::Green2, "Other", NormalFont);
    BOOST_TEST(panel->content().getCtrl<ctrlButton>(5) == nullptr);
    BOOST_TEST(dsk.getCtrl<ctrlButton>(5) == other);
}

BOOST_AUTO_TEST_CASE(DestroyingTheOwnerWithAdoptedControls)
{
    PageMock* desktop = showDesktop();
    auto* panel = addPanel(*desktop, Rect(0, 0, 800, 600), 1000);
    touch::adopt(*desktop, 10, panel->content());
    touch::adopt(*desktop, 12, panel->content());
    WINDOWMANAGER.draw();
    // The old desktop is destroyed with the panel and everything it holds
    WINDOWMANAGER.switchTo(std::make_unique<PageMock>());
    WINDOWMANAGER.draw();
    WINDOWMANAGER.draw();
    BOOST_TEST(WINDOWMANAGER.getCurrentDesktop() != nullptr);
}

BOOST_AUTO_TEST_CASE(TableInsidePanelScrollsItself)
{
    PageMock* desktop = showDesktop();
    auto* panel = addPanel(*desktop, Rect(0, 100, 800, 300), 1000);
    auto* table = desktop->getCtrl<ctrlTable>(12);
    BOOST_TEST_REQUIRE(table);
    for(unsigned i = 0; i < 30; ++i)
        table->addRow({"Row"});
    touch::adopt(*desktop, 12, panel->content());
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(table->getCtrl<Window>(0)->isVisible());

    // A finger swipes over the table: the table scrolls, not the panel
    const DrawPoint start = center(*table);
    MouseCoords mc(start);
    mc.ldown = true;
    mc.num_tfingers = 1;
    WINDOWMANAGER.msgLeftDown(mc);
    for(int step = 1; step <= 6; ++step)
    {
        MouseCoords move(DrawPoint(start.x, start.y - step * 15));
        move.ldown = true;
        move.num_tfingers = 1;
        WINDOWMANAGER.msgMouseMove(move);
    }
    MouseCoords up(DrawPoint(start.x, start.y - 90));
    up.num_tfingers = 1;
    WINDOWMANAGER.msgLeftUp(up);
    BOOST_TEST(panel->getScrollOffset() == 0u);
    BOOST_TEST(!panel->isScrolling());
}

BOOST_AUTO_TEST_CASE(PlaceIsIdempotent)
{
    Window* button = addButton(30, "Place");
    BOOST_TEST(touch::place(*button, DrawPoint(10, 20), Extent(120, 40)));
    BOOST_TEST(button->getPos() == DrawPoint(10, 20));
    BOOST_TEST(button->getSize() == Extent(120, 40));
    BOOST_TEST(!touch::place(*button, DrawPoint(10, 20), Extent(120, 40)));
    // Only the size or only the position differs
    BOOST_TEST(touch::place(*button, DrawPoint(10, 20), Extent(130, 40)));
    BOOST_TEST(touch::place(*button, DrawPoint(11, 20), Extent(130, 40)));
}

BOOST_AUTO_TEST_CASE(GridAndColumns)
{
    BOOST_TEST(touch::columnsFor(343, 108, 6, 3) == 3u);
    BOOST_TEST(touch::columnsFor(343, 120, 6, 3) == 2u);
    BOOST_TEST(touch::columnsFor(50, 120, 6, 3) == 1u);
    BOOST_TEST(touch::columnsFor(2000, 100, 6, 3) == 3u);

    const Rect area(16, 10, 343, 600);
    const auto cells = touch::grid(area, 9, 3, 40, 6);
    BOOST_TEST_REQUIRE(cells.size() == 9u);
    std::vector<int> tops;
    for(const Rect& cell : cells)
    {
        const bool known = std::find(tops.begin(), tops.end(), cell.top) != tops.end();
        if(!known)
            tops.push_back(cell.top);
        BOOST_TEST(cell.left >= area.left);
        BOOST_TEST(cell.right <= area.right);
        BOOST_TEST(cell.getSize().y == 40u);
    }
    BOOST_TEST(tops.size() == 3u);
    for(std::size_t i = 0; i < cells.size(); ++i)
    {
        for(std::size_t j = i + 1; j < cells.size(); ++j)
            BOOST_TEST(!overlap(cells[i], cells[j]));
    }
    // The cells fill the width
    BOOST_TEST(cells[2].right == area.right);
}

BOOST_AUTO_TEST_CASE(FooterSplitsARowThatDoesNotFit)
{
    std::vector<Window*> buttons;
    for(unsigned i = 0; i < 5; ++i)
        buttons.push_back(addButton(40 + i, "Button"));
    // Five buttons with this text need more than the width, three fit
    const auto* first = dynamic_cast<ctrlTextButton*>(buttons[0]);
    BOOST_TEST_REQUIRE(first);
    BOOST_TEST(touch::buttonTextWidth(*first) == NormalFont->getWidth("Button") + 2 * touch::buttonTextPadding);

    const Rect area(0, 0, 375, 800);
    const touch::FooterResult result = touch::layoutFooter(area, {buttons}, true);
    BOOST_TEST(result.rows == 2u);
    for(const Window* button : buttons)
    {
        const Rect rect = button->getDrawRect();
        BOOST_TEST(rect.left >= area.left + touch::pageMargin);
        BOOST_TEST(rect.right <= area.right - touch::pageMargin);
        BOOST_TEST(rect.bottom <= area.bottom - touch::pageBottomMargin);
        BOOST_TEST(rect.top >= result.top);
    }
    for(std::size_t i = 0; i < buttons.size(); ++i)
    {
        for(std::size_t j = i + 1; j < buttons.size(); ++j)
            BOOST_TEST(!overlap(buttons[i]->getDrawRect(), buttons[j]->getDrawRect()));
    }

    // On a wide screen they merge into one row
    const Rect wideArea(0, 0, 900, 800);
    const std::vector<std::vector<Window*>> twoRows{{buttons[0], buttons[1]}, {buttons[2]}};
    const touch::FooterResult wide = touch::layoutFooter(wideArea, twoRows, true);
    BOOST_TEST(wide.rows == 1u);
    // Without merging the rows stay
    const touch::FooterResult kept = touch::layoutFooter(wideArea, twoRows, false);
    BOOST_TEST(kept.rows == 2u);
    // Hidden buttons are skipped, an empty row is dropped
    buttons[2]->setVisible(false);
    const touch::FooterResult hidden = touch::layoutFooter(wideArea, twoRows, false);
    BOOST_TEST(hidden.rows == 1u);
    // A limited button width centers the row
    const touch::FooterResult limited = touch::layoutFooter(wideArea, {{buttons[0], buttons[1]}}, false, 150);
    BOOST_TEST(limited.rows == 1u);
    BOOST_TEST(buttons[0]->getSize().x <= 150u);
    const int left = buttons[0]->getDrawPos().x;
    const int right = buttons[1]->getDrawRect().right;
    BOOST_TEST(left - 0 == 900 - right);
}

BOOST_AUTO_TEST_CASE(LayoutRowsLabelsLeftOrAbove)
{
    auto* shortLabel = dsk.addText(50, DrawPoint(0, 0), "Name", COLOR_YELLOW, FontStyle{}, NormalFont);
    Window* shortButton = addButton(51, "Value");
    const auto* slider = dsk.addProgress(52, DrawPoint(0, 0), Extent(200, 22), TextureColor::Green2, 0, 0, 10);
    Window* sliderCtrl = dsk.getCtrl<Window>(52);
    BOOST_TEST_REQUIRE(slider);

    // Short labels, wide screen: label left of the control, the slider in a row of its own
    std::map<const Window*, unsigned> widths;
    const int end = touch::layoutRows({{shortLabel, {shortButton, sliderCtrl}}}, 16, 10, 700, &widths);
    BOOST_TEST(shortLabel->getPos().x == 16);
    BOOST_TEST(shortButton->getPos().x > 16 + static_cast<int>(NormalFont->getWidth("Name")));
    BOOST_TEST(shortButton->getPos().y == 10);
    BOOST_TEST(sliderCtrl->getPos().y > shortButton->getPos().y + static_cast<int>(shortButton->getSize().y) - 1);
    BOOST_TEST(end == sliderCtrl->getPos().y + static_cast<int>(sliderCtrl->getSize().y));
    BOOST_TEST(widths.size() == 2u);
    // Both controls fill the width right of the label
    BOOST_TEST(shortButton->getPos().x + static_cast<int>(shortButton->getSize().x) == 16 + 700);

    // A long label on a narrow screen: above its control
    auto* longLabel = dsk.addText(53, DrawPoint(0, 0), "A rather long description of the option below", COLOR_YELLOW,
                                  FontStyle{}, NormalFont);
    Window* control = addButton(54, "Value");
    touch::layoutRows({{longLabel, {control}}}, 16, 10, 300);
    BOOST_TEST(longLabel->getPos() == DrawPoint(16, 10));
    BOOST_TEST(control->getPos().x == 16);
    BOOST_TEST(control->getPos().y > 10);
}

BOOST_AUTO_TEST_CASE(PageLayoutRunsEveryFrame)
{
    PageMock* desktop = showDesktop();
    auto page = std::make_unique<CountingPage>();
    CountingPage* counting = page.get();
    touch::setMenuPage(*desktop, std::move(page));
    WINDOWMANAGER.draw();
    WINDOWMANAGER.draw();
    BOOST_TEST(counting->calls >= 2u);
    BOOST_TEST(touch::getMenuPage(*desktop) == counting);
    // A desktop with a page does not use the generic arrangement
    BOOST_TEST(!touch::arrangesControls(*desktop));
    // The page is also asked after a change of the screen size
    const unsigned before = counting->calls;
    WINDOWMANAGER.msgScreenResize(Extent(700, 500));
    BOOST_TEST(counting->calls > before);
    WINDOWMANAGER.msgScreenResize(Extent(800, 600));
}

BOOST_AUTO_TEST_CASE(PageBodyHoldsTheControls)
{
    touch::PageBody body;
    body.create(dsk, touch::pageBodyId, {10, 12, 77});
    body.setBounds(Rect(0, 100, 400, 300));
    body.setContentHeight(900);
    BOOST_TEST(body.panel().getSize() == Extent(400, 300));
    // The pages put pageMargin (16) on both sides of the width: together with the inset the margin is the same on both
    // sides and holds the scrollbar (20 + gap)
    BOOST_TEST(body.panel().getSideInset() * 2 + body.width() == 400u);
    BOOST_TEST(body.panel().getSideInset() + touch::pageMargin >= touch::ScrollPanel::gutterWidth);
    BOOST_TEST(body.panel().content().getPos().x == static_cast<int>(body.panel().getSideInset()));
    BOOST_TEST(body.content().getCtrl<Window>(10) != nullptr);
    BOOST_TEST(body.content().getCtrl<ctrlTable>(12) != nullptr);
    // An id without a control is ignored
    BOOST_TEST(body.content().getCtrl<Window>(77) == nullptr);
    BOOST_TEST(dsk.getCtrl<ctrlButton>(10) != nullptr);
    BOOST_TEST(body.panel().getContentHeight() == 900u);
    // The ids of the panels are free in the desktop
    BOOST_TEST(touch::pageBodyId != touch::pageBodyId2);
    BOOST_TEST(touch::ctrls(dsk, {10, 12, 77}).size() == 2u);
}

BOOST_FIXTURE_TEST_CASE(FooterStaysInsideTheSafeAreaAndNeverOverlaps, MenuScreenFixture)
{
    const std::vector<MenuCase> cases = {
      {{1194, 834, "iPad landscape"}, ScreenInsets{}},
      {{834, 1194, "iPad portrait"}, ScreenInsets{}},
      {{375, 812, "iPhone portrait"}, ScreenInsets{47, 0, 34, 0}},
      {{812, 375, "iPhone landscape"}, ScreenInsets{0, 47, 21, 47}},
      {{375, 375, "smallest window"}, ScreenInsets{}},
    };
    for(const MenuCase& c : cases)
    {
        auto* menu = showMenu<dskMainMenu>(c.size, c.insets);
        const Rect safe = touch::getSafeArea();
        const auto texts = footerTexts(*menu);
        BOOST_TEST_REQUIRE(texts.size() >= 2u);
        for(const Window* text : texts)
        {
            const Rect rect = text->getBoundaryRect();
            BOOST_TEST_CONTEXT(c.size.name << " " << rect.left << "," << rect.right << " y " << rect.bottom)
            {
                BOOST_TEST(rect.left >= safe.left + 24 - 1);
                BOOST_TEST(rect.right <= safe.right - 24 + 1);
                BOOST_TEST(rect.top >= safe.top);
                BOOST_TEST(rect.bottom <= static_cast<int>(VIDEODRIVER.getRenderSize().y) - 4 + 1);
            }
        }
        // The lowest text sits at the very bottom: 4 points above the edge, or 16 above it where a home indicator takes
        // room (insets of 20 to 34 points), not above the whole inset
        const int screenBottom = static_cast<int>(VIDEODRIVER.getRenderSize().y);
        const int bottomInset = screenBottom - safe.bottom;
        const int expectedBottom = screenBottom - std::max(4, std::min(bottomInset, 6));
        int lowest = 0;
        for(const Window* text : texts)
            lowest = std::max(lowest, text->getBoundaryRect().bottom);
        BOOST_TEST_CONTEXT(c.size.name << " lowest " << lowest << " expected " << expectedBottom)
        BOOST_TEST(std::abs(lowest - expectedBottom) <= 1);
        for(std::size_t i = 0; i < texts.size(); ++i)
        {
            for(std::size_t j = i + 1; j < texts.size(); ++j)
            {
                BOOST_TEST_CONTEXT(c.size.name << " texts " << i << " and " << j)
                BOOST_TEST(!overlap(texts[i]->getBoundaryRect(), texts[j]->getBoundaryRect()));
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(FooterStacksWhenNarrow, MenuScreenFixture)
{
    auto* menu = showMenu<dskMainMenu>({375, 812, "iPhone portrait"}, ScreenInsets{47, 0, 34, 0});
    const Rect safe = touch::getSafeArea();
    const auto* version = menu->getCtrl<Window>(dskMenuBase::ID_txtVersion);
    const auto* copyright = menu->getCtrl<Window>(dskMenuBase::ID_txtCopyright);
    BOOST_TEST_REQUIRE(version);
    BOOST_TEST_REQUIRE(copyright);
    const Rect v = version->getBoundaryRect();
    const Rect c = copyright->getBoundaryRect();
    // The version is below the copyright, both are centered in the safe area
    BOOST_TEST(v.top >= c.bottom - 1);
    const int center = (safe.left + safe.right) / 2;
    BOOST_TEST(std::abs((v.left + v.right) / 2 - center) <= 1);
    BOOST_TEST(std::abs((c.left + c.right) / 2 - center) <= 1);
    // The address does not fit between them
    BOOST_TEST(!menu->getCtrl<Window>(dskMenuBase::ID_txtURL)->isVisible());
}

BOOST_FIXTURE_TEST_CASE(MenuBlockIsCenteredOnNarrowScreens, MenuScreenFixture)
{
    // (Screens with room left of the ship put the block at the left edge instead, see
    // MenuButtonsAndLogoStayLeftOfTheShip)
    for(const layoutSizes::Size& size :
        {layoutSizes::Size{375, 812, "iPhone portrait"}, layoutSizes::Size{420, 834, "iPad narrow"}})
    {
        auto* menu = showMenu<dskMainMenu>(size);
        const Rect safe = touch::getSafeArea();
        const auto buttons = menuButtons(*menu);
        BOOST_TEST_REQUIRE(!buttons.empty());
        int left = safe.right, right = safe.left;
        for(const ctrlButton* button : buttons)
        {
            left = std::min(left, button->getDrawRect().left);
            right = std::max(right, button->getDrawRect().right);
        }
        BOOST_TEST_CONTEXT(size.name << " left " << left << " right " << right)
        BOOST_TEST(std::abs((left - safe.left) - (safe.right - right)) <= 2);
    }
    // A large screen keeps the block left aligned at the place of the design
    auto* menu = showMenu<dskMainMenu>({1194, 834, "iPad landscape"});
    int left = 100000;
    for(const ctrlButton* button : menuButtons(*menu))
        left = std::min(left, button->getDrawRect().left);
    BOOST_TEST(left == 115 * 1194 / 800);
}

BOOST_FIXTURE_TEST_CASE(LogoNeverOverlapsTheButtons, MenuScreenFixture)
{
    for(const MenuCase& c : allMenuCases())
    {
        const auto check = [&](Desktop* menu, const char* name) {
            const auto* logo = menu->getCtrl<touch::ZoomedImage>(touch::pageLogoId);
            BOOST_TEST_REQUIRE(logo);
            BOOST_TEST_CONTEXT(name << " " << c.size.name << " " << c.size.x << "x" << c.size.y)
            {
                if(!logo->isVisible())
                    return;
                const Rect logoRect = logo->getBoundaryRect();
                const Rect safe = touch::getSafeArea();
                BOOST_TEST(logoRect.left >= safe.left);
                BOOST_TEST(logoRect.right <= safe.right);
                BOOST_TEST(logoRect.top >= safe.top);
                for(const ctrlButton* button : menuButtons(*menu))
                    BOOST_TEST(!overlap(logoRect, button->getDrawRect()));
            }
        };
        check(showMenu<dskMainMenu>(c.size, c.insets), "main menu");
        check(showMenu<dskSinglePlayer>(c.size, c.insets), "single player");
        check(showMenu<dskMultiPlayer>(c.size, c.insets), "multiplayer");
        check(showMenu<dskDirectIP>(c.size, c.insets), "direct IP");
    }
}

namespace {
/// Screens where the menus keep the ship of the background free: landscape phones, a small window and everything wider
/// or flatter than a portrait phone. (A portrait phone is too narrow for a column left of the ship.)
std::vector<MenuCase> shipFreeCases()
{
    std::vector<MenuCase> cases = {
      {{812, 375, "iPhone landscape"}, ScreenInsets{}},
      {{667, 375, "iPhone SE landscape"}, ScreenInsets{}},
      {{375, 375, "smallest window"}, ScreenInsets{}},
      {{600, 375, "flat 600"}, ScreenInsets{}},
      {{1194, 375, "flat 1194"}, ScreenInsets{}},
      {{1194, 500, "low 1194"}, ScreenInsets{}},
      {{1194, 834, "iPad landscape"}, ScreenInsets{}},
      {{834, 1194, "iPad portrait"}, ScreenInsets{}},
      {{520, 700, "mid portrait"}, ScreenInsets{}},
      {{896, 414, "iPhone 11 landscape"}, ScreenInsets{0, 44, 21, 44}},
      {{852, 393, "iPhone 15 landscape"}, ScreenInsets{0, 59, 21, 59}},
      {{812, 375, "iPhone landscape insets"}, ScreenInsets{0, 47, 21, 47}},
      {{667, 375, "iPhone SE landscape insets"}, ScreenInsets{0, 20, 0, 20}},
      {{834, 1194, "iPad portrait insets"}, ScreenInsets{24, 0, 20, 0}},
    };
    return cases;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(MenuButtonsAndLogoStayLeftOfTheShip, MenuScreenFixture)
{
    for(const MenuCase& c : shipFreeCases())
    {
        const auto check = [&](Desktop* menu, const char* name) {
            const int shipLeft = touch::menuShipLeftEdge(menu->getDrawRect());
            const auto* logo = menu->getCtrl<touch::ZoomedImage>(touch::pageLogoId);
            BOOST_TEST_REQUIRE(logo);
            BOOST_TEST_CONTEXT(name << " " << c.size.name << " " << c.size.x << "x" << c.size.y << " ship at "
                                    << shipLeft)
            {
                const auto buttons = menuButtons(*menu);
                BOOST_TEST_REQUIRE(!buttons.empty());
                for(const ctrlButton* button : buttons)
                {
                    const Rect rect = button->getDrawRect();
                    // A button that is scrolled out of the panel is clipped; the others are entirely left of the ship
                    BOOST_TEST(rect.right <= shipLeft - touch::menuShipGap);
                    BOOST_TEST(rect.getSize().y >= 40u);
                }
                if(logo->isVisible())
                    BOOST_TEST(logo->getBoundaryRect().right <= shipLeft - touch::menuShipGap);
                // The scroll panel holds the buttons; its bar (which is visible only if the buttons scroll) stays left
                // of the ship as well
                const auto* panel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId);
                BOOST_TEST_REQUIRE(panel);
                if(panel->getContentHeight() > panel->getDrawRect().getSize().y)
                    BOOST_TEST(panel->getDrawRect().right <= shipLeft);
            }
        };
        check(showMenu<dskMainMenu>(c.size, c.insets), "main menu");
        // The test font is 12 pixels per character (far wider than the real one): "Resume last game" needs 216 pixels,
        // which does not fit left of the ship in a 375x375 window. The page then keeps the old layout there.
        if(c.size.x != 375 || c.size.y != 375)
            check(showMenu<dskSinglePlayer>(c.size, c.insets), "single player");
        check(showMenu<dskMultiPlayer>(c.size, c.insets), "multiplayer");
        check(showMenu<dskDirectIP>(c.size, c.insets), "direct IP");
    }
}

BOOST_FIXTURE_TEST_CASE(OnlyTheColumnScrollsWhenTheHeightIsShort, MenuScreenFixture)
{
    // A low screen: the column with the buttons scrolls if it has to, the logo and the footer stay where they are, and
    // nothing of it reaches the right half
    for(const MenuCase& c : shipFreeCases())
    {
        auto* menu = showMenu<dskMainMenu>(c.size, c.insets);
        const Rect safe = touch::getSafeArea();
        const int shipLeft = touch::menuShipLeftEdge(menu->getDrawRect());
        const auto* panel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId);
        BOOST_TEST_REQUIRE(panel);
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            const Rect rect = panel->getDrawRect();
            BOOST_TEST(rect.left >= safe.left);
            BOOST_TEST(rect.bottom <= safe.bottom);
            // The panel scrolls only if the buttons do not fit its height; then its bar is left of the ship, too
            const bool scrolls = panel->getContentHeight() > rect.getSize().y;
            if(scrolls)
                BOOST_TEST(rect.right <= shipLeft);
            if(c.size.y >= 700)
                BOOST_TEST(!scrolls);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(ShipEdgeFollowsTheCroppedBackground, MenuScreenFixture)
{
    // Wide screens show the whole 1920x1080 image stretched: the ship edge is at 54 % of the width
    setScreen({1194, 834, "iPad landscape"});
    BOOST_TEST(std::abs(touch::menuShipLeftEdge(Rect(0, 0, 1194, 834)) - static_cast<int>(0.54 * 1194)) <= 1);
    BOOST_TEST(std::abs(touch::menuShipLeftEdge(Rect(0, 0, 812, 375)) - static_cast<int>(0.54 * 812)) <= 1);
    // Portrait screens cut the sides off (focus 0.7): the ship moves to the left, the edge is still inside the screen
    const int portraitEdge = touch::menuShipLeftEdge(Rect(0, 0, 375, 812));
    BOOST_TEST(portraitEdge > 0);
    BOOST_TEST(portraitEdge < 375 / 2);
    // Nearly square screens move the ship to the right again so a column fits left of it
    BOOST_TEST(touch::menuShipLeftEdge(Rect(0, 0, 375, 375)) > 375 / 2);
    // The edge moves continuously with the width of the screen
    int previous = touch::menuShipLeftEdge(Rect(0, 0, 300, 600));
    for(unsigned width = 301; width <= 1200; ++width)
    {
        const int edge = touch::menuShipLeftEdge(Rect(0, 0, width, 600));
        BOOST_TEST_CONTEXT("width " << width)
        BOOST_TEST(std::abs(edge - previous) <= 12);
        previous = edge;
    }
}

BOOST_FIXTURE_TEST_CASE(PortraitPhoneStillCentersTheButtons, MenuScreenFixture)
{
    // Too narrow for a column left of the ship: the old layout (block centered, may cover the ship) stays
    auto* menu = showMenu<dskMainMenu>({375, 812, "iPhone portrait"}, ScreenInsets{47, 0, 34, 0});
    const Rect safe = touch::getSafeArea();
    int left = safe.right, right = safe.left;
    for(const ctrlButton* button : menuButtons(*menu))
    {
        left = std::min(left, button->getDrawRect().left);
        right = std::max(right, button->getDrawRect().right);
    }
    BOOST_TEST(std::abs((left - safe.left) - (safe.right - right)) <= 2);
}

BOOST_FIXTURE_TEST_CASE(LogoZoomIsCrisp, MenuScreenFixture)
{
    const auto isOneOf = [](const double zoom, const std::vector<double>& allowed) {
        return std::any_of(allowed.begin(), allowed.end(), [&](const double a) { return std::abs(zoom - a) < 1e-4; });
    };
    for(const layoutSizes::Size& size : layoutSizes::sizes)
    {
        {
            auto* menu = showMenu<dskMainMenu>(size, ScreenInsets{}, 200);
            const auto* logo = menu->getCtrl<touch::ZoomedImage>(touch::pageLogoId);
            BOOST_TEST_REQUIRE(logo);
            BOOST_TEST_CONTEXT("200% " << size.name << " zoom " << logo->getZoom())
            BOOST_TEST(isOneOf(logo->getZoom(), {1., 0.5}));
        }
        {
            auto* menu = showMenu<dskMainMenu>(size, ScreenInsets{}, 300);
            const auto* logo = menu->getCtrl<touch::ZoomedImage>(touch::pageLogoId);
            BOOST_TEST_REQUIRE(logo);
            BOOST_TEST_CONTEXT("300% " << size.name << " zoom " << logo->getZoom())
            BOOST_TEST(isOneOf(logo->getZoom(), {1., 2. / 3., 1. / 3.}));
        }
    }
}

BOOST_FIXTURE_TEST_CASE(DirectIPIdsMatch, MenuScreenFixture)
{
    // The page of the menu knows these ids (see CreateMenuPage)
    auto* menu = showMenu<dskDirectIP>({1194, 834, "iPad landscape"});
    for(const unsigned id : {3u, 4u, 5u})
        BOOST_TEST(menu->getCtrl<ctrlTextButton>(id) != nullptr);
    BOOST_TEST(menu->getCtrl<ctrlImage>(6) != nullptr);
}

BOOST_FIXTURE_TEST_CASE(MainMenuButtonsStayReachable, MenuScreenFixture)
{
    // Every button is inside of the safe area or in a scroll panel whose viewport is inside of it
    for(const MenuCase& c : allMenuCases())
    {
        auto* menu = showMenu<dskMainMenu>(c.size, c.insets);
        const Rect safe = touch::getSafeArea();
        const auto* panel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId);
        BOOST_TEST_REQUIRE(panel);
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            const Rect rect = panel->getDrawRect();
            BOOST_TEST(rect.left >= safe.left);
            BOOST_TEST(rect.right <= safe.right);
            BOOST_TEST(rect.top >= safe.top);
            BOOST_TEST(rect.bottom <= safe.bottom);
            // The content is as high as all buttons need and scrolls if it does not fit
            BOOST_TEST(panel->getContentHeight() > 0u);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(SinglePlayerKeepsNaturalSpacingOnUnfoldedFoldableLandscape, MenuScreenFixture)
{
    const layoutSizes::Size unfoldedLandscape{951, 669, "iPhone Duo unfolded landscape"};
    for(const ScreenInsets& insets : {ScreenInsets{}, ScreenInsets{59, 0, 21, 0}})
    {
        auto* menu = showMenu<dskSinglePlayer>(unfoldedLandscape, insets);
        const Rect safe = touch::getSafeArea();
        const int shipLeft = touch::menuShipLeftEdge(menu->getDrawRect());
        const auto buttons = menuButtons(*menu);
        BOOST_TEST_REQUIRE(buttons.size() == 6u);
        for(const ctrlButton* button : buttons)
        {
            const Rect rect = button->getDrawRect();
            BOOST_TEST(rect.left >= safe.left);
            BOOST_TEST(rect.top >= safe.top);
            BOOST_TEST(rect.bottom <= safe.bottom);
            BOOST_TEST(rect.right <= shipLeft - touch::menuShipGap);
            BOOST_TEST(rect.getSize().y == 42u);
        }
        const auto* resume = menu->getCtrl<ctrlButton>(3);
        const auto* load = menu->getCtrl<ctrlButton>(7);
        const auto* campaigns = menu->getCtrl<ctrlButton>(5);
        BOOST_TEST_REQUIRE(resume);
        BOOST_TEST_REQUIRE(load);
        BOOST_TEST_REQUIRE(campaigns);
        BOOST_TEST(load->getDrawRect().top - resume->getDrawRect().bottom >= 14);
        BOOST_TEST(campaigns->getDrawRect().top - load->getDrawRect().bottom >= 30);
    }
}

namespace {
/// Show the map selection at the size (it has no default constructor, so MenuScreenFixture::showMenu does not fit)
dskSelectMap* showSelectMap(MenuScreenFixture& fixture, const MenuCase& c)
{
    fixture.setScreen(c.size, c.insets);
    const CreateServerInfo csi(ServerType::Local, 3665, "Unlimited Play");
    auto* desktop = static_cast<dskSelectMap*>(WINDOWMANAGER.switchTo(std::make_unique<dskSelectMap>(csi)));
    WINDOWMANAGER.draw();
    return desktop;
}

std::vector<const ctrlTextButton*> categoryButtons(const dskSelectMap& desktop)
{
    std::vector<const ctrlTextButton*> result;
    const auto* group = desktop.getCtrl<ctrlOptionGroup>(10);
    if(group)
    {
        for(unsigned i = 0; i < 9; ++i)
        {
            if(const auto* button = group->getCtrl<ctrlTextButton>(i))
                result.push_back(button);
        }
    }
    return result;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(SelectMapIdsMatch, MenuScreenFixture)
{
    // The page of the map selection knows these ids (see PageSelectMap.cpp)
    const MenuCase c{{1194, 834, "iPad landscape"}, ScreenInsets{}};
    auto* menu = showSelectMap(*this, c);
    BOOST_TEST(menu->getCtrl<ctrlTable>(1) != nullptr);
    for(const unsigned id : {2u, 12u, 13u})
        BOOST_TEST(menu->getCtrl<ctrlText>(id) != nullptr);
    for(const unsigned id : {3u, 4u, 5u, 6u, 7u})
        BOOST_TEST(menu->getCtrl<ctrlTextButton>(id) != nullptr);
    const auto* group = menu->getCtrl<ctrlOptionGroup>(10);
    BOOST_TEST_REQUIRE(group);
    for(unsigned i = 0; i < 9; ++i)
        BOOST_TEST(group->getCtrl<ctrlTextButton>(i) != nullptr);
    BOOST_TEST(menu->getCtrl<ctrlPreviewMinimap>(11) != nullptr);
    // The generator button says what it does
    BOOST_TEST(menu->getCtrl<ctrlTextButton>(7)->getText() != "...");
}

BOOST_FIXTURE_TEST_CASE(SelectMapCategoriesShowTheirWholeText, MenuScreenFixture)
{
    for(const MenuCase& c : allMenuCases())
    {
        auto* menu = showSelectMap(*this, c);
        const auto buttons = categoryButtons(*menu);
        BOOST_TEST_REQUIRE(buttons.size() == 9u);
        // Where the buttons do not fit, a dropdown with the same texts takes their place (testTouchTableCards.cpp)
        if(!menu->getCtrl<ctrlOptionGroup>(10)->isVisible())
        {
            const auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*menu));
            BOOST_TEST_REQUIRE(page);
            const ctrlComboBox* combo = page->categoryCombo();
            BOOST_TEST_REQUIRE(combo);
            BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y << " dropdown")
            {
                BOOST_TEST(combo->isVisible());
                BOOST_TEST(static_cast<unsigned>(combo->getDrawRect().getSize().y) >= touch::pageControlHeight());
                BOOST_TEST(combo->getNumItems() == 9u);
            }
            continue;
        }
        for(const ctrlTextButton* button : buttons)
        {
            BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y << " \"" << button->getText() << "\"")
            {
                const Rect rect = button->getDrawRect();
                BOOST_TEST(static_cast<unsigned>(rect.getSize().x)
                           >= button->getFont()->getWidth(button->getText()) + 4);
                BOOST_TEST(static_cast<unsigned>(rect.getSize().y) >= touch::pageControlHeight());
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(SelectMapFooterIsAlwaysVisible, MenuScreenFixture)
{
    for(const MenuCase& c : allMenuCases())
    {
        auto* menu = showSelectMap(*this, c);
        const Rect safe = touch::getSafeArea();
        std::vector<const Window*> footer;
        for(const unsigned id : {3u, 4u, 5u, 6u, 7u})
            footer.push_back(menu->getCtrl<Window>(id));
        for(std::size_t i = 0; i < footer.size(); ++i)
        {
            BOOST_TEST_REQUIRE(footer[i]);
            const Rect rect = footer[i]->getDrawRect();
            BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y << " button " << i)
            {
                BOOST_TEST(footer[i]->isVisible());
                BOOST_TEST(rect.left >= safe.left);
                BOOST_TEST(rect.right <= safe.right);
                BOOST_TEST(rect.top >= safe.top);
                BOOST_TEST(rect.bottom <= safe.bottom);
                for(std::size_t j = i + 1; j < footer.size(); ++j)
                    BOOST_TEST(!overlap(rect, footer[j]->getDrawRect()));
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(SelectMapUsesADropdownOnNarrowScreens, MenuScreenFixture)
{
    {
        auto* menu = showSelectMap(*this, {{375, 812, "iPhone portrait"}, ScreenInsets{}});
        const auto* table = menu->getCtrl<ctrlTable>(1);
        BOOST_TEST_REQUIRE(table);
        // The buttons are gone, a dropdown above the table does their job
        BOOST_TEST(!menu->getCtrl<ctrlOptionGroup>(10)->isVisible());
        const auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*menu));
        BOOST_TEST_REQUIRE(page);
        BOOST_TEST_REQUIRE(page->categoryCombo());
        BOOST_TEST(page->categoryCombo()->getDrawRect().bottom <= table->getDrawRect().top);
    }
    {
        auto* menu = showSelectMap(*this, {{1194, 834, "iPad landscape"}, ScreenInsets{}});
        const auto* table = menu->getCtrl<ctrlTable>(1);
        BOOST_TEST_REQUIRE(table);
        for(const ctrlTextButton* button : categoryButtons(*menu))
            BOOST_TEST(button->getDrawRect().right <= table->getDrawRect().left);
    }
}

BOOST_FIXTURE_TEST_CASE(SelectMapFollowsALiveResize, MenuScreenFixture)
{
    // Dragging the window from wide to narrow and back swaps the buttons left of the table and the dropdown above it
    auto* menu = showSelectMap(*this, {{1194, 834, "iPad landscape"}, ScreenInsets{}});
    const auto* table = menu->getCtrl<ctrlTable>(1);
    BOOST_TEST_REQUIRE(table);
    const auto buttons = categoryButtons(*menu);
    const auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*menu));
    BOOST_TEST_REQUIRE(page);
    const auto* group = menu->getCtrl<ctrlOptionGroup>(10);
    BOOST_TEST(group->isVisible());
    BOOST_TEST(!page->categoryCombo()->isVisible());
    setScreen({375, 812, "iPhone portrait"});
    WINDOWMANAGER.draw();
    BOOST_TEST(!group->isVisible());
    BOOST_TEST(page->categoryCombo()->isVisible());
    BOOST_TEST(page->categoryCombo()->getDrawRect().bottom <= table->getDrawRect().top);
    setScreen({1194, 834, "iPad landscape"});
    WINDOWMANAGER.draw();
    BOOST_TEST(group->isVisible());
    BOOST_TEST(!page->categoryCombo()->isVisible());
    BOOST_TEST(buttons.front()->getDrawRect().right <= table->getDrawRect().left);
}

BOOST_FIXTURE_TEST_CASE(SelectMapContentHasTheSameMarginOnBothSides, MenuScreenFixture)
{
    // The scroll bar lies in the margin, it never makes the content narrower or moves it: the margin left and right is
    // the same (bar visible or not) and wide enough for the bar
    for(const MenuCase& c : allMenuCases())
    {
        auto* menu = showSelectMap(*this, c);
        const auto* page = dynamic_cast<touch::SelectMapPage*>(touch::getMenuPage(*menu));
        const auto* panel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId);
        BOOST_TEST_REQUIRE(page);
        BOOST_TEST_REQUIRE(panel);
        std::vector<const Window*> content = {menu->getCtrl<Window>(1), menu->getCtrl<Window>(11)};
        if(menu->getCtrl<ctrlOptionGroup>(10)->isVisible())
        {
            for(const ctrlTextButton* button : categoryButtons(*menu))
                content.push_back(button);
        } else
            content.push_back(page->categoryCombo());
        int left = 1 << 30, right = -(1 << 30);
        for(const Window* wnd : content)
        {
            BOOST_TEST_REQUIRE(wnd);
            left = std::min(left, wnd->getDrawRect().left);
            right = std::max(right, wnd->getDrawRect().right);
        }
        const Rect box = panel->getDrawRect();
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            BOOST_TEST(std::abs((left - box.left) - (box.right - right)) <= 1);
            BOOST_TEST(left - box.left >= static_cast<int>(touch::ScrollPanel::scrollBarWidth));
            BOOST_TEST(box.right - right >= static_cast<int>(touch::ScrollPanel::scrollBarWidth));
        }
    }
}

namespace {
/// Shows the map generator at any size; the window remembers its place, which is restored afterwards
struct MapGeneratorFixture : MenuScreenFixture
{
    rttr::mapGenerator::MapSettings settings;
    const decltype(SETTINGS.windows.persistentSettings) oldWindowSettings = SETTINGS.windows.persistentSettings;
    ~MapGeneratorFixture()
    {
        // The window refers to the settings of this fixture: it is gone before they are
        WINDOWMANAGER.switchTo(std::make_unique<PageMock>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.draw();
        SETTINGS.windows.persistentSettings = oldWindowSettings;
    }

    iwMapGenerator& open(const layoutSizes::Size& size, const ScreenInsets& insets = ScreenInsets{})
    {
        setScreen(size, insets);
        WINDOWMANAGER.switchTo(std::make_unique<PageMock>());
        WINDOWMANAGER.draw();
        auto& wnd = WINDOWMANAGER.show(std::make_unique<iwMapGenerator>(settings));
        WINDOWMANAGER.draw();
        return wnd;
    }

    static bool insideSafeArea(const IngameWindow& wnd)
    {
        const Rect safe = touch::getSafeArea();
        const Rect box(wnd.getPos(), wnd.getSize());
        return box.left >= safe.left && box.top >= safe.top && box.right <= safe.right && box.bottom <= safe.bottom;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(MapGeneratorIsAWindowOnTheIPadAndFullScreenOnSmallScreens, MapGeneratorFixture)
{
    for(const layoutSizes::Size& size : {layoutSizes::Size{1194, 834, "iPad landscape"}, {834, 1194, "iPad portrait"}})
    {
        auto& wnd = open(size);
        BOOST_TEST_CONTEXT(size.name)
        {
            BOOST_TEST(!touch::isFullScreenWindow(wnd));
            BOOST_TEST(insideSafeArea(wnd));
        }
    }
    for(const layoutSizes::Size& size :
        {layoutSizes::Size{375, 812, "iPhone portrait"}, {812, 375, "iPhone landscape"}, {375, 375, "smallest window"}})
    {
        auto& wnd = open(size);
        BOOST_TEST_CONTEXT(size.name)
        {
            BOOST_TEST(touch::isFullScreenWindow(wnd));
            BOOST_TEST(wnd.getPos() == DrawPoint(0, 0));
            BOOST_TEST(wnd.getSize() == Extent(size.x, size.y));
        }
    }
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorSwitchesWhileTheScreenIsDragged, MapGeneratorFixture)
{
    auto& wnd = open({1194, 834, "iPad landscape"});
    const auto* body = wnd.getCtrl<touch::ScrollPanel>(touch::pageBodyId);
    BOOST_TEST_REQUIRE(body);
    const auto checkNoOverlap = [&] {
        for(const unsigned id : {unsigned(iwMapGenerator::ID_btBack), unsigned(iwMapGenerator::ID_btApply)})
        {
            const auto* button = wnd.getCtrl<ctrlButton>(id);
            BOOST_TEST_REQUIRE(button);
            BOOST_TEST(!overlap(body->getDrawRect(), button->getDrawRect()));
        }
        const auto* back = wnd.getCtrl<ctrlButton>(iwMapGenerator::ID_btBack);
        const auto* apply = wnd.getCtrl<ctrlButton>(iwMapGenerator::ID_btApply);
        BOOST_TEST(!overlap(back->getDrawRect(), apply->getDrawRect()));
    };
    BOOST_TEST(!touch::isFullScreenWindow(wnd));
    checkNoOverlap();
    for(int round = 0; round < 2; ++round)
    {
        setScreen({375, 375, "smallest window"});
        WINDOWMANAGER.draw();
        BOOST_TEST(touch::isFullScreenWindow(wnd));
        BOOST_TEST(wnd.getSize() == Extent(375, 375));
        checkNoOverlap();
        setScreen({1194, 834, "iPad landscape"});
        WINDOWMANAGER.draw();
        BOOST_TEST(!touch::isFullScreenWindow(wnd));
        BOOST_TEST(insideSafeArea(wnd));
        checkNoOverlap();
    }
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorControlsAreForFingers, MapGeneratorFixture)
{
    for(const layoutSizes::Size& size : {layoutSizes::Size{1194, 834, "iPad landscape"}, {375, 812, "iPhone portrait"}})
    {
        auto& wnd = open(size);
        BOOST_TEST_CONTEXT(size.name)
        {
            const auto combos = wnd.getCtrls<ctrlComboBox>();
            const auto sliders = wnd.getCtrls<ctrlProgress>();
            const auto buttons = wnd.getCtrls<ctrlButton>();
            BOOST_TEST(combos.size() == 7u);
            BOOST_TEST(sliders.size() == 7u);
            for(const ctrlComboBox* combo : combos)
                BOOST_TEST(combo->getSize().y >= 40u);
            for(const ctrlProgress* slider : sliders)
            {
                BOOST_TEST(slider->getSize().y >= 40u);
                // The buttons stay square
                for(const unsigned id : {0u, 1u})
                {
                    const auto* button = slider->getCtrl<Window>(id);
                    BOOST_TEST_REQUIRE(button);
                    BOOST_TEST(button->getSize().x == button->getSize().y);
                }
            }
            for(const ctrlButton* button : buttons)
                BOOST_TEST(button->getSize().y >= 40u);
        }
    }
}

BOOST_AUTO_TEST_CASE(MapGeneratorPreviewPathOnlyForSameSettings)
{
    rttr::mapGenerator::MapSettings a, b;
    BOOST_TEST(touch::sameMapGeneratorSettings(a, b));
    // The name and the author are not part of the map
    b.name = "other";
    BOOST_TEST(touch::sameMapGeneratorSettings(a, b));
    b.trees = a.trees + 1;
    BOOST_TEST(!touch::sameMapGeneratorSettings(a, b));
    b = a;
    b.size.x = a.size.x + 32;
    BOOST_TEST(!touch::sameMapGeneratorSettings(a, b));
    b = a;
    b.style = rttr::mapGenerator::MapStyle::Water;
    BOOST_TEST(!touch::sameMapGeneratorSettings(a, b));
}

namespace {
/// A map generator whose maker only counts: the maps are made on their own after changes, with a clock the test sets
struct AutoMapFixture : MapGeneratorFixture
{
    unsigned now = 5000;
    unsigned made = 0;
    std::vector<rttr::mapGenerator::MapSettings> madeWith;

    AutoMapFixture()
    {
        uiHelper::getVideoDriver()->tickCount_ = now;
        touch::setMapMaker([this](const boost::filesystem::path&, const rttr::mapGenerator::MapSettings& s) {
            ++made;
            madeWith.push_back(s);
            return std::unique_ptr<libsiedler2::ArchivItem_Map>();
        });
    }
    ~AutoMapFixture()
    {
        // The window is still there: it must not use a maker of this fixture any more
        touch::setMapMaker([](const boost::filesystem::path&, const rttr::mapGenerator::MapSettings&) noexcept {
            return std::unique_ptr<libsiedler2::ArchivItem_Map>();
        });
    }

    /// Time passes and a frame is drawn
    void frame(const unsigned ms = 16)
    {
        now += ms;
        uiHelper::getVideoDriver()->tickCount_ = now;
        WINDOWMANAGER.draw();
    }

    /// Frames for `ms` in steps of 16 ms
    void wait(const unsigned ms)
    {
        for(unsigned t = 0; t < ms; t += 16)
            frame();
    }

    /// The first map is made in the second frame after the window was opened
    iwMapGenerator& openWithFirstMap(const layoutSizes::Size& size = {1194, 834, "iPad landscape"})
    {
        auto& wnd = open(size);
        for(int i = 0; i < 4 && made == 0; ++i)
            frame();
        BOOST_TEST_REQUIRE(made == 1u);
        return wnd;
    }

    static bool waitTextShown(iwMapGenerator& wnd)
    {
        const auto* text = wnd.getCtrl<ctrlText>(touch::mapGenWaitId);
        return text && text->isVisible() && text->getText().find(_("Please")) != std::string::npos;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(MapGeneratorMakesTheFirstMapOnItsOwn, AutoMapFixture)
{
    auto& wnd = open({1194, 834, "iPad landscape"});
    // "Please wait..." is on the preview before the map is made, the button waits
    BOOST_TEST(made == 0u);
    BOOST_TEST(waitTextShown(wnd));
    BOOST_TEST(!wnd.getCtrl<ctrlButton>(touch::mapGenGenerateId)->getEnabled());
    const auto* preview = wnd.getCtrl<ctrlPreviewMinimap>(touch::mapGenPreviewId);
    const auto* waitText = wnd.getCtrl<ctrlText>(touch::mapGenWaitId);
    BOOST_TEST_REQUIRE(preview);
    BOOST_TEST(waitText->getDrawRect().left >= preview->getDrawRect().left);
    BOOST_TEST(waitText->getDrawRect().right <= preview->getDrawRect().right);
    for(int i = 0; i < 4 && made == 0; ++i)
        frame();
    BOOST_TEST(made == 1u);
    BOOST_TEST(!waitTextShown(wnd));
    BOOST_TEST(wnd.getCtrl<ctrlButton>(touch::mapGenGenerateId)->getEnabled());
    BOOST_TEST(!touch::getMapGeneratorPreviewPath(wnd).empty());
    // Without a change no further map is made
    wait(3000);
    BOOST_TEST(made == 1u);
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorMakesANewMapHalfASecondAfterTheLastChange, AutoMapFixture)
{
    auto& wnd = openWithFirstMap();
    auto* trees = wnd.getCtrl<ctrlProgress>(iwMapGenerator::ID_pgTrees);
    BOOST_TEST_REQUIRE(trees);
    const unsigned first = trees->getPosition();
    trees->setPosition(first > 50 ? first - 30 : first + 30);
    frame();
    // Nothing happens while the settings are quiet for less than 500 ms ...
    wait(400);
    BOOST_TEST(made == 1u);
    BOOST_TEST(!waitTextShown(wnd));
    // ... and every change starts the time again (a slider that is dragged makes no map at each pixel)
    unsigned lastChange = now;
    for(int i = 0; i < 5; ++i)
    {
        lastChange = now;
        trees->setPosition(trees->getPosition() + 1);
        wait(300);
        BOOST_TEST(made == 1u);
    }
    // 500 ms after the last change "Please wait..." is shown, the map is made in the second frame after it
    while(now - lastChange < 700 && !waitTextShown(wnd))
        frame();
    BOOST_TEST(waitTextShown(wnd));
    BOOST_TEST(now - lastChange >= touch::mapGenDelayMs);
    BOOST_TEST(now - lastChange < touch::mapGenDelayMs + 64);
    BOOST_TEST(made == 1u);
    for(int i = 0; i < 4 && made == 1; ++i)
        frame();
    BOOST_TEST(made == 2u);
    BOOST_TEST(!waitTextShown(wnd));
    BOOST_TEST(madeWith.back().trees == trees->getPosition());
    // The map belongs to the settings: Apply takes it
    BOOST_TEST(!touch::getMapGeneratorPreviewPath(wnd).empty());
    BOOST_TEST(made == 2u);
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorWaitsLongerForLargeMaps, AutoMapFixture)
{
    rttr::mapGenerator::MapSettings small, large;
    small.size = MapExtent::all(128);
    large.size = MapExtent::all(256);
    BOOST_TEST(touch::mapGeneratorDelayMs(small) == touch::mapGenDelayMs);
    BOOST_TEST(touch::mapGeneratorDelayMs(large) == touch::mapGenDelayLargeMs);
    BOOST_TEST(touch::mapGenDelayLargeMs > touch::mapGenDelayMs);

    auto& wnd = openWithFirstMap();
    // 256 x 256: index 7 of the sizes 32 ... 320
    wnd.getCtrl<ctrlComboBox>(iwMapGenerator::ID_cbMapSizeX)->setSelection(7);
    wnd.getCtrl<ctrlComboBox>(iwMapGenerator::ID_cbMapSizeY)->setSelection(7);
    const unsigned changed = now;
    frame();
    wait(touch::mapGenDelayMs + 200);
    BOOST_TEST(made == 1u);
    BOOST_TEST(!waitTextShown(wnd));
    while(now - changed < touch::mapGenDelayLargeMs + 200 && !waitTextShown(wnd))
        frame();
    BOOST_TEST(waitTextShown(wnd));
    BOOST_TEST(now - changed >= touch::mapGenDelayLargeMs);
    for(int i = 0; i < 4 && made == 1; ++i)
        frame();
    BOOST_TEST(made == 2u);
    BOOST_TEST(madeWith.back().size.x == 256u);
    BOOST_TEST(madeWith.back().size.y == 256u);
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorRandomMapButtonMakesANewMapAtOnce, AutoMapFixture)
{
    auto& wnd = openWithFirstMap();
    const auto* button = wnd.getCtrl<ctrlButton>(touch::mapGenGenerateId);
    BOOST_TEST_REQUIRE(button);
    BOOST_TEST(button->getEnabled());
    // The same settings, a new random map, without waiting for a quiet time
    wnd.msgButtonClick(touch::mapGenGenerateId);
    BOOST_TEST(!button->getEnabled());
    BOOST_TEST(waitTextShown(wnd));
    BOOST_TEST(made == 1u);
    // A second press while the map is announced does not make a second one
    wnd.msgButtonClick(touch::mapGenGenerateId);
    for(int i = 0; i < 4 && made == 1; ++i)
        frame();
    BOOST_TEST(made == 2u);
    BOOST_TEST(button->getEnabled());
    BOOST_TEST(!waitTextShown(wnd));
    BOOST_TEST(touch::sameMapGeneratorSettings(madeWith[0], madeWith[1]));
    wait(2000);
    BOOST_TEST(made == 2u);
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorApplyTakesTheShownMap, AutoMapFixture)
{
    boost::filesystem::path applied = "not set";
    auto& wnd = openWithFirstMap();
    wnd.setOnApplied([&applied](const boost::filesystem::path& path) { applied = path; });
    wnd.msgButtonClick(iwMapGenerator::ID_btApply);
    // The settings fit the preview: no new map
    BOOST_TEST(made == 1u);
    BOOST_TEST(!applied.empty());
    BOOST_TEST(applied != "not set");
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorApplyDoesNotWaitForTheQuietTime, AutoMapFixture)
{
    boost::filesystem::path applied = "not set";
    auto& wnd = openWithFirstMap();
    wnd.setOnApplied([&applied](const boost::filesystem::path& path) { applied = path; });
    auto* gold = wnd.getCtrl<ctrlProgress>(iwMapGenerator::ID_pgGoldRatio);
    gold->setPosition(gold->getPosition() > 50 ? 10 : 90);
    frame();
    wait(100);
    BOOST_TEST(made == 1u);
    // The change is not a map yet: Apply makes it now and hands over the map of the settings
    const unsigned goldRatio = gold->getPosition();
    wnd.msgButtonClick(iwMapGenerator::ID_btApply);
    BOOST_TEST(made == 2u);
    BOOST_TEST(madeWith.back().ratioGold == goldRatio);
    BOOST_TEST(!applied.empty());
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorApplyBeforeTheFirstMapMakesIt, AutoMapFixture)
{
    boost::filesystem::path applied = "not set";
    auto& wnd = open({375, 812, "iPhone portrait"});
    wnd.setOnApplied([&applied](const boost::filesystem::path& path) { applied = path; });
    BOOST_TEST(made == 0u);
    // The first map is announced but not made: Apply does not leave without it
    wnd.msgButtonClick(iwMapGenerator::ID_btApply);
    BOOST_TEST(made == 1u);
    BOOST_TEST(!applied.empty());
    BOOST_TEST(applied != "not set");
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorShowsTheErrorOfTheGenerator, AutoMapFixture)
{
    touch::setMapMaker([this](const boost::filesystem::path&,
                              const rttr::mapGenerator::MapSettings&) -> std::unique_ptr<libsiedler2::ArchivItem_Map> {
        ++made;
        throw std::runtime_error("no room");
    });
    auto& wnd = open({375, 812, "iPhone portrait"});
    for(int i = 0; i < 4 && made == 0; ++i)
        frame();
    BOOST_TEST(made == 1u);
    const auto* status = wnd.getCtrl<ctrlText>(touch::mapGenStatusId);
    BOOST_TEST_REQUIRE(status);
    BOOST_TEST(status->isVisible());
    BOOST_TEST(status->getText().find("no room") != std::string::npos);
    // There is no map to apply, the selection makes it (and shows the error again)
    BOOST_TEST(touch::getMapGeneratorPreviewPath(wnd).empty());
    // No endless retries: the next map is made after the next change
    wait(2000);
    BOOST_TEST(made == 1u);
}

namespace {
/// All sizes of the layout tests, then the ones with screen insets
std::vector<layoutSizes::InsetCase> allScreenCases()
{
    std::vector<layoutSizes::InsetCase> cases;
    for(const layoutSizes::Size& size : layoutSizes::sizes)
        cases.push_back({size, ScreenInsets{}});
    cases.insert(cases.end(), layoutSizes::insetCases.begin(), layoutSizes::insetCases.end());
    return cases;
}

bool sameRect(const Rect& a, const Rect& b)
{
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(MapGeneratorPreviewStaysFixedAndVisibleAtEverySize, MapGeneratorFixture)
{
    for(const auto& c : allScreenCases())
    {
        auto& wnd = open(c.size, c.insets);
        BOOST_TEST_CONTEXT(c.size.name << (c.insets.top || c.insets.bottom ? " insets" : ""))
        {
            const auto* preview = wnd.getCtrl<ctrlPreviewMinimap>(touch::mapGenPreviewId);
            const auto* random = wnd.getCtrl<ctrlButton>(touch::mapGenGenerateId);
            auto* body = wnd.getCtrl<touch::ScrollPanel>(touch::pageBodyId);
            BOOST_TEST_REQUIRE(preview);
            BOOST_TEST_REQUIRE(random);
            BOOST_TEST_REQUIRE(body);
            const Rect before = preview->getDrawRect();
            const Rect randomBefore = random->getDrawRect();
            const Rect safe = touch::getSafeArea();
            // Square, not smaller than the minimum, completely on the screen (inside the safe area)
            BOOST_TEST(before.getSize().x == before.getSize().y);
            BOOST_TEST(before.getSize().x >= 96u);
            BOOST_TEST(before.getSize().x >= static_cast<unsigned>(touch::mapGenPreviewMinSide));
            BOOST_TEST(before.left >= safe.left);
            BOOST_TEST(before.top >= safe.top);
            BOOST_TEST(before.right <= safe.right);
            BOOST_TEST(before.bottom <= safe.bottom);
            // Never over the settings or the buttons
            for(const Window* other :
                std::initializer_list<const Window*>{body, random, wnd.getCtrl<ctrlButton>(iwMapGenerator::ID_btBack),
                                                     wnd.getCtrl<ctrlButton>(iwMapGenerator::ID_btApply)})
            {
                BOOST_TEST_REQUIRE(other);
                BOOST_TEST(!overlap(before, other->getDrawRect()));
            }
            // The settings scroll to the end, the preview stays exactly where it is
            body->scrollTo(100000);
            for(int i = 0; i < 3; ++i)
                WINDOWMANAGER.draw();
            BOOST_TEST(sameRect(preview->getDrawRect(), before));
            BOOST_TEST(sameRect(random->getDrawRect(), randomBefore));
            // The frame of the preview and the text over it are on the preview
            const Rect overlay = wnd.getCtrl<Window>(touch::mapGenOverlayId)->getDrawRect();
            BOOST_TEST(sameRect(overlay, before));
            // Where the settings need more room than they have, they scroll
            if(c.size.y <= 375)
                BOOST_TEST(body->getScrollOffset() > 0u);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorPreviewIsLargerWhereThereIsRoom, MapGeneratorFixture)
{
    const auto side = [&](const layoutSizes::Size& size) {
        auto& wnd = open(size);
        return wnd.getCtrl<ctrlPreviewMinimap>(touch::mapGenPreviewId)->getSize().x;
    };
    BOOST_TEST(side({1194, 834, "iPad landscape"}) >= 200u);
    BOOST_TEST(side({375, 812, "iPhone portrait"}) >= 150u);
    BOOST_TEST(side({375, 375, "smallest window"}) >= static_cast<unsigned>(touch::mapGenPreviewMinSide));
    BOOST_TEST(side({375, 375, "smallest window"}) < side({375, 812, "iPhone portrait"}));
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorOptionsAreDropdownsAtEverySize, MapGeneratorFixture)
{
    for(const auto& c : allScreenCases())
    {
        auto& wnd = open(c.size, c.insets);
        BOOST_TEST_CONTEXT(c.size.name << (c.insets.top || c.insets.bottom ? " insets" : ""))
        {
            // The choices (landscape, size, style, distance to mountains, islands, players) are never a list of buttons
            BOOST_TEST(wnd.getCtrls<ctrlOptionGroup>().empty());
            for(const unsigned id :
                {unsigned(iwMapGenerator::ID_cbNumPlayers), unsigned(iwMapGenerator::ID_cbMapStyle),
                 unsigned(iwMapGenerator::ID_cbMapSizeX), unsigned(iwMapGenerator::ID_cbMapSizeY),
                 unsigned(iwMapGenerator::ID_cbMapType), unsigned(iwMapGenerator::ID_cbMountainDist),
                 unsigned(iwMapGenerator::ID_cbIslands)})
            {
                const auto* combo = wnd.getCtrl<ctrlComboBox>(id);
                BOOST_TEST_CONTEXT("combo " << id) BOOST_TEST_REQUIRE(combo);
                BOOST_TEST(combo->getSize().y >= 40u);
                BOOST_TEST(combo->getSize().x >= 40u);
                BOOST_TEST(combo->getNumItems() >= 2u);
            }
            // "old/new/own" landscapes: all of them are in the dropdown
            BOOST_TEST(wnd.getCtrl<ctrlComboBox>(iwMapGenerator::ID_cbMapType)->getNumItems() >= 3u);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorDropdownsSetTheShownSettings, MapGeneratorFixture)
{
    using namespace rttr::mapGenerator;
    auto& wnd = open({375, 812, "iPhone portrait"});
    const auto select = [&wnd](const unsigned id, const unsigned index) {
        auto* combo = wnd.getCtrl<ctrlComboBox>(id);
        BOOST_TEST_REQUIRE(combo);
        BOOST_TEST_REQUIRE(index < combo->getNumItems());
        combo->setSelection(index);
    };
    select(iwMapGenerator::ID_cbMapType, 2);
    select(iwMapGenerator::ID_cbMountainDist, 3);
    select(iwMapGenerator::ID_cbIslands, 2);
    select(iwMapGenerator::ID_cbMapStyle, 0);
    select(iwMapGenerator::ID_cbNumPlayers, 3);
    select(iwMapGenerator::ID_cbMapSizeX, 5);
    select(iwMapGenerator::ID_cbMapSizeY, 1);
    const MapSettings shown = wnd.getShownSettings();
    BOOST_TEST(shown.type.value == 2u);
    BOOST_TEST((shown.mountainDistance == MountainDistance::VeryFar));
    BOOST_TEST((shown.islands == IslandAmount::Many));
    BOOST_TEST((shown.style == MapStyle::Water));
    BOOST_TEST(shown.numPlayers == 5u);
    BOOST_TEST(shown.size.x == 192u);
    BOOST_TEST(shown.size.y == 64u);
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorControlsAreForFingersAtEverySize, MapGeneratorFixture)
{
    for(const auto& c : allScreenCases())
    {
        auto& wnd = open(c.size, c.insets);
        BOOST_TEST_CONTEXT(c.size.name << (c.insets.top || c.insets.bottom ? " insets" : ""))
        {
            for(const ctrlComboBox* combo : wnd.getCtrls<ctrlComboBox>())
                BOOST_TEST(combo->getSize().y >= 40u);
            for(const ctrlProgress* slider : wnd.getCtrls<ctrlProgress>())
            {
                BOOST_TEST(slider->getSize().y >= 40u);
                for(const unsigned id : {0u, 1u})
                {
                    const auto* button = slider->getCtrl<Window>(id);
                    BOOST_TEST_REQUIRE(button);
                    // Square, and as high as the slider (never wider than high)
                    BOOST_TEST(button->getSize().x == button->getSize().y);
                    BOOST_TEST(button->getSize().y >= 40u);
                }
            }
            for(const ctrlTextButton* button : wnd.getCtrls<ctrlTextButton>())
            {
                BOOST_TEST(button->getSize().y >= 40u);
                BOOST_TEST(button->getFont()->getWidth(button->getText()) + 4 <= button->getSize().x);
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorIdsMatch, MapGeneratorFixture)
{
    // The page adopts the controls with these ids (see PageMapGenerator.cpp)
    auto& wnd = open({1194, 834, "iPad landscape"});
    for(unsigned id = iwMapGenerator::ID_txtLandscape; id <= iwMapGenerator::ID_cbIslands; ++id)
        BOOST_TEST_CONTEXT("id " << id) BOOST_TEST(wnd.getCtrl<Window>(id) != nullptr);
    BOOST_TEST(wnd.getCtrl<ctrlButton>(iwMapGenerator::ID_btBack) != nullptr);
    BOOST_TEST(wnd.getCtrl<ctrlButton>(iwMapGenerator::ID_btApply) != nullptr);
}

namespace {
/// Drives the combo boxes of the map generator (adopted by its scroll panel) with the mouse or a finger through the
/// window manager, like the real input does
struct ComboInputFixture : MapGeneratorFixture
{
    unsigned now = 1000;

    void tick(const unsigned ms = 16)
    {
        now += ms;
        uiHelper::getVideoDriver()->tickCount_ = now;
    }

    MouseCoords coords(const DrawPoint& pos, const bool finger, const bool down) const
    {
        MouseCoords mc(pos);
        mc.ldown = down;
        mc.num_tfingers = finger ? 1 : 0;
        return mc;
    }

    void tap(const DrawPoint& pos, const bool finger)
    {
        tick();
        WINDOWMANAGER.msgLeftDown(coords(pos, finger, true));
        tick(40);
        WINDOWMANAGER.msgLeftUp(coords(pos, finger, false));
        WINDOWMANAGER.draw();
    }

    /// Swipe from `from` to `to` in steps of 16 ms and let the fling run out
    void swipe(const DrawPoint& from, const DrawPoint& to)
    {
        tick();
        WINDOWMANAGER.msgLeftDown(coords(from, true, true));
        constexpr int steps = 8;
        for(int i = 1; i <= steps; ++i)
        {
            tick();
            const DrawPoint pos(from.x + (to.x - from.x) * i / steps, from.y + (to.y - from.y) * i / steps);
            WINDOWMANAGER.msgMouseMove(coords(pos, true, true));
        }
        tick();
        WINDOWMANAGER.msgLeftUp(coords(to, true, false));
        settle();
    }

    /// Draw frames until the scrolling stands still
    void settle()
    {
        for(int i = 0; i < 400; ++i)
        {
            tick();
            WINDOWMANAGER.draw();
        }
    }

    /// Open the combo with a tap and return its list
    ctrlList& openCombo(iwMapGenerator& wnd, const unsigned id, const bool finger)
    {
        auto* combo = wnd.getCtrl<ctrlComboBox>(id);
        BOOST_TEST_REQUIRE(combo);
        auto* body = wnd.getCtrl<touch::ScrollPanel>(touch::pageBodyId);
        BOOST_TEST_REQUIRE(body);
        body->ensureVisible(*combo);
        WINDOWMANAGER.draw();
        combo->setSelection(0);
        tap(center(*combo), finger);
        auto* list = combo->getCtrl<ctrlList>(0);
        BOOST_TEST_REQUIRE(list->isVisible());
        WINDOWMANAGER.draw();
        return *list;
    }

    static DrawPoint rowCenter(const ctrlList& list, const unsigned visibleRow)
    {
        const auto rowHeight = static_cast<int>(list.getRowHeight());
        const Rect rect = list.getDrawRect();
        return DrawPoint(rect.left + 10, rect.top + 2 + static_cast<int>(visibleRow) * rowHeight + rowHeight / 2);
    }

    static unsigned visibleRows(const ctrlList& list) { return (list.getSize().y - 4) / list.getRowHeight(); }

    static bool onScreen(const Rect& rect)
    {
        const Extent screen = VIDEODRIVER.getRenderSize();
        return rect.left >= 0 && rect.top >= 0 && rect.right <= static_cast<int>(screen.x)
               && rect.bottom <= static_cast<int>(screen.y);
    }
};

const std::vector<layoutSizes::Size> comboTestSizes = {{1194, 834, "iPad landscape"},
                                                       {375, 812, "iPhone portrait"},
                                                       {812, 375, "iPhone landscape"},
                                                       {375, 375, "smallest window"}};
} // namespace

BOOST_FIXTURE_TEST_CASE(MapGeneratorComboEntryCanBeChosen, ComboInputFixture)
{
    // A dropdown of a page that a scroll panel adopted: the list opens, an entry can be tapped, the list closes
    for(const bool finger : {false, true})
    {
        for(const auto& size : comboTestSizes)
        {
            for(const unsigned id : {unsigned(iwMapGenerator::ID_cbNumPlayers), unsigned(iwMapGenerator::ID_cbMapSizeX),
                                     unsigned(iwMapGenerator::ID_cbIslands)})
            {
                auto& wnd = open(size);
                BOOST_TEST_CONTEXT(size.name << (finger ? " finger" : " mouse") << " combo " << id)
                {
                    auto& list = openCombo(wnd, id, finger);
                    auto* combo = wnd.getCtrl<ctrlComboBox>(id);
                    BOOST_TEST(onScreen(list.getDrawRect()));
                    BOOST_TEST_REQUIRE(list.getNumLines() >= 3u);
                    tap(rowCenter(list, 2), finger);
                    BOOST_TEST(!list.isVisible());
                    BOOST_TEST(combo->getSelection().value_or(99u) == 2u);
                }
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(MapGeneratorComboListScrollsAndReachesTheLastEntry, ComboInputFixture)
{
    // The list of the map size has ten entries: on a low screen it does not show all of them, so it has to scroll,
    // and the page behind it must stay where it is
    const unsigned lastEntry = 9;
    for(const auto& size : comboTestSizes)
    {
        for(const bool finger : {false, true})
        {
            auto& wnd = open(size);
            BOOST_TEST_CONTEXT(size.name << (finger ? " finger" : " mouse"))
            {
                auto& list = openCombo(wnd, iwMapGenerator::ID_cbMapSizeX, finger);
                auto* body = wnd.getCtrl<touch::ScrollPanel>(touch::pageBodyId);
                BOOST_TEST(onScreen(list.getDrawRect()));
                BOOST_TEST_REQUIRE(list.getNumLines() == lastEntry + 1);
                const unsigned panelOffset = body->getScrollOffset();
                auto* scrollBar = list.getCtrl<ctrlScrollBar>(0);
                const unsigned page = visibleRows(list);
                for(int i = 0;
                    i < 12 && page < list.getNumLines() && scrollBar->getScrollPos() + page < list.getNumLines(); ++i)
                {
                    const DrawPoint from = rowCenter(list, page - 1);
                    if(finger)
                        swipe(from, from - DrawPoint(0, static_cast<int>(list.getRowHeight()) * 2));
                    else
                    {
                        tick();
                        WINDOWMANAGER.msgWheelDown(coords(from, false, false));
                        settle();
                    }
                }
                BOOST_TEST(list.isVisible());
                BOOST_TEST(body->getScrollOffset() == panelOffset);
                BOOST_TEST(scrollBar->getScrollPos() + page >= list.getNumLines());
                tap(rowCenter(list, page - 1), finger);
                BOOST_TEST(!list.isVisible());
                BOOST_TEST(wnd.getCtrl<ctrlComboBox>(iwMapGenerator::ID_cbMapSizeX)->getSelection().value_or(99u)
                           == lastEntry);
            }
        }
    }
}

namespace {
/// A classic window that is much wider than a phone
class WideWindow : public IngameWindow
{
public:
    WideWindow()
        : IngameWindow(CGI_README, IngameWindow::posLastOrCenter, Extent(700, 200), "Wide",
                       LOADER.getImageN("resource", 41))
    {}
};

/// Shows the windows for loading, saving and the replay list at any size. Windows remember their place, which is
/// restored afterwards.
struct SaveLoadFixture : MenuScreenFixture
{
    const decltype(SETTINGS.windows.persistentSettings) oldWindowSettings = SETTINGS.windows.persistentSettings;
    ~SaveLoadFixture()
    {
        WINDOWMANAGER.switchTo(std::make_unique<PageMock>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.draw();
        SETTINGS.windows.persistentSettings = oldWindowSettings;
    }

    /// Show the window at the size on an empty desktop
    template<class W, class... Args>
    W& openWithInsets(const layoutSizes::Size& size, const ScreenInsets& insets, Args&&... args)
    {
        setScreen(size, insets);
        WINDOWMANAGER.switchTo(std::make_unique<PageMock>());
        WINDOWMANAGER.draw();
        auto& wnd = WINDOWMANAGER.show(std::make_unique<W>(std::forward<Args>(args)...));
        WINDOWMANAGER.draw();
        return wnd;
    }

    template<class W, class... Args>
    W& open(const layoutSizes::Size& size, Args&&... args)
    {
        return openWithInsets<W>(size, ScreenInsets{}, std::forward<Args>(args)...);
    }

    static bool insideSafeArea(const IngameWindow& wnd)
    {
        const Rect safe = touch::getSafeArea();
        const Rect box(wnd.getPos(), wnd.getSize());
        return box.left >= safe.left && box.top >= safe.top && box.right <= safe.right && box.bottom <= safe.bottom;
    }

    static bool insideWindow(const IngameWindow& wnd, const Window& ctrl)
    {
        const Rect box = wnd.getDrawRect();
        const Rect rect = ctrl.getDrawRect();
        return rect.left >= box.left && rect.top >= box.top && rect.right <= box.right && rect.bottom <= box.bottom;
    }

    static void tap(const Window& ctrl)
    {
        MouseCoords mc(center(ctrl));
        mc.ldown = true;
        WINDOWMANAGER.msgLeftDown(mc);
        mc.ldown = false;
        WINDOWMANAGER.msgLeftUp(mc);
    }
};

const CreateServerInfo loadServerInfo(ServerType::Local, 3665, "Unlimited Play");
} // namespace

BOOST_FIXTURE_TEST_CASE(WideWindowIsNotPlacedLeftOfTheScreen, SaveLoadFixture)
{
    for(const layoutSizes::Size& size : {layoutSizes::Size{375, 812, "iPhone portrait"}, {375, 375, "smallest window"}})
    {
        BOOST_TEST_CONTEXT(size.name)
        {
            auto& wnd = open<WideWindow>(size);
            BOOST_TEST(wnd.getPos().x >= 0);
            BOOST_TEST(wnd.getPos().y >= 0);
            // Dragging or restoring a place keeps it at the edge as well, even if the window is wider than the screen
            wnd.setPos(DrawPoint(100, 50));
            if(wnd.getSize().x > size.x)
                BOOST_TEST(wnd.getPos().x == 0);
            BOOST_TEST(wnd.getPos().x >= 0);
            wnd.setPos(DrawPoint(-20, -20));
            BOOST_TEST(wnd.getPos() == DrawPoint(0, 0));
        }
    }
}

BOOST_FIXTURE_TEST_CASE(WindowLargerThanTheScreenStartsAtItsTopLeftCorner, SaveLoadFixture)
{
    // A window that is too large in both directions: all values stay at the edge instead of wrapping around
    setScreen({300, 200, "tiny"});
    WideWindow wnd;
    wnd.resize(Extent(400, 300));
    wnd.setPos(DrawPoint(50, 40));
    BOOST_TEST(wnd.getPos() == DrawPoint(0, 0));
}

BOOST_FIXTURE_TEST_CASE(LoadWindowIsFullScreenOnSmallScreens, SaveLoadFixture)
{
    for(const layoutSizes::Size& size : {layoutSizes::Size{375, 812, "iPhone portrait"},
                                         {812, 375, "iPhone landscape"},
                                         {375, 375, "smallest window"},
                                         {597, 834, "iPad half"}})
    {
        auto& wnd = open<iwLoad>(size, loadServerInfo);
        BOOST_TEST_CONTEXT(size.name)
        {
            BOOST_TEST(touch::isFullScreenWindow(wnd));
            BOOST_TEST(wnd.getPos() == DrawPoint(0, 0));
            BOOST_TEST(wnd.getSize() == Extent(size.x, size.y));
        }
    }
    for(const layoutSizes::Size& size : {layoutSizes::Size{1194, 834, "iPad landscape"}, {834, 1194, "iPad portrait"}})
    {
        auto& wnd = open<iwLoad>(size, loadServerInfo);
        BOOST_TEST_CONTEXT(size.name)
        {
            BOOST_TEST(!touch::isFullScreenWindow(wnd));
            BOOST_TEST(insideSafeArea(wnd));
        }
    }
}

BOOST_FIXTURE_TEST_CASE(SaveAndReplayWindowsAreFullScreenOnSmallScreens, SaveLoadFixture)
{
    {
        auto& wnd = open<iwSave>({375, 812, "iPhone portrait"});
        BOOST_TEST(touch::isFullScreenWindow(wnd));
    }
    {
        auto& wnd = open<iwPlayReplay>({375, 812, "iPhone portrait"});
        BOOST_TEST(touch::isFullScreenWindow(wnd));
    }
    {
        auto& wnd = open<iwSave>({1194, 834, "iPad landscape"});
        BOOST_TEST(!touch::isFullScreenWindow(wnd));
        BOOST_TEST(insideSafeArea(wnd));
    }
    {
        auto& wnd = open<iwPlayReplay>({1194, 834, "iPad landscape"});
        BOOST_TEST(!touch::isFullScreenWindow(wnd));
        BOOST_TEST(insideSafeArea(wnd));
    }
}

BOOST_FIXTURE_TEST_CASE(LoadWindowHasABackButtonInFullScreen, SaveLoadFixture)
{
    {
        auto& wnd = open<iwLoad>({375, 812, "iPhone portrait"}, loadServerInfo);
        const auto* back = wnd.getCtrl<ctrlTextButton>(touch::saveLoadBackId);
        BOOST_TEST_REQUIRE(back);
        BOOST_TEST(back->isVisible());
        BOOST_TEST(back->getSize().y >= 40u);
        BOOST_TEST(insideWindow(wnd, *back));
        BOOST_TEST(!wnd.shouldBeClosed());
        tap(*back);
        BOOST_TEST(wnd.shouldBeClosed());
    }
    {
        auto& wnd = open<iwLoad>({1194, 834, "iPad landscape"}, loadServerInfo);
        const auto* back = wnd.getCtrl<ctrlTextButton>(touch::saveLoadBackId);
        BOOST_TEST_REQUIRE(back);
        BOOST_TEST(!back->isVisible());
    }
}

BOOST_FIXTURE_TEST_CASE(SaveLoadControlsAreInsideAndForFingers, SaveLoadFixture)
{
    for(const layoutSizes::Size& size : {layoutSizes::Size{1194, 834, "iPad landscape"},
                                         {375, 812, "iPhone portrait"},
                                         {812, 375, "iPhone landscape"},
                                         {375, 375, "smallest window"}})
    {
        // With the insets of a phone (Dynamic Island, rounded corners, home indicator)
        auto& wnd = openWithInsets<iwSave>(size, ScreenInsets{20, 40, 21, 40});
        BOOST_TEST_CONTEXT(size.name)
        {
            const Rect safe = touch::getSafeArea();
            for(const unsigned id : {touch::saveLoadTableId, touch::saveLoadFilenameId, touch::saveLoadButtonId,
                                     touch::saveLoadAutoSaveComboId})
            {
                const auto* ctrl = wnd.getCtrl<Window>(id);
                BOOST_TEST_REQUIRE(ctrl);
                BOOST_TEST_CONTEXT("id " << id)
                {
                    BOOST_TEST(insideWindow(wnd, *ctrl));
                    if(id != touch::saveLoadTableId)
                        BOOST_TEST(ctrl->getSize().y >= 40u);
                    BOOST_TEST(ctrl->getDrawRect().right <= safe.right);
                    BOOST_TEST(ctrl->getDrawRect().bottom <= safe.bottom);
                }
            }
            // The button for saving is square and the table has room for a few rows
            const auto* button = wnd.getCtrl<Window>(touch::saveLoadButtonId);
            BOOST_TEST(button->getSize().x == button->getSize().y);
            BOOST_TEST(wnd.getCtrl<Window>(touch::saveLoadTableId)->getSize().y >= 100u);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(SaveLoadRowsDoNotOverlap, SaveLoadFixture)
{
    for(const layoutSizes::Size& size : {layoutSizes::Size{1194, 834, "iPad landscape"},
                                         {375, 812, "iPhone portrait"},
                                         {812, 375, "iPhone landscape"},
                                         {375, 375, "smallest window"}})
    {
        auto& wnd = open<iwSave>(size);
        BOOST_TEST_CONTEXT(size.name)
        {
            std::vector<const Window*> ctrls;
            for(const unsigned id : {touch::saveLoadTableId, touch::saveLoadFilenameId, touch::saveLoadButtonId,
                                     touch::saveLoadAutoSaveComboId, touch::saveLoadBackId})
            {
                const auto* ctrl = wnd.getCtrl<Window>(id);
                BOOST_TEST_REQUIRE(ctrl);
                if(ctrl->isVisible())
                    ctrls.push_back(ctrl);
            }
            for(std::size_t a = 0; a < ctrls.size(); ++a)
            {
                for(std::size_t b = a + 1; b < ctrls.size(); ++b)
                    BOOST_TEST(!overlap(ctrls[a]->getDrawRect(), ctrls[b]->getDrawRect()));
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(SaveLoadFollowsTheScreenWhileItIsDragged, SaveLoadFixture)
{
    auto& wnd = open<iwLoad>({1194, 834, "iPad landscape"}, loadServerInfo);
    const auto* back = wnd.getCtrl<ctrlTextButton>(touch::saveLoadBackId);
    BOOST_TEST_REQUIRE(back);
    BOOST_TEST(!touch::isFullScreenWindow(wnd));
    for(int round = 0; round < 2; ++round)
    {
        setScreen({375, 375, "smallest window"});
        WINDOWMANAGER.draw();
        BOOST_TEST(touch::isFullScreenWindow(wnd));
        BOOST_TEST(back->isVisible());
        BOOST_TEST(insideWindow(wnd, *back));
        setScreen({1194, 834, "iPad landscape"});
        WINDOWMANAGER.draw();
        BOOST_TEST(!touch::isFullScreenWindow(wnd));
        BOOST_TEST(!back->isVisible());
        BOOST_TEST(insideSafeArea(wnd));
    }
}

BOOST_FIXTURE_TEST_CASE(ReplayButtonsAreAlwaysReachable, SaveLoadFixture)
{
    for(const layoutSizes::Size& size : {layoutSizes::Size{1194, 834, "iPad landscape"},
                                         {834, 1194, "iPad portrait"},
                                         {597, 834, "iPad half"},
                                         {375, 812, "iPhone portrait"},
                                         {812, 375, "iPhone landscape"},
                                         {375, 375, "smallest window"}})
    {
        auto& wnd = open<iwPlayReplay>(size);
        BOOST_TEST_CONTEXT(size.name)
        {
            const Rect area = touch::isFullScreenWindow(wnd) ? touch::getSafeArea() : wnd.getDrawRect();
            std::vector<const Window*> buttons;
            for(const unsigned id : {touch::replayStartId, touch::replayBackId, touch::replayClearId,
                                     touch::replayDeleteSelectedId, touch::replayDeleteInvalidId})
            {
                const auto* button = wnd.getCtrl<ctrlTextButton>(id);
                BOOST_TEST_REQUIRE(button);
                if(!button->isVisible())
                    continue;
                const Rect rect = button->getDrawRect();
                BOOST_TEST(rect.left >= area.left);
                BOOST_TEST(rect.right <= area.right);
                BOOST_TEST(rect.top >= area.top);
                BOOST_TEST(rect.bottom <= area.bottom);
                BOOST_TEST(button->getSize().y >= 40u);
                buttons.push_back(button);
            }
            BOOST_TEST(buttons.size() >= 4u);
            for(std::size_t a = 0; a < buttons.size(); ++a)
            {
                for(std::size_t b = a + 1; b < buttons.size(); ++b)
                    BOOST_TEST(!overlap(buttons[a]->getDrawRect(), buttons[b]->getDrawRect()));
            }
            const auto* table = wnd.getCtrl<ctrlTable>(touch::replayTableId);
            BOOST_TEST_REQUIRE(table);
            for(const Window* button : buttons)
                BOOST_TEST(!overlap(table->getDrawRect(), button->getDrawRect()));
        }
    }
}

BOOST_FIXTURE_TEST_CASE(ReplayPageIsLaidOutAgainWhenDeleteInvalidAppears, SaveLoadFixture)
{
    auto& wnd = open<iwPlayReplay>({375, 812, "iPhone portrait"});
    auto* invalid = wnd.getCtrl<ctrlTextButton>(touch::replayDeleteInvalidId);
    auto* table = wnd.getCtrl<ctrlTable>(touch::replayTableId);
    BOOST_TEST_REQUIRE(invalid);
    BOOST_TEST_REQUIRE(table);
    const unsigned tableHeight = table->getSize().y;
    // The window shows the button when there are invalid replays: the footer needs more room, the table gets smaller
    invalid->setVisible(true);
    invalid->setText("Delete Invalid (3)");
    WINDOWMANAGER.draw();
    BOOST_TEST(table->getSize().y <= tableHeight);
    BOOST_TEST(!overlap(table->getDrawRect(), invalid->getDrawRect()));
    BOOST_TEST(invalid->getPos().y > 0);
}

BOOST_FIXTURE_TEST_CASE(SaveLoadAndReplayIdsMatch, SaveLoadFixture)
{
    // The pages repeat the IDs of the anonymous enums of iwSave.cpp and iwPlayReplay.cpp
    {
        auto& wnd = open<iwSave>({1194, 834, "iPad landscape"});
        BOOST_TEST(wnd.getCtrl<ctrlTable>(touch::saveLoadTableId) != nullptr);
        BOOST_TEST(wnd.getCtrl<ctrlEdit>(touch::saveLoadFilenameId) != nullptr);
        BOOST_TEST(wnd.getCtrl<ctrlButton>(touch::saveLoadButtonId) != nullptr);
        BOOST_TEST(wnd.getCtrl<ctrlText>(touch::saveLoadAutoSaveTextId) != nullptr);
        BOOST_TEST(wnd.getCtrl<ctrlComboBox>(touch::saveLoadAutoSaveComboId) != nullptr);
        BOOST_TEST(wnd.getCtrl<ctrlText>(touch::saveLoadFolderTextId) != nullptr);
    }
    {
        auto& wnd = open<iwLoad>({1194, 834, "iPad landscape"}, loadServerInfo);
        BOOST_TEST(wnd.getCtrl<ctrlTable>(touch::saveLoadTableId) != nullptr);
        BOOST_TEST(wnd.getCtrl<ctrlEdit>(touch::saveLoadFilenameId) != nullptr);
        BOOST_TEST(wnd.getCtrl<ctrlButton>(touch::saveLoadButtonId) != nullptr);
        BOOST_TEST(wnd.getCtrl<ctrlText>(touch::saveLoadFolderTextId) != nullptr);
        // Only the window for saving has the interval
        BOOST_TEST(wnd.getCtrl<ctrlComboBox>(touch::saveLoadAutoSaveComboId) == nullptr);
    }
    {
        auto& wnd = open<iwPlayReplay>({1194, 834, "iPad landscape"});
        BOOST_TEST(wnd.getCtrl<ctrlTable>(touch::replayTableId) != nullptr);
        for(const unsigned id : {touch::replayStartId, touch::replayClearId, touch::replayDeleteSelectedId,
                                 touch::replayBackId, touch::replayDeleteInvalidId})
            BOOST_TEST_CONTEXT("id " << id) BOOST_TEST(wnd.getCtrl<ctrlTextButton>(id) != nullptr);
    }
}

namespace {
/// A lobby with four slots as in a local game: host, computer player, free, locked
std::shared_ptr<GameLobby> makeGameLobby()
{
    auto lobby = std::make_shared<GameLobby>(false, true, 4);
    lobby->getPlayer(0).ps = PlayerState::Occupied;
    lobby->getPlayer(0).name = "Player";
    lobby->getPlayer(0).isHost = true;
    lobby->getPlayer(1).ps = PlayerState::AI;
    lobby->getPlayer(1).name = "Computer";
    lobby->getPlayer(1).aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
    lobby->getPlayer(2).ps = PlayerState::Free;
    lobby->getPlayer(3).ps = PlayerState::Locked;
    return lobby;
}

/// Shows the game room at any size
struct GameLobbyFixture : MenuScreenFixture
{
    std::shared_ptr<GameLobby> lobby = makeGameLobby();

    dskGameLobby* show(const MenuCase& c)
    {
        setScreen(c.size, c.insets);
        auto* desktop = static_cast<dskGameLobby*>(
          WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(ServerType::Local, lobby, 0, nullptr)));
        WINDOWMANAGER.draw();
        return desktop;
    }

    static ctrlGroup* playerGroup(dskGameLobby& desktop, const unsigned slot)
    {
        return desktop.getCtrl<ctrlGroup>(48 + slot);
    }
};

/// All visible controls of the window, the ones in groups included (the groups themselves not)
void collectVisible(const Window& parent, std::vector<const Window*>& out)
{
    for(const Window* child : parent.getCtrls<Window>())
    {
        if(!child->isVisible())
            continue;
        if(dynamic_cast<const ctrlGroup*>(child))
            collectVisible(*child, out);
        else
            out.push_back(child);
    }
}
} // namespace

BOOST_FIXTURE_TEST_CASE(GameLobbyIdsMatch, GameLobbyFixture)
{
    // The page of the game room knows these ids (see PageGameLobby.cpp)
    auto* menu = show({{1194, 834, "iPad landscape"}, ScreenInsets{}});
    BOOST_TEST(menu->getCtrl<ctrlTextButton>(0) != nullptr);
    BOOST_TEST(menu->getCtrl<ctrlTextButton>(1) != nullptr);
    BOOST_TEST(menu->getCtrl<ctrlText>(15) != nullptr);
    BOOST_TEST(menu->getCtrl<ctrlComboBox>(17) != nullptr);
    for(const unsigned id : {2u, 3u, 4u})
        BOOST_TEST_CONTEXT("id " << id) BOOST_TEST(menu->getCtrl<ctrlCheck>(id) != nullptr);
    BOOST_TEST(menu->getCtrl<ctrlText>(5) != nullptr);
    BOOST_TEST(menu->getCtrl<ctrlTextButton>(6) != nullptr);
    for(const unsigned id : {19u, 21u, 23u})
        BOOST_TEST_CONTEXT("id " << id) BOOST_TEST(menu->getCtrl<ctrlComboBox>(id) != nullptr);
    for(const unsigned id : {16u, 18u, 20u, 22u})
        BOOST_TEST_CONTEXT("id " << id) BOOST_TEST(menu->getCtrl<ctrlText>(id) != nullptr);
    // The map cannot be loaded in the test: its preview and its name are missing then, the other ids are there
    for(unsigned i = 0; i < 4; ++i)
    {
        BOOST_TEST_CONTEXT("slot " << i) BOOST_TEST(menu->getCtrl<ctrlGroup>(48 + i) != nullptr);
        BOOST_TEST_CONTEXT("swap " << i) BOOST_TEST(menu->getCtrl<ctrlButton>(56 + i) != nullptr);
    }
    const ctrlGroup* host = playerGroup(*menu, 0);
    BOOST_TEST_REQUIRE(host);
    for(const unsigned id : {27u, 28u, 29u, 30u, 31u})
        BOOST_TEST_CONTEXT("player control " << id) BOOST_TEST(host->getCtrl<Window>(id) != nullptr);
    // The headers of the columns
    for(const unsigned id : {8u, 9u, 10u, 11u, 12u})
        BOOST_TEST_CONTEXT("header " << id) BOOST_TEST(menu->getCtrl<ctrlText>(id) != nullptr);
}

BOOST_FIXTURE_TEST_CASE(GameLobbyReturnAndStartAreAlwaysVisible, GameLobbyFixture)
{
    for(const MenuCase& c : allMenuCases())
    {
        auto* menu = show(c);
        const Rect safe = touch::getSafeArea();
        const Window* back = menu->getCtrl<Window>(1);
        const Window* start = menu->getCtrl<Window>(0);
        BOOST_TEST_REQUIRE(back);
        BOOST_TEST_REQUIRE(start);
        // What is not in the scrolling middle: the middle itself (its content is clipped to it) and the fixed controls
        std::vector<const Window*> all;
        const std::vector<Window*> adopted = touch::adoptedCtrls(*menu);
        for(const Window* ctrl : menu->getCtrls<Window>())
        {
            if(ctrl->isVisible() && std::find(adopted.begin(), adopted.end(), ctrl) == adopted.end())
                all.push_back(ctrl);
        }
        for(const Window* button : {back, start})
        {
            BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y << " button " << button->getID())
            {
                BOOST_TEST(button->isVisible());
                const Rect rect = button->getDrawRect();
                BOOST_TEST(rect.left >= safe.left);
                BOOST_TEST(rect.right <= safe.right);
                BOOST_TEST(rect.top >= safe.top);
                BOOST_TEST(rect.bottom <= safe.bottom);
                BOOST_TEST(static_cast<unsigned>(rect.getSize().y) >= touch::pageControlHeight());
                // Nothing that is shown covers it
                for(const Window* other : all)
                {
                    if(other != button)
                        BOOST_TEST(!overlap(rect, other->getDrawRect()), "overlaps control " << other->getID());
                }
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyUsesCardsOnSmallScreens, GameLobbyFixture)
{
    {
        auto* menu = show({{375, 812, "iPhone portrait"}, ScreenInsets{}});
        // No column headers
        for(const unsigned id : {8u, 9u, 10u, 11u, 12u})
        {
            const auto* header = menu->getCtrl<ctrlText>(id);
            BOOST_TEST_REQUIRE(header);
            BOOST_TEST_CONTEXT("header " << id) BOOST_TEST(!header->isVisible());
        }
        // The color is below the name
        const ctrlGroup* group = playerGroup(*menu, 0);
        BOOST_TEST_REQUIRE(group);
        const Window* name = group->getCtrl<Window>(27);
        const Window* color = group->getCtrl<Window>(30);
        BOOST_TEST_REQUIRE(name);
        BOOST_TEST_REQUIRE(color);
        BOOST_TEST(color->getDrawRect().top >= name->getDrawRect().bottom);
        // The cards are below each other
        const Window* second = playerGroup(*menu, 1);
        BOOST_TEST_REQUIRE(second);
        BOOST_TEST(second->getDrawRect().top >= group->getDrawRect().top + group->getSize().y);
    }
    {
        auto* menu = show({{1194, 834, "iPad landscape"}, ScreenInsets{}});
        for(const unsigned id : {8u, 9u, 10u, 11u, 12u})
        {
            const auto* header = menu->getCtrl<ctrlText>(id);
            BOOST_TEST_REQUIRE(header);
            BOOST_TEST_CONTEXT("header " << id) BOOST_TEST(header->isVisible());
        }
        // Name and color are in one row
        const ctrlGroup* group = playerGroup(*menu, 0);
        BOOST_TEST_REQUIRE(group);
        const Window* name = group->getCtrl<Window>(27);
        const Window* color = group->getCtrl<Window>(30);
        BOOST_TEST_REQUIRE(name);
        BOOST_TEST_REQUIRE(color);
        BOOST_TEST(color->getDrawRect().left >= name->getDrawRect().right);
        BOOST_TEST(color->getDrawRect().top < name->getDrawRect().bottom);
    }
    {
        // In between (iPad portrait): still one line per player with the headers, the map and the options below them
        auto* menu = show({{834, 1194, "iPad portrait"}, ScreenInsets{}});
        BOOST_TEST(menu->getCtrl<ctrlText>(9)->isVisible());
        const Window* group = playerGroup(*menu, 0);
        const Window* last = playerGroup(*menu, 3);
        const Window* speed = menu->getCtrl<Window>(23);
        BOOST_TEST_REQUIRE(group);
        BOOST_TEST_REQUIRE(last);
        BOOST_TEST_REQUIRE(speed);
        BOOST_TEST(speed->getDrawRect().top >= last->getDrawRect().bottom);
        // The name is in one line with the color
        const Window* name = group->getCtrl<Window>(27);
        const Window* color = group->getCtrl<Window>(30);
        BOOST_TEST_REQUIRE(name);
        BOOST_TEST_REQUIRE(color);
        BOOST_TEST(color->getDrawRect().left >= name->getDrawRect().right);
        BOOST_TEST(color->getDrawRect().top < name->getDrawRect().bottom);
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyFollowsALiveResize, GameLobbyFixture)
{
    auto* menu = show({{1194, 834, "iPad landscape"}, ScreenInsets{}});
    const ctrlText* header = menu->getCtrl<ctrlText>(9);
    const ctrlGroup* group = playerGroup(*menu, 0);
    const Window* back = menu->getCtrl<Window>(1);
    BOOST_TEST_REQUIRE(header);
    BOOST_TEST_REQUIRE(group);
    BOOST_TEST_REQUIRE(back);
    BOOST_TEST(header->isVisible());
    for(const auto& size : {layoutSizes::Size{375, 812, "iPhone portrait"},
                            {1194, 834, "iPad landscape"},
                            {600, 375, "flat 600"},
                            {834, 1194, "iPad portrait"}})
    {
        setScreen(size);
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT(size.name)
        {
            const Rect safe = touch::getSafeArea();
            BOOST_TEST(back->getDrawRect().bottom <= safe.bottom);
            BOOST_TEST(back->getDrawRect().right <= safe.right);
            // As long as a line fits: rows with headers (the map and the options below them if there is no room next
            // to them), narrow: cards
            BOOST_TEST(header->isVisible() == (size.x >= 700));
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyRowsSurviveRebuild, GameLobbyFixture)
{
    for(const MenuCase& c : {MenuCase{{1194, 834, "iPad landscape"}, ScreenInsets{}},
                             MenuCase{{834, 1194, "iPad portrait"}, ScreenInsets{}},
                             MenuCase{{375, 812, "iPhone portrait"}, ScreenInsets{}}})
    {
        auto* menu = show(c);
        BOOST_TEST_CONTEXT(c.size.name)
        {
            // A free slot becomes a computer player, a computer player is closed: their groups are created anew
            lobby->getPlayer(2).ps = PlayerState::AI;
            lobby->getPlayer(2).name = "Computer 2";
            lobby->getPlayer(2).aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
            lobby->getPlayer(1).ps = PlayerState::Locked;
            auto* ci = static_cast<ClientInterface*>(menu);
            ci->CI_PlayerDataChanged(2);
            ci->CI_PlayerDataChanged(1);
            WINDOWMANAGER.draw();

            std::vector<const ctrlGroup*> groups;
            for(unsigned i = 0; i < 4; ++i)
            {
                const ctrlGroup* group = playerGroup(*menu, i);
                BOOST_TEST_REQUIRE(group);
                groups.push_back(group);
                // The new group is in the middle (the panel), not at the origin of the desktop
                const auto* panel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId);
                BOOST_TEST_REQUIRE(panel);
                BOOST_TEST(group->getDrawRect().left >= panel->getDrawRect().left);
                BOOST_TEST(group->getDrawRect().right <= panel->getDrawRect().right);
                BOOST_TEST(group->getSize().y > 0u);
            }
            for(std::size_t i = 0; i < groups.size(); ++i)
            {
                for(std::size_t j = i + 1; j < groups.size(); ++j)
                    BOOST_TEST(!overlap(groups[i]->getDrawRect(), groups[j]->getDrawRect()),
                               "slots " << i << " and " << j << " overlap");
            }
            // The rebuilt group has all its controls inside of its rectangle
            const ctrlGroup* rebuilt = playerGroup(*menu, 2);
            BOOST_TEST(rebuilt->getCtrl<Window>(30) != nullptr);
            const Rect box = rebuilt->getDrawRect();
            for(const Window* ctrl : rebuilt->getCtrls<Window>())
            {
                if(!ctrl->isVisible())
                    continue;
                const Rect rect = ctrl->getDrawRect();
                BOOST_TEST(rect.left >= box.left);
                BOOST_TEST(rect.right <= box.right);
                BOOST_TEST(rect.top >= box.top);
                BOOST_TEST(rect.bottom <= box.bottom);
            }
            // The closed slot has only its name
            BOOST_TEST(playerGroup(*menu, 1)->getCtrl<Window>(30) == nullptr);
        }
        // The next case builds a new lobby state
        lobby = makeGameLobby();
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyPortraitHasItsOriginalSize, GameLobbyFixture)
{
    // The portrait button is the portrait at its own size plus the border of the button (at least 40 wide and as high
    // as the other controls), the same in rows and in cards and in every row, never blown up
    for(const MenuCase& c : allMenuCases())
    {
        auto* menu = show(c);
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            Extent first;
            for(unsigned i = 0; i < 2; ++i)
            {
                const ctrlGroup* group = playerGroup(*menu, i);
                BOOST_TEST_REQUIRE(group);
                const Window* portrait = group->getCtrl<Window>(29);
                BOOST_TEST_REQUIRE(portrait);
                const auto* image = dynamic_cast<const ctrlBaseImage*>(portrait);
                BOOST_TEST_REQUIRE(image);
                const Extent size = image->getImage()->getSize();
                const unsigned width = std::max(40u, size.x + 4u);
                const unsigned height = std::max(touch::pageControlHeight(), size.y + 4u);
                BOOST_TEST(portrait->getSize().x == width);
                BOOST_TEST(portrait->getSize().y == height);
                if(i == 0)
                    first = portrait->getSize();
                BOOST_TEST(portrait->getSize() == first);
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyNetworkGameHasColumnsAndChat, GameLobbyFixture)
{
    lobby = std::make_shared<GameLobby>(false, true, 4);
    lobby->getPlayer(0).ps = PlayerState::Occupied;
    lobby->getPlayer(0).name = "Player";
    lobby->getPlayer(0).isHost = true;
    lobby->getPlayer(1).ps = PlayerState::Occupied;
    lobby->getPlayer(1).name = "Guest";
    lobby->getPlayer(2).ps = PlayerState::Free;
    lobby->getPlayer(3).ps = PlayerState::Free;
    for(const MenuCase& c : allMenuCases())
    {
        setScreen(c.size, c.insets);
        auto* menu = static_cast<dskGameLobby*>(
          WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(ServerType::Direct, lobby, 0, nullptr)));
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            const auto* playersPanel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId);
            const auto* optionsPanel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId2);
            const Window* chat = menu->getCtrl<Window>(42);
            const Window* edit = menu->getCtrl<Window>(44);
            BOOST_TEST_REQUIRE((playersPanel && optionsPanel));
            BOOST_TEST_REQUIRE(chat);
            BOOST_TEST_REQUIRE(edit);
            // The chat is always in view: it has room for a few lines of messages, and the input line is fingers high
            const unsigned twoLines = 2 * (NormalFont->getHeight() + 2) + 4;
            BOOST_TEST(chat->getSize().y >= twoLines);
            BOOST_TEST(edit->getSize().y >= touch::pageControlHeight());
            const Rect chatRect = chat->getDrawRect();
            const Rect editRect = edit->getDrawRect();
            const Rect safe = touch::getSafeArea();
            BOOST_TEST(chat->isVisible());
            BOOST_TEST(chatRect.left >= safe.left);
            BOOST_TEST(chatRect.right <= safe.right);
            BOOST_TEST(chatRect.top >= safe.top);
            BOOST_TEST(editRect.bottom <= menu->getCtrl<Window>(1)->getDrawRect().top);
            BOOST_TEST(editRect.top >= chatRect.bottom);
            BOOST_TEST(editRect.left == chatRect.left);
            BOOST_TEST(editRect.right == chatRect.right);
            // The chat is not inside of either scrolling area
            const Rect playersRect = playersPanel->getDrawRect();
            BOOST_TEST(chat->getParent() == menu);
            const Rect optionsRect = optionsPanel->getDrawRect();
            const bool columns = optionsRect.left >= playersRect.right;
            if(columns)
            {
                // Directly below the players (their area ends where the chat begins, a gap between them)
                BOOST_TEST(chatRect.top >= playersRect.bottom);
                BOOST_TEST(chatRect.top <= playersRect.bottom + touch::pageGap);
                BOOST_TEST(optionsRect.top == playersRect.top);
            } else
            {
                // Narrow: with room for everything the players, the map and the options and the chat are below each
                // other. With little room the map and the options are behind a button between the players and the
                // chat and share the place of the players. The chat is at the bottom directly above the footer.
                const Window* toggle = menu->getCtrl<Window>(0xF0F7);
                BOOST_TEST_REQUIRE(toggle);
                if(toggle->isVisible())
                {
                    const Rect toggleRect = toggle->getDrawRect();
                    BOOST_TEST(toggleRect.getSize().y >= touch::minControlHeight());
                    BOOST_TEST(playersRect.bottom <= toggleRect.top);
                    BOOST_TEST(optionsRect.bottom <= toggleRect.top);
                    BOOST_TEST(toggleRect.bottom <= chatRect.top);
                    BOOST_TEST(playersPanel->isVisible());
                    BOOST_TEST(!optionsPanel->isVisible());
                } else
                {
                    BOOST_TEST(optionsRect.top >= playersRect.bottom);
                    BOOST_TEST(chatRect.top >= optionsRect.bottom);
                    BOOST_TEST(playersPanel->isVisible());
                    BOOST_TEST(optionsPanel->isVisible());
                }
                const int footerTop =
                  std::min(menu->getCtrl<Window>(0)->getDrawRect().top, menu->getCtrl<Window>(1)->getDrawRect().top);
                BOOST_TEST(editRect.bottom <= footerTop);
                BOOST_TEST(editRect.bottom >= footerTop - touch::pageGap - 1);
            }
            // The players' last card is inside of its area or the area scrolls
            const Window* last = playerGroup(*menu, 3);
            BOOST_TEST_REQUIRE(last);
            const int lastBottom = last->getPos().y + static_cast<int>(last->getSize().y);
            BOOST_TEST(static_cast<int>(playersPanel->getContentHeight()) >= lastBottom);
            // The guest has a checkbox for "ready" and the host a swap button
            BOOST_TEST(playerGroup(*menu, 1)->getCtrl<ctrlCheck>(32) != nullptr);
            BOOST_TEST(menu->getCtrl<Window>(56) != nullptr);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyMapAndOptionsAreBehindAButtonWhenRoomIsShort, GameLobbyFixture)
{
    lobby = std::make_shared<GameLobby>(false, true, 8);
    lobby->getPlayer(0).ps = PlayerState::Occupied;
    lobby->getPlayer(0).name = "Player";
    lobby->getPlayer(0).isHost = true;
    for(unsigned i = 1; i < 8; ++i)
        lobby->getPlayer(i).ps = PlayerState::Free;
    setScreen({375, 812, "iPhone portrait"});
    auto* menu = static_cast<dskGameLobby*>(
      WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(ServerType::Direct, lobby, 0, nullptr)));
    WINDOWMANAGER.draw();
    auto* page = dynamic_cast<touch::GameLobbyPage*>(touch::getMenuPage(*menu));
    BOOST_TEST_REQUIRE(page);
    Window* toggle = page->optionsToggle();
    BOOST_TEST_REQUIRE(toggle);
    BOOST_TEST_REQUIRE(toggle->isVisible());
    WINDOWMANAGER.setActiveWindow(*menu);
    BOOST_TEST_REQUIRE(toggle->isActive());
    BOOST_TEST(!page->optionsOpen());
    BOOST_TEST(page->playersPanel().isVisible());
    BOOST_TEST(!page->optionsPanel()->isVisible());
    // The players get a good part of the screen: at least three of their eight slots are in view
    BOOST_TEST(page->playersPanel().getSize().y >= page->playersPanel().getContentHeight() * 3 / 8);
    // The button gets the touch directly (which window of the manager is on top does not matter for this check). A
    // mouse click: the coordinates must say that no finger is down (the field is not set by the constructor).
    const auto tap = [&] {
        MouseCoords mc(center(*toggle));
        mc.num_tfingers = 0;
        mc.ldown = true;
        toggle->msgLeftDown(mc);
        mc.ldown = false;
        toggle->msgLeftUp(mc);
        WINDOWMANAGER.draw();
    };
    tap();
    BOOST_TEST(page->optionsOpen());
    BOOST_TEST(!page->playersPanel().isVisible());
    BOOST_TEST(page->optionsPanel()->isVisible());
    BOOST_TEST(page->optionsPanel()->getDrawRect().bottom <= toggle->getDrawRect().top);
    tap();
    BOOST_TEST(!page->optionsOpen());
    BOOST_TEST(page->playersPanel().isVisible());

    // A wide screen needs no button: players and options are in two columns
    setScreen({1194, 834, "iPad landscape"});
    menu = static_cast<dskGameLobby*>(
      WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(ServerType::Direct, lobby, 0, nullptr)));
    WINDOWMANAGER.draw();
    page = dynamic_cast<touch::GameLobbyPage*>(touch::getMenuPage(*menu));
    BOOST_TEST_REQUIRE(page);
    BOOST_TEST(!page->optionsToggle()->isVisible());
    BOOST_TEST(page->playersPanel().isVisible());
    BOOST_TEST(page->optionsPanel()->isVisible());
}

BOOST_FIXTURE_TEST_CASE(GameLobbyChatStaysInViewWhileTheAreasScrollAndFocusDoesNotMoveAnything, GameLobbyFixture)
{
    // Eight players: the players do not fit on a small screen and scroll, the chat does not move with them
    lobby = std::make_shared<GameLobby>(false, true, 8);
    lobby->getPlayer(0).ps = PlayerState::Occupied;
    lobby->getPlayer(0).name = "Player";
    lobby->getPlayer(0).isHost = true;
    for(unsigned i = 1; i < 8; ++i)
        lobby->getPlayer(i).ps = PlayerState::Free;
    for(const MenuCase& c : allMenuCases())
    {
        setScreen(c.size, c.insets);
        auto* menu = static_cast<dskGameLobby*>(
          WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(ServerType::Direct, lobby, 0, nullptr)));
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            auto* playersPanel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId);
            auto* optionsPanel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId2);
            const auto* chat = menu->getCtrl<ctrlChat>(42);
            const auto* edit = menu->getCtrl<ctrlEdit>(44);
            BOOST_TEST_REQUIRE((playersPanel && optionsPanel && chat && edit));
            const Rect chatBefore = chat->getDrawRect();
            const Rect editBefore = edit->getDrawRect();
            // The game room gives the input line the focus in every frame: nothing may move because of it
            BOOST_TEST(edit->hasFocus());
            for(unsigned frame = 0; frame < 3; ++frame)
            {
                WINDOWMANAGER.draw();
                BOOST_TEST((chat->getDrawRect() == chatBefore));
                BOOST_TEST((edit->getDrawRect() == editBefore));
                BOOST_TEST(edit->hasFocus());
            }
            // Scrolling the players or the options does not move the chat
            playersPanel->scrollBy(100000);
            optionsPanel->scrollBy(100000);
            WINDOWMANAGER.draw();
            BOOST_TEST((chat->getDrawRect() == chatBefore));
            BOOST_TEST((edit->getDrawRect() == editBefore));
            BOOST_TEST(chat->isVisible());
            BOOST_TEST(edit->isVisible());
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyInternetGameKeepsTabbedChatSeparateAndVisible, GameLobbyFixture)
{
    struct StubLobbyClient final : ILobbyClient
    {
        bool isLoggedIn() const override { return true; }
        void addListener(LobbyInterface*) override {}
        void removeListener(LobbyInterface*) override {}
        void sendServerJoinRequest() override {}
        void sendChat(const std::string&) override {}
    };

    lobby = std::make_shared<GameLobby>(false, true, 6);
    lobby->getPlayer(0).ps = PlayerState::Occupied;
    lobby->getPlayer(0).name = "Host";
    lobby->getPlayer(0).isHost = true;
    for(unsigned i = 1; i < 6; ++i)
        lobby->getPlayer(i).ps = PlayerState::Free;
    for(const MenuCase& c : allMenuCases())
    {
        setScreen(c.size, c.insets);
        auto* menu = static_cast<dskGameLobby*>(WINDOWMANAGER.switchTo(
          std::make_unique<dskGameLobby>(ServerType::Lobby, lobby, 0, std::make_unique<StubLobbyClient>())));
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            const auto* tabs = menu->getCtrl<ctrlOptionGroup>(45);
            const auto* gameChat = menu->getCtrl<ctrlChat>(42);
            const auto* lobbyChat = menu->getCtrl<ctrlChat>(43);
            const auto* edit = menu->getCtrl<ctrlEdit>(44);
            BOOST_TEST_REQUIRE((tabs && gameChat && lobbyChat && edit));
            BOOST_TEST(tabs->getParent() == menu);
            BOOST_TEST(gameChat->getParent() == menu);
            BOOST_TEST(lobbyChat->getParent() == menu);
            BOOST_TEST(edit->getParent() == menu);
            const auto* tabGame = tabs->getCtrl<Window>(46);
            const auto* tabLobby = tabs->getCtrl<Window>(47);
            BOOST_TEST_REQUIRE((tabGame && tabLobby));
            const Rect safe = touch::getSafeArea();
            const Rect gameTabRect = tabGame->getDrawRect();
            const Rect lobbyTabRect = tabLobby->getDrawRect();
            const Rect chatRect = gameChat->getDrawRect();
            const Rect editRect = edit->getDrawRect();
            BOOST_TEST(gameTabRect.top >= safe.top);
            BOOST_TEST(lobbyTabRect.top == gameTabRect.top);
            BOOST_TEST(chatRect.top >= gameTabRect.bottom);
            BOOST_TEST(editRect.top >= chatRect.bottom);
            BOOST_TEST(editRect.bottom <= menu->getCtrl<Window>(1)->getDrawRect().top);
            BOOST_TEST(gameChat->getSize().y >= 2 * (NormalFont->getHeight() + 2) + 4);
            BOOST_TEST(gameTabRect.getSize().y >= touch::pageControlHeight());
            BOOST_TEST(editRect.getSize().y >= touch::pageControlHeight());
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbySavegameHasTheMoveColumn, GameLobbyFixture)
{
    lobby = std::make_shared<GameLobby>(true, true, 3);
    for(unsigned i = 0; i < 3; ++i)
    {
        lobby->getPlayer(i).ps = PlayerState::Occupied;
        lobby->getPlayer(i).name = "Player " + std::to_string(i);
        lobby->getPlayer(i).originName = "Origin " + std::to_string(i);
        lobby->getPlayer(i).isHost = i == 0;
    }
    for(const MenuCase& c : allMenuCases())
    {
        setScreen(c.size, c.insets);
        auto* menu = static_cast<dskGameLobby*>(
          WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(ServerType::Direct, lobby, 0, nullptr)));
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            for(unsigned i = 0; i < 3; ++i)
            {
                const ctrlGroup* group = playerGroup(*menu, i);
                BOOST_TEST_REQUIRE(group);
                const Window* move = group->getCtrl<Window>(34);
                BOOST_TEST_REQUIRE(move);
                // The box fits in the card and has the width for a name
                BOOST_TEST(move->getSize().x >= 100u);
                BOOST_TEST(move->getDrawRect().right <= group->getDrawRect().right);
            }
            // Savegames have no swap buttons
            BOOST_TEST(menu->getCtrl<Window>(56) == nullptr);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbySavegameCardsGetOnlyTheLinesTheyNeed, GameLobbyFixture)
{
    // A single player savegame ("continue last game"): only the human slot has the move box (which of the former
    // players it is), the computer players have none. In the cards layout only the card with the move box gets the
    // extra line; a card without it stays as high as its fields instead of leaving an empty line below them, which
    // otherwise pushes the next cards apart.
    lobby = std::make_shared<GameLobby>(true, true, 3);
    lobby->getPlayer(0).ps = PlayerState::Occupied;
    lobby->getPlayer(0).name = "Player";
    lobby->getPlayer(0).originName = "Origin 0";
    lobby->getPlayer(0).isHost = true;
    for(unsigned i = 1; i < 3; ++i)
    {
        lobby->getPlayer(i).ps = PlayerState::AI;
        lobby->getPlayer(i).name = "Computer " + std::to_string(i);
        lobby->getPlayer(i).originName = "Origin " + std::to_string(i);
        lobby->getPlayer(i).aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
    }
    // Narrow screens show the players as cards below each other (wide ones as rows)
    for(const auto& size : {layoutSizes::Size{375, 812, "iPhone portrait"}, layoutSizes::Size{420, 834, "iPad narrow"},
                            layoutSizes::Size{520, 700, "mid portrait"}})
    {
        auto* menu = show({size, ScreenInsets{}});
        BOOST_TEST_CONTEXT(size.name << " " << size.x << "x" << size.y)
        {
            const ctrlGroup* human = playerGroup(*menu, 0);
            const ctrlGroup* computer = playerGroup(*menu, 1);
            BOOST_TEST_REQUIRE(human);
            BOOST_TEST_REQUIRE(computer);
            // Only the human has the move box
            BOOST_TEST(human->getCtrl<Window>(34) != nullptr);
            BOOST_TEST(computer->getCtrl<Window>(34) == nullptr);
            // The move box is exactly one line more: the card without it does not reserve an empty line
            const int line = static_cast<int>(touch::pageControlHeight()) + touch::pageGap;
            BOOST_TEST(human->getSize().y > computer->getSize().y);
            BOOST_TEST(human->getSize().y - computer->getSize().y == line);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyLongNamesAreShownInFull, GameLobbyFixture)
{
    // The test font is much wider than the real one (12 pixels per letter): "Computer 1 (AI)" is 180 wide, the
    // longer name cannot fit a narrow card at all and then gets the whole width of the card. Rows are only used if
    // their name column shows the longest name in full.
    lobby->getPlayer(0).name = "Computer 1 (AI: Default)";
    lobby->getPlayer(1).name = "Computer 1 (AI)";
    for(const MenuCase& c : allMenuCases())
    {
        auto* menu = show(c);
        for(unsigned slot = 0; slot < 2; ++slot)
        {
            const ctrlGroup* group = playerGroup(*menu, slot);
            BOOST_TEST_REQUIRE(group);
            const auto* name = group->getCtrl<ctrlBaseText>(27);
            const Window* nation = group->getCtrl<Window>(28);
            BOOST_TEST_REQUIRE(name);
            BOOST_TEST_REQUIRE(nation);
            BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y << " slot " << slot)
            {
                // The text is not wider than its control, or the control has the whole width next to the portrait
                const Window* nameWnd = group->getCtrl<Window>(27);
                const unsigned portrait = group->getCtrl<Window>(29)->getSize().x;
                const unsigned maxWidth = group->getSize().x - portrait - touch::pageGap;
                BOOST_TEST((name->getFont()->getWidth(name->getText()) + 4 <= nameWnd->getSize().x
                            || nameWnd->getSize().x == maxWidth));
                if(slot == 1)
                    BOOST_TEST(name->getFont()->getWidth(name->getText()) + 4 <= nameWnd->getSize().x);
                // The race does not cover the name
                BOOST_TEST(!overlap(nameWnd->getDrawRect(), nation->getDrawRect()));
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyFieldsAreForFingers, GameLobbyFixture)
{
    for(const MenuCase& c : allMenuCases())
    {
        auto* menu = show(c);
        std::vector<const Window*> all;
        collectVisible(*menu, all);
        for(const Window* ctrl : all)
        {
            if(!dynamic_cast<const ctrlButton*>(ctrl) && !dynamic_cast<const ctrlCheck*>(ctrl)
               && !dynamic_cast<const ctrlComboBox*>(ctrl))
                continue;
            BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y << " control " << ctrl->getID())
            {
                BOOST_TEST(ctrl->getSize().x >= touch::minControlHeight());
                BOOST_TEST(ctrl->getSize().y >= touch::minControlHeight());
            }
        }
    }
}

namespace {
/// A lobby of all occupied slots: the host and computer players
std::shared_ptr<GameLobby> makeFullGameLobby(const unsigned players)
{
    auto lobby = std::make_shared<GameLobby>(false, true, players);
    for(unsigned i = 0; i < players; ++i)
    {
        lobby->getPlayer(i).ps = i == 0 ? PlayerState::Occupied : PlayerState::AI;
        lobby->getPlayer(i).name = i == 0 ? "Player" : "Computer " + std::to_string(i);
        lobby->getPlayer(i).isHost = i == 0;
        if(i > 0)
            lobby->getPlayer(i).aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
    }
    return lobby;
}

} // namespace

BOOST_FIXTURE_TEST_CASE(GameLobbyStaysCompactOnLargeScreens, GameLobbyFixture)
{
    // Plenty of room (also a tall iPad): the players stay together as in the classic screen, one row or card each
    // with the touch minimum and the classic distance. What is left stays empty.
    lobby = makeFullGameLobby(6);
    for(const auto& size :
        {layoutSizes::Size{1194, 834, "iPad landscape"}, {834, 1194, "iPad portrait"}, {1194, 1668, "iPad tall"}})
    {
        auto* menu = show({size, ScreenInsets{}});
        BOOST_TEST_CONTEXT(size.name << " " << size.x << "x" << size.y)
        {
            const ctrlGroup* first = playerGroup(*menu, 0);
            BOOST_TEST_REQUIRE(first);
            const auto* image = dynamic_cast<const ctrlBaseImage*>(first->getCtrl<Window>(29));
            BOOST_TEST_REQUIRE(image);
            // All of these screens are wide enough for one line per player
            const bool rows = menu->getCtrl<ctrlText>(9)->isVisible();
            BOOST_TEST(rows);
            // Smallest height of a row: the portrait button (its original size and the border). A card has two lines
            // of fields next to it.
            const unsigned portrait = std::max(touch::pageControlHeight(), image->getImage()->getSize().y + 4u);
            const unsigned twoLines = 2 * touch::pageControlHeight() + touch::pageGap;
            const unsigned minimum =
              rows ? std::max(touch::pageControlHeight(), portrait) : std::max(portrait, twoLines);
            // The compact distance between two rows or two cards
            const int maxGap = rows ? touch::pageGap : 16;
            int previousBottom = 0;
            for(unsigned i = 0; i < 6; ++i)
            {
                const ctrlGroup* group = playerGroup(*menu, i);
                BOOST_TEST_REQUIRE(group);
                BOOST_TEST(group->getSize().y >= minimum);
                BOOST_TEST(group->getSize().y == minimum);
                if(i > 0)
                    BOOST_TEST(group->getPos().y - previousBottom == maxGap);
                previousBottom = group->getPos().y + static_cast<int>(group->getSize().y);
                // The fields are as high as the touch minimum asks, and not higher
                for(const unsigned id : {27u, 28u, 30u, 31u})
                {
                    const Window* field = group->getCtrl<Window>(id);
                    BOOST_TEST_REQUIRE(field);
                    BOOST_TEST(field->getSize().y == touch::pageControlHeight());
                }
            }
            // Together they do not take more than their smallest height plus the distances
            const int total = previousBottom - first->getPos().y;
            BOOST_TEST(total == static_cast<int>(6 * minimum) + 5 * maxGap);
            // The map keeps its classic side
            if(const Window* map = menu->getCtrl<Window>(26))
                BOOST_TEST(map->getSize().x <= 260u);
            // Nothing needs scrolling on these screens
            const auto* panel = menu->getCtrl<touch::ScrollPanel>(touch::pageBodyId);
            BOOST_TEST_REQUIRE(panel);
            BOOST_TEST(panel->getContentHeight() <= panel->getSize().y);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyRowsAreAlikeForAllPlayerTypes, GameLobbyFixture)
{
    // A network game with a player, a computer player, a guest, an open and a closed slot
    lobby = std::make_shared<GameLobby>(false, true, 5);
    lobby->getPlayer(0).ps = PlayerState::Occupied;
    lobby->getPlayer(0).name = "Player";
    lobby->getPlayer(0).isHost = true;
    lobby->getPlayer(1).ps = PlayerState::AI;
    lobby->getPlayer(1).name = "Computer 1 (AI)";
    lobby->getPlayer(1).aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
    lobby->getPlayer(2).ps = PlayerState::Occupied;
    lobby->getPlayer(2).name = "Guest";
    lobby->getPlayer(3).ps = PlayerState::Free;
    lobby->getPlayer(4).ps = PlayerState::Locked;
    for(const auto& size : {layoutSizes::Size{1194, 834, "iPad landscape"},
                            {1194, 1668, "iPad tall"},
                            {1194, 500, "low 1194"},
                            {834, 1194, "iPad portrait"}})
    {
        setScreen(size);
        auto* menu = static_cast<dskGameLobby*>(
          WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(ServerType::Direct, lobby, 0, nullptr)));
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT(size.name << " " << size.x << "x" << size.y)
        {
            BOOST_TEST_REQUIRE(menu->getCtrl<ctrlText>(9)->isVisible());
            // Elements of one column: the same size and the same left edge in every row
            for(const unsigned id : {27u, 28u, 29u, 30u, 31u, 32u, 33u})
            {
                std::vector<const Window*> column;
                for(unsigned i = 0; i < 5; ++i)
                {
                    const Window* ctrl = playerGroup(*menu, i)->getCtrl<Window>(id);
                    if(ctrl && ctrl->isVisible())
                        column.push_back(ctrl);
                }
                BOOST_TEST_CONTEXT("column " << id)
                {
                    BOOST_TEST_REQUIRE(!column.empty());
                    for(const Window* ctrl : column)
                    {
                        BOOST_TEST(ctrl->getSize() == column.front()->getSize());
                        BOOST_TEST(ctrl->getDrawRect().left == column.front()->getDrawRect().left);
                    }
                }
            }
            // The swap buttons are alike, too
            std::vector<const Window*> swaps;
            for(unsigned i = 0; i < 5; ++i)
            {
                if(const Window* swap = menu->getCtrl<Window>(56 + i))
                    swaps.push_back(swap);
            }
            BOOST_TEST_REQUIRE(swaps.size() == 5u);
            for(const Window* swap : swaps)
            {
                BOOST_TEST(swap->getSize() == swaps.front()->getSize());
                BOOST_TEST(swap->getDrawRect().left == swaps.front()->getDrawRect().left);
            }
            // Every row has the same height, and every element of a row (the portrait button included) is as high as
            // the row and starts at its top: nothing stands out of the line
            const unsigned fieldHeight = playerGroup(*menu, 0)->getCtrl<Window>(27)->getSize().y;
            BOOST_TEST(fieldHeight >= std::max(40u, touch::minControlHeight()));
            // The portrait button holds the whole image (inside its frame of 2 px) and sets the height
            const auto* image = dynamic_cast<const ctrlBaseImage*>(playerGroup(*menu, 0)->getCtrl<Window>(29));
            BOOST_TEST_REQUIRE((image && image->getImage()));
            BOOST_TEST(fieldHeight == std::max(touch::pageControlHeight(), image->getImage()->getSize().y + 4u));
            for(unsigned i = 0; i < 5; ++i)
            {
                const ctrlGroup* group = playerGroup(*menu, i);
                BOOST_TEST(group->getSize().y == playerGroup(*menu, 0)->getSize().y);
                for(const Window* ctrl : group->getCtrls<Window>())
                {
                    if(!ctrl->isVisible())
                        continue;
                    BOOST_TEST(ctrl->getSize().y == fieldHeight, "row " << i << " control " << ctrl->getID());
                    BOOST_TEST(ctrl->getDrawRect().top == group->getDrawRect().top,
                               "row " << i << " control " << ctrl->getID());
                }
                BOOST_TEST(menu->getCtrl<Window>(56 + i)->getSize().y == fieldHeight);
                BOOST_TEST(menu->getCtrl<Window>(56 + i)->getDrawRect().top == group->getDrawRect().top);
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(GameLobbyCardsAreAlikeForAllPlayerTypes, GameLobbyFixture)
{
    lobby = std::make_shared<GameLobby>(false, true, 4);
    lobby->getPlayer(0).ps = PlayerState::Occupied;
    lobby->getPlayer(0).name = "Player";
    lobby->getPlayer(0).isHost = true;
    lobby->getPlayer(1).ps = PlayerState::AI;
    lobby->getPlayer(1).name = "Computer 1 (AI)";
    lobby->getPlayer(1).aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
    lobby->getPlayer(2).ps = PlayerState::Occupied;
    lobby->getPlayer(2).name = "Guest";
    lobby->getPlayer(3).ps = PlayerState::Locked;
    for(const auto& size : {layoutSizes::Size{375, 812, "iPhone portrait"}, {834, 1194, "iPad portrait"}})
    {
        setScreen(size);
        auto* menu = static_cast<dskGameLobby*>(
          WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(ServerType::Direct, lobby, 0, nullptr)));
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT(size.name << " " << size.x << "x" << size.y)
        {
            // The same field of every card of a player has the same size and the same place inside the card
            for(const unsigned id : {27u, 28u, 29u, 30u, 31u})
            {
                std::vector<const Window*> column;
                for(unsigned i = 0; i < 3; ++i)
                {
                    const Window* ctrl = playerGroup(*menu, i)->getCtrl<Window>(id);
                    BOOST_TEST_REQUIRE(ctrl);
                    column.push_back(ctrl);
                }
                BOOST_TEST_CONTEXT("field " << id)
                for(const Window* ctrl : column)
                {
                    BOOST_TEST(ctrl->getSize() == column.front()->getSize());
                    BOOST_TEST(ctrl->getPos() == column.front()->getPos());
                }
            }
            // All fields have the same height, all cards of players the same height
            const unsigned fieldHeight = playerGroup(*menu, 0)->getCtrl<Window>(27)->getSize().y;
            BOOST_TEST(fieldHeight >= touch::minControlHeight());
            for(unsigned i = 0; i < 3; ++i)
            {
                BOOST_TEST(playerGroup(*menu, i)->getSize().y == playerGroup(*menu, 0)->getSize().y);
                for(const unsigned id : {27u, 28u, 30u, 31u})
                    BOOST_TEST(playerGroup(*menu, i)->getCtrl<Window>(id)->getSize().y == fieldHeight);
            }
        }
    }
}

namespace {
/// "Create Game"/"Join Game" (Add server) are windows with large fields above the room of a typical keyboard. Windows
/// remember their place and the settings change with them: restored afterwards.
struct KeyboardRoomFixture : SaveLoadFixture
{
    const decltype(SETTINGS.server) oldServer = SETTINGS.server;
    const decltype(SETTINGS.lobby) oldLobby = SETTINGS.lobby;
    ~KeyboardRoomFixture()
    {
        WINDOWMANAGER.switchTo(std::make_unique<PageMock>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.draw();
        SETTINGS.server = oldServer;
        SETTINGS.lobby = oldLobby;
    }

    /// The window sits above the room of a typical keyboard from the start and does not move when the keyboard comes
    template<class W, class... Args>
    void check(const layoutSizes::Size& size, const unsigned keyboard, Args&&... args)
    {
        auto& wnd = open<W>(size, std::forward<Args>(args)...);
        const DrawPoint posBefore = wnd.getPos();
        const Extent sizeBefore = wnd.getSize();
        BOOST_TEST_CONTEXT(size.name << " keyboard " << keyboard)
        {
            // A window with a frame and large controls, not a full screen page
            BOOST_TEST(!touch::isFullScreenWindow(wnd));
            const int typical = static_cast<int>((size.x > size.y ? 0.48f : 0.4f) * static_cast<float>(size.y));
            const Rect box(wnd.getPos(), wnd.getSize());
            BOOST_TEST(box.left >= 0);
            BOOST_TEST(box.right <= static_cast<int>(size.x));
            BOOST_TEST(box.top >= 0);
            // Above the room of the keyboard (or as far up as the safe area allows)
            BOOST_TEST(box.bottom <= static_cast<int>(size.y) - typical);
            setScreen(size, ScreenInsets{0, 0, 0, 0, keyboard});
            WINDOWMANAGER.draw();
            WINDOWMANAGER.draw();
            BOOST_TEST((wnd.getPos() == posBefore));
            BOOST_TEST((wnd.getSize() == sizeBefore));
        }
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(ConnectWindowsAreWindowsAboveTheKeyboardRoom, KeyboardRoomFixture)
{
    struct Case
    {
        layoutSizes::Size size;
        unsigned keyboard;
    };
    // The login of the online lobby, "Create Game" and "Join Game" are ordinary windows that keep the room of a
    // typical keyboard free, so the keyboard never covers their fields
    for(const Case& c : {Case{{834, 1194, "iPad portrait"}, 430}, {{1194, 834, "iPad landscape"}, 400}})
    {
        check<iwLobbyConnect>(c.size, c.keyboard);
        check<iwDirectIPCreate>(c.size, c.keyboard, ServerType::Local);
        check<iwDirectIPConnect>(c.size, c.keyboard, ServerType::Local);
    }
}

namespace {
/// Shows the connect dialogs at any size. Windows remember their place and the settings change with the options:
/// restored afterwards.
struct ConnectFixture : SaveLoadFixture
{
    const decltype(SETTINGS.lobby) oldLobby = SETTINGS.lobby;
    const bool oldIpv6 = SETTINGS.server.ipv6;
    unsigned now = 9000;

    ConnectFixture() { uiHelper::getVideoDriver()->tickCount_ = now; }
    ~ConnectFixture()
    {
        WINDOWMANAGER.switchTo(std::make_unique<PageMock>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.draw();
        VIDEODRIVER.swapBuffers();
        SETTINGS.lobby = oldLobby;
        SETTINGS.server.ipv6 = oldIpv6;
    }

    void frame(const unsigned ms = 16)
    {
        now += ms;
        uiHelper::getVideoDriver()->tickCount_ = now;
        WINDOWMANAGER.draw();
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(LobbyConnectIdsMatch, ConnectFixture)
{
    // The page repeats the IDs of the anonymous enum of iwLobbyConnect.cpp
    auto& wnd = open<iwLobbyConnect>({1194, 834, "iPad landscape"});
    for(const unsigned id : {touch::lobbyUserTextId, touch::lobbyPasswordTextId, touch::lobbySavePasswordTextId,
                             touch::lobbyProtocolTextId, touch::lobbyStatusTextId})
        BOOST_TEST_CONTEXT("text " << id) BOOST_TEST(wnd.getCtrl<ctrlText>(id) != nullptr);
    for(const unsigned id : {touch::lobbyUserEditId, touch::lobbyPasswordEditId})
        BOOST_TEST_CONTEXT("edit " << id) BOOST_TEST(wnd.getCtrl<ctrlEdit>(id) != nullptr);
    for(const unsigned id : {touch::lobbySavePasswordGroupId, touch::lobbyProtocolGroupId})
    {
        const auto* group = wnd.getCtrl<ctrlOptionGroup>(id);
        BOOST_TEST_CONTEXT("group " << id) BOOST_TEST_REQUIRE(group);
        BOOST_TEST(group->getCtrl<ctrlTextButton>(0) != nullptr);
        BOOST_TEST(group->getCtrl<ctrlTextButton>(1) != nullptr);
    }
    for(const unsigned id : {touch::lobbyConnectButtonId, touch::lobbyRegisterButtonId})
        BOOST_TEST_CONTEXT("button " << id) BOOST_TEST(wnd.getCtrl<ctrlTextButton>(id) != nullptr);
    BOOST_TEST(wnd.getCtrl<ctrlTextButton>(touch::connectBackId) != nullptr);
}

BOOST_FIXTURE_TEST_CASE(LobbyConnectIsAWindowInPortraitAndAPageInLandscape, ConnectFixture)
{
    // A window with large controls wherever it fits (the phone in portrait, the tablet); a full screen page only where
    // it does not (the phone in landscape)
    for(const layoutSizes::Size& size :
        {layoutSizes::Size{375, 812, "iPhone portrait"}, {834, 1194, "iPad portrait"}, {1194, 834, "iPad landscape"}})
    {
        auto& wnd = open<iwLobbyConnect>(size);
        BOOST_TEST_CONTEXT(size.name) BOOST_TEST(!touch::isFullScreenWindow(wnd));
    }
    auto& wnd = open<iwLobbyConnect>({812, 375, "iPhone landscape"});
    BOOST_TEST(touch::isFullScreenWindow(wnd));
}

BOOST_FIXTURE_TEST_CASE(LobbyConnectButtonsAreForFingers, ConnectFixture)
{
    // The buttons are large enough to hit with a finger in every mode (window and page)
    for(const layoutSizes::Size& size : {layoutSizes::Size{375, 812, "iPhone portrait"},
                                         {812, 375, "iPhone landscape"},
                                         {834, 1194, "iPad portrait"},
                                         {1194, 834, "iPad landscape"}})
    {
        auto& wnd = open<iwLobbyConnect>(size);
        BOOST_TEST_CONTEXT(size.name)
        {
            for(const unsigned id : {touch::lobbyConnectButtonId, touch::lobbyRegisterButtonId})
            {
                const auto* button = wnd.getCtrl<ctrlTextButton>(id);
                BOOST_TEST_REQUIRE(button);
                BOOST_TEST(button->isVisible());
                BOOST_TEST(button->getSize().y >= 40u);
                BOOST_TEST(button->getSize().x >= 40u);
            }
            const auto* user = wnd.getCtrl<ctrlEdit>(touch::lobbyUserEditId);
            BOOST_TEST(user->getSize().y >= 40u);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(LobbyConnectModeDoesNotChangeWithTheKeyboard, ConnectFixture)
{
    // The keyboard may come up at any time: it must not turn the window into a page (the mode is decided on the screen)
    auto& wnd = open<iwLobbyConnect>({375, 812, "iPhone portrait"});
    BOOST_TEST(!touch::isFullScreenWindow(wnd));
    const auto* connect = wnd.getCtrl<ctrlTextButton>(touch::lobbyConnectButtonId);
    const unsigned height = connect->getSize().y;
    uiHelper::getVideoDriver()->screenInsets_.keyboard = 300;
    for(int i = 0; i < 3; ++i)
        frame();
    BOOST_TEST(!touch::isFullScreenWindow(wnd));
    BOOST_TEST(connect->getSize().y == height);
    BOOST_TEST(connect->getSize().y >= 40u);
    uiHelper::getVideoDriver()->screenInsets_.keyboard = 0;
}

BOOST_FIXTURE_TEST_CASE(LobbyConnectLandscapePageFitsWithoutScrolling, ConnectFixture)
{
    // The phone in landscape becomes a page; two columns of fields keep it inside the room above the keyboard
    auto& wnd = open<iwLobbyConnect>({812, 375, "iPhone landscape"});
    BOOST_TEST(touch::isFullScreenWindow(wnd));
    auto* body = wnd.getCtrl<touch::ScrollPanel>(touch::pageBodyId);
    BOOST_TEST(body->getContentHeight() <= body->getSize().y);
    uiHelper::getVideoDriver()->screenInsets_.keyboard = 170;
    for(int i = 0; i < 3; ++i)
        frame();
    BOOST_TEST(body->getContentHeight() <= body->getSize().y);
    const auto* connect = wnd.getCtrl<ctrlTextButton>(touch::lobbyConnectButtonId);
    BOOST_TEST(connect->getDrawRect().bottom <= 375 - 170);
    uiHelper::getVideoDriver()->screenInsets_.keyboard = 0;
}

BOOST_FIXTURE_TEST_CASE(DirectIPButtonsAreForFingers, ConnectFixture)
{
    // "Create Game" and "Join Game" have the same large buttons as the login, in a window and in a page
    for(const layoutSizes::Size& size :
        {layoutSizes::Size{375, 812, "iPhone portrait"}, {812, 375, "iPhone landscape"}, {1194, 834, "iPad landscape"}})
    {
        const auto& create = open<iwDirectIPCreate>(size, ServerType::Local);
        BOOST_TEST_CONTEXT(size.name << " create")
        {
            for(const unsigned id : {touch::directIpCreateStartId, touch::directIpCreateBackId})
            {
                const auto* button = create.getCtrl<ctrlTextButton>(id);
                BOOST_TEST_REQUIRE(button);
                BOOST_TEST(button->isVisible());
                BOOST_TEST(button->getSize().y >= 40u);
            }
        }
        const auto& connect = open<iwDirectIPConnect>(size, ServerType::Local);
        BOOST_TEST_CONTEXT(size.name << " connect")
        {
            for(const unsigned id : {touch::directIpConnectConnectId, touch::directIpConnectBackId})
            {
                const auto* button = connect.getCtrl<ctrlTextButton>(id);
                BOOST_TEST_REQUIRE(button);
                BOOST_TEST(button->isVisible());
                BOOST_TEST(button->getSize().y >= 40u);
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(ConnectWindowButtonsHaveMarginFromFrame, ConnectFixture)
{
    const touch::SkinMetrics metrics = touch::getSkinMetrics();
    for(const layoutSizes::Size& size : {layoutSizes::Size{834, 1194, "iPad portrait"}, {1194, 834, "iPad landscape"}})
    {
        auto& wnd = open<iwLobbyConnect>(size);
        const Rect wndRect = wnd.getDrawRect();
        const int innerLeft = wndRect.left + static_cast<int>(metrics.sideBorder);
        const int innerRight = wndRect.right - static_cast<int>(metrics.sideBorder);
        const int innerBottom = wndRect.bottom - static_cast<int>(metrics.bottomBar);
        for(const unsigned id : {touch::lobbyConnectButtonId, touch::lobbyRegisterButtonId})
        {
            const Rect bt = wnd.getCtrl<ctrlTextButton>(id)->getDrawRect();
            BOOST_TEST_CONTEXT(size.name << " button " << id)
            {
                BOOST_TEST(bt.left >= innerLeft + 12);
                BOOST_TEST(bt.right <= innerRight - 12);
                BOOST_TEST(bt.bottom <= innerBottom - 12);
            }
        }
    }
}

BOOST_FIXTURE_TEST_CASE(LobbyConnectInitialFocusAndKeyboardBehavior, ConnectFixture)
{
    const std::string origName = SETTINGS.lobby.name;
    const std::string origPassword = SETTINGS.lobby.password;
    const bool origSavePassword = SETTINGS.lobby.savePassword;
    struct RestoreSettings
    {
        std::string name;
        std::string password;
        bool savePassword;
        ~RestoreSettings()
        {
            SETTINGS.lobby.name = name;
            SETTINGS.lobby.password = password;
            SETTINGS.lobby.savePassword = savePassword;
        }
    } restore{origName, origPassword, origSavePassword};

    struct TestSettings : Settings
    {
        using Settings::loadDefaults;
    };
    TestSettings defaults;
    defaults.loadDefaults();
    BOOST_TEST(defaults.lobby.name.empty());

    struct TestLobbyConnect : iwLobbyConnect
    {
        using iwLobbyConnect::msgEditEnter;
        using iwLobbyConnect::msgKeyDown;
    };

    // Empty username -> focus username and request on-screen keyboard immediately
    SETTINGS.lobby.name.clear();
    SETTINGS.lobby.password.clear();
    {
        auto& wnd = open<TestLobbyConnect>({1194, 834, "iPad landscape"});
        const auto* user = wnd.getCtrl<ctrlEdit>(touch::lobbyUserEditId);
        const auto* pass = wnd.getCtrl<ctrlEdit>(touch::lobbyPasswordEditId);
        BOOST_TEST_REQUIRE(user);
        BOOST_TEST_REQUIRE(pass);
        BOOST_TEST(user->getText().empty());
        BOOST_TEST(user->hasFocus());
        BOOST_TEST(user->isScreenKeyboardRequested());
        BOOST_TEST(!pass->hasFocus());

        // Switching to password via Tab or Return moves focus and keeps the keyboard requested
        BOOST_TEST(wnd.msgKeyDown(KeyEvent(KeyType::Tab)));
        BOOST_TEST(!user->hasFocus());
        BOOST_TEST(pass->hasFocus());
        BOOST_TEST(pass->isScreenKeyboardRequested());

        BOOST_TEST(wnd.msgKeyDown(KeyEvent(KeyType::Tab)));
        BOOST_TEST(user->hasFocus());
        wnd.msgEditEnter(touch::lobbyUserEditId);
        BOOST_TEST(!user->hasFocus());
        BOOST_TEST(pass->hasFocus());
        BOOST_TEST(pass->isScreenKeyboardRequested());
    }

    // Saved username without password -> jump straight to password with keyboard
    SETTINGS.lobby.name = "Max";
    SETTINGS.lobby.password.clear();
    {
        auto& wnd = open<iwLobbyConnect>({1194, 834, "iPad landscape"});
        const auto* user = wnd.getCtrl<ctrlEdit>(touch::lobbyUserEditId);
        const auto* pass = wnd.getCtrl<ctrlEdit>(touch::lobbyPasswordEditId);
        BOOST_TEST_REQUIRE(user);
        BOOST_TEST_REQUIRE(pass);
        BOOST_TEST(user->getText() == "Max");
        BOOST_TEST(!user->hasFocus());
        BOOST_TEST(pass->hasFocus());
        BOOST_TEST(pass->isScreenKeyboardRequested());
    }

    // Both saved -> neither field blinks or opens the keyboard
    SETTINGS.lobby.name = "Max";
    SETTINGS.lobby.password = "secret";
    {
        auto& wnd = open<iwLobbyConnect>({1194, 834, "iPad landscape"});
        const auto* user = wnd.getCtrl<ctrlEdit>(touch::lobbyUserEditId);
        const auto* pass = wnd.getCtrl<ctrlEdit>(touch::lobbyPasswordEditId);
        BOOST_TEST_REQUIRE(user);
        BOOST_TEST_REQUIRE(pass);
        BOOST_TEST(!user->hasFocus());
        BOOST_TEST(!pass->hasFocus());
        BOOST_TEST(!user->isScreenKeyboardRequested());
        BOOST_TEST(!pass->isScreenKeyboardRequested());
    }
}

BOOST_AUTO_TEST_SUITE_END()
