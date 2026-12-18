// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/TouchKeychain.h"
#include "touch/TouchUi.h"
#ifdef __APPLE__
#    include <TargetConditionals.h>
#endif

namespace touch {

void loadLobbyCredentials(std::string& name, std::string& password)
{
    detail::loadKeychainLobbyCredentials(name, password);
}

bool saveLobbyCredentials(const std::string& name, const std::string& password, const bool savePassword)
{
    return detail::saveKeychainLobbyCredentials(name, password, savePassword);
}

#if !defined(TARGET_OS_IPHONE) || !TARGET_OS_IPHONE
namespace detail {

    void loadKeychainLobbyCredentials(std::string&, std::string&) {}

    bool saveKeychainLobbyCredentials(const std::string&, const std::string&, const bool) { return false; }

} // namespace detail
#endif

} // namespace touch
