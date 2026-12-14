// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace touch {

/// Identifies which graphics of the buildings are loaded: They are loaded again for every game, and the files differ
/// with the type of the world (winter). Things derived from them are only valid for the token they were made with
struct GraphicsToken
{
    /// The loaded graphics (their address changes when they are loaded again)
    const void* buildings = nullptr;
    /// The graphics of a winter world are loaded
    bool winter = false;

    friend bool operator==(const GraphicsToken& lhs, const GraphicsToken& rhs)
    {
        return lhs.buildings == rhs.buildings && lhs.winter == rhs.winter;
    }
    friend bool operator!=(const GraphicsToken& lhs, const GraphicsToken& rhs) { return !(lhs == rhs); }
};

} // namespace touch
