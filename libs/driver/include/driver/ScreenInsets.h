// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// Parts of the screen that system UI covers (notch, Dynamic Island, home indicator, on-screen keyboard). All values
/// are in view coordinates, like IVideoDriver::GetRenderSize(). Zero on systems where the whole screen is usable.
struct ScreenInsets
{
    unsigned top = 0;
    unsigned left = 0;
    unsigned bottom = 0;
    unsigned right = 0;
    /// Height of the on-screen keyboard from the bottom edge of the screen (0 while it is hidden or a hardware keyboard
    /// is used). It includes the space of the home indicator, so it is not added to `bottom`.
    unsigned keyboard = 0;
};
