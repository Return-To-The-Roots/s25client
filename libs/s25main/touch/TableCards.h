// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <utility>
#include <vector>

class glFont;

namespace touch {

/// How a table (ctrlTable) shows its rows as "cards" on a narrow screen: instead of columns every row has a heading
/// (the text of one column, in full) and below it small lines with the other values and their labels. A table is not
/// readable with five columns on a phone, a card is.
struct CardColumns
{
    /// Column of the heading
    unsigned heading = 0;
    /// Columns of the detail lines in the order of their importance. A value is shown with the title of its column as
    /// the label ("Player: 3"), empty values are left out.
    std::vector<unsigned> details;
    /// Height of a row in points of the screen. A row is higher if its lines need more.
    float rowHeightPt = 56.f;
    /// Detail columns whose value says what it is already ("3 Player") and is shown without the label
    std::vector<unsigned> unlabeled;

    CardColumns() = default;
    CardColumns(const unsigned heading, std::vector<unsigned> details, const float rowHeightPt = 56.f,
                std::vector<unsigned> unlabeled = {})
        : heading(heading), details(std::move(details)), rowHeightPt(rowHeightPt), unlabeled(std::move(unlabeled))
    {}

    bool operator==(const CardColumns& other) const
    {
        return heading == other.heading && details == other.details && rowHeightPt == other.rowHeightPt
               && unlabeled == other.unlabeled;
    }
    bool operator!=(const CardColumns& other) const { return !(*this == other); }
};

/// A value of a card with the label of its column
struct CardDetail
{
    std::string label;
    std::string value;
};

/// The lines of text of a card as they are drawn
struct CardText
{
    std::string heading;
    /// Font of the heading: the one of the table, a smaller one if the heading does not fit otherwise
    const glFont* headingFont = nullptr;
    /// Font of the detail lines
    const glFont* detailFont = nullptr;
    std::vector<std::string> details;
};

/// A card has at most this many detail lines
constexpr unsigned maxCardDetailLines = 2;
/// Space left and right of the text of a card
constexpr unsigned cardPadding = 6;
/// Distance between the heading and the detail lines, and between two detail lines
constexpr unsigned cardLineGap = 2;

/// Fit the texts of a card into `width` pixels. The heading stays whole (in the small font if it does not fit
/// otherwise). The details are filled into at most maxCardDetailLines lines, separated by a dot; a detail is never cut
/// (without its label if it does not fit with it, left out if it does not fit at all). Only a heading that does not
/// fit even in the small font is wider than `width` (the caller clips it).
#ifdef RTTR_TOUCH_UI
CardText makeCardText(const glFont& headingFont, const glFont& detailFont, const std::string& heading,
                      const std::vector<CardDetail>& details, unsigned width);

/// Height of a row of a card table in GUI pixels: the height in points of the columns, or what the lines of text need
unsigned cardRowHeight(const CardColumns& columns, const glFont& headingFont, const glFont& detailFont);

/// The text between two details of a line
std::string cardSeparator(const glFont& font);
#else
inline CardText makeCardText(const glFont&, const glFont&, const std::string&, const std::vector<CardDetail>&, unsigned)
{
    return {};
}
constexpr unsigned cardRowHeight(const CardColumns&, const glFont&, const glFont&)
{
    return 0;
}
inline std::string cardSeparator(const glFont&)
{
    return {};
}
#endif

} // namespace touch
