// Copyright (C) 2005 - 2025 Settlers Freaks (sfteam at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <optional>

/// State of mouse buttons and position
struct MouseCoords
{
    MouseCoords() = default;
    MouseCoords(Position pos) : pos(pos) {}
    MouseCoords(int x, int y) : pos(x, y) {}

    Position pos = Position(0, 0);
    bool ldown = false;                /// left button down
    bool rdown = false;                /// right button down
    bool mdown = false;                /// middle button down
    bool dbl_click = false;            /// double-click (left button)
    unsigned num_tfingers = 0;         /// Count of fingers currently on touchscreen
    std::optional<unsigned> timestamp; /// Event timestamp in ms when provided by the driver (e.g. touch events)
};

/// Maximum interval between two clicks to be considered a double-click (in milliseconds)
constexpr unsigned DOUBLE_CLICK_INTERVAL = 500;

// Max time difference in ms to trigger contextclick
constexpr unsigned TOUCH_MAX_CLICK_INTERVAL = 250;
constexpr unsigned TOUCH_DOUBLE_CLICK_INTERVAL = 175;
// Max distance between the two clicks to trigger doubleclick
constexpr unsigned TOUCH_MAX_DOUBLE_CLICK_DISTANCE = 30;
// Distance a finger has to move before the touch scrolls the map instead of clicking
constexpr unsigned TOUCH_SCROLL_THRESHOLD = 10;
// Relative zoom change per zoom event of a pinch gesture
constexpr float TOUCH_ZOOM_INCREMENT = 0.01f;
