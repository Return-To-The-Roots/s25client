// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/OptionsLayout.h"
#include "Window.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlText.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/glFont.h"
#include "touch/PageTools.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include <algorithm>
#include <functional>
#include <memory>
#include <numeric>

namespace touch {

namespace {
    /// The controls stay in a column of at most this width in the middle of a large screen
    constexpr unsigned maxColumnWidth = 760;
    /// Distance of the content to the left and right edge of the usable screen (like the margins of iOS)
    constexpr int sideMargin = 16;
    constexpr int topMargin = 8;
    /// Space between the heading, the scrolling lines and the footer
    constexpr int sectionGap = 8;
    /// Space between controls of a line and between the lines
    constexpr int controlGap = 8;
    constexpr int lineGap = 10;
    /// Space between a label and its controls below it
    constexpr int labelGap = 4;
    /// Additional space where the classic menu had a larger gap between two lines (a new group of options)
    constexpr int groupGap = 12;
    /// A classic gap larger than this (pixels between the tops of two lines) starts a new group of options
    constexpr int classicGroupGap = 40;
    /// Controls whose classic tops differ by less than this are in the same line (labels are a bit lower)
    constexpr int sameLineTolerance = 12;
    /// Below this usable height the footer is one row and there is no heading
    constexpr unsigned lowScreenHeight = 420;
    /// The labels are left of their controls if the label column needs at most this part of the width
    constexpr float maxLabelColumnShare = 0.42f;

    bool isLabel(const Window& wnd) { return dynamic_cast<const ctrlText*>(&wnd) != nullptr; }

    int textWidth(const Window& wnd)
    {
        const auto* text = dynamic_cast<const ctrlBaseText*>(&wnd);
        if(!text || !text->getFont())
            return 0;
        return static_cast<int>(text->getFont()->getWidth(text->getText()));
    }

    /// Visible including all parents up to the page
    bool isShown(const Window& wnd, const Window& page)
    {
        for(const Window* cur = &wnd; cur && cur != &page; cur = cur->getParent())
        {
            if(!cur->isVisible())
                return false;
        }
        return true;
    }

    /// Place the control at pos (relative to the page) and give it the size
    void place(Window& wnd, const Window& page, const DrawPoint& pos, const Extent& size)
    {
        const DrawPoint parentOffset = wnd.getParent()->getDrawPos() - page.getDrawPos();
        wnd.setPos(pos - parentOffset);
        wnd.resize(size);
    }

    /// Widths of the controls of a line: proportional to their classic widths, filling the available width
    std::vector<int> shareWidth(const std::vector<int>& classicWidths, const int available)
    {
        std::vector<int> widths(classicWidths.size(), 1);
        const int gaps = static_cast<int>(classicWidths.size() - 1) * controlGap;
        const int total = std::max(1, std::accumulate(classicWidths.begin(), classicWidths.end(), 0));
        int used = 0;
        for(std::size_t i = 0; i < classicWidths.size(); ++i)
        {
            if(i + 1 == classicWidths.size())
                widths[i] = std::max(1, available - gaps - used);
            else
                widths[i] = std::max(1, (available - gaps) * classicWidths[i] / total);
            used += widths[i];
        }
        return widths;
    }

} // namespace

Window& OptionsPage::createBody(Window& menu, const unsigned panelId)
{
    menu_ = &menu;
    if(!isTouchDevice())
        return menu;
    panel_ = menu.addCtrl(
      std::make_unique<ScrollPanel>(&menu, panelId, DrawPoint(0, 0), Extent(100, 100), TextureColor::Green2));
    panel_->disableScaling();
    // The lines have sideMargin on both sides, with the inset the margin left and right is the same and holds the bar
    panel_->setSideInset(ScrollPanel::insetFor(sideMargin));
    return panel_->content();
}

Window& OptionsPage::body(Window& menu) const
{
    if(panel_)
        return panel_->content();
    return menu;
}

void OptionsPage::recordPages()
{
    // The classic positions decide which controls form a line. They are recorded once, before anything was moved.
    const std::function<void(Window&, Page&)> collect = [&collect](Window& wnd, Page& page) {
        for(Window* child : wnd.getCtrls<Window>())
        {
            if(dynamic_cast<ctrlGroup*>(child))
                collect(*child, page);
            else
                page.items.push_back(Item{child, child->getDrawPos() - page.group->getDrawPos(), child->getSize()});
        }
    };
    for(ctrlGroup* group : panel_->content().getCtrls<ctrlGroup>())
    {
        Page page{group, {}};
        collect(*group, page);
        std::stable_sort(page.items.begin(), page.items.end(),
                         [](const Item& lhs, const Item& rhs) { return lhs.classicPos.y < rhs.classicPos.y; });
        pages_.push_back(std::move(page));
    }
}

void OptionsPage::layout()
{
    if(!panel_ || !menu_)
        return;
    if(pages_.empty())
        recordPages();

    const Rect safe = getSafeArea();
    const int controlHeight = static_cast<int>(std::max(minControlHeight(), 22u));
    const unsigned safeWidth = safe.getSize().x;
    const unsigned safeHeight = safe.getSize().y;
    const auto columnWidth = static_cast<int>(std::min(maxColumnWidth, safeWidth));
    const int columnX = safe.left + static_cast<int>(safeWidth - static_cast<unsigned>(columnWidth)) / 2;
    const bool lowScreen = safeHeight < lowScreenHeight;

    // Heading
    int top = safe.top + topMargin;
    if(title_)
    {
        title_->setVisible(!lowScreen);
        if(!lowScreen)
        {
            title_->setPos(DrawPoint(columnX + columnWidth / 2, top));
            const auto* text = dynamic_cast<const ctrlBaseText*>(title_);
            top += static_cast<int>(text && text->getFont() ? text->getFont()->getHeight() : 0) + sectionGap;
        }
    }

    const Rect footerArea(DrawPoint(columnX, safe.top), Extent(static_cast<unsigned>(columnWidth), safeHeight));
    const auto layoutPages = [&](const bool mergeFooter, const int rowGap, const int sectionGroupGap) {
        const int footerY = layoutFooter(footerArea, footerRows_, mergeFooter).top;

        // The lines scroll between heading and footer. The scrollbar lies in the margin at the right edge of the
        // column.
        panel_->setPos(DrawPoint(columnX, top));
        panel_->resize(
          Extent(static_cast<unsigned>(columnWidth), static_cast<unsigned>(std::max(1, footerY - sectionGap - top))));
        const int lineWidth = std::max(1, static_cast<int>(panel_->contentWidth()) - 2 * sideMargin);

        unsigned activeContentHeight = 0;
        for(Page& page : pages_)
        {
            // Lines: labels and controls at the same classic height
            std::vector<std::vector<const Item*>> lines;
            std::vector<int> lineClassicTops;
            for(const Item& item : page.items)
            {
                if(!isShown(*item.wnd, *page.group))
                    continue;
                if(lines.empty() || item.classicPos.y > lineClassicTops.back() + sameLineTolerance)
                {
                    lines.emplace_back();
                    lineClassicTops.push_back(item.classicPos.y);
                }
                lines.back().push_back(&item);
            }

            // Labels left of the controls if the longest one leaves enough room, else above them
            int labelColumn = 0;
            for(const auto& line : lines)
            {
                for(const Item* item : line)
                {
                    if(isLabel(*item->wnd))
                        labelColumn = std::max(labelColumn, textWidth(*item->wnd) + controlGap);
                }
            }
            const bool labelsLeft =
              labelColumn <= static_cast<int>(static_cast<float>(lineWidth) * maxLabelColumnShare);

            int y = controlGap;
            for(std::size_t l = 0; l < lines.size(); ++l)
            {
                if(l > 0 && lineClassicTops[l] - lineClassicTops[l - 1] > classicGroupGap)
                    y += sectionGroupGap;

                const Item* label = nullptr;
                std::vector<const Item*> controls;
                for(const Item* item : lines[l])
                {
                    if(!label && isLabel(*item->wnd))
                        label = item;
                    else
                        controls.push_back(item);
                }
                std::stable_sort(controls.begin(), controls.end(), [](const Item* lhs, const Item* rhs) {
                    return lhs->classicPos.x < rhs->classicPos.x;
                });

                int controlsX = sideMargin;
                int controlsWidth = lineWidth;
                if(label)
                {
                    auto& text = static_cast<ctrlText&>(*label->wnd);
                    if(labelsLeft)
                    {
                        controlsX += labelColumn;
                        controlsWidth -= labelColumn;
                        const int labelHeight = static_cast<int>(text.getFont()->getHeight());
                        // The label is centred to the line, which is as high as the portrait button if there is one
                        int lineHeight = controlHeight;
                        for(const Item* item : controls)
                        {
                            if(const auto* button = dynamic_cast<const ctrlImageButton*>(item->wnd))
                                lineHeight =
                                  std::max(lineHeight, static_cast<int>(portraitButtonSide(button->getImage())));
                        }
                        text.setPos(DrawPoint(sideMargin, y + (lineHeight - labelHeight) / 2));
                    } else
                    {
                        text.setPos(DrawPoint(sideMargin, y));
                        text.setMaxWidth(static_cast<unsigned short>(lineWidth));
                        y += static_cast<int>(text.getFont()->getHeight()) + labelGap;
                    }
                }

                // A slider gets a line of its own if it shares it with other controls, so it is wide enough for
                // fingers. An image (the portrait) is a square at the end of the line.
                std::vector<std::vector<const Item*>> rowsOfControls(1);
                const Item* image = nullptr;
                for(const Item* item : controls)
                {
                    if(dynamic_cast<ctrlImageButton*>(item->wnd) && !image)
                        image = item;
                    else if(dynamic_cast<ctrlProgress*>(item->wnd) && controls.size() > 1)
                        rowsOfControls.push_back({item});
                    else
                        rowsOfControls.front().push_back(item);
                }
                if(rowsOfControls.front().empty() && !image)
                    rowsOfControls.erase(rowsOfControls.begin());

                // The portrait is drawn at its own size in a square button (shared with the game room page)
                const int imageSide =
                  image ? static_cast<int>(portraitButtonSide(static_cast<ctrlImageButton*>(image->wnd)->getImage())) :
                          0;
                for(std::size_t r = 0; r < rowsOfControls.size(); ++r)
                {
                    const auto& row = rowsOfControls[r];
                    int available = controlsWidth;
                    if(r == 0 && image)
                        available -= imageSide + controlGap;
                    // The other controls of the line with the image are centred beside it
                    const int rowTop =
                      (r == 0 && image && imageSide > controlHeight) ? y + (imageSide - controlHeight) / 2 : y;
                    std::vector<int> classicWidths;
                    for(const Item* item : row)
                        classicWidths.push_back(std::max(1, static_cast<int>(item->classicSize.x)));
                    const std::vector<int> widths = shareWidth(classicWidths, std::max(1, available));
                    int x = controlsX;
                    for(std::size_t i = 0; i < row.size(); ++i)
                    {
                        place(*row[i]->wnd, *page.group, DrawPoint(x, rowTop),
                              Extent(static_cast<unsigned>(widths[i]), static_cast<unsigned>(controlHeight)));
                        x += widths[i] + controlGap;
                    }
                    int rowHeight = controlHeight;
                    if(r == 0 && image)
                    {
                        place(*image->wnd, *page.group, DrawPoint(controlsX + controlsWidth - imageSide, y),
                              Extent(static_cast<unsigned>(imageSide), static_cast<unsigned>(imageSide)));
                        rowHeight = imageSide;
                    }
                    y += rowHeight + (r + 1 < rowsOfControls.size() ? controlGap : 0);
                }
                // A label without controls (beside it) still needs its line
                if(controls.empty() && labelsLeft)
                    y += controlHeight;
                y += (l + 1 < lines.size()) ? rowGap : controlGap;
            }

            if(page.group->isVisible())
            {
                activeContentHeight = static_cast<unsigned>(y);
                panel_->setContentHeight(activeContentHeight);
            }
        }
        return activeContentHeight <= panel_->getSize().y;
    };

    // Avoid scrolling when merging the footer into one row or slightly tighter spacing lets the whole page fit
    if(!layoutPages(lowScreen, lineGap, groupGap))
    {
        if(!lowScreen && layoutPages(true, lineGap, groupGap))
            return;
        if(!layoutPages(true, 6, 6))
            layoutPages(lowScreen, lineGap, groupGap);
    }
}

void OptionsPage::showPage()
{
    layout();
    if(panel_)
        panel_->scrollToTop();
}

void adaptOptionsMetrics(int& rowHeight, DrawPoint& optionRowsStartPosition, DrawPoint& tabButtonsStartPosition)
{
    if(!isTouchDevice())
        return;
    // Row height and positions on the options pages for fingers: rows are higher, the space above the first row is used
    rowHeight = 32;
    optionRowsStartPosition = DrawPoint(80, 38);
    tabButtonsStartPosition = DrawPoint(80, 532);
}

} // namespace touch
