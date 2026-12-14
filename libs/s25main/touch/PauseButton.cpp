// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/PauseButton.h"
#include "ogl/glFont.h"
#include <algorithm>

namespace touch {

PauseButton::PauseButton(Window* parent, const unsigned id, const DrawPoint& pos, const Extent& size,
                         const TextureColor tc, const std::string& tooltip)
    : ctrlButton(parent, id, pos, size, tc, tooltip)
{}

void PauseButton::drawContent() const
{
    // Inside the 3D border
    const int border = hasBorder ? 2 : 0;
    const Extent inner = getSize() - Extent::all(2 * border);
    const bool pressed = (state == ButtonState::Pressed || isChecked) && isEnabled;
    const int shift = pressed ? 2 : 0;

    const auto barHeight = static_cast<int>(inner.y * 55 / 100);
    const auto barWidth = std::max(2, barHeight / 3);
    const int gap = barWidth;
    const int totalWidth = 2 * barWidth + gap;
    if(barHeight <= 0 || totalWidth > static_cast<int>(inner.x))
        return;
    const DrawPoint topLeft = getDrawPos()
                              + DrawPoint(border + (static_cast<int>(inner.x) - totalWidth + shift) / 2,
                                          border + (static_cast<int>(inner.y) - barHeight + shift) / 2);
    const unsigned color = isEnabled ? COLOR_YELLOW : 0xFF818993;
    drawRectangle(Rect(topLeft, Extent(barWidth, barHeight)), color);
    drawRectangle(Rect(topLeft + DrawPoint(barWidth + gap, 0), Extent(barWidth, barHeight)), color);
}

} // namespace touch
