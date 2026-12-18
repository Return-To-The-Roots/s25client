// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/TableCards.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/glFont.h"
#include <algorithm>
#include <cmath>

namespace touch {

namespace {
    /// Space above the first and below the last line
    constexpr unsigned verticalPadding = 4;
} // namespace

std::string cardSeparator(const glFont& font)
{
    // The middle dot is not in every font
    return font.charExist(U'·') ? " \xC2\xB7 " : " | ";
}

CardText makeCardText(const glFont& headingFont, const glFont& detailFont, const std::string& heading,
                      const std::vector<CardDetail>& details, const unsigned width)
{
    CardText text;
    text.heading = heading;
    text.headingFont = &headingFont;
    text.detailFont = &detailFont;
    if(headingFont.getWidth(heading) > width && detailFont.getWidth(heading) < headingFont.getWidth(heading))
        text.headingFont = &detailFont;

    const std::string separator = cardSeparator(detailFont);
    std::string line;
    for(const CardDetail& detail : details)
    {
        if(detail.value.empty())
            continue;
        std::string item = detail.label.empty() ? detail.value : detail.label + ": " + detail.value;
        // Without its label, if it does not fit with it
        if(detailFont.getWidth(item) > width && detailFont.getWidth(detail.value) <= width)
            item = detail.value;
        if(detailFont.getWidth(item) > width)
            continue;
        const std::string joined = line.empty() ? item : line + separator + item;
        if(detailFont.getWidth(joined) <= width)
        {
            line = joined;
            continue;
        }
        // The item starts the next line; the lines that are left out are the least important ones
        text.details.push_back(line);
        line = item;
        if(text.details.size() == maxCardDetailLines)
        {
            line.clear();
            break;
        }
    }
    if(!line.empty() && text.details.size() < maxCardDetailLines)
        text.details.push_back(line);
    return text;
}

unsigned cardRowHeight(const CardColumns& columns, const glFont& headingFont, const glFont& detailFont)
{
    const float wanted = VIDEODRIVER.getGuiScale().screenToView(columns.rowHeightPt * VIDEODRIVER.getDpiScale());
    const unsigned needed = 2 * verticalPadding + headingFont.getHeight() + cardLineGap
                            + maxCardDetailLines * detailFont.getHeight() + (maxCardDetailLines - 1) * cardLineGap;
    return std::max(needed, static_cast<unsigned>(std::ceil(wanted)));
}

} // namespace touch
