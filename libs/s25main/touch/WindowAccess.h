// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "ingameWindows/IngameWindow.h"

namespace touch {

/// Gives the touch module access to the touch state and the scale flag of a Window
struct WindowAccess
{
    static ControlState& state(Window& wnd) { return wnd.touch_; }
    static const ControlState& state(const Window& wnd) { return wnd.touch_; }
    static bool isScaled(const Window& wnd) { return wnd.scale_; }
    /// The controls of a window by id (a scroll panel moves them from the owner to its content)
    static Window::ControlMap& children(Window& wnd) { return wnd.childIdToWnd_; }
    // The sizes of the frame of an ingame window
    static Extent& contentOffset(IngameWindow& wnd) { return wnd.contentOffset; }
    static Extent& contentOffsetEnd(IngameWindow& wnd) { return wnd.contentOffsetEnd; }
    static unsigned short& contentHeight(IngameWindow& wnd) { return wnd.iwHeight; }
};

} // namespace touch
