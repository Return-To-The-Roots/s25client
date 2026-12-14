// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/MenuPage.h"

class ctrlText;
class dskLobby;
class Window;

namespace touch {

// IDs of dskLobby (dskLobby.cpp enum, checked by a test)
constexpr unsigned lobbyBackId = 3;
constexpr unsigned lobbyConnectId = 4;
constexpr unsigned lobbyAddServerId = 5;
constexpr unsigned lobbyGamesTableId = 6;
constexpr unsigned lobbyPlayersTableId = 7;
constexpr unsigned lobbyChatId = 8;
constexpr unsigned lobbyChatEditId = 9;

/// Touch page of the online lobby (dskLobby). On wide and high screens the columns of the design: games and chat on
/// the left, the players and the buttons on the right. Otherwise the buttons are a fixed footer, the chat and its input
/// line stay separate and always visible at the bottom (bounded in height if space is tight), and games and players are
/// stacked, side by side, or switched with a button above the chat.
class LobbyPage : public MenuPage
{
public:
    explicit LobbyPage(dskLobby& desktop);
    void layout(Desktop& desktop) override;
    /// Toggle button switching between the games and players lists on compact screens
    Window* playersToggle() { return toggle_; }
    /// True while the players list is shown instead of the games list on compact screens
    bool playersOpen() const { return playersOpen_; }

private:
    dskLobby& dsk_;
    Window* toggle_ = nullptr;
    ctrlText* gamesHeading_ = nullptr;
    bool playersOpen_ = false;
};

} // namespace touch
