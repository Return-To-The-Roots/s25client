// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

namespace touch {

/// One row of a connect dialog: a label with a single edit field, or with a two-button option group
struct ConnectRow
{
    unsigned labelId;
    unsigned controlId;
    bool isGroup = false;
};

/// The controls of a connect dialog (login to the online lobby, "Create Game", "Join Game"), all already added by the
/// window. The three dialogs share one layout so they look and behave the same.
struct ConnectSpec
{
    std::vector<ConnectRow> rows;
    unsigned statusId = 0;    // the status text (0 = none)
    unsigned primaryId = 0;   // Connect / Start
    unsigned secondaryId = 0; // Register (login only); 0 = none
    unsigned backId = 0;      // Back (the window's own, or connectBackId for the login)
    /// Show Back also in a window (the Direct IP windows close with it, the login has the close button of the frame)
    bool backAlwaysShown = false;
};

// Controls the touch layout adds behind the window's own enum
constexpr unsigned connectBackId = 200;
constexpr unsigned connectTitleId = 201;
constexpr unsigned connectWatcherId = 202;

// IDs of the controls of iwLobbyConnect (the anonymous enum in iwLobbyConnect.cpp, repeated here and checked by a test)
constexpr unsigned lobbyUserTextId = 0;
constexpr unsigned lobbyUserEditId = 1;
constexpr unsigned lobbyPasswordTextId = 2;
constexpr unsigned lobbyPasswordEditId = 3;
constexpr unsigned lobbySavePasswordTextId = 4;
/// Option group with the buttons 0 ("No") and 1 ("Yes")
constexpr unsigned lobbySavePasswordGroupId = 5;
constexpr unsigned lobbyProtocolTextId = 6;
/// Option group with the buttons 0 ("IPv4") and 1 ("IPv6")
constexpr unsigned lobbyProtocolGroupId = 7;
constexpr unsigned lobbyConnectButtonId = 8;
constexpr unsigned lobbyRegisterButtonId = 9;
constexpr unsigned lobbyStatusTextId = 10;

// IDs of the controls of iwDirectIPCreate ("Create Game", the literals in iwDirectIPCreate.cpp, checked by a test)
constexpr unsigned directIpCreateNameTextId = 0;
constexpr unsigned directIpCreateNameEditId = 1;
constexpr unsigned directIpCreatePortTextId = 2;
constexpr unsigned directIpCreatePortEditId = 3;
constexpr unsigned directIpCreatePasswordTextId = 4;
constexpr unsigned directIpCreatePasswordEditId = 5;
constexpr unsigned directIpCreateIpv6TextId = 11;
/// Option group with the buttons 0 ("IPv4") and 1 ("IPv6")
constexpr unsigned directIpCreateIpv6GroupId = 12;
constexpr unsigned directIpCreateStatusId = 6;
constexpr unsigned directIpCreateStartId = 7;
constexpr unsigned directIpCreateBackId = 8;

// IDs of the controls of iwDirectIPConnect ("Join Game", the anonymous enum in iwDirectIPConnect.cpp, checked by a
// test)
constexpr unsigned directIpConnectIpTextId = 0;
constexpr unsigned directIpConnectIpEditId = 1;
constexpr unsigned directIpConnectPortTextId = 2;
constexpr unsigned directIpConnectPortEditId = 3;
constexpr unsigned directIpConnectPasswordTextId = 4;
constexpr unsigned directIpConnectPasswordEditId = 5;
constexpr unsigned directIpConnectIpv6TextId = 6;
/// Option group with the buttons 0 ("IPv4") and 1 ("IPv6")
constexpr unsigned directIpConnectIpv6GroupId = 7;
constexpr unsigned directIpConnectStatusId = 8;
constexpr unsigned directIpConnectConnectId = 9;
constexpr unsigned directIpConnectBackId = 10;

} // namespace touch
