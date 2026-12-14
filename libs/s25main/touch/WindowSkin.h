// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"

class IngameWindow;
class Window;

/// The skin of the windows in the game: The frame, tabs and building icons of a window are drawn in the pixel size of
/// the menus (one pixel of the original graphics is one pixel of the GUI) instead of enlarging the whole window.
/// Only the controls (tabs, cells, buttons of the title bar) are larger for fingers, their graphics are not.
/// Only part of the touch module (RTTR_TOUCH_UI), the core uses the hooks in TouchUi.h
namespace touch {

/// Zoom of the controls of a window with the skin: its content is this much larger than in the classic window. Also
/// the zoom of the upper bar with the buttons of the frame, which is the same in all windows
constexpr float skinZoom = 1.5f;
/// The smallest zoom of the content: used only if the screen is too small for anything larger (the buttons stay as
/// large as possible)
constexpr float minSkinZoom = 0.75f;

/// A coordinate (may be negative) multiplied with the zoom, rounded to whole pixels
int zoomValue(int value, float zoom);
/// A rectangle of the classic window after the zoom. The corners are rounded, not the size, so rectangles that touch
/// each other still touch
Rect zoomRect(const Rect& rect, float zoom);

/// Sizes of the frame of a window with the skin
struct SkinMetrics
{
    /// Height of the upper bar with the title. The close and minimize buttons are squares of this size
    unsigned titleHeight;
    /// Width of the borders left and right
    unsigned sideBorder;
    /// Height of the lower bar
    unsigned bottomBar;
};
/// The frame: borders as thin as in the classic window, the upper bar and its buttons larger
SkinMetrics getSkinMetrics();

/// Size of a window with the skin for the size of the classic window. The content area (inside of the frame) is
/// larger by the zoom, the frame is the one of GetSkinMetrics. classicFrame is the width and height of the frame of
/// the classic window (both borders, or the upper and lower bar)
Extent getSkinWindowSize(const Extent& classicSize, const Extent& classicFrame, float zoom);

/// Does a window with the skin fit on the screen even in its tallest form (given as height of the classic window)?
/// Otherwise it does not get the skin
bool skinFitsOnScreen(const Extent& classicSize, unsigned tallestClassicHeight, const Extent& classicFrame, float zoom,
                      const Extent& screenSize);

/// The zoom of the content for a window with the given size of the classic window: 1.5, or the largest one (in steps of
/// 0.05, at least 0.75) with which the window fits on the screen. The frame is the same for all of them
float chooseSkinZoom(const Extent& classicSize, const Extent& classicFrame, const Extent& screenSize);

/// Does the window have the skin? (decided once, when it was created)
bool hasSkin(const Window& wnd);

/// For a window that lays itself out (its ControlState::selfLayout is set): Show it as a window with the frame and the
/// given content size if that fits into the safe area (with a margin), else as a full screen page without a frame.
/// Returns the rectangle for the content in window coordinates: inside of the frame, or the safe area.
/// With `aboveKeyboard` the on-screen keyboard counts as covered: the window is placed (again whenever the keyboard
/// appears, disappears or changes its height) in the part of the safe area above it, or is a page that ends above it.
/// With `reserveKeyboard` the room that a typical keyboard takes counts from the start (also while no keyboard is
/// shown), so the window does not move when the keyboard comes.
Rect placeSelfLaidOutWindow(IngameWindow& wnd, const Extent& preferredContent, bool aboveKeyboard = false,
                            bool reserveKeyboard = false);

} // namespace touch
