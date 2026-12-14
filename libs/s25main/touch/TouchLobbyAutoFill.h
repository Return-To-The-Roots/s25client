// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace touch {

enum class LobbyAutoFillFocus
{
    None,
    User,
    Password
};

struct LobbyAutoFillRect
{
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

struct LobbyAutoFillExtent
{
    unsigned x = 0;
    unsigned y = 0;
};

struct LobbyAutoFillState
{
    const void* owner = nullptr;
    bool visible = false;
    bool userDisabled = false;
    bool passDisabled = false;
    LobbyAutoFillRect userRect{};
    LobbyAutoFillRect passRect{};
    LobbyAutoFillExtent renderSize{};
    std::string userText;
    std::string passText;
    LobbyAutoFillFocus focus = LobbyAutoFillFocus::None;
    std::uint64_t focusSerial = 0;
    std::function<void(const std::string&)> onUserChanged;
    std::function<void(const std::string&)> onPassChanged;
    std::function<void(LobbyAutoFillFocus)> onFocusChanged;
    std::function<void(LobbyAutoFillFocus)> onReturnPressed;
};

/// True when the active platform provides native UIKit AutoFill fields for the lobby login dialog
#ifdef RTTR_TOUCH_UI
bool hasNativeLobbyAutoFill();
/// Synchronize the native AutoFill text fields with the lobby dialog state
void updateLobbyAutoFill(const LobbyAutoFillState& state);
/// Tear down any native AutoFill fields owned by the given window
void clearLobbyAutoFill(const void* owner);
#else
inline bool hasNativeLobbyAutoFill()
{
    return false;
}
inline void updateLobbyAutoFill(const LobbyAutoFillState&) {}
inline void clearLobbyAutoFill(const void*) {}
#endif

} // namespace touch
