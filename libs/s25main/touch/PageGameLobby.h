// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/MenuPage.h"
#include "touch/PageTools.h"

class dskGameLobby;

namespace touch {

/// Touch page of the game room (dskGameLobby). "Return" and "Start game"/"Ready" are fixed at the bottom, everything
/// else scrolls in the middle. Depending on the width the players are rows with column headers (wide), cards of two
/// lines (medium and narrow) or cards below each other with the map and the options below them (narrow).
/// A game with a chat (network game) has two scrolling areas, the players and the map with the options, and the chat
/// outside of both: it is always in view with at least a few lines of messages and its input line, directly below the
/// players (left column on a wide screen, between the players and the options on a narrow one).
class GameLobbyPage : public MenuPage
{
public:
    explicit GameLobbyPage(dskGameLobby& desktop);
    void layout(Desktop& desktop) override;
    /// Does the game have a chat (and so the layout with two scrolling areas)?
    bool hasChat() const { return hasChat_; }
    /// The scrolling areas with the players, and (only with a chat) with the map and the options; for tests
    ScrollPanel& playersPanel() { return body_.panel(); }
    ScrollPanel* optionsPanel() { return hasChat_ ? &optionsBody_.panel() : nullptr; }
    Window* optionsToggle() { return toggle_; }
    bool optionsOpen() const { return optionsOpen_; }

private:
    dskGameLobby& dsk_;
    PageBody body_;
    PageBody optionsBody_;
    bool hasChat_ = false;
    /// The button that switches between the players and the map with the options (null without a chat), and whether the
    /// map and options are shown (narrow layout with little room)
    Window* toggle_ = nullptr;
    bool optionsOpen_ = false;
};

} // namespace touch
