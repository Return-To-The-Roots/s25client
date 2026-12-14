// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/MenuPage.h"
#include "touch/PageTools.h"
#include "touch/TableSort.h"
#include <optional>

class ctrlComboBox;
class dskSelectMap;

namespace touch {

/// Touch page of the map selection (dskSelectMap). On wide and high screens the categories are a column of buttons left
/// of the table. On narrow or low screens they are a dropdown above the table, which then gets the room (the rows of
/// the table are cards if it is too narrow for its columns). The dropdown does the same as the buttons: it chooses the
/// category of the option group. The title and the footer are fixed, the middle (categories, table, preview, texts)
/// scrolls if it does not fit. All category texts are shown in full.
class SelectMapPage : public MenuPage
{
public:
    explicit SelectMapPage(dskSelectMap& desktop);
    void layout(Desktop& desktop) override;

    /// The dropdown of the categories (nullptr without categories); for tests
    ctrlComboBox* categoryCombo() const { return combo_; }
    /// The dropdown and button that sort the table while it shows cards; for tests
    const TableSortBar& sortBar() const { return sort_; }
    TableSortBar& sortBar() { return sort_; }

private:
    /// Make the dropdown and the option group show the same category and pass a choice in the dropdown on
    void syncCategories();

    dskSelectMap& dsk_;
    PageBody body_;
    TableSortBar sort_;
    ctrlComboBox* combo_ = nullptr;
    /// Selection of the dropdown after the last call of syncCategories
    std::optional<unsigned> lastComboSelection_;
};

} // namespace touch
