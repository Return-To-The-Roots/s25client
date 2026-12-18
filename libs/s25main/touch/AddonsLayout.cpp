// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/AddonsLayout.h"
#include "Loader.h"
#include "Window.h"
#include "controls/ctrlText.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/glFont.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchUi.h"
#include <algorithm>

namespace touch {

namespace {
    /// Below this width the addon rows are too narrow for one line and the categories need two rows
    constexpr unsigned narrowWidth = 560;
    /// On a large screen the controls stay in a column of this width in the middle, so names and values of a line are
    /// not too far apart
    constexpr unsigned maxColumnWidth = 760;
    /// Space above the title or the categories
    constexpr int topMargin = 12;
    /// Height of the heading with the window title
    constexpr int titleHeight = 40;
    /// A phone in portrait is high enough for two-row addon lines. In landscape the list would lose too much.
    constexpr unsigned compactMinScreenHeight = 560;
    /// Below this screen height the footer uses one row of buttons and there is no heading
    constexpr unsigned lowScreenHeight = 420;
    /// The narrowest button a one-row footer may produce
    constexpr unsigned minFooterButtonWidth = 90;

    constexpr unsigned touchControlHeight = 40;
    constexpr unsigned wideLineHeight = 44;
    /// Space between the name and the value below it in a compact row, so both read as one item
    constexpr int nameValueGap = 4;
    /// Space below the value of a compact row. Together with the name and the value this is the line height of the
    /// options page.
    constexpr int compactRowGap = 10;

    constexpr int outerMargin = 20;
    constexpr int categoryGap = 10;
    constexpr int categoryGapTwoRows = 8;
    constexpr int footerGap = 8;
    constexpr int listGap = 12;
    /// Distance of the lower row of footer buttons from the bottom of the window
    constexpr int footerBottom = 12;
    /// Space between the two rows of footer buttons
    constexpr int footerRowGap = 8;

    constexpr unsigned twoRowFooterSpace = 112;
    constexpr unsigned oneRowFooterSpace = 64;
    constexpr unsigned abortOnlyFooterSpace = 60;
    /// Width of the value control in a wide row (the same as on the desktop)
    constexpr int valueWidth = 220;
    /// Small distance between the info button, the value control and an optional lock symbol in a compact row
    constexpr int valueInfoGap = 8;
    constexpr int lockGap = 4;
    /// Distance of a control to the window content edge
    constexpr int contentMargin = 16;

    unsigned splitWidth(const unsigned width, const unsigned columns, const unsigned gap)
    {
        const int available = static_cast<int>(width) - 2 * outerMargin - static_cast<int>(columns - 1) * gap;
        return static_cast<unsigned>(std::max(1, available / static_cast<int>(columns)));
    }

    /// Length between two insets, at least one pixel. Insets larger than the screen (during a transition) are ignored.
    unsigned usableLength(const unsigned size, const unsigned first, const unsigned second)
    {
        const unsigned firstClamped = std::min(size, first);
        const unsigned secondClamped = std::min(size - firstClamped, second);
        return std::max(1u, size - firstClamped - secondClamped);
    }
} // namespace

AddonsMetrics getAddonsMetrics(const bool hasPresetButtons)
{
    AddonsMetrics metrics;
    if(!isTouchDevice())
        return metrics;

    const Extent screen = VIDEODRIVER.getRenderSize();
    metrics.windowWidth = screen.x;
    metrics.windowHeight = screen.y;
    metrics.controlHeight = touchControlHeight;

    // The part of the screen that the notch, the Dynamic Island and the home indicator leave free
    const ScreenInsets insets = VIDEODRIVER.getScreenInsets();
    const int safeLeft = static_cast<int>(std::min(screen.x, insets.left));
    const int safeTop = static_cast<int>(std::min(screen.y, insets.top));
    const unsigned safeWidth = usableLength(screen.x, insets.left, insets.right);
    const unsigned safeHeight = usableLength(screen.y, insets.top, insets.bottom);
    const int safeBottom = safeTop + static_cast<int>(safeHeight);
    const unsigned columnWidth = std::min(maxColumnWidth, safeWidth);
    const int columnX = safeLeft + static_cast<int>(safeWidth - columnWidth) / 2;

    const bool twoCategoryRows = columnWidth < narrowWidth;
    metrics.compactRows = twoCategoryRows && safeHeight >= compactMinScreenHeight;
    // A compact row is as high as a line of the options page: the name directly above the value
    const unsigned fontHeight = NormalFont ? NormalFont->getHeight() : 14u;
    metrics.lineHeight = metrics.compactRows ? fontHeight + static_cast<unsigned>(nameValueGap) + touchControlHeight
                                                 + static_cast<unsigned>(compactRowGap) :
                                               wideLineHeight;

    // The window has no title bar, so its title is a heading when the screen is high enough
    const bool lowScreen = safeHeight < lowScreenHeight;
    metrics.showTitle = !lowScreen;
    metrics.titlePos = DrawPoint(columnX + static_cast<int>(columnWidth) / 2, safeTop + topMargin);
    const int categoryY = safeTop + topMargin + (metrics.showTitle ? titleHeight : 0);

    // The categories use one row of five buttons, or three and two on a narrow screen
    if(twoCategoryRows)
    {
        metrics.categoryWidth = splitWidth(columnWidth, 3, categoryGapTwoRows);
        const int width = static_cast<int>(metrics.categoryWidth);
        const int secondRowY = categoryY + static_cast<int>(metrics.controlHeight) + 4;
        const int secondRowX = columnX + (static_cast<int>(columnWidth) - (2 * width + categoryGapTwoRows)) / 2;
        const int x0 = columnX + outerMargin;
        metrics.categoryPos = {DrawPoint(x0, categoryY), DrawPoint(x0 + width + categoryGapTwoRows, categoryY),
                               DrawPoint(x0 + 2 * (width + categoryGapTwoRows), categoryY),
                               DrawPoint(secondRowX, secondRowY),
                               DrawPoint(secondRowX + width + categoryGapTwoRows, secondRowY)};
        metrics.listTop = secondRowY + static_cast<int>(metrics.controlHeight) + listGap;
    } else
    {
        metrics.categoryWidth = splitWidth(columnWidth, 5, categoryGap);
        const int width = static_cast<int>(metrics.categoryWidth);
        for(unsigned i = 0; i < metrics.categoryPos.size(); ++i)
            metrics.categoryPos[i] =
              DrawPoint(columnX + outerMargin + static_cast<int>(i) * (width + categoryGap), categoryY);
        metrics.listTop = categoryY + static_cast<int>(metrics.controlHeight) + listGap;
    }

    // The footer has two rows normally and one row when the screen is too low for two
    const unsigned oneRowWidth = splitWidth(columnWidth, 5, footerGap);
    const bool oneRow = lowScreen && oneRowWidth >= minFooterButtonWidth;
    unsigned footerSpace = twoRowFooterSpace;
    if(!hasPresetButtons)
        footerSpace = abortOnlyFooterSpace;
    else if(oneRow)
        footerSpace = oneRowFooterSpace;
    metrics.bottomSpace = (screen.y - static_cast<unsigned>(safeBottom)) + footerSpace;

    // The list fills the rest, its scrollbar is at the right edge of the column
    metrics.listPos = DrawPoint(columnX, metrics.listTop);
    const int listHeight = static_cast<int>(screen.y) - metrics.listTop - static_cast<int>(metrics.bottomSpace);
    metrics.listSize = Extent(columnWidth, static_cast<unsigned>(std::max(1, listHeight)));
    // The rows have contentMargin on both sides; with the inset the margin left and right of them is the same and
    // holds the scrollbar (it overlays the right margin, so rows are never narrowed by it)
    metrics.listInset = ScrollPanel::insetFor(contentMargin);
    metrics.rowWidth = columnWidth > 2 * metrics.listInset ? columnWidth - 2 * metrics.listInset : 1u;

    const int lowerY = safeBottom - footerBottom - static_cast<int>(metrics.controlHeight);
    if(!hasPresetButtons)
    {
        metrics.footerWidth =
          std::min(200u, columnWidth > 2 * static_cast<unsigned>(outerMargin) ? columnWidth - 2 * outerMargin : 1u);
        const DrawPoint pos(columnX + (static_cast<int>(columnWidth) - static_cast<int>(metrics.footerWidth)) / 2,
                            lowerY);
        metrics.footerPos = {pos, pos, pos, pos, pos};
    } else if(oneRow)
    {
        metrics.footerWidth = oneRowWidth;
        const int width = static_cast<int>(metrics.footerWidth);
        for(unsigned i = 0; i < metrics.footerPos.size(); ++i)
            metrics.footerPos[i] = DrawPoint(columnX + outerMargin + static_cast<int>(i) * (width + footerGap), lowerY);
    } else
    {
        metrics.footerWidth = splitWidth(columnWidth, 3, footerGap);
        const int width = static_cast<int>(metrics.footerWidth);
        const int upperY = lowerY - footerRowGap - static_cast<int>(metrics.controlHeight);
        const int x0 = columnX + outerMargin;
        metrics.footerPos = {DrawPoint(x0, upperY), DrawPoint(x0 + width + footerGap, upperY),
                             DrawPoint(x0 + 2 * (width + footerGap), upperY), DrawPoint(x0, lowerY),
                             DrawPoint(x0 + width + footerGap, lowerY)};
    }
    return metrics;
}

void layoutAddonRow(Window& row, const AddonsMetrics& metrics, const unsigned viewportWidth)
{
    if(!isTouchDevice())
        return;

    const int lineHeight = static_cast<int>(metrics.lineHeight);
    const int controlHeight = static_cast<int>(metrics.controlHeight);
    const int viewport = static_cast<int>(viewportWidth);
    const int fontHeight = NormalFont->getHeight();

    Window* name = row.getCtrl<Window>(0);
    Window* info = row.getCtrl<Window>(1);
    Window* value = row.getCtrl<Window>(2);
    Window* lock = row.getCtrl<Window>(3);
    const int lockWidth = lock ? static_cast<int>(lock->getSize().x) : 0;

    if(metrics.compactRows)
    {
        // The name is the heading of the line. Below it the info button on the left like in a wide line, the value
        // fills the rest
        const int valueY = lineHeight - controlHeight - compactRowGap;
        const int infoX = contentMargin;
        const int valueX = infoX + controlHeight + valueInfoGap;
        const int lockSpace = lock ? lockWidth + lockGap : 0;
        const int width = std::max(1, viewport - contentMargin - valueX - lockSpace);

        if(name)
        {
            name->setPos(DrawPoint(contentMargin, valueY - nameValueGap - fontHeight));
            if(auto* nameText = row.getCtrl<ctrlText>(0))
                nameText->setMaxWidth(static_cast<unsigned short>(std::max(1, viewport - 2 * contentMargin)));
        }
        if(value)
        {
            value->resize(Extent(static_cast<unsigned>(width), static_cast<unsigned>(controlHeight)));
            value->setPos(DrawPoint(valueX, valueY));
        }
        if(lock)
        {
            const int lockHeight = static_cast<int>(lock->getSize().y);
            lock->setPos(DrawPoint(valueX + width + lockGap, valueY + (controlHeight - lockHeight) / 2));
        }
        if(info)
        {
            info->resize(Extent(static_cast<unsigned>(controlHeight), static_cast<unsigned>(controlHeight)));
            info->setPos(DrawPoint(infoX, valueY));
        }
    } else
    {
        // Name, info, value and lock symbol on one line, the value on the right
        const int controlY = (lineHeight - controlHeight) / 2;
        const int width = std::min(valueWidth, std::max(1, viewport - 2 * contentMargin));
        const int valueX = viewport - contentMargin - width;
        const int lockX = valueX - lockGap - lockWidth;
        const int nameX = 64;
        const int nameEnd = lock ? lockX - 8 : valueX - 8;

        if(name)
        {
            name->setPos(DrawPoint(nameX, (lineHeight - fontHeight) / 2));
            if(auto* nameText = row.getCtrl<ctrlText>(0))
                nameText->setMaxWidth(static_cast<unsigned short>(std::max(1, nameEnd - nameX)));
        }
        if(info)
        {
            info->resize(Extent(static_cast<unsigned>(controlHeight), static_cast<unsigned>(controlHeight)));
            info->setPos(DrawPoint(contentMargin, controlY));
        }
        if(value)
        {
            value->resize(Extent(static_cast<unsigned>(width), static_cast<unsigned>(controlHeight)));
            value->setPos(DrawPoint(valueX, controlY));
        }
        if(lock)
        {
            const int lockHeight = static_cast<int>(lock->getSize().y);
            lock->setPos(DrawPoint(lockX, controlY + (controlHeight - lockHeight) / 2));
        }
    }
}

} // namespace touch
