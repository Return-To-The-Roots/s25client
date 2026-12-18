// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/predef/os.h>

/// What the platform the game runs on can do, as far as the user interface and the game logic depend on it
namespace platform {

#if BOOST_OS_IOS
/// The app is quit by the system (home screen), not from the menu
constexpr bool canQuitApp = false;
/// The window always fills the screen and there is only one (static) driver of each type, so there is nothing to choose
constexpr bool hasDisplayModes = false;
/// Only integer GUI scale factors keep pixel graphics sharp on high-DPI screens
constexpr bool integerGuiScaleSteps = true;
/// The system can take the network sockets of a suspended app, including those to our own server
constexpr bool reclaimsSocketsInBackground = true;
/// The GUI scale follows the pixel density of the screen, there is no choice
constexpr bool choosesGuiScale = false;
/// Whether the platform allows moving the mouse cursor programmatically (used by Smart Cursor and scroll warping)
constexpr bool canWarpMouseCursor = false;
/// Keyboard shortcuts need a hardware keyboard, which is rare: no help for them in the options
constexpr bool hasKeyboardShortcutHelp = false;
/// The system shows its own launch screen while the app starts, so the game starts in the main menu
constexpr bool showsSplashScreen = false;
#else
constexpr bool canQuitApp = true;
constexpr bool hasDisplayModes = true;
constexpr bool integerGuiScaleSteps = false;
constexpr bool reclaimsSocketsInBackground = false;
constexpr bool choosesGuiScale = true;
constexpr bool canWarpMouseCursor = true;
constexpr bool hasKeyboardShortcutHelp = true;
constexpr bool showsSplashScreen = true;
#endif

} // namespace platform
