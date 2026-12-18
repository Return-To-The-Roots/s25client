// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ctrlCheck.h"

#include "CollisionDetection.h"
#include "Loader.h"
#include "driver/MouseCoords.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include "touch/TouchUi.h"
#include <utility>

ctrlCheck::ctrlCheck(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                     std::string text, const glFont* font, bool readonly)
    : Window(parent, id, pos, size), tc(tc), text(std::move(text)), font(font), check(false), readonly(readonly)
{}

bool ctrlCheck::msgLeftDown(const MouseCoords& mc)
{
    // A finger does not move onto the checkbox first, so there is no mouse move that shows the tooltip
    if(touch::isFinger(mc) && isPointInRect(mc.pos, getDrawRect()))
        showTooltip();
    if(!readonly && isPointInRect(mc.pos, getDrawRect()))
    {
        check = !check;
        getParent()->msgCheckboxChange(getID(), check);
        return true;
    }

    return false;
}

bool ctrlCheck::msgMouseMove(const MouseCoords& mc)
{
    if(isMouseOver(mc.pos))
    {
        showTooltip();
        return true;
    } else
    {
        hideTooltip();
        return false;
    }
}

void ctrlCheck::drawImpl()
{
    const unsigned short boxSize = 20;
    short spacing = (getSize().y - boxSize) / 2;
    if(spacing < 0)
        spacing = 0;
    Rect drawRect = getDrawRect();
    const bool drawText = font && !text.empty();
    if(!drawText)
    {
        // If we draw only the check mark, draw surrounding box smaller and center checkbox
        drawRect.setSize(Extent(boxSize + 2 * spacing, drawRect.getSize().y));
        drawRect.move(DrawPoint((getSize().x - drawRect.getSize().x) / 2, 0));
    }
    short boxStartOffsetX = drawRect.getSize().x - spacing - boxSize;
    if(boxStartOffsetX < 0)
        boxStartOffsetX = 0;

    draw3D(drawRect, tc, false);

    if(drawText)
    {
        int availableWidth = boxStartOffsetX - 4;
        if(availableWidth < 0)
            availableWidth = 0;
        font->draw(drawRect.getOrigin() + DrawPoint(4, getSize().y / 2), text, FontStyle::VCENTER,
                   (check ? COLOR_YELLOW : 0xFFBBBBBB), availableWidth);
    }

    DrawPoint boxPos = drawRect.getOrigin() + DrawPoint(boxStartOffsetX, spacing);

    if(!readonly)
        draw3D(Rect(boxPos, Extent::all(boxSize)), tc, false);

    if(check)
        LOADER.getImageN("io", 32)->drawFull(boxPos + DrawPoint(boxSize, boxSize) / 2);
}
