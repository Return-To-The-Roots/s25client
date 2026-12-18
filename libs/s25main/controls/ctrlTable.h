// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "touch/Scroller.h"
#include "touch/TableCards.h"
#include "gameTypes/TextureColor.h"
#include <optional>
#include <string>
#include <vector>

struct MouseCoords;
class glFont;
struct KeyEvent;

enum class TableSortType
{
    String,
    MapSize,
    Number,
    Date,
    Time,
    Default
};
enum class TableSortDir
{
    Ascending,
    Descending
};

struct TableColumn
{
    std::string title;
    /// Column width in relation to other cells
    unsigned short width;
    TableSortType sortType;
};
class ctrlTable : public Window
{
public:
    using Column = TableColumn;
    using SortType = TableSortType;
    using Columns = std::vector<Column>;

    ctrlTable(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
              const glFont* font, Columns columns);

    void resize(const Extent& newSize) override;
    /// löscht alle Items.
    void deleteAllItems();
    /// fügt eine Zeile hinzu.
    void addRow(std::vector<std::string> row);
    void removeRow(unsigned rowIdx);
    /// liefert den Wert eines Feldes.
    const std::string& getItemText(unsigned short row, unsigned short column) const;
    /// sortiert die Zeilen.
    void sortRows(unsigned column, TableSortDir sortDir);
    int getSortColumn() const { return sortColumn_; }
    TableSortDir getSortDirection() const { return sortDir_; }
    unsigned short getNumRows() const { return static_cast<unsigned short>(rows_.size()); }
    unsigned short getNumColumns() const { return static_cast<unsigned short>(columns_.size()); }
    const std::optional<unsigned>& getSelection() const { return selection_; }
    void setSelection(const std::optional<unsigned>& selection);
    /// Touch UI: show the rows as cards (a heading and small detail lines with labels) without column headers, or the
    /// classic table again for nullopt. Selection, scrolling and the order of the rows are not affected.
    void setCardColumns(const std::optional<touch::CardColumns>& cards);
    const std::optional<touch::CardColumns>& getCardColumns() const { return cards_; }
    /// A column (title, width, sort type), e.g. for the sort dropdown of the cards
    const Column& getColumn(unsigned idx) const { return columns_[idx]; }
    /// The texts of the card of a row as they are drawn now
    touch::CardText getCardText(unsigned row) const;
    /// Width in which the lines of a card are drawn
    unsigned getCardTextWidth() const;

    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgRightDown(const MouseCoords& mc) override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgWheelUp(const MouseCoords& mc) override;
    bool msgWheelDown(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    void msgButtonClick(unsigned ctrl_id) override;
    void msgScrollShow(unsigned ctrl_id, bool visible) override;
    bool msgKeyDown(const KeyEvent& ke) override;

protected:
    void drawImpl() override;

    /// Setzt die Breite und Position der Buttons ohne Scrolleiste
    void resetButtonWidths();
    std::optional<unsigned> getSelectionFromMouse(const MouseCoords& mc) const;
    /// Select the row at the mouse position and notify the parent
    void selectFromMouse(const MouseCoords& mc);
    /// Get the area of the content (table itself w/o header)
    Rect getContentDrawArea() const;
    /// Get the full area (element less spacing)
    Rect getFullDrawArea() const;

private:
    TextureColor tc;
    const glFont* font;
    unsigned getRowHeight() const;

    unsigned short header_height;
    unsigned short line_count;
    Columns columns_;

    /// Selected row.
    std::optional<unsigned> selection_;
    /// Column to sort by. -1 for none
    int sortColumn_;
    TableSortDir sortDir_;
    touch::Scroller touchScroller_;
    /// Set while the rows are shown as cards. The header is gone then (header_height is 0).
    std::optional<touch::CardColumns> cards_;
    void drawCard(const DrawPoint& pos, unsigned row, bool selected) const;

    struct Row
    {
        std::vector<std::string> columns;
    };
    std::vector<Row> rows_;
};
