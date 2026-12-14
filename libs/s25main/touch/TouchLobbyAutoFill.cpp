// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/TouchLobbyAutoFill.h"
#ifdef __APPLE__
#    include <TargetConditionals.h>
#endif

#if !defined(TARGET_OS_IPHONE) || !TARGET_OS_IPHONE
namespace touch {

bool hasNativeLobbyAutoFill()
{
    return false;
}

void updateLobbyAutoFill(const LobbyAutoFillState&) {}

void clearLobbyAutoFill(const void*) {}

} // namespace touch
#endif
