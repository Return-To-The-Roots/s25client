// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Touch pages of the LAN games, the online lobby and the intro (step 10 of the menu plan)

#include "PointOutput.h"
#include "WindowManager.h"
#include "controls/ctrlChat.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlImage.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlTextButton.h"
#include "desktops/Desktop.h"
#include "desktops/dskIntro.h"
#include "desktops/dskLAN.h"
#include "desktops/dskLobby.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "layoutSizes.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "ogl/glFont.h"
#include "stubLogo.h"
#include "touch/CreditsPage.h"
#include "touch/IntroPage.h"
#include "touch/LanPage.h"
#include "touch/LobbyPage.h"
#include "touch/MenuButtonsPage.h"
#include "touch/MenuPage.h"
#include "touch/PageTools.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include "liblobby/LobbyPlayerList.h"
#include "liblobby/LobbyServerList.h"
#include <boost/test/unit_test.hpp>
#include <cstdlib>
#include <memory>
#include <vector>

namespace {
/// An empty desktop to switch to at the end, so the menus are destroyed before the screen changes back
class EmptyDesktop : public Desktop
{
public:
    EmptyDesktop() : Desktop(nullptr) {}
};

/// The controls of dskCredits without the credits themselves (see dskCredits.cpp)
class CreditsLikeDesktop : public Desktop
{
public:
    CreditsLikeDesktop() : Desktop(nullptr)
    {
        addTextButton(touch::creditsBackId, DrawPoint(300, 550), Extent(200, 22), TextureColor::Red1, "Back",
                      NormalFont);
    }
};

struct NetworkMenuFixture : uiHelper::Fixture
{
    touch::TouchDeviceOverride touchDevice{true};
    /// The intro has the logo, which the test setup lacks
    StubLogoScope stubLogo;
    const Extent oldSize = VIDEODRIVER.getRenderSize();
    const unsigned oldScale = VIDEODRIVER.getGuiScale().percent();
    const ScreenInsets oldInsets = uiHelper::getVideoDriver()->screenInsets_;

    ~NetworkMenuFixture()
    {
        WINDOWMANAGER.switchTo(std::make_unique<EmptyDesktop>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.draw();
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

    template<class T>
    T* show(const layoutSizes::Size& size, const ScreenInsets& insets = ScreenInsets{})
    {
        setScreen(size, insets);
        auto* desktop = static_cast<T*>(WINDOWMANAGER.switchTo(std::make_unique<T>()));
        WINDOWMANAGER.draw();
        return desktop;
    }
};

struct ScreenCase
{
    layoutSizes::Size size;
    ScreenInsets insets;
};
std::vector<ScreenCase> allScreens()
{
    std::vector<ScreenCase> cases;
    for(const auto& size : layoutSizes::sizes)
        cases.push_back({size, ScreenInsets{}});
    for(const auto& inset : layoutSizes::insetCases)
        cases.push_back({inset.size, inset.insets});
    return cases;
}

bool inside(const Rect& inner, const Rect& outer)
{
    return inner.left >= outer.left && inner.top >= outer.top && inner.right <= outer.right
           && inner.bottom <= outer.bottom;
}

bool overlap(const Rect& a, const Rect& b)
{
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

/// The buttons are inside of the safe area, apart from each other, high enough and show their texts in full
void checkButtons(const Window& menu, const std::vector<unsigned>& ids)
{
    const Rect safe = touch::getSafeArea();
    for(std::size_t i = 0; i < ids.size(); ++i)
    {
        const auto* button = menu.getCtrl<ctrlTextButton>(ids[i]);
        BOOST_TEST_REQUIRE(button);
        const Rect rect = button->getDrawRect();
        BOOST_TEST(inside(rect, safe), "button " << ids[i] << " at " << rect.getOrigin() << " not in the safe area");
        BOOST_TEST(rect.getSize().y >= touch::pageControlHeight());
        BOOST_TEST(button->getFont()->getWidth(button->getText()) + 4 <= rect.getSize().x);
        for(std::size_t j = i + 1; j < ids.size(); ++j)
            BOOST_TEST(!overlap(rect, menu.getCtrl<Window>(ids[j])->getDrawRect()));
    }
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchNetworkMenus, NetworkMenuFixture)

BOOST_AUTO_TEST_CASE(NetworkMenuIdsMatch)
{
    // The pages know these ids (see LanPage.h, LobbyPage.h, IntroPage.h and CreditsPage.h)
    auto* lan = show<dskLAN>({1194, 834, "iPad landscape"});
    for(const unsigned id : {touch::lanBackId, touch::lanConnectId, touch::lanAddServerId})
        BOOST_TEST(lan->getCtrl<ctrlTextButton>(id) != nullptr);
    BOOST_TEST(lan->getCtrl<ctrlTable>(touch::lanServerTableId) != nullptr);
    BOOST_TEST(dynamic_cast<touch::LanPage*>(touch::getMenuPage(*lan)) != nullptr);

    auto* lobby = show<dskLobby>({1194, 834, "iPad landscape"});
    for(const unsigned id : {touch::lobbyBackId, touch::lobbyConnectId, touch::lobbyAddServerId})
        BOOST_TEST(lobby->getCtrl<ctrlTextButton>(id) != nullptr);
    BOOST_TEST(lobby->getCtrl<ctrlTable>(touch::lobbyGamesTableId) != nullptr);
    BOOST_TEST(lobby->getCtrl<ctrlTable>(touch::lobbyPlayersTableId) != nullptr);
    BOOST_TEST(lobby->getCtrl<ctrlChat>(touch::lobbyChatId) != nullptr);
    BOOST_TEST(lobby->getCtrl<ctrlEdit>(touch::lobbyChatEditId) != nullptr);
    BOOST_TEST(dynamic_cast<touch::LobbyPage*>(touch::getMenuPage(*lobby)) != nullptr);

    auto* intro = show<dskIntro>({1194, 834, "iPad landscape"});
    BOOST_TEST(intro->getCtrl<ctrlTextButton>(touch::introBackId) != nullptr);
    BOOST_TEST(dynamic_cast<touch::IntroPage*>(touch::getMenuPage(*intro)) != nullptr);
}

BOOST_AUTO_TEST_CASE(LanButtonsAreAlwaysReachable)
{
    for(const ScreenCase& c : allScreens())
    {
        auto* menu = show<dskLAN>(c.size, c.insets);
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            checkButtons(*menu, {touch::lanBackId, touch::lanConnectId, touch::lanAddServerId});
            // The table is inside of the safe area and does not cover a button
            const Rect table = menu->getCtrl<Window>(touch::lanServerTableId)->getDrawRect();
            BOOST_TEST(inside(table, touch::getSafeArea()));
            for(const unsigned id : {touch::lanBackId, touch::lanConnectId, touch::lanAddServerId})
                BOOST_TEST(!overlap(table, menu->getCtrl<Window>(id)->getDrawRect()));
        }
    }
    // Wide: the buttons are a column right of the table, "Back" at the bottom
    {
        auto* menu = show<dskLAN>({1194, 834, "iPad landscape"});
        const Rect table = menu->getCtrl<Window>(touch::lanServerTableId)->getDrawRect();
        const Rect back = menu->getCtrl<Window>(touch::lanBackId)->getDrawRect();
        const Rect add = menu->getCtrl<Window>(touch::lanAddServerId)->getDrawRect();
        BOOST_TEST(back.left >= table.right);
        BOOST_TEST(add.left == back.left);
        BOOST_TEST(add.bottom < back.top);
    }
    // Narrow: the buttons are below the table
    {
        auto* menu = show<dskLAN>({375, 812, "iPhone portrait"});
        const Rect table = menu->getCtrl<Window>(touch::lanServerTableId)->getDrawRect();
        for(const unsigned id : {touch::lanBackId, touch::lanConnectId, touch::lanAddServerId})
            BOOST_TEST(menu->getCtrl<Window>(id)->getDrawRect().top >= table.bottom);
    }
}

BOOST_AUTO_TEST_CASE(LobbyButtonsAreAlwaysReachable)
{
    const unsigned twoLines = 2 * (NormalFont->getHeight() + 2) + 4;
    for(const ScreenCase& c : allScreens())
    {
        auto* menu = show<dskLobby>(c.size, c.insets);
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            checkButtons(*menu, {touch::lobbyBackId, touch::lobbyConnectId, touch::lobbyAddServerId});
            const Rect safe = touch::getSafeArea();
            const Window* chat = menu->getCtrl<Window>(touch::lobbyChatId);
            const Window* edit = menu->getCtrl<Window>(touch::lobbyChatEditId);
            BOOST_TEST_REQUIRE((chat && edit));
            // The chat and its input line stay directly on the desktop (not in a scroll panel) and always in view
            BOOST_TEST(chat->getParent() == menu);
            BOOST_TEST(edit->getParent() == menu);
            BOOST_TEST(chat->isVisible());
            BOOST_TEST(edit->isVisible());
            const Rect chatRect = chat->getDrawRect();
            const Rect editRect = edit->getDrawRect();
            BOOST_TEST(inside(chatRect, safe));
            BOOST_TEST(inside(editRect, safe));
            BOOST_TEST(chatRect.getSize().y >= twoLines);
            BOOST_TEST(editRect.getSize().y >= touch::pageControlHeight());
            BOOST_TEST(editRect.top >= chatRect.bottom);
            BOOST_TEST(editRect.left == chatRect.left);
            BOOST_TEST(editRect.right == chatRect.right);
            for(const unsigned id : {touch::lobbyBackId, touch::lobbyConnectId, touch::lobbyAddServerId})
            {
                const Rect btn = menu->getCtrl<Window>(id)->getDrawRect();
                BOOST_TEST(!overlap(chatRect, btn));
                BOOST_TEST(!overlap(editRect, btn));
            }
        }
    }
    // Wide and high: the columns of the design, both tables and the separate chat are visible
    {
        auto* menu = show<dskLobby>({1194, 834, "iPad landscape"});
        auto* page = dynamic_cast<touch::LobbyPage*>(touch::getMenuPage(*menu));
        BOOST_TEST_REQUIRE(page);
        BOOST_TEST(!page->playersToggle()->isVisible());
        const Window* gamesWnd = menu->getCtrl<Window>(touch::lobbyGamesTableId);
        const Window* playersWnd = menu->getCtrl<Window>(touch::lobbyPlayersTableId);
        BOOST_TEST((gamesWnd->isVisible() && playersWnd->isVisible()));
        const Rect games = gamesWnd->getDrawRect();
        const Rect players = playersWnd->getDrawRect();
        const Rect chat = menu->getCtrl<Window>(touch::lobbyChatId)->getDrawRect();
        const Rect edit = menu->getCtrl<Window>(touch::lobbyChatEditId)->getDrawRect();
        const Rect back = menu->getCtrl<Window>(touch::lobbyBackId)->getDrawRect();
        BOOST_TEST(players.left >= games.right);
        BOOST_TEST(chat.top >= games.bottom);
        BOOST_TEST(edit.top >= chat.bottom);
        BOOST_TEST(back.top >= players.bottom);
        BOOST_TEST(back.left == players.left);
        BOOST_TEST(edit.bottom == back.bottom);
    }
    // Portrait: stacked games, players and separate chat above the buttons, no toggle needed
    for(const ScreenCase& c : {ScreenCase{{834, 1194, "iPad portrait"}, ScreenInsets{24, 0, 20, 0}},
                               ScreenCase{{375, 812, "iPhone portrait"}, ScreenInsets{47, 0, 34, 0}}})
    {
        auto* menu = show<dskLobby>(c.size, c.insets);
        auto* page = dynamic_cast<touch::LobbyPage*>(touch::getMenuPage(*menu));
        BOOST_TEST_REQUIRE(page);
        BOOST_TEST(!page->playersToggle()->isVisible());
        const Window* gamesWnd = menu->getCtrl<Window>(touch::lobbyGamesTableId);
        const Window* playersWnd = menu->getCtrl<Window>(touch::lobbyPlayersTableId);
        BOOST_TEST((gamesWnd->isVisible() && playersWnd->isVisible()));
        const Rect games = gamesWnd->getDrawRect();
        const Rect players = playersWnd->getDrawRect();
        const Rect chat = menu->getCtrl<Window>(touch::lobbyChatId)->getDrawRect();
        const Rect edit = menu->getCtrl<Window>(touch::lobbyChatEditId)->getDrawRect();
        BOOST_TEST(players.top >= games.bottom);
        BOOST_TEST(chat.top >= players.bottom);
        BOOST_TEST(edit.top >= chat.bottom);
        BOOST_TEST(chat.getSize().y >= 160u);
        BOOST_TEST(edit.bottom <= menu->getCtrl<Window>(touch::lobbyAddServerId)->getDrawRect().top);
    }
    // Flat landscape: games and players side by side above the bounded separate chat
    {
        auto* menu = show<dskLobby>({812, 375, "iPhone landscape"}, ScreenInsets{0, 47, 21, 47});
        auto* page = dynamic_cast<touch::LobbyPage*>(touch::getMenuPage(*menu));
        BOOST_TEST_REQUIRE(page);
        BOOST_TEST(!page->playersToggle()->isVisible());
        const Rect games = menu->getCtrl<Window>(touch::lobbyGamesTableId)->getDrawRect();
        const Rect players = menu->getCtrl<Window>(touch::lobbyPlayersTableId)->getDrawRect();
        const Rect chat = menu->getCtrl<Window>(touch::lobbyChatId)->getDrawRect();
        const Rect edit = menu->getCtrl<Window>(touch::lobbyChatEditId)->getDrawRect();
        BOOST_TEST(players.left >= games.right);
        BOOST_TEST(chat.top >= games.bottom);
        BOOST_TEST(chat.top >= players.bottom);
        BOOST_TEST(edit.bottom <= menu->getCtrl<Window>(touch::lobbyBackId)->getDrawRect().top);
    }
    // The smallest window: toggle switches between games and players while the bounded chat stays in view
    {
        auto* menu = show<dskLobby>({375, 375, "smallest window"});
        auto* page = dynamic_cast<touch::LobbyPage*>(touch::getMenuPage(*menu));
        BOOST_TEST_REQUIRE(page);
        Window* toggle = page->playersToggle();
        BOOST_TEST_REQUIRE(toggle);
        BOOST_TEST(toggle->isVisible());
        Window* games = menu->getCtrl<Window>(touch::lobbyGamesTableId);
        Window* players = menu->getCtrl<Window>(touch::lobbyPlayersTableId);
        const Rect chatBefore = menu->getCtrl<Window>(touch::lobbyChatId)->getDrawRect();
        const Rect editBefore = menu->getCtrl<Window>(touch::lobbyChatEditId)->getDrawRect();
        BOOST_TEST(games->isVisible());
        BOOST_TEST(!players->isVisible());
        BOOST_TEST(toggle->getDrawRect().top >= games->getDrawRect().bottom);
        BOOST_TEST(chatBefore.top >= toggle->getDrawRect().bottom);

        WINDOWMANAGER.setActiveWindow(*menu);
        const Rect tr = toggle->getDrawRect();
        MouseCoords mc(DrawPoint((tr.left + tr.right) / 2, (tr.top + tr.bottom) / 2));
        mc.num_tfingers = 0;
        mc.ldown = true;
        toggle->msgLeftDown(mc);
        mc.ldown = false;
        toggle->msgLeftUp(mc);
        WINDOWMANAGER.draw();

        BOOST_TEST(page->playersOpen());
        BOOST_TEST(!games->isVisible());
        BOOST_TEST(players->isVisible());
        BOOST_TEST((menu->getCtrl<Window>(touch::lobbyChatId)->getDrawRect() == chatBefore));
        BOOST_TEST((menu->getCtrl<Window>(touch::lobbyChatEditId)->getDrawRect() == editBefore));
    }
}

BOOST_AUTO_TEST_CASE(LobbyFollowsALiveResize)
{
    auto* menu = show<dskLobby>({1194, 834, "iPad landscape"});
    const auto* games = menu->getCtrl<Window>(touch::lobbyGamesTableId);
    const auto* players = menu->getCtrl<Window>(touch::lobbyPlayersTableId);
    auto* page = dynamic_cast<touch::LobbyPage*>(touch::getMenuPage(*menu));
    BOOST_TEST_REQUIRE(page);
    setScreen({375, 812, "iPhone portrait"});
    WINDOWMANAGER.draw();
    BOOST_TEST(players->getDrawRect().top >= games->getDrawRect().bottom);
    BOOST_TEST(!page->playersToggle()->isVisible());
    setScreen({375, 375, "smallest window"});
    WINDOWMANAGER.draw();
    BOOST_TEST(page->playersToggle()->isVisible());
    setScreen({1194, 834, "iPad landscape"});
    WINDOWMANAGER.draw();
    BOOST_TEST(players->getDrawRect().left >= games->getDrawRect().right);
    BOOST_TEST(!page->playersToggle()->isVisible());
    BOOST_TEST(games->isVisible());
    BOOST_TEST(players->isVisible());
}

BOOST_AUTO_TEST_CASE(LobbyTablesPreserveScrollAcrossFramesAndUpdates)
{
    auto* menu = show<dskLobby>({375, 812, "iPhone portrait"});
    auto* playersTable = menu->getCtrl<ctrlTable>(touch::lobbyPlayersTableId);
    auto* gamesTable = menu->getCtrl<ctrlTable>(touch::lobbyGamesTableId);
    BOOST_TEST_REQUIRE(playersTable);
    BOOST_TEST_REQUIRE(gamesTable);

    LobbyPlayerList players;
    for(unsigned i = 0; i < 30; ++i)
    {
        LobbyPlayerInfo info;
        info.setId(i + 1);
        info.setName("Player_" + std::to_string(i));
        info.setVersion("20261206");
        players.push_back(info);
    }
    menu->LC_PlayerList(players);

    LobbyServerList servers;
    for(unsigned i = 0; i < 30; ++i)
    {
        LobbyServerInfo info;
        info.setId(i + 1);
        info.setName("Game_" + std::to_string(i));
        info.setMap("TestMap");
        info.setVersion("20261206");
        servers.push_back(info);
    }
    menu->LC_ServerList(servers);
    WINDOWMANAGER.draw();

    auto* playerScroll = playersTable->getCtrl<ctrlScrollBar>(0);
    auto* gameScroll = gamesTable->getCtrl<ctrlScrollBar>(0);
    BOOST_TEST_REQUIRE(playerScroll);
    BOOST_TEST_REQUIRE(gameScroll);
    BOOST_TEST_REQUIRE(playerScroll->isVisible());
    BOOST_TEST_REQUIRE(gameScroll->isVisible());

    // Scroll down in both tables and verify that subsequent frames (msgPaintBefore) do not snap back to the top
    playerScroll->setScrollPos(5);
    playerScroll->setScrollFraction(0.4f);
    gameScroll->setScrollPos(4);
    gameScroll->setScrollFraction(0.25f);
    WINDOWMANAGER.draw();
    WINDOWMANAGER.draw();
    BOOST_TEST(playerScroll->getScrollPos() == 5u);
    BOOST_TEST(gameScroll->getScrollPos() == 4u);

    // Live updates from the lobby server also keep the current scroll position (and clamp when the list shrinks)
    menu->LC_PlayerList(players);
    menu->LC_ServerList(servers);
    WINDOWMANAGER.draw();
    BOOST_TEST(playerScroll->getScrollPos() == 5u);
    BOOST_TEST(gameScroll->getScrollPos() == 4u);

    players.resize(2);
    menu->LC_PlayerList(players);
    WINDOWMANAGER.draw();
    BOOST_TEST(playerScroll->getScrollPos() == 0u);
}

BOOST_AUTO_TEST_CASE(LobbyChatInputStaysAboveTheOnScreenKeyboard)
{
    for(const layoutSizes::Size& size :
        {layoutSizes::Size{1194, 834, "iPad landscape"}, layoutSizes::Size{375, 812, "iPhone portrait"}})
    {
        BOOST_TEST_CONTEXT(size.name)
        {
            const unsigned keyboardHeight = 320;
            auto* menu = show<dskLobby>(size, ScreenInsets{0, 0, 21, 0, keyboardHeight});
            const auto* edit = menu->getCtrl<Window>(touch::lobbyChatEditId);
            BOOST_TEST_REQUIRE(edit);
            const int keyboardTop = static_cast<int>(size.y - keyboardHeight);
            BOOST_TEST(edit->getDrawRect().bottom <= keyboardTop);
        }
    }
}

BOOST_AUTO_TEST_CASE(IntroBackButtonIsInTheSafeArea)
{
    for(const ScreenCase& c : allScreens())
    {
        auto* intro = show<dskIntro>(c.size, c.insets);
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            const Rect safe = touch::getSafeArea();
            checkButtons(*intro, {touch::introBackId});
            // Centered at the bottom
            const Rect back = intro->getCtrl<Window>(touch::introBackId)->getDrawRect();
            BOOST_TEST(std::abs((back.left + back.right) / 2 - (safe.left + safe.right) / 2) <= 1);
            // The logo is never under the button and inside of the safe area (if shown)
            const auto* logo = intro->getCtrl<Window>(touch::pageLogoId);
            BOOST_TEST_REQUIRE(logo);
            if(logo->isVisible())
            {
                BOOST_TEST(inside(logo->getBoundaryRect(), safe));
                BOOST_TEST(!overlap(logo->getBoundaryRect(), back));
            }
        }
    }
    // A large screen shows the logo
    auto* intro = show<dskIntro>({1194, 834, "iPad landscape"});
    BOOST_TEST(intro->getCtrl<Window>(touch::pageLogoId)->isVisible());
}

BOOST_AUTO_TEST_CASE(CreditsBackButtonIsInTheSafeArea)
{
    // dskCredits needs the game files (it loads the graphics of the people walking by), so the page is tested on a
    // desktop with the "Back" button of the credits (dskCredits.cpp)
    for(const ScreenCase& c : allScreens())
    {
        auto* credits = show<CreditsLikeDesktop>(c.size, c.insets);
        touch::setMenuPage(*credits, std::make_unique<touch::CreditsPage>(*credits));
        WINDOWMANAGER.draw();
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            checkButtons(*credits, {touch::creditsBackId});
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
