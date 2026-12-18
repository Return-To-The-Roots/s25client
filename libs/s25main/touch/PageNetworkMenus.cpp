// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "desktops/dskLAN.h"
#include "desktops/dskLobby.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "touch/LanPage.h"
#include "touch/LobbyPage.h"
#include "touch/PageTools.h"
#include "touch/TouchLayout.h"
#include <algorithm>
#include <mygettext/mygettext.h>
#include <vector>

namespace touch {

namespace {
    /// From this width of the area above the menu footer on the buttons are a column right of the table (LAN and
    /// lobby), as in the design
    constexpr int wideAreaWidth = 900;
    /// The lobby shows its full-height columns only from this height of the area on
    constexpr int wideLobbyHeight = 560;
    /// Width of the column of buttons on a wide screen
    constexpr int buttonColumnWidth = 280;
    /// Maximum width of the right column in the wide lobby so player versions (date + revision) fit without clipping
    constexpr int lobbyRightColumnMaxWidth = 400;
    /// Space that the column of buttons takes from the width of the table on a wide screen (column and the gap)
    constexpr int buttonColumnReserve = 300;
    /// The table of the LAN games and the content of the lobby are at most this wide on a narrow screen
    constexpr int maxColumnWidth = 1000;
    /// A footer row is at most this wide (as in PageTools.cpp)
    constexpr int footerMaxWidth = 760;
    /// Part of the height of the left column that the table of the games gets in the wide lobby
    constexpr float wideGamesShare = 0.45f;
    /// Minimum rows shown when games and players are stacked above the chat
    constexpr unsigned minGamesRows = 1;
    constexpr unsigned minPlayersRows = 1;
    /// Minimum rows shown when games and players sit side by side above the chat
    constexpr unsigned minSideBySideRows = 2;
    /// Minimum widths for placing games and players side by side above the chat
    constexpr int playersSideMinWidth = 200;
    constexpr int sideBySideMinWidth = 300 + pageGap + playersSideMinWidth;
    /// Preferred and bounded heights for the separate chat area
    constexpr int minChatHeight = 160;
    constexpr int chatMinLines = 3;
    constexpr int chatMinLinesNarrow = 2;
    /// Height shares in the stacked portrait lobby: chat is largest, players and games share the rest (~55/45)
    constexpr float stackedChatShare = 0.45f;
    constexpr float stackedPlayersShare = 0.55f;
    /// Button that switches between games and players when the screen is both narrow and very short
    constexpr unsigned idPlayersToggle = 0xF0F8;
    /// Heading shown above the games list only when it switches to card mode (hiding its column header bar)
    constexpr unsigned idGamesHeading = 0xF0F9;
    constexpr int headingGap = 4;
    /// A narrow list of games shows a game as a card: its name, below it the players, the map and the version (and the
    /// ping in the lobby). Columns of dskLAN and dskLobby.
    const CardColumns lanCards{1, {3, 2, 4}};
    const CardColumns lobbyGamesCards{1, {3, 2, 4, 5}};

    Rect makeRect(const int x, const int y, const int w, const int h)
    {
        return Rect(x, y, static_cast<unsigned>(std::max(1, w)), static_cast<unsigned>(std::max(1, h)));
    }

    void placeRect(Window* wnd, const Rect& rect)
    {
        if(wnd)
            place(*wnd, rect.getOrigin(), rect.getSize());
    }

    /// The table shows cards if its width is too small for its columns. Returns the height of `rows` rows.
    int prepareGames(ctrlTable* table, const int width, const CardColumns& cards, const unsigned rows)
    {
        return table ? prepareTable(*table, width < cardRowsBelowWidth, cards, rows) : 0;
    }

    /// The part of the safe area above the footer of the menu (version, copyright)
    Rect areaAboveMenuFooter(dskMenuBase& menu)
    {
        const Rect safe = getSafeArea();
        const int footerTop = layoutMenuFooter(menu);
        const int bottom = std::max(safe.top + 1, std::min(safe.bottom, footerTop - pageGap));
        return makeRect(safe.left, safe.top, static_cast<int>(safe.getSize().x), bottom - safe.top);
    }

    /// The three buttons of both menus as a footer: "Back" left of the others in one row if it fits, else "Add
    /// server" and "Connect" in a row above "Back"
    FooterResult layoutButtonFooter(Window& dsk, const Rect& area, const unsigned backId, const unsigned addServerId,
                                    const unsigned connectId)
    {
        const int available =
          std::max(1, std::min(static_cast<int>(area.getSize().x) - 2 * pageMargin, footerMaxWidth));
        const std::vector<Window*> oneRow = ctrls(dsk, {backId, addServerId, connectId});
        if(footerRowFits(oneRow, available))
            return layoutFooter(area, {oneRow}, false);
        return layoutFooter(area, {ctrls(dsk, {addServerId, connectId}), ctrls(dsk, {backId})}, false);
    }

    /// The buttons as a column of the given width at x: "Add server" and "Connect" from `top` on (if `atTop`) or above
    /// "Back", "Back" at the bottom ending at `bottom`. Returns the top of the uppermost button.
    int layoutButtonColumn(Window& dsk, const int x, const int top, const int bottom, const int width, const bool atTop,
                           const unsigned backId, const unsigned addServerId, const unsigned connectId)
    {
        const int h = static_cast<int>(pageControlHeight());
        const Extent size(static_cast<unsigned>(std::max(1, width)), static_cast<unsigned>(h));
        const int backY = bottom - h;
        if(auto* back = dsk.getCtrl<Window>(backId))
            place(*back, DrawPoint(x, backY), size);
        const int addY = atTop ? top : backY - 2 * (h + pageGap);
        if(auto* add = dsk.getCtrl<Window>(addServerId))
            place(*add, DrawPoint(x, addY), size);
        if(auto* connect = dsk.getCtrl<Window>(connectId))
            place(*connect, DrawPoint(x, addY + h + pageGap), size);
        return addY;
    }

    void placeLobbyChat(Window* chat, Window* edit, const int x, const int y, const int width, const int totalHeight,
                        const int h)
    {
        const int editHeight = edit ? pageGap + h : 0;
        const int listHeight = std::max(1, totalHeight - editHeight);
        placeRect(chat, makeRect(x, y, width, listHeight));
        if(edit)
            placeRect(edit, makeRect(x, y + listHeight + pageGap, width, h));
    }
} // namespace

// The lists of games have no sort bar: there are only a few servers, so sorting would only confuse
LanPage::LanPage(dskLAN& desktop) : dsk_(desktop) {}

void LanPage::layout(Desktop&)
{
    const Rect area = areaAboveMenuFooter(dsk_);
    const int areaWidth = static_cast<int>(area.getSize().x);
    const int top = area.top + pageTopMargin;
    auto* table = dsk_.getCtrl<ctrlTable>(lanServerTableId);

    if(areaWidth >= wideAreaWidth)
    {
        // As in the design: the table on the left, the buttons as a column on the right
        const int bottom = area.bottom - pageBottomMargin;
        const int columnX = area.right - pageMargin - buttonColumnWidth;
        layoutButtonColumn(dsk_, columnX, top, bottom, buttonColumnWidth, true, lanBackId, lanAddServerId,
                           lanConnectId);
        const int tableWidth = areaWidth - buttonColumnReserve - 3 * pageMargin;
        prepareGames(table, tableWidth, lanCards, 1);
        const int tableX = area.left + pageMargin;
        placeRect(table, makeRect(tableX, top, tableWidth, bottom - top));
        return;
    }

    // The buttons at the bottom, the table above them
    const FooterResult footer = layoutButtonFooter(dsk_, area, lanBackId, lanAddServerId, lanConnectId);
    const int width = std::min(areaWidth - 2 * pageMargin, maxColumnWidth);
    prepareGames(table, width, lanCards, 1);
    const int tableX = area.left + (areaWidth - width) / 2;
    placeRect(table, makeRect(tableX, top, width, footer.top - pageGap - top));
}

LobbyPage::LobbyPage(dskLobby& desktop) : dsk_(desktop)
{
    toggle_ = addActionButton(desktop, idPlayersToggle, _("Players"), [this] {
        playersOpen_ = !playersOpen_;
        layout(dsk_);
    });
    gamesHeading_ =
      desktop.addText(idGamesHeading, DrawPoint(0, 0), _("Games"), COLOR_YELLOW, FontStyle::LEFT, NormalFont);
    if(gamesHeading_)
        gamesHeading_->setVisible(false);
}

void LobbyPage::layout(Desktop&)
{
    const Rect fullArea = areaAboveMenuFooter(dsk_);
    const Rect area = getKeyboardHeight() > 0 ? getSafeAreaAboveKeyboard() : fullArea;
    const int areaWidth = static_cast<int>(area.getSize().x);
    const int h = static_cast<int>(pageControlHeight());
    auto* games = dsk_.getCtrl<ctrlTable>(lobbyGamesTableId);
    auto* players = dsk_.getCtrl<ctrlTable>(lobbyPlayersTableId);
    Window* chat = dsk_.getCtrl<Window>(lobbyChatId);
    Window* edit = dsk_.getCtrl<Window>(lobbyChatEditId);

    const auto showBothTables = [&] {
        if(games)
            games->setVisible(true);
        if(players)
            players->setVisible(true);
        if(toggle_)
            toggle_->setVisible(false);
        playersOpen_ = false;
    };

    const auto headingHeightFor = [&](const ctrlTable* tbl) {
        if(!gamesHeading_ || !tbl || !tbl->getCardColumns().has_value() || !gamesHeading_->getFont())
            return 0;
        return static_cast<int>(gamesHeading_->getFont()->getHeight()) + headingGap;
    };
    const auto placeGamesWithHeading = [&](const int gx, const int gy, const int gw, const int gh) {
        const bool showHeading = gamesHeading_ && games && games->isVisible() && games->getCardColumns().has_value();
        if(gamesHeading_)
            gamesHeading_->setVisible(showHeading);
        if(showHeading)
        {
            const int hh = headingHeightFor(games);
            gamesHeading_->setPos(DrawPoint(gx, gy));
            placeRect(games, makeRect(gx, gy + hh, gw, std::max(1, gh - hh)));
        } else
        {
            placeRect(games, makeRect(gx, gy, gw, gh));
        }
    };

    // Decide the 2-column layout from the full screen height so opening the keyboard never shrinks left/right margins
    if(areaWidth >= wideAreaWidth && static_cast<int>(fullArea.getSize().y) >= wideLobbyHeight)
    {
        // The columns of the design: players and buttons on the right, games and separate chat on the left
        showBothTables();
        const int top = area.top + pageTopMargin;
        const int bottom = area.bottom - pageBottomMargin;
        const int rightWidth = std::clamp(areaWidth / 3, buttonColumnWidth, lobbyRightColumnMaxWidth);
        const int columnX = area.right - pageMargin - rightWidth;
        const int buttonsTop = layoutButtonColumn(dsk_, columnX, top, bottom, rightWidth, false, lobbyBackId,
                                                  lobbyAddServerId, lobbyConnectId);
        if(players)
            prepareTable(*players, false, lobbyGamesCards, 1);
        placeRect(players, makeRect(columnX, top, rightWidth, std::max(1, buttonsTop - pageGap - top)));

        const int leftX = area.left + pageMargin;
        const int leftWidth = columnX - pageMargin - leftX;
        const int totalH = std::max(1, bottom - top);
        const int minChatBlock = chatListMinHeight(chatMinLinesNarrow) + (edit ? pageGap + h : 0);
        const int gamesHeight = std::min(static_cast<int>(wideGamesShare * static_cast<float>(totalH)),
                                         std::max(1, totalH - minChatBlock - pageGap));
        prepareGames(games, leftWidth, lobbyGamesCards, 1);
        placeGamesWithHeading(leftX, top, leftWidth, gamesHeight);
        const int chatY = top + gamesHeight + pageGap;
        placeLobbyChat(chat, edit, leftX, chatY, leftWidth, std::max(1, bottom - chatY), h);
        return;
    }

    // The buttons at the bottom; the chat stays separate and always visible right above them, bounded when short
    const FooterResult footer = layoutButtonFooter(dsk_, area, lobbyBackId, lobbyAddServerId, lobbyConnectId);
    const int top = area.top + pageTopMargin;
    const int bodyBottom = std::max(top + 1, footer.top - pageGap);
    const int bodyHeight = bodyBottom - top;
    const int columnWidth = std::max(1, std::min(areaWidth - 2 * pageMargin, maxColumnWidth));
    const int x = area.left + (areaWidth - columnWidth) / 2;

    const int editHeight = edit ? pageGap + h : 0;
    const int preferredList = std::max(chatListMinHeight(chatMinLines), minChatHeight);
    const int chatPreferred = preferredList + editHeight;
    const int narrowChatMin = chatListMinHeight(chatMinLinesNarrow) + editHeight;

    const int gamesTableMin = prepareGames(games, columnWidth, lobbyGamesCards, minGamesRows);
    const int gamesHeadH = headingHeightFor(games);
    const int gamesStackedMin = gamesHeadH + gamesTableMin;
    // The list of players has two short columns, so it stays a table
    const int playersStackedMin = players ? prepareTable(*players, false, lobbyGamesCards, minPlayersRows) : 0;
    const int stackedMinChat = getKeyboardHeight() > 0 ? narrowChatMin : chatPreferred;
    const int stackedBase = gamesStackedMin + pageGap + playersStackedMin + pageGap + stackedMinChat;

    if(areaWidth < wideAreaWidth && stackedBase <= bodyHeight)
    {
        // Enough height to stack games, players and the separate chat cleanly without hiding any list.
        // Chat gets the largest share; players and games share the rest roughly 55/45.
        showBothTables();
        const int maxChatForTables = bodyHeight - gamesStackedMin - playersStackedMin - 2 * pageGap;
        const int desiredChat = static_cast<int>(stackedChatShare * static_cast<float>(bodyHeight));
        const int chatBlockH = std::clamp(desiredChat, stackedMinChat, std::max(stackedMinChat, maxChatForTables));
        const int tablesAvail = std::max(gamesStackedMin + playersStackedMin, bodyHeight - chatBlockH - 2 * pageGap);
        const int desiredPlayers = static_cast<int>(stackedPlayersShare * static_cast<float>(tablesAvail));
        const int playersH =
          std::clamp(desiredPlayers, playersStackedMin, std::max(playersStackedMin, tablesAvail - gamesStackedMin));
        const int gamesH = std::max(gamesStackedMin, tablesAvail - playersH);

        placeGamesWithHeading(x, top, columnWidth, gamesH);
        placeRect(players, makeRect(x, top + gamesH + pageGap, columnWidth, playersH));
        placeLobbyChat(chat, edit, x, bodyBottom - chatBlockH, columnWidth, chatBlockH, h);
        return;
    }

    if(columnWidth >= sideBySideMinWidth)
    {
        // Wide enough for games and players side by side above the separate chat (e.g. phone landscape, flat window)
        showBothTables();
        const int playersW = std::clamp(columnWidth / 3, playersSideMinWidth, lobbyRightColumnMaxWidth);
        const int gamesW = columnWidth - playersW - pageGap;
        const int minGamesH = prepareGames(games, gamesW, lobbyGamesCards, minSideBySideRows);
        const int minPlayersH = players ? prepareTable(*players, false, lobbyGamesCards, minSideBySideRows) : 0;
        const int tablesMinH = std::max(minGamesH, minPlayersH);
        const int chatLimit = bodyHeight - tablesMinH - pageGap;
        const int chatBlockH = std::clamp(chatPreferred, narrowChatMin, std::max(narrowChatMin, chatLimit));
        const int tablesH = std::max(1, bodyHeight - chatBlockH - pageGap);

        placeGamesWithHeading(x, top, gamesW, tablesH);
        placeRect(players, makeRect(x + gamesW + pageGap, top, playersW, tablesH));
        placeLobbyChat(chat, edit, x, bodyBottom - chatBlockH, columnWidth, chatBlockH, h);
        return;
    }

    // Both narrow and short (e.g. smallest window): switch between games and players above the bounded, visible chat
    const int gamesOne = prepareGames(games, columnWidth, lobbyGamesCards, 1);
    const int playersOne = players ? prepareTable(*players, false, lobbyGamesCards, 1) : 0;
    const int tableMin = std::max(gamesOne, playersOne);
    const int chatLimit = bodyHeight - tableMin - h - 2 * pageGap;
    const int chatBlockH = std::clamp(chatPreferred, narrowChatMin, std::max(narrowChatMin, chatLimit));
    const int toggleY = bodyBottom - chatBlockH - pageGap - h;
    const int tableH = std::max(1, toggleY - pageGap - top);

    if(games)
        games->setVisible(!playersOpen_);
    if(players)
        players->setVisible(playersOpen_);
    placeGamesWithHeading(x, top, columnWidth, tableH);
    placeRect(players, makeRect(x, top, columnWidth, tableH));
    if(toggle_)
    {
        toggle_->setVisible(true);
        placeRect(toggle_, makeRect(x, toggleY, columnWidth, h));
        const std::string text = playersOpen_ ? _("Games") : _("Players");
        if(auto* button = dynamic_cast<ctrlBaseText*>(toggle_); button && button->getText() != text)
            button->setText(text);
    }
    placeLobbyChat(chat, edit, x, bodyBottom - chatBlockH, columnWidth, chatBlockH, h);
}

} // namespace touch
