// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlTable.h"
#include <optional>
#include <vector>

class Window;
class ctrlComboBox;

namespace touch {

class SortDirectionButton;

/// IDs of the dropdown and of the button of the sort bar that a page adds (free in the desktops and windows with
/// tables; the ids of the scroll panels of pages are 0xF0F0 and above)
constexpr unsigned sortComboId = 0xF0F4;
constexpr unsigned sortButtonId = 0xF0F5;

/// Sorting for a table that shows its rows as cards (no column headers to tap): a dropdown with the titles of the
/// columns and a button for the direction. Choosing a column sorts like a tap on its header (ascending); the button
/// reverses the direction. Only existing titles are used: the dropdown has no label of its own. The sort stays when
/// the table is filled again (a table that is cleared loses its order, the bar applies it again) and when rows are
/// added.
class TableSortBar
{
public:
    /// Create the dropdown and the button as controls of `owner` (the ids must be free). They sort `table`, which must
    /// live as long as the bar. Columns without a title or without a width are not offered.
    void create(Window& owner, ctrlTable& table, unsigned comboId, unsigned buttonId);

    /// Call once per frame (from the layout): apply a choice in the dropdown, keep the order after the table was
    /// filled again and show the order of the table in both controls
    void sync();

    /// Width the dropdown needs so that every title is shown whole
    unsigned minComboWidth() const;
    /// Width of the whole row (dropdown and button) for a row of this height so that every title is shown whole
    unsigned minRowWidth(unsigned height) const;
    /// Put the dropdown and the button in a row at (x, y) that is `width` wide and `height` high: the button is
    /// square at the right end
    void placeRow(int x, int y, unsigned width, unsigned height);
    /// Show or hide both controls of the sort bar
    void setVisible(bool visible);

    /// Dropdown listing the sortable columns
    ctrlComboBox* combo() const { return combo_; }
    /// Button reversing the sort direction
    SortDirectionButton* button() const { return button_; }
    /// Column of the table that is sorted by (-1 for none)
    int sortedColumn() const { return column_ ? static_cast<int>(*column_) : -1; }
    /// Ids of the controls, for a page that adopts them into its panel
    unsigned comboId() const { return comboId_; }
    unsigned buttonId() const { return buttonId_; }

private:
    void apply();
    void toggleDirection();

    ctrlTable* table_ = nullptr;
    ctrlComboBox* combo_ = nullptr;
    SortDirectionButton* button_ = nullptr;
    unsigned comboId_ = 0;
    unsigned buttonId_ = 0;
    /// Column of the table for every item of the dropdown
    std::vector<unsigned> columns_;
    /// What the bar sorts by (nothing as long as nobody chose)
    std::optional<unsigned> column_;
    TableSortDir dir_ = TableSortDir::Ascending;
    /// Selection of the dropdown after the last Sync
    std::optional<unsigned> lastSelection_;
    /// Number of rows when the order was applied last
    unsigned lastRows_ = 0;
};

/// ID of the holder that AddSortBar adds
constexpr unsigned sortHolderId = 0xF0F6;
/// Add a sort bar for the table to the window `owner` (with the ids sortComboId, sortButtonId and sortHolderId, which
/// must be free). The returned bar lives as long as the owner.
TableSortBar& addSortBar(Window& owner, ctrlTable& table);
/// The sort bar that AddSortBar added to the owner, nullptr without one
TableSortBar* findSortBar(Window& owner);

} // namespace touch
