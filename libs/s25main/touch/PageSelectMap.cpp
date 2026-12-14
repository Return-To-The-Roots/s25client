// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/PageSelectMap.h"
#include "Loader.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlPreviewMinimap.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskSelectMap.h"
#include "ogl/glFont.h"
#include "touch/ScrollPanel.h"
#include "touch/Scroller.h"
#include "touch/TableSort.h"
#include "touch/TouchLayout.h"
#include <algorithm>
#include <array>
#include <mygettext/mygettext.h>

namespace touch {

namespace {
    // IDs of dskSelectMap (dskSelectMap.cpp)
    constexpr unsigned idTable = 1;
    constexpr unsigned idTitle = 2;
    constexpr unsigned idBack = 3;
    constexpr unsigned idLoad = 4;
    constexpr unsigned idContinue = 5;
    constexpr unsigned idRandom = 6;
    constexpr unsigned idGenerator = 7;
    constexpr unsigned idCategories = 10;
    constexpr unsigned idPreview = 11;
    constexpr unsigned idMapName = 12;
    constexpr unsigned idMapFile = 13;
    constexpr unsigned numCategories = 9;
    /// ID of the dropdown of the categories that the page adds (free in dskSelectMap, above the ids of the panels)
    constexpr unsigned idCategoryCombo = 0xF0F3;

    /// From this width of the content on the categories are a column of buttons left of the table (if they fit into the
    /// height as one column)
    constexpr int wideBodyWidth = 760;
    /// Distance between two category buttons
    constexpr int categoryGap = 6;
    /// Narrowest category button
    constexpr int minCategoryWidth = 120;
    /// The table shows at least this many rows
    constexpr unsigned minTableRows = 5;
    /// ... and on a low screen (landscape phone) this many
    constexpr unsigned lowScreenMinTableRows = 3;
    /// Side of the preview of the map (as in the design)
    constexpr int previewSide = 140;
    /// Side of the preview below the table on a narrow screen (small, the table needs the room)
    constexpr int narrowPreviewSide = 96;
    /// From this width of the content on (without the margins) the preview is right of the table and the dropdown,
    /// else below them
    constexpr int sideBySideMinWidth = 560;
    /// The texts are next to the preview if they get at least this width, else below it
    constexpr int minTextWidth = 160;
    /// Distance between the two lines of text of the map
    constexpr int textLineGap = 4;
    /// A footer row is at most this wide (as in PageTools.cpp)
    constexpr int footerMaxWidth = 760;
    /// Maximum height of the list of the dropdown (the page puts it on the screen)
    constexpr unsigned short categoryListHeight = 200;
    /// A map is shown as a card: its name, below it the number of players ("3 Player" says it already), the size, the
    /// type and the author (columns of dskSelectMap)
    const CardColumns mapCards{0, {2, 4, 3, 1}, 56.f, {2}};
    /// On a low screen the rows are as high as a finger needs at least, so the table keeps its rows
    constexpr float compactRowHeightPt = 46.f;

    /// The row(s) above the table: the dropdown of the categories and the sort bar (only for cards, which have no
    /// header to tap). Rectangles are in the coordinates of the content of the page.
    struct HeadPlan
    {
        Rect category{0, 0, 0u, 0u};
        Rect sort{0, 0, 0u, 0u};
        bool showSort = false;
        int height = 0;
    };

    /// Both in one row if the category with its whole text and the titles of the sort bar fit, else in two rows
    HeadPlan planHead(const int x, const int width, const int h, const ctrlComboBox* categories,
                      const TableSortBar& sort, const bool withCategories, const bool asCards)
    {
        HeadPlan plan;
        plan.height = h;
        plan.showSort = asCards;
        const unsigned w = static_cast<unsigned>(std::max(1, width));
        const unsigned rowHeight = static_cast<unsigned>(h);
        if(!withCategories)
        {
            plan.sort = Rect(x, 0, w, rowHeight);
            return plan;
        }
        if(!asCards)
        {
            plan.category = Rect(x, 0, w, rowHeight);
            return plan;
        }
        unsigned categoryNeed = 0;
        for(unsigned i = 0; categories && i < categories->getNumItems(); ++i)
            categoryNeed = std::max(categoryNeed, textWidth(*NormalFont, categories->getText(i)));
        // The text and the arrow button of the box
        categoryNeed += 8 + rowHeight;
        const unsigned sortNeed = sort.minRowWidth(rowHeight);
        if(w >= categoryNeed + pageGap + sortNeed)
        {
            plan.category = Rect(x, 0, w - pageGap - sortNeed, rowHeight);
            plan.sort = Rect(x + static_cast<int>(w - sortNeed), 0, sortNeed, rowHeight);
        } else
        {
            // Two rows: every one as wide as the table
            plan.category = Rect(x, 0, w, rowHeight);
            plan.sort = Rect(x, h + pageGap, w, rowHeight);
            plan.height = 2 * h + pageGap;
        }
        return plan;
    }

    void setPos(Window& wnd, const DrawPoint& pos)
    {
        if(wnd.getPos() != pos)
            wnd.setPos(pos);
    }

    /// Show the text only if it fits the width as a whole (a text that is cut is useless)
    void placeText(ctrlText& text, const DrawPoint& pos, const int width, const bool onlyWhole)
    {
        setPos(text, pos);
        const int needed = text.getFont() ? static_cast<int>(text.getFont()->getWidth(text.getText())) : 0;
        text.setVisible(!onlyWhole || needed <= width);
        text.setMaxWidth(static_cast<unsigned short>(std::clamp(width, 1, 65535)));
    }
} // namespace

SelectMapPage::SelectMapPage(dskSelectMap& desktop) : dsk_(desktop)
{
    // The dropdown has the texts of the category buttons and is created before the panel takes it over
    if(auto* group = desktop.getCtrl<ctrlOptionGroup>(idCategories))
    {
        combo_ = desktop.addComboBox(idCategoryCombo, DrawPoint(0, 0), Extent(100, 22), TextureColor::Grey, NormalFont,
                                     categoryListHeight);
        for(unsigned i = 0; i < numCategories; ++i)
        {
            if(const auto* button = group->getCtrl<ctrlTextButton>(i))
                combo_->addItem(button->getText());
        }
        combo_->setSelection(group->getSelection());
        lastComboSelection_ = combo_->getSelection();
    }
    std::vector<unsigned> adopted{idCategories, idTable, idPreview, idMapName, idMapFile, idCategoryCombo};
    // The rows of the table are cards on a narrow screen and have no header to tap: a dropdown sorts them instead
    if(auto* table = desktop.getCtrl<ctrlTable>(idTable))
    {
        sort_.create(desktop, *table, sortComboId, sortButtonId);
        adopted.push_back(sortComboId);
        adopted.push_back(sortButtonId);
    }
    body_.create(desktop, pageBodyId, adopted);
    // "..." does not say what the button does, the full text fits here
    if(auto* generator = desktop.getCtrl<ctrlTextButton>(idGenerator))
        generator->setText(_("Map Generator"));
}

void SelectMapPage::syncCategories()
{
    auto* group = dsk_.getCtrl<ctrlOptionGroup>(idCategories);
    if(!group || !combo_)
        return;
    const std::optional<unsigned> chosen = combo_->getSelection();
    if(chosen && chosen != lastComboSelection_)
    {
        // Chosen in the dropdown: the same as pressing the button of the category
        group->setSelection(*chosen, true);
    } else if(!chosen || *chosen != group->getSelection())
        combo_->setSelection(group->getSelection());
    lastComboSelection_ = combo_->getSelection();
}

void SelectMapPage::layout(Desktop&)
{
    syncCategories();
    sort_.sync();

    const Rect safe = getSafeArea();
    const int safeWidth = static_cast<int>(safe.getSize().x);
    const int h = static_cast<int>(pageControlHeight());
    const int lineHeight = static_cast<int>(NormalFont->getHeight());

    // Title
    int headerBottom = safe.top + pageTopMargin;
    if(auto* title = dsk_.getCtrl<ctrlText>(idTitle))
    {
        const bool show = safe.getSize().y >= lowPageHeight;
        title->setVisible(show);
        if(show)
        {
            setPos(*title, DrawPoint(safe.left + safeWidth / 2, headerBottom));
            headerBottom += static_cast<int>(LargeFont->getHeight()) + pageGap;
        }
    }

    // Footer: "Back" left and "Continue" right in one row if everything fits, else the buttons that do something to
    // the map above and the navigation below
    const std::vector<Window*> oneRow = ctrls(dsk_, {idBack, idLoad, idRandom, idGenerator, idContinue});
    // The footer has the same left and right edge as the content of the scrolling middle (which lies inside the margin
    // of the scroll bar), so dropdowns, table, preview and buttons are flush
    const unsigned inset = ScrollPanel::insetFor(pageMargin);
    const Rect footerArea(safe.left + static_cast<int>(inset), safe.top, safe.getSize().x - 2 * inset,
                          safe.getSize().y);
    const int available =
      std::max(1, std::min(static_cast<int>(footerArea.getSize().x) - 2 * pageMargin, footerMaxWidth));
    const FooterResult footer =
      footerRowFits(oneRow, available) ?
        layoutFooter(footerArea, {oneRow}, false) :
        layoutFooter(footerArea, {ctrls(dsk_, {idLoad, idRandom, idGenerator}), ctrls(dsk_, {idBack, idContinue})},
                     false);

    // The middle between the title and the footer
    const int bodyHeight = std::max(1, footer.top - pageGap - headerBottom);
    body_.setBounds(Rect(safe.left, headerBottom, safe.getSize().x, static_cast<unsigned>(bodyHeight)));
    const int width = static_cast<int>(body_.width());

    // Category buttons: all texts in full
    std::array<ctrlTextButton*, numCategories> categories{};
    auto* group = dsk_.getCtrl<ctrlOptionGroup>(idCategories);
    int categoryWidth = minCategoryWidth;
    for(unsigned i = 0; i < numCategories; ++i)
    {
        categories[i] = group ? group->getCtrl<ctrlTextButton>(i) : nullptr;
        if(categories[i])
            categoryWidth = std::max(categoryWidth, static_cast<int>(buttonTextWidth(*categories[i])));
    }
    auto* table = dsk_.getCtrl<ctrlTable>(idTable);
    // A table that is too narrow for its columns shows cards; this also gives the height it needs at least
    CardColumns cards = mapCards;
    const bool lowScreen = safe.getSize().y < lowPageHeight;
    if(lowScreen)
        cards.rowHeightPt = compactRowHeightPt;
    // A low screen cannot show five rows without making the page scroll as well as the table
    const unsigned minRows = lowScreen ? lowScreenMinTableRows : minTableRows;
    const auto prepareTable = [table, &cards, minRows](const int tableWidth) {
        return table ? touch::prepareTable(*table, tableWidth < cardRowsBelowWidth, cards, minRows) : 0;
    };

    int tableX, tableY = 0, tableWidth, tableHeight;
    int previewX, previewY, side, textX, textY, textWidth;
    bool nameOnlyWhole = false;
    int contentBottom;
    std::vector<Rect> cells;
    HeadPlan head;
    // Buttons as a column on a wide screen with the height for all of them, else a dropdown
    const bool wide = width >= wideBodyWidth && static_cast<int>(numCategories) * (h + categoryGap) <= bodyHeight;
    if(wide)
    {
        // Categories as a column left of the table, the preview below the table
        cells = grid(Rect(pageMargin, 0, static_cast<unsigned>(categoryWidth), 0), numCategories, 1,
                     static_cast<unsigned>(h), categoryGap);
        tableX = pageMargin + categoryWidth + 2 * pageGap;
        tableWidth = std::max(1, width - tableX - pageMargin);
        side = previewSide;
        // Cards have no header to sort by: the sort bar is above the table
        head = planHead(tableX, tableWidth, h, combo_, sort_, false, tableWidth < cardRowsBelowWidth);
        tableY = head.showSort ? head.height + pageGap : 0;
        tableHeight = std::max(prepareTable(tableWidth), bodyHeight - tableY - 2 * pageGap - side);
        previewX = tableX;
        previewY = tableY + tableHeight + pageGap;
        textX = previewX + side + pageGap;
        textWidth = std::max(1, tableX + tableWidth - textX);
        textY = previewY + (side - (2 * lineHeight + textLineGap)) / 2;
        contentBottom = std::max(cells.back().bottom, previewY + side);
    } else
    {
        // Categories as a dropdown above the table, which gets all the room that is left
        const int contentWidth = std::max(1, width - 2 * pageMargin);
        const int textsHeight = 2 * lineHeight + textLineGap;
        tableX = pageMargin;
        if(contentWidth >= sideBySideMinWidth)
        {
            // Dropdown and table left, the preview with its texts right of them
            side = previewSide;
            tableWidth = contentWidth - side - pageGap;
            head = planHead(pageMargin, tableWidth, h, combo_, sort_, true, tableWidth < cardRowsBelowWidth);
            tableY = head.height + pageGap;
            // The content ends a gap below the table, so it does not scroll when the table gets all the room
            tableHeight = std::max(prepareTable(tableWidth), bodyHeight - tableY - pageGap);
            previewX = pageMargin + tableWidth + pageGap;
            previewY = 0;
            textX = previewX;
            textWidth = side;
            textY = previewY + side + pageGap;
            nameOnlyWhole = true;
            contentBottom = std::max(tableY + tableHeight, textY + textsHeight);
        } else
        {
            // The table over the whole width, the small preview below it
            tableWidth = contentWidth;
            head = planHead(pageMargin, contentWidth, h, combo_, sort_, true, tableWidth < cardRowsBelowWidth);
            tableY = head.height + pageGap;
            side = std::min(narrowPreviewSide, contentWidth);
            textX = pageMargin + side + pageGap;
            textWidth = std::max(1, width - pageMargin - textX);
            const bool textBeside = textWidth >= minTextWidth;
            const int previewBlock = textBeside ? side : side + pageGap + textsHeight;
            tableHeight = std::max(prepareTable(tableWidth), bodyHeight - tableY - 2 * pageGap - previewBlock);
            previewX = pageMargin;
            previewY = tableY + tableHeight + pageGap;
            if(textBeside)
                textY = previewY + (side - textsHeight) / 2;
            else
            {
                textX = pageMargin;
                textWidth = contentWidth;
                textY = previewY + side + pageGap;
            }
            contentBottom = previewY + previewBlock;
        }
    }

    // Apply: the group stays at the origin of the content, its buttons carry the positions; without room for the
    // column the group is hidden and the dropdown takes its place
    if(group)
    {
        group->setVisible(wide);
        if(wide)
        {
            for(unsigned i = 0; i < numCategories; ++i)
            {
                if(categories[i])
                    place(*categories[i], cells[i].getOrigin(), cells[i].getSize());
            }
            place(*group, DrawPoint(0, 0),
                  Extent(static_cast<unsigned>(cells.back().right), static_cast<unsigned>(cells.back().bottom)));
        }
    }
    if(combo_)
    {
        combo_->setVisible(!wide);
        if(!wide)
            place(*combo_, head.category.getOrigin(), head.category.getSize());
    }
    if(sort_.combo())
    {
        sort_.setVisible(head.showSort);
        if(head.showSort)
            sort_.placeRow(head.sort.left, head.sort.top, head.sort.getSize().x, head.sort.getSize().y);
    }
    if(table)
    {
        place(*table, DrawPoint(tableX, tableY),
              Extent(static_cast<unsigned>(tableWidth), static_cast<unsigned>(tableHeight)));
    }
    if(auto* preview = dsk_.getCtrl<ctrlPreviewMinimap>(idPreview))
    {
        place(*preview, DrawPoint(previewX, previewY),
              Extent(static_cast<unsigned>(side), static_cast<unsigned>(side)));
    }
    // The path is only shown if it fits whole, the name is cut at the border (or hidden next to a narrow preview)
    if(auto* name = dsk_.getCtrl<ctrlText>(idMapName))
        placeText(*name, DrawPoint(textX, textY), textWidth, nameOnlyWhole);
    if(auto* file = dsk_.getCtrl<ctrlText>(idMapFile))
        placeText(*file, DrawPoint(textX, textY + lineHeight + textLineGap), textWidth, true);

    body_.setContentHeight(static_cast<unsigned>(std::max(1, contentBottom + pageGap)));
}

} // namespace touch
