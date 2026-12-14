// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Rect.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "touch/TouchUi.h"
#include <algorithm>

namespace touch {

Extent getBorderBuildSize(const Extent& viewSize)
{
    // The smallest size CustomBorderBuilder can build the borders for
    constexpr Extent minBorderSize(640, 480);
    return Extent(std::max(viewSize.x, minBorderSize.x), std::max(viewSize.y, minBorderSize.y));
}

bool drawNarrowBorder(glArchivItem_Bitmap& border, const int y, const int screenWidth)
{
    const int width = border.getWidth();
    if(width <= screenWidth)
        return false;
    const int leftWidth = screenWidth / 2;
    const int rightWidth = screenWidth - leftWidth;
    border.drawPart(Rect(DrawPoint(0, y), Extent(leftWidth, border.getHeight())), DrawPoint(0, 0));
    border.drawPart(Rect(DrawPoint(leftWidth, y), Extent(rightWidth, border.getHeight())),
                    DrawPoint(width - rightWidth, 0));
    return true;
}

} // namespace touch
