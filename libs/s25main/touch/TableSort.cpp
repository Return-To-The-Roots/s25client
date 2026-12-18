// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/TableSort.h"
#include "Loader.h"
#include "controls/ctrlComboBox.h"
#include "driver/MouseCoords.h"
#include "ogl/glFont.h"
#include "touch/PageTools.h"
#include "touch/SortBarHolder.h"
#include "touch/SortDirectionButton.h"
#include <algorithm>

namespace touch {

namespace {
    /// Gap between the dropdown and the direction button
    constexpr int sortGap = 4;
    /// Space of the text in the dropdown around it and for its arrow button (the button is as wide as the box is high)
    constexpr unsigned comboTextPadding = 8;
    /// Longest list of the dropdown
    constexpr unsigned short sortListHeight = 200;
} // namespace

SortDirectionButton::SortDirectionButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size,
                                         const TextureColor tc)
    : ctrlButton(parent, id, pos, size, tc, "")
{}

bool SortDirectionButton::msgLeftUp(const MouseCoords& mc)
{
    const bool clicked = state == ButtonState::Pressed && isEnabled && isMouseOver(mc);
    const bool handled = ctrlButton::msgLeftUp(mc);
    if(clicked && onClick)
        onClick();
    return handled;
}

void SortDirectionButton::drawContent() const
{
    // A triangle of rows of rectangles, its tip up for ascending (the smallest first) and down for descending
    const bool pressed = state == ButtonState::Pressed;
    const Extent size = getSize();
    const int height = std::max(3, static_cast<int>(std::min(size.x, size.y)) / 4);
    const int base = 2 * height - 1;
    const unsigned color = isEnabled ? COLOR_YELLOW : 0xFF818993;
    const DrawPoint center = getDrawPos() + DrawPoint(static_cast<int>(size.x) / 2, static_cast<int>(size.y) / 2)
                             + (pressed ? DrawPoint(1, 1) : DrawPoint(0, 0));
    for(int row = 0; row < height; ++row)
    {
        const int width = dir_ == TableSortDir::Ascending ? 2 * row + 1 : base - 2 * row;
        const DrawPoint topLeft(center.x - width / 2, center.y - height / 2 + row);
        drawRectangle(Rect(topLeft, static_cast<unsigned>(width), 1u), color);
    }
}

void TableSortBar::create(Window& owner, ctrlTable& table, const unsigned comboId, const unsigned buttonId)
{
    table_ = &table;
    comboId_ = comboId;
    buttonId_ = buttonId;
    combo_ =
      owner.addComboBox(comboId, DrawPoint(0, 0), Extent(100, 22), TextureColor::Grey, NormalFont, sortListHeight);
    for(unsigned c = 0; c < table.getNumColumns(); ++c)
    {
        const TableColumn& column = table.getColumn(c);
        if(column.title.empty() || column.width == 0)
            continue;
        combo_->addItem(column.title);
        columns_.push_back(c);
    }
    button_ = owner.addCtrl(
      std::make_unique<SortDirectionButton>(&owner, buttonId, DrawPoint(0, 0), Extent(22, 22), TextureColor::Grey));
    button_->onClick = [this] { toggleDirection(); };
    lastRows_ = table.getNumRows();
}

unsigned TableSortBar::minComboWidth() const
{
    unsigned widest = 0;
    for(const unsigned c : columns_)
        widest = std::max(widest, textWidth(*NormalFont, table_->getColumn(c).title));
    return widest + comboTextPadding;
}

unsigned TableSortBar::minRowWidth(const unsigned height) const
{
    // The arrow button of the dropdown is as wide as the box is high, the direction button is square
    return minComboWidth() + height + sortGap + height;
}

void TableSortBar::placeRow(const int x, const int y, const unsigned width, const unsigned height)
{
    const unsigned buttonSide = height;
    const unsigned comboWidth = width > buttonSide + sortGap ? width - buttonSide - sortGap : 1;
    // The arrow button of the dropdown is as wide as the box is high and takes room from the text
    place(*combo_, DrawPoint(x, y), Extent(comboWidth, height));
    place(*button_, DrawPoint(x + static_cast<int>(width - buttonSide), y), Extent(buttonSide, height));
}

void TableSortBar::setVisible(const bool visible)
{
    combo_->setVisible(visible);
    button_->setVisible(visible);
}

void TableSortBar::apply()
{
    if(!column_)
        return;
    table_->sortRows(*column_, dir_);
    lastRows_ = table_->getNumRows();
    // Like the tap on a header: the parent shows the row that is now at the selected place
    table_->setSelection(table_->getSelection());
}

void TableSortBar::toggleDirection()
{
    if(!column_)
        return;
    dir_ = dir_ == TableSortDir::Ascending ? TableSortDir::Descending : TableSortDir::Ascending;
    apply();
    sync();
}

SortBarHolder::SortBarHolder(Window& owner, const unsigned id, ctrlTable& table)
    : Window(&owner, id, DrawPoint(0, 0), Extent(0, 0))
{
    bar_.create(owner, table, sortComboId, sortButtonId);
    // Hidden until the page lays it out (a table with headers does not need it)
    bar_.setVisible(false);
}

TableSortBar& addSortBar(Window& owner, ctrlTable& table)
{
    return owner.addCtrl(std::make_unique<SortBarHolder>(owner, sortHolderId, table))->bar();
}

TableSortBar* findSortBar(Window& owner)
{
    auto* holder = owner.getCtrl<SortBarHolder>(sortHolderId);
    return holder ? &holder->bar() : nullptr;
}

void TableSortBar::sync()
{
    if(!table_ || !combo_)
        return;
    const std::optional<unsigned> chosen = combo_->getSelection();
    if(chosen && chosen != lastSelection_ && *chosen < columns_.size())
    {
        // Chosen in the dropdown: the same as a tap on the header of the column
        column_ = columns_[*chosen];
        dir_ = TableSortDir::Ascending;
        apply();
    } else if(table_->getSortColumn() >= 0
              && std::find(columns_.begin(), columns_.end(), static_cast<unsigned>(table_->getSortColumn()))
                   != columns_.end()
              && (!column_ || static_cast<int>(*column_) != table_->getSortColumn()
                  || dir_ != table_->getSortDirection()))
    {
        // The table was sorted by its header (the screen was wide before) or by its desktop
        column_ = static_cast<unsigned>(table_->getSortColumn());
        dir_ = table_->getSortDirection();
    } else if(column_ && (static_cast<int>(*column_) != table_->getSortColumn() || table_->getNumRows() != lastRows_))
    {
        // The table was filled again (or its desktop sorted it by a column that is not offered) or got rows: sort them
        apply();
    }

    // Show what is sorted
    if(column_)
    {
        const auto it = std::find(columns_.begin(), columns_.end(), *column_);
        if(it != columns_.end() && combo_->getSelection() != static_cast<unsigned>(it - columns_.begin()))
            combo_->setSelection(static_cast<unsigned>(it - columns_.begin()));
    }
    lastSelection_ = combo_->getSelection();
    button_->setDirection(dir_);
    button_->setEnabled(column_.has_value());
}

} // namespace touch
