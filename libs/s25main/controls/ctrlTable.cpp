// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ctrlTable.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "ctrlButton.h"
#include "ctrlScrollBar.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "helpers/containerUtils.h"
#include "helpers/mathFuncs.h"
#include "ogl/glFont.h"
#include "touch/TouchUi.h"
#include "s25util/StringConversion.h"
#include "s25util/strAlgos.h"
#include <algorithm>
#include <numeric>
#include <sstream>

/// Return <0 for a < b; >0 for a>b and 0 for a==b
static int compare(const std::string& a, const std::string& b, ctrlTable::SortType sortType)
{
    using SRT = ctrlTable::SortType;
    switch(sortType)
    {
        case SRT::Default:
        case SRT::String: return a.compare(b); break;
        case SRT::MapSize:
        {
            // Nach Mapgrößen-String sortieren: ZahlxZahl
            s25util::ClassicImbuedStream<std::istringstream> ss_a(a);
            s25util::ClassicImbuedStream<std::istringstream> ss_b(b);
            char x;
            int x_a, yA, x_b, yB;
            ss_a >> x_a >> x >> yA;
            ss_b >> x_b >> x >> yB;
            RTTR_Assert(ss_a);
            RTTR_Assert(ss_b);
            const int result = x_a * yA - x_b * yB;
            // In case of same number of nodes sort by first value
            return (result == 0) ? x_a - x_b : result;
        }
        break;
        case SRT::Number:
        {
            s25util::ClassicImbuedStream<std::istringstream> ss_a(a);
            s25util::ClassicImbuedStream<std::istringstream> ss_b(b);
            int numA, numB;
            ss_a >> numA;
            ss_b >> numB;
            RTTR_Assert(ss_a);
            RTTR_Assert(ss_b);
            return numA - numB;
        }
        break;
        case SRT::Date:
        {
            // Nach Datum im Format dd.mm.yyyy - hh:mm sortieren
            s25util::ClassicImbuedStream<std::istringstream> ss_a(a);
            s25util::ClassicImbuedStream<std::istringstream> ss_b(b);
            int dA, d_b, mA, m_b, yA, yB;
            char c;

            // "dd.mm.yyyy"
            ss_a >> dA >> c >> mA >> c >> yA;
            ss_b >> d_b >> c >> m_b >> c >> yB;

            RTTR_Assert(ss_a);
            RTTR_Assert(ss_b);
            if(yA != yB)
                return yA - yB;

            if(mA != m_b)
                return mA - m_b;

            if(dA != d_b)
                return dA - d_b;

            // " - "
            ss_a >> c;
            ss_b >> c;

            int hA, h_b, minA, minB;

            // "hh:mm"
            ss_a >> hA >> c >> minA;
            ss_b >> h_b >> c >> minB;

            RTTR_Assert(ss_a);
            RTTR_Assert(ss_b);
            if(hA != h_b)
                return hA - h_b;
            return minA - minB;
        }
        case SRT::Time:
        {
            // Sort by time with format h:mm:ss or mm:ss
            s25util::ClassicImbuedStream<std::istringstream> ss_a(a);
            s25util::ClassicImbuedStream<std::istringstream> ss_b(b);

            int secondsA = 0;
            int secondsB = 0;
            char c;

            // "h:mm:ss" or "mm:ss"
            int tmp;
            while(ss_a >> tmp)
            {
                secondsA *= 60;
                secondsA += tmp;
                ss_a >> c;
            }
            while(ss_b >> tmp)
            {
                secondsB *= 60;
                secondsB += tmp;
                ss_b >> c;
            }

            return secondsA - secondsB;
        }
        break;
    }
    return 0;
}

ctrlTable::ctrlTable(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                     const glFont* font, Columns columns)
    : Window(parent, id, pos, elMax(size, Extent(20, 30))), tc(tc), font(font), columns_(std::move(columns)),
      selection_(-1), sortColumn_(-1), sortDir_(TableSortDir::Ascending)
{
    // We use unsigned short when handling the column count
    if(columns_.size() > std::numeric_limits<unsigned short>::max())
        throw std::range_error("Maximum amount of columns exceeded");

    header_height = font->getHeight() + 10;
    line_count = (getSize().y - header_height - 2) / getRowHeight();

    // Scrollbar hinzufügen
    addScrollBar(0, DrawPoint(getSize().x - 20, 0), Extent(20, getSize().y), 20, tc, line_count);

    for(unsigned i = 0; i < columns_.size(); ++i)
    {
        addTextButton(i + 1, DrawPoint(0, 0), Extent(0, header_height), tc, columns_[i].title, font);
    }

    resetButtonWidths();
}

unsigned ctrlTable::getRowHeight() const
{
    if constexpr(touch::enabled)
    {
        if(cards_)
            return touch::cardRowHeight(*cards_, *font, *SmallFont);
    }
    return touch::rowHeight(font->getHeight());
}

void ctrlTable::setCardColumns([[maybe_unused]] const std::optional<touch::CardColumns>& cards)
{
    if constexpr(touch::enabled)
    {
        if(cards == cards_)
            return;
        cards_ = cards;
        header_height = cards_ ? 0 : font->getHeight() + 10;
        for(unsigned i = 1; i <= columns_.size(); ++i)
            getCtrl<ctrlButton>(i)->setVisible(!cards_);
        resize(getSize());
    }
}

unsigned ctrlTable::getCardTextWidth() const
{
    const unsigned rowsWidth = getSize().x - 4 - (getCtrl<ctrlScrollBar>(0)->isVisible() ? 24 : 0);
    return rowsWidth > 2 * touch::cardPadding ? rowsWidth - 2 * touch::cardPadding : 1;
}

touch::CardText ctrlTable::getCardText(const unsigned row) const
{
    RTTR_Assert(cards_ && row < rows_.size());
    std::vector<touch::CardDetail> details;
    for(const unsigned c : cards_->details)
    {
        if(c < columns_.size())
        {
            const auto& unlabeled = cards_->unlabeled;
            const bool labeled = std::find(unlabeled.begin(), unlabeled.end(), c) == unlabeled.end();
            details.push_back({labeled ? columns_[c].title : std::string(), rows_[row].columns[c]});
        }
    }
    const std::string heading = cards_->heading < columns_.size() ? rows_[row].columns[cards_->heading] : "";
    return touch::makeCardText(*font, *SmallFont, heading, details, getCardTextWidth());
}

void ctrlTable::drawCard(const DrawPoint& pos, const unsigned row, const bool selected) const
{
    const touch::CardText text = getCardText(row);
    const unsigned numDetails = text.details.size();
    const unsigned detailHeight = text.detailFont->getHeight();
    unsigned blockHeight = text.headingFont->getHeight();
    if(numDetails)
        blockHeight += touch::cardLineGap + numDetails * detailHeight + (numDetails - 1) * touch::cardLineGap;
    const unsigned rowHeight = getRowHeight();
    const unsigned textWidth = getCardTextWidth();
    const unsigned topSpace = rowHeight > blockHeight ? (rowHeight - blockHeight) / 2 : 0;
    DrawPoint linePos = pos + DrawPoint(touch::cardPadding, topSpace);
    text.headingFont->draw(linePos, text.heading, FontStyle{}, selected ? 0xFFFFAA00 : COLOR_YELLOW, textWidth, "");
    linePos.y += text.headingFont->getHeight() + touch::cardLineGap;
    for(const std::string& line : text.details)
    {
        text.detailFont->draw(linePos, line, FontStyle{}, selected ? 0xFFE0B060 : 0xFFD8D8A8, textWidth, "");
        linePos.y += detailHeight + touch::cardLineGap;
    }
    // No line between two cards: the rows are told apart by their space and the highlight of the selection
}

/**
 *  Größe verändern
 */
void ctrlTable::resize(const Extent& newSize)
{
    const bool heightIncreased = newSize.y > getSize().y;
    Window::resize(newSize);
    // Make header buttons keep their size
    for(unsigned i = 1; i <= columns_.size(); ++i)
        getCtrl<ctrlButton>(i)->setHeight(header_height);

    auto* scrollbar = getCtrl<ctrlScrollBar>(0);

    // changed height

    scrollbar->resize(Extent(20, newSize.y));
    scrollbar->setPos(DrawPoint(newSize.x - scrollbar->getSize().x, 0));

    line_count = (newSize.y - header_height - 2) / getRowHeight();
    scrollbar->setPageSize(line_count);

    // If the size was enlarged we have to check that we don't try to
    // display more lines than present
    if(heightIncreased)
        while(rows_.size() - scrollbar->getScrollPos() < line_count && scrollbar->getScrollPos() > 0)
            scrollbar->setScrollPos(scrollbar->getScrollPos() - 1);

    // changed width

    resetButtonWidths();
    if(scrollbar->isVisible())
        msgScrollShow(0, true);
}

/**
 *  löscht alle Items.
 */
void ctrlTable::deleteAllItems()
{
    rows_.clear();

    getCtrl<ctrlScrollBar>(0)->setRange(0);

    setSelection(std::nullopt);
    sortColumn_ = -1;
    sortDir_ = TableSortDir::Ascending;
}

/**
 *  setzt die Auswahl.
 *
 *  @param[in] selection Der Auswahlindex
 */
void ctrlTable::setSelection(const std::optional<unsigned>& selection)
{
    if(!selection)
        selection_ = std::nullopt;
    else if(*selection >= rows_.size())
        return;
    else
    {
        selection_ = selection;
        // Scroll into view
        auto* scrollbar = getCtrl<ctrlScrollBar>(0);
        if(*selection_ < scrollbar->getScrollPos())
            scrollbar->setScrollPos(*selection_);
        else if(*selection_ >= static_cast<unsigned>(scrollbar->getScrollPos() + scrollbar->getPageSize()))
            scrollbar->setScrollPos(*selection_ - scrollbar->getPageSize() + 1);
    }

    if(getParent())
        getParent()->msgTableSelectItem(getID(), selection_);
}

void ctrlTable::addRow(std::vector<std::string> row)
{
    // We use unsigned short when handling the row count
    if(rows_.size() == std::numeric_limits<unsigned short>::max())
        throw std::range_error("Maximum amount of rows exceeded");
    if(row.size() > getNumColumns())
        throw std::logic_error("Invalid number of columns for added row");
    for(unsigned i = row.size(); i < getNumColumns(); ++i)
    {
        row.push_back("");
    }

    rows_.emplace_back(Row{std::move(row)});
    getCtrl<ctrlScrollBar>(0)->setRange(getNumRows());
}

void ctrlTable::removeRow(unsigned rowIdx)
{
    if(rowIdx >= rows_.size())
        return;
    rows_.erase(rows_.begin() + rowIdx);
    getCtrl<ctrlScrollBar>(0)->setRange(static_cast<unsigned short>(rows_.size()));
    if(selection_ && *selection_ >= rows_.size())
    {
        if(rows_.empty())
            selection_.reset();
        else
            selection_ = rows_.size() - 1u;
    }
    setSelection(selection_);
}

/**
 *  liefert den Wert eines Feldes.
 *
 *  @param[in] row    Die Zeile
 *  @param[in] column Die Spalte
 *
 *  @return Text in Feld <@p column,@p row>
 */
const std::string& ctrlTable::getItemText(unsigned short row, unsigned short column) const
{
    static std::string empty;
    if(row >= rows_.size() || column >= columns_.size())
        return empty;

    return rows_[row].columns[column];
}

/**
 *  sortiert die Zeilen.
 *
 *  @param[in] column    Die Spalte nach der sortiert werden soll.
 *  @param[in] ascending Die Richtung in die sortiert werden soll
 *                         @p true  - A-Z,
 *                         @p false - Z-A
 */
void ctrlTable::sortRows(unsigned column, const TableSortDir sortDir)
{
    sortDir_ = sortDir;
    sortColumn_ = column;

    if(sortColumn_ >= getNumColumns())
    {
        sortColumn_ = -1;
        return;
    }

    const TableSortType sortType = columns_[column].sortType;
    const auto compareFunc = [sortType, sortDir, column](const Row& lhs, const Row& rhs) {
        const std::string a = s25util::toLower(lhs.columns[column]);
        const std::string b = s25util::toLower(rhs.columns[column]);
        const int cmpResult = compare(a, b, sortType);
        return (sortDir == TableSortDir::Ascending) ? cmpResult < 0 : cmpResult > 0;
    };
    helpers::sort(rows_, compareFunc);
}

/**
 *  Zeichenmethode
 *
 *  @return @p true bei Erfolg, @p false bei Fehler
 */
void ctrlTable::drawImpl()
{
    // The rows scroll pixel by pixel on touch devices. This moves the scrollbar, so it comes before drawing it.
    auto* scroll = getCtrl<ctrlScrollBar>(0);
    const unsigned viewHeight = getSize().y > header_height + 4u ? getSize().y - header_height - 4u : 0u;
    const touch::ScrollView view = touchScroller_.update(*scroll, getRowHeight(), viewHeight, rows_.size());

    draw3D(Rect(getDrawPos(), getSize()), tc, false);

    Window::drawImpl();

    const unsigned rowsWidth = getSize().x - 4 - (scroll->isVisible() ? 24 : 0);
    touch::ScrollClip clip(Rect(getDrawPos() + DrawPoint(2, 2 + header_height), Extent(rowsWidth, viewHeight)));
    DrawPoint curPos = getDrawPos() + DrawPoint(2, 2 + header_height - view.shift);
    for(unsigned i = 0; i < view.numRows; ++i)
    {
        const unsigned curRow = view.firstRow + i;
        RTTR_Assert(curRow < getNumRows());
        const bool isSelected = selection_ == curRow;
        if(isSelected)
        {
            // durchsichtig schwarze Markierung malen
            drawRectangle(Rect(curPos, rowsWidth, getRowHeight()), 0x80000000);
        }
        if constexpr(touch::enabled)
        {
            if(cards_)
            {
                drawCard(curPos, curRow, isSelected);
                curPos.y += getRowHeight();
                continue;
            }
        }

        DrawPoint colPos = curPos;
        for(unsigned c = 0; c < columns_.size(); ++c)
        {
            if(columns_[c].width == 0)
                continue;

            const auto* bt = getCtrl<ctrlButton>(c + 1);
            font->draw(colPos + DrawPoint(0, (getRowHeight() - font->getHeight()) / 2), rows_[curRow].columns[c],
                       FontStyle{}, (isSelected ? 0xFFFFAA00 : COLOR_YELLOW), bt->getSize().x, "");
            colPos.x += bt->getSize().x;
        }
        curPos.y += getRowHeight();
    }
}

void ctrlTable::msgButtonClick(const unsigned ctrl_id)
{
    RTTR_Assert(ctrl_id > 0);
    const int column = ctrl_id - 1;
    sortRows(column, column == getSortColumn() && getSortDirection() == TableSortDir::Ascending ?
                       TableSortDir::Descending :
                       TableSortDir::Ascending);
    setSelection(selection_);
}

Rect ctrlTable::getContentDrawArea() const
{
    DrawPoint orig = getDrawPos();
    orig.y += header_height;
    Extent size = getSize() - Extent(20, header_height);
    return Rect(orig, size);
}

Rect ctrlTable::getFullDrawArea() const
{
    DrawPoint orig = getDrawPos() + DrawPoint(2, 2);
    Extent size = getSize() - Extent(2, 4);
    return Rect(orig, size);
}

void ctrlTable::selectFromMouse(const MouseCoords& mc)
{
    if(touch::isTouchDevice())
    {
        auto* scrollbar = getCtrl<ctrlScrollBar>(0);
        const unsigned short oldScrollPos = scrollbar->getScrollPos();
        const float oldFraction = scrollbar->getScrollFraction();
        setSelection(getSelectionFromMouse(mc));
        // Keep the touch scroll position unchanged when tapping a partially visible row
        scrollbar->setScrollPos(oldScrollPos);
        scrollbar->setScrollFraction(oldFraction);
    } else
        setSelection(getSelectionFromMouse(mc));
    if(getParent())
        getParent()->msgTableLeftButton(this->getID(), selection_);
}

bool ctrlTable::msgLeftDown(const MouseCoords& mc)
{
    auto* scrollbar = getCtrl<ctrlScrollBar>(0);
    if(touchScroller_.onDownInScrollBar(mc, *scrollbar))
        return true;
    if(isPointInRect(mc.pos, getContentDrawArea()))
    {
        // A finger may start scrolling, so select only when it is lifted again
        if(!touchScroller_.onDown(mc, *scrollbar) && !touch::isFinger(mc))
            selectFromMouse(mc);
        return true;
    } else
    {
        const bool handled = relayMouseMessage(&Window::msgLeftDown, mc);
        // Allow swipes starting over the header row (outside the scrollbar) to scroll the table too
        if(isPointInRect(mc.pos, getDrawRect()) && !isPointInRect(mc.pos, scrollbar->getDrawRect()))
            touchScroller_.onDown(mc, *scrollbar);
        return handled || touchScroller_.isTracking();
    }
}

bool ctrlTable::msgRightDown(const MouseCoords& mc)
{
    if(isPointInRect(mc.pos, getContentDrawArea()))
    {
        setSelection(getSelectionFromMouse(mc));
        if(getParent())
            getParent()->msgTableRightButton(this->getID(), selection_);

        return true;
    } else
        return relayMouseMessage(&Window::msgRightDown, mc);
}

std::optional<unsigned> ctrlTable::getSelectionFromMouse(const MouseCoords& mc) const
{
    // Rows are drawn shifted by some pixels while scrolling (touch devices)
    const int rowPos = mc.pos.y - getContentDrawArea().top + touchScroller_.getShift();
    if(rowPos < 0)
        return std::nullopt;
    const int visibleItem = rowPos / static_cast<int>(getRowHeight());
    const unsigned itemIdx = static_cast<unsigned>(visibleItem) + getCtrl<ctrlScrollBar>(0)->getScrollPos();
    if(itemIdx >= getNumRows())
        return std::nullopt;
    return itemIdx;
}

bool ctrlTable::msgWheelUp(const MouseCoords& mc)
{
    // If mouse in list or scrollbar
    if(isPointInRect(mc.pos, getFullDrawArea()))
    {
        auto* scrollbar = getCtrl<ctrlScrollBar>(0);
        scrollbar->scroll(-1);
        return true;
    } else
        return false;
}

bool ctrlTable::msgWheelDown(const MouseCoords& mc)
{
    if(isPointInRect(mc.pos, getFullDrawArea()))
    {
        auto* scrollbar = getCtrl<ctrlScrollBar>(0);
        scrollbar->scroll(+1);
        return true;
    } else
        return false;
}

bool ctrlTable::msgLeftUp(const MouseCoords& mc)
{
    const bool touchTapped = touchScroller_.onUp(mc);
    if(touchScroller_.wasConsumed())
    {
        // Release pressed header buttons or scrollbar without triggering a click
        relayMouseMessage(&Window::msgLeftUp, MouseCoords(Position(-100000, -100000)));
        return true;
    }
    if(isPointInRect(mc.pos, getContentDrawArea()))
    {
        const auto oldSelection = getSelection();
        if(touchTapped)
            selectFromMouse(mc);
        if(mc.dbl_click && (!touch::isFinger(mc) || touchTapped) && getParent())
        {
            if(!touchTapped)
                setSelection(getSelectionFromMouse(mc));
            if(selection_ && oldSelection == selection_)
            {
                getParent()->msgTableChooseItem(this->getID(), *selection_);
                return true;
            }
        }
    }
    return relayMouseMessage(&Window::msgLeftUp, mc);
}

bool ctrlTable::msgMouseMove(const MouseCoords& mc)
{
    if(touchScroller_.onMove(mc, *getCtrl<ctrlScrollBar>(0), getRowHeight()))
    {
        // Cancel pressed header buttons once a swipe over the header starts scrolling
        for(unsigned i = 1; i <= columns_.size(); ++i)
        {
            if(auto* btn = getCtrl<Window>(i))
                btn->msgLeftUp(MouseCoords(Position(-100000, -100000)));
        }
        return true;
    }
    // ButtonMessages weiterleiten
    return relayMouseMessage(&Window::msgMouseMove, mc);
}

void ctrlTable::msgScrollShow(const unsigned /*ctrl_id*/, const bool /*visible*/)
{
    resetButtonWidths();
}

void ctrlTable::resetButtonWidths()
{
    auto addColumnWidth = [](unsigned cur, const Column& c) { return cur + c.width; };
    const unsigned sumWidth = std::max(1u, std::accumulate(columns_.begin(), columns_.end(), 0u, addColumnWidth));
    const auto* scrollbar = getCtrl<ctrlScrollBar>(0);
    const unsigned availableSize =
      std::max<int>(0, getSize().x - (scrollbar->isVisible() ? scrollbar->getSize().x : 0));
    const double sizeFactor = static_cast<double>(availableSize) / static_cast<double>(sumWidth);
    DrawPoint btPos(0, 0);
    for(unsigned i = 0; i < columns_.size(); ++i)
    {
        auto* button = getCtrl<ctrlButton>(i + 1);
        button->setWidth(helpers::iround<unsigned>(columns_[i].width * sizeFactor));
        button->setPos(btPos);
        btPos.x += button->getSize().x;
    }

    // Adjust last column size to cater for rounding error
    for(unsigned i = columns_.size(); i > 0; --i)
    {
        if(columns_[i - 1].width)
        {
            auto* bt = getCtrl<ctrlButton>(i);
            bt->setWidth(std::max(0, static_cast<int>(availableSize) - bt->getPos().x));
            break;
        }
    }
}

bool ctrlTable::msgKeyDown(const KeyEvent& ke)
{
    switch(ke.kt)
    {
        default: return false;
        case KeyType::Up:
            if(selection_.value_or(0u) > 0u)
                setSelection(*selection_ - 1);
            return true;
        case KeyType::Down: setSelection(selection_.value_or(0u) + 1u); return true;
    }
}
