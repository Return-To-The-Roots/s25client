// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include <array>

class dskGameInterface;

namespace touch {

#ifdef RTTR_TOUCH_UI

/// Where the lower bar and its buttons are placed: one zoom for the whole bar, so it always fits into the safe area
struct DockLayout
{
    /// Zoom of the bar graphic and the buttons: 1.5 where there is room, else smaller in steps of 1/16
    float zoom = 1.f;
    /// Area of all buttons (button size times their number)
    Rect buttons;
    /// Whole bar (buttons and the stone ends left and right of them)
    Rect bar;
    /// Size of one button
    Extent buttonSize;
};

/// Layout of the bar for numButtons buttons (at least the 4 of upstream) inside the safe area of the screen. The bar is
/// centered, as large as 1.5 times the original, and gets smaller in steps only as far as it needs to fit the width.
/// The bar sits at the very bottom of the screen; the lower safe area (home indicator) is ignored.
/// @param safe Usable area of the screen (see GetSafeArea)
/// @param screen Size of the whole screen, the bar graphic is part of it down to the edge
DockLayout computeDockLayout(const Rect& safe, const Extent& screen, unsigned numButtons);

/// The lower bar of the game: drawn larger for fingers, the middle part grows with the button for the chat. Works on
/// top of the 4 buttons which dskGameInterface creates like upstream. Does nothing on devices that are not touch
/// devices.
class Dock
{
public:
    explicit Dock(dskGameInterface& gameDesktop) : gi_(gameDesktop) {}

    /// Replace the buttons by larger ones and add the chat button. buttonIds: Map, main selection, construction aid,
    /// post (from left to right). numMsgTextId: Text with the number of post messages
    void init(const std::array<unsigned, 4>& buttonIds, unsigned numMsgTextId);
    /// Place the buttons on the bar, which is at the bottom, centered
    void place();
    /// Draw the bar. Returns false if the caller has to draw it
    bool draw();
    /// Area of the buttons, where the map cannot be touched. original: The area with only the 4 buttons
    Rect barRect(const Rect& original) const;
    /// True if the dock is active and the position lies inside its bar
    bool isInBar(const Position& pos) const;
    /// A button of the dock was clicked. Returns false for the 4 original buttons
    bool onClick(unsigned ctrlId);

private:
    bool isActive() const { return active_; }
    /// Value scaled by the zoom of the bar
    int scale(int value) const;
    /// Size of a dock button at the current zoom
    Extent buttonSize() const;
    /// IDs of all buttons from left to right (some may be hidden)
    std::array<unsigned, 5> getAllButtonIds() const;
    /// Area of the visible buttons, which grows with their number
    Rect getButtonsRect() const;
    /// Layout for the buttons that are visible now, in the safe area of the screen
    DockLayout getLayout() const;
    /// Number of visible buttons
    unsigned countVisibleButtons() const;

    dskGameInterface& gi_;
    /// Init found a touch device, so the bar is ours
    bool active_ = false;
    float zoom_ = 1.f;
    /// The layout the buttons were placed with last (Draw places them again when it changed, e.g. by new insets)
    DockLayout placed_;
    std::array<unsigned, 4> buttonIds_{};
    unsigned numMsgTextId_ = 0;
};

#else

class Dock
{
public:
    explicit Dock(dskGameInterface&) {}
    static void init(const std::array<unsigned, 4>&, unsigned) {}
    static void place() {}
    static constexpr bool draw() { return false; }
    static Rect barRect(const Rect& original) { return original; }
    static constexpr bool isInBar(const Position&) { return false; }
    static constexpr bool onClick(unsigned) { return false; }
};

#endif

} // namespace touch
