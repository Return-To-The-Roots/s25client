// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/PageTools.h"
#include "Loader.h"
#include "Window.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "driver/MouseCoords.h"
#include "ogl/ITexture.h"
#include "ogl/glFont.h"
#include "touch/Adopt.h"
#include "touch/ScrollPanel.h"
#include "touch/Scroller.h"
#include "touch/TouchLayout.h"
#include <algorithm>
#include <memory>
#include <numeric>
#include <optional>

namespace touch {

namespace {
    /// Constants of the page tools. The measures that pages use themselves are in PageTools.h.
    /// A footer row is at most this wide, also on a large screen
    constexpr int maxFooterWidth = 760;
    /// Smallest height of a button or a line on a page (the minimum height for fingers wins if it is larger)
    constexpr unsigned minPageControlHeight = 22;
    /// Space between the rows of a list of labelled controls
    constexpr int lineGap = 10;
    /// Space between a label and its controls below it
    constexpr int labelGap = 4;
    /// The labels are left of their controls if the label column needs at most this part of the width
    constexpr float maxLabelColumnShare = 0.42f;
    /// Space between the content and the scroll bar of a body
    constexpr unsigned bodyBarGap = 4;
    /// Space between the portrait image and the border of its button (each side)
    constexpr unsigned portraitInnerMargin = 4;

    /// Width of the text of a control that has one, else 0
    int windowTextWidth(const Window& wnd)
    {
        const auto* text = dynamic_cast<const ctrlBaseText*>(&wnd);
        if(!text || !text->getFont())
            return 0;
        return static_cast<int>(text->getFont()->getWidth(text->getText()));
    }

    int textHeight(const Window& wnd)
    {
        const auto* text = dynamic_cast<const ctrlBaseText*>(&wnd);
        return text && text->getFont() ? static_cast<int>(text->getFont()->getHeight()) : 0;
    }

    /// Widths of controls that share the width in the ratio of their widths
    std::vector<int> shareWidth(const std::vector<int>& ratio, const int available)
    {
        std::vector<int> widths(ratio.size(), 1);
        const int gaps = static_cast<int>(ratio.size() - 1) * pageGap;
        const int total = std::max(1, std::accumulate(ratio.begin(), ratio.end(), 0));
        int used = 0;
        for(std::size_t i = 0; i < ratio.size(); ++i)
        {
            if(i + 1 == ratio.size())
                widths[i] = std::max(1, available - gaps - used);
            else
                widths[i] = std::max(1, (available - gaps) * ratio[i] / total);
            used += widths[i];
        }
        return widths;
    }
    class ActionTextButton : public ctrlTextButton
    {
    public:
        using ctrlTextButton::ctrlTextButton;
        std::function<void()> onClick;

        bool msgLeftUp(const MouseCoords& mc) override
        {
            const bool clicked = state == ButtonState::Pressed && isEnabled && isMouseOver(mc);
            const bool handled = ctrlTextButton::msgLeftUp(mc);
            if(clicked && onClick)
                onClick();
            return handled;
        }
    };
} // namespace

int prepareTable(ctrlTable& table, const bool asCards, const CardColumns& cards, const unsigned minRows)
{
    table.setCardColumns(asCards ? std::optional<CardColumns>(cards) : std::nullopt);
    // The rows are drawn in the table minus its border (2 px on each side), the header comes first (not for cards)
    constexpr int border = 4;
    if(asCards)
        return static_cast<int>(minRows * cardRowHeight(cards, *NormalFont, *SmallFont)) + border;
    const unsigned fontHeight = NormalFont->getHeight();
    return static_cast<int>(fontHeight + 10 + minRows * rowHeight(fontHeight)) + border;
}

unsigned pageControlHeight()
{
    return std::max(minControlHeight(), minPageControlHeight);
}

Window* addActionButton(Window& owner, const unsigned id, const std::string& text, std::function<void()> onClick)
{
    auto* button = owner.addCtrl(std::make_unique<ActionTextButton>(&owner, id, DrawPoint(0, 0), Extent(100, 40),
                                                                    TextureColor::Green2, text, NormalFont, ""));
    button->onClick = std::move(onClick);
    button->setVisible(false);
    return button;
}

int chatListMinHeight(const int lines)
{
    return std::max(40, lines * (static_cast<int>(NormalFont->getHeight()) + 2) + 8);
}

unsigned portraitButtonSide(const ITexture* image)
{
    if(!image)
        return pageControlHeight();
    const Extent size = image->getSize();
    return std::max(pageControlHeight(), std::max(size.x, size.y) + 2 * portraitInnerMargin);
}

bool place(Window& wnd, const DrawPoint& pos, const Extent& size)
{
    bool changed = false;
    if(wnd.getPos() != pos)
    {
        wnd.setPos(pos);
        changed = true;
    }
    if(wnd.getSize() != size)
    {
        wnd.resize(size);
        changed = true;
    }
    return changed;
}

unsigned textWidth(const glFont& font, const std::string& text)
{
    return font.getWidth(text);
}

unsigned buttonTextWidth(const ctrlTextButton& button)
{
    return static_cast<unsigned>(windowTextWidth(button) + 2 * buttonTextPadding);
}

std::string wrapText(const glFont& font, const std::string& text, const int width)
{
    if(text.empty())
        return text;
    const auto lineWidth = static_cast<unsigned short>(std::clamp(width, 1, 65535));
    const auto lines = font.getWrapInfo(text, lineWidth, lineWidth).createSingleStrings(text);
    std::string result;
    for(const std::string& line : lines)
    {
        if(!result.empty())
            result += '\n';
        result += line;
    }
    return result;
}

int countLines(const std::string& text)
{
    return text.empty() ? 0 : static_cast<int>(std::count(text.begin(), text.end(), '\n')) + 1;
}

std::vector<int> footerWidths(const std::vector<Window*>& buttons, const int available)
{
    const int count = static_cast<int>(buttons.size());
    const int gaps = (count - 1) * pageGap;
    const int equal = std::max(1, (available - gaps) / count);
    std::vector<int> needed;
    bool fits = true;
    for(const Window* button : buttons)
    {
        needed.push_back(windowTextWidth(*button) + 2 * buttonTextPadding);
        fits = fits && needed.back() <= equal;
    }
    if(fits)
        return std::vector<int>(buttons.size(), equal);
    const int sumNeeded = std::accumulate(needed.begin(), needed.end(), 0);
    const int extra = std::max(0, available - gaps - sumNeeded) / count;
    for(int& width : needed)
        width += extra;
    return needed;
}

bool footerRowFits(const std::vector<Window*>& buttons, const int available)
{
    int needed = static_cast<int>(buttons.size() - 1) * pageGap;
    for(const Window* button : buttons)
        needed += windowTextWidth(*button) + 2 * buttonTextPadding;
    return needed <= available;
}

FooterResult layoutFooter(const Rect& area, std::vector<std::vector<Window*>> rows, const bool merge,
                          const unsigned maxButtonWidth)
{
    const int available = std::max(1, std::min(static_cast<int>(area.getSize().x) - 2 * pageMargin, maxFooterWidth));

    // Only the visible buttons count, a row without any is dropped
    std::vector<std::vector<Window*>> shown;
    for(const auto& row : rows)
    {
        std::vector<Window*> visible;
        for(Window* button : row)
        {
            if(button && button->isVisible())
                visible.push_back(button);
        }
        if(!visible.empty())
            shown.push_back(std::move(visible));
    }
    if(shown.empty())
        return FooterResult{area.bottom - pageBottomMargin, 0};

    if(merge && shown.size() > 1)
    {
        std::vector<Window*> all;
        for(const auto& row : shown)
            all.insert(all.end(), row.begin(), row.end());
        if(footerRowFits(all, available))
            shown = {all};
    }

    // A row that does not fit is split into two
    std::vector<std::vector<Window*>> placed;
    for(auto& row : shown)
    {
        if(row.size() > 1 && !footerRowFits(row, available))
        {
            const auto half = static_cast<std::ptrdiff_t>((row.size() + 1) / 2);
            placed.emplace_back(row.begin(), row.begin() + half);
            placed.emplace_back(row.begin() + half, row.end());
        } else
            placed.push_back(std::move(row));
    }

    const int height = static_cast<int>(pageControlHeight());
    const auto rowCount = static_cast<int>(placed.size());
    const int top = area.bottom - pageBottomMargin - rowCount * height - (rowCount - 1) * pageGap;
    for(int r = 0; r < rowCount; ++r)
    {
        const auto& row = placed[r];
        std::vector<int> widths = footerWidths(row, available);
        if(maxButtonWidth > 0)
        {
            for(int& width : widths)
                width = std::min(width, static_cast<int>(maxButtonWidth));
        }
        const int gaps = static_cast<int>(row.size() - 1) * pageGap;
        int total = gaps + std::accumulate(widths.begin(), widths.end(), 0);
        // A text that is too wide even alone: shrink the buttons so none leaves the row
        if(total > available)
        {
            const int content = std::max<int>(1, total - gaps);
            const int shrunk = std::max<int>(static_cast<int>(row.size()), available - gaps);
            for(int& width : widths)
                width = std::max(1, width * shrunk / content);
            total = gaps + std::accumulate(widths.begin(), widths.end(), 0);
        }
        int x = area.left + (static_cast<int>(area.getSize().x) - total) / 2;
        const int y = top + r * (height + pageGap);
        for(std::size_t i = 0; i < row.size(); ++i)
        {
            place(*row[i], DrawPoint(x, y), Extent(static_cast<unsigned>(widths[i]), static_cast<unsigned>(height)));
            x += widths[i] + pageGap;
        }
    }
    return FooterResult{top, static_cast<unsigned>(rowCount)};
}

std::vector<Window*> ctrls(Window& owner, std::initializer_list<unsigned> ids)
{
    std::vector<Window*> result;
    for(const unsigned id : ids)
    {
        if(Window* ctrl = owner.getCtrl<Window>(id))
            result.push_back(ctrl);
    }
    return result;
}

unsigned columnsFor(const unsigned width, const unsigned minCellWidth, const unsigned gap, const unsigned maxColumns)
{
    const unsigned columns = (width + gap) / std::max(1u, minCellWidth + gap);
    return std::max(1u, std::min(columns, std::max(1u, maxColumns)));
}

std::vector<Rect> grid(const Rect& area, const unsigned count, const unsigned columns, const unsigned cellHeight,
                       const unsigned gap)
{
    std::vector<Rect> cells;
    const unsigned cols = std::max(1u, columns);
    const unsigned width = area.getSize().x;
    const unsigned gaps = (cols - 1) * gap;
    const unsigned free = width > gaps ? width - gaps : cols;
    // The left edge of the column c without the gaps, so the rounding is spread over the columns
    const auto edge = [&](const unsigned c) { return free * c / cols; };
    for(unsigned i = 0; i < count; ++i)
    {
        const unsigned col = i % cols;
        const unsigned row = i / cols;
        const int x = area.left + static_cast<int>(edge(col) + col * gap);
        const int y = area.top + static_cast<int>(row * (cellHeight + gap));
        cells.emplace_back(x, y, edge(col + 1) - edge(col), cellHeight);
    }
    return cells;
}

int layoutRows(const std::vector<RowItem>& rows, const int x, int y, const unsigned width,
               std::map<const Window*, unsigned>* classicWidths)
{
    const int controlHeight = static_cast<int>(pageControlHeight());
    const int fullWidth = static_cast<int>(width);

    // Labels left of the controls if the longest one leaves enough room, else above them
    int labelColumn = 0;
    for(const RowItem& row : rows)
    {
        if(row.label && row.label->isVisible())
            labelColumn = std::max(labelColumn, windowTextWidth(*row.label) + pageGap);
    }
    const bool labelsLeft = labelColumn <= static_cast<int>(static_cast<float>(fullWidth) * maxLabelColumnShare);

    bool first = true;
    for(const RowItem& row : rows)
    {
        std::vector<Window*> controls;
        for(Window* ctrl : row.controls)
        {
            if(ctrl && ctrl->isVisible())
                controls.push_back(ctrl);
        }
        const bool hasLabel = row.label && row.label->isVisible();
        if(!hasLabel && controls.empty())
            continue;
        if(!first)
            y += lineGap;
        first = false;

        int controlsX = x;
        int controlsWidth = fullWidth;
        if(hasLabel)
        {
            Window& label = *row.label;
            if(labelsLeft)
            {
                controlsX += labelColumn;
                controlsWidth -= labelColumn;
                const DrawPoint pos(x, y + (controlHeight - textHeight(label)) / 2);
                if(label.getPos() != pos)
                    label.setPos(pos);
            } else
            {
                if(label.getPos() != DrawPoint(x, y))
                    label.setPos(DrawPoint(x, y));
                if(auto* text = dynamic_cast<ctrlText*>(&label))
                    text->setMaxWidth(static_cast<unsigned short>(std::min(fullWidth, 65535)));
                y += textHeight(label) + labelGap;
            }
        }

        // A slider gets a row of its own if it shares the row, so it is wide enough for fingers
        std::vector<std::vector<Window*>> lines(1);
        for(Window* ctrl : controls)
        {
            if(dynamic_cast<ctrlProgress*>(ctrl) && controls.size() > 1)
                lines.push_back({ctrl});
            else
                lines.front().push_back(ctrl);
        }
        if(lines.front().empty())
            lines.erase(lines.begin());

        for(std::size_t l = 0; l < lines.size(); ++l)
        {
            const auto& line = lines[l];
            std::vector<int> ratio;
            for(const Window* ctrl : line)
            {
                unsigned classic = std::max(1u, ctrl->getSize().x);
                if(classicWidths)
                    classic = classicWidths->emplace(ctrl, classic).first->second;
                ratio.push_back(static_cast<int>(classic));
            }
            const std::vector<int> widths = shareWidth(ratio, std::max(1, controlsWidth));
            int cx = controlsX;
            for(std::size_t i = 0; i < line.size(); ++i)
            {
                place(*line[i], DrawPoint(cx, y),
                      Extent(static_cast<unsigned>(widths[i]), static_cast<unsigned>(controlHeight)));
                cx += widths[i] + pageGap;
            }
            y += controlHeight + (l + 1 < lines.size() ? pageGap : 0);
        }
        // A label without controls next to it still needs its line
        if(controls.empty() && labelsLeft)
            y += controlHeight;
    }
    return y;
}

void PageBody::create(Window& owner, const unsigned panelId, const std::vector<unsigned>& ids)
{
    owner_ = &owner;
    panel_ = owner.addCtrl(
      std::make_unique<ScrollPanel>(&owner, panelId, DrawPoint(0, 0), Extent(100, 100), TextureColor::Green2));
    panel_->disableScaling();
    for(const unsigned id : ids)
        adopt(owner, id, panel_->content());
    // The pages add pageMargin on both sides of the content width: with this inset the margin left and right of the
    // content is the same and wide enough for the scrollbar. Set after adopting: an adopted control keeps its place
    // on the screen, which would put the (empty) groups of controls at -inset
    panel_->setSideInset(ScrollPanel::insetFor(pageMargin));
}

void PageBody::setBarOutside()
{
    panel_->setSideInset(0);
}

void PageBody::autoAdopt(std::function<bool(unsigned)> filter)
{
    if(owner_ && panel_)
        setAutoAdopt(*owner_, panel_->content(), std::move(filter));
}

void PageBody::setBounds(const Rect& rect)
{
    place(*panel_, rect.getOrigin(), rect.getSize());
}

void PageBody::setContentHeight(const unsigned height)
{
    if(panel_->getContentHeight() != height)
        panel_->setContentHeight(height);
}

unsigned PageBody::barReserve()
{
    return ScrollPanel::scrollBarWidth + bodyBarGap;
}

unsigned PageBody::width() const
{
    return panel_->contentWidth();
}

ScrollPanel& PageBody::panel()
{
    return *panel_;
}

Window& PageBody::content()
{
    return panel_->content();
}

} // namespace touch
