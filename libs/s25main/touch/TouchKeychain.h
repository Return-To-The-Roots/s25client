// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace touch::detail {

/// Load lobby credentials from the iOS Keychain (no-op on other platforms)
void loadKeychainLobbyCredentials(std::string& name, std::string& password);
/// Save or delete lobby credentials in the iOS Keychain (returns false on other platforms)
bool saveKeychainLobbyCredentials(const std::string& name, const std::string& password, bool savePassword);

} // namespace touch::detail
