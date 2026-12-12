// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/predef/os.h>

/// What the platform the game runs on can do, as far as the user interface and the game logic depend on it
namespace platform {

#if BOOST_OS_IOS
/// The window always fills the screen and there is only one (static) driver of each type, so there is nothing to choose
constexpr bool hasDisplayModes = false;
#else
constexpr bool hasDisplayModes = true;
#endif

} // namespace platform
