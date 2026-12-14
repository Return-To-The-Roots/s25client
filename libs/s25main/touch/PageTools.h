// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "touch/TableCards.h"
#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

class Window;
class ctrlTable;
class ctrlTextButton;
class glFont;
class ITexture;

namespace touch {

class ScrollPanel;

// Measures shared by the menu pages (all in GUI pixels, see the plan in plans/menues-touch)
/// Distance to the left and right edge of the safe area
constexpr int pageMargin = 16;
/// Distance between elements
constexpr int pageGap = 8;
/// Distance to the top of the safe area
constexpr int pageTopMargin = 8;
/// Distance to the bottom of the safe area
constexpr int pageBottomMargin = 4;
/// Below this usable height a page hides its title
constexpr unsigned lowPageHeight = 420;
/// Space left and right of the text of a button
constexpr int buttonTextPadding = 12;
/// IDs of the scroll panels of pages (pages with two scrolling areas use both)
constexpr unsigned pageBodyId = 0xF0F0;
constexpr unsigned pageBodyId2 = 0xF0F1;
/// ID of the logo image that a page puts in place of the classic logo of a menu
constexpr unsigned pageLogoId = 0xF0F2;

/// Height of buttons and lines on a page: at least the minimum height for fingers
unsigned pageControlHeight();

/// Create a text button owned by `owner` that calls `onClick` when tapped
Window* addActionButton(Window& owner, unsigned id, const std::string& text, std::function<void()> onClick);

/// Smallest height of a chat message list showing `lines` lines (plus border, at least enough for its scroll bar)
int chatListMinHeight(int lines);

/// Side of the square button of a player portrait: the image at its own size (zoom 1, as sharp as the other menu
/// images) with a small margin, at least as high as other controls. Without an image: the control height.
unsigned portraitButtonSide(const ITexture* image);

/// Set the position and the size of the window, but only if they differ from the current ones. Returns whether
/// something changed. The position is relative to the layout parent (for an adopted control: the panel content).
bool place(Window& wnd, const DrawPoint& pos, const Extent& size);

/// Width of the text in the font in GUI pixels
unsigned textWidth(const glFont& font, const std::string& text);
/// Width a button needs for its text, with space on both sides
unsigned buttonTextWidth(const ctrlTextButton& button);
/// The text broken into lines (separated by '\n') that are at most `width` wide, for a ctrlText that has to show the
/// whole text. A single word that is wider than `width` stays on a line of its own.
std::string wrapText(const glFont& font, const std::string& text, int width);
/// Number of lines of a text with '\n' (0 for an empty text)
int countLines(const std::string& text);

// Footer
/// Widths of the buttons of a footer row: equal, unless a text would not fit. Then the texts get their width and the
/// rest is shared equally.
std::vector<int> footerWidths(const std::vector<Window*>& buttons, int available);
/// Do all buttons fit next to each other in the width with the text on them?
bool footerRowFits(const std::vector<Window*>& buttons, int available);

struct FooterResult
{
    /// Top of the uppermost row
    int top;
    /// Number of rows that were placed
    unsigned rows;
};
/// Place buttons at the bottom of `area` (the safe area). `rows` is the preferred split into rows (top row first). A
/// row that does not fit the width is split into two. If `merge` and all buttons fit into one row, use one row.
/// Buttons that are not visible are skipped. `maxButtonWidth` > 0 limits the width of every button, the row is then
/// centered.
FooterResult layoutFooter(const Rect& area, std::vector<std::vector<Window*>> rows, bool merge,
                          unsigned maxButtonWidth = 0);
/// The controls of owner with these ids (ids without a control are skipped)
std::vector<Window*> ctrls(Window& owner, std::initializer_list<unsigned> ids);

// Grid
/// Number of columns of cells of at least minCellWidth that fit into the width (at least 1, at most maxColumns)
unsigned columnsFor(unsigned width, unsigned minCellWidth, unsigned gap, unsigned maxColumns);
/// Cells of a grid in `area`, row by row from the left. The cells fill the width, the height follows from the count.
std::vector<Rect> grid(const Rect& area, unsigned count, unsigned columns, unsigned cellHeight, unsigned gap);

// Tables
/// A table of a desktop narrower than this shows its rows as cards (the columns would not fit)
constexpr int cardRowsBelowWidth = 600;
/// Show the rows of the table as cards if `asCards`, else as the columns of the table. Returns the smallest height the
/// table needs to show `minRows` rows (and the header in case of columns).
int prepareTable(ctrlTable& table, bool asCards, const CardColumns& cards, unsigned minRows);

// Rows of a label and its controls
struct RowItem
{
    Window* label = nullptr;
    std::vector<Window*> controls;
};
/// Lay out rows of a label and its controls inside [x, x+width) from y on. Labels left if the widest label takes at
/// most 42 % of the width, else above their controls. A ctrlProgress gets a row of its own if it shares the row.
/// Controls share the width in the ratio of their widths. These are the widths of the first call if `classicWidths` is
/// given: the page keeps the map, so the ratios do not change from frame to frame. Returns the y below the last row.
int layoutRows(const std::vector<RowItem>& rows, int x, int y, unsigned width,
               std::map<const Window*, unsigned>* classicWidths = nullptr);

/// The scrolling middle of a page: a scroll panel as a control of the owner that holds controls taken over from it
class PageBody
{
public:
    /// Create the scroll panel as a control of `owner` (the id must be free) and take over the controls with the given
    /// ids
    void create(Window& owner, unsigned panelId, const std::vector<unsigned>& ids);
    /// Take over the controls that the owner adds later, if the filter accepts their ids (see SetAutoAdopt)
    void autoAdopt(std::function<bool(unsigned)> filter);
    /// Place the panel (in the coordinates of the owner)
    void setBounds(const Rect& rect);
    void setContentHeight(unsigned height);
    /// Width of the content to lay out (pages put pageMargin on both sides of it). The panel is wider by an inset on
    /// each side: the margin left and right of the content is the same, wide enough for the scroll bar, which lies
    /// in the right margin (see ScrollPanel::gutterWidth). Always the same, also while the bar is hidden, so the
    /// layout never jumps between two widths and the content is never narrowed or shifted by the bar.
    unsigned width() const;
    /// For a column of controls placed at x = 0 without a margin of their own (the buttons of a main menu): no inset,
    /// the page makes room for the bar beside the column (BarReserve)
    void setBarOutside();
    /// Width a panel with SetBarOutside needs in addition to the width of its column: the bar and a gap to it
    static unsigned barReserve();
    ScrollPanel& panel();
    Window& content();

private:
    Window* owner_ = nullptr;
    ScrollPanel* panel_ = nullptr;
};

} // namespace touch
