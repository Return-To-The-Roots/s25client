// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/PageConnect.h"
#include "Loader.h"
#include "Window.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "touch/PageTools.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "touch/WindowAccess.h"
#include "touch/WindowSkin.h"
#include "s25util/colors.h"
#include <algorithm>
#include <limits>
#include <memory>
#include <mygettext/mygettext.h>
#include <string>
#include <vector>

namespace touch {

namespace {
    // Measures of the page (all in GUI pixels). The shared ones (margins, gaps) are in PageTools.h.
    /// The column (and with it the fields and buttons) is at most this wide and centered on a wide screen
    constexpr int maxColumnWidth = 708;
    /// Margin inside a framed connect window around the fields and buttons
    constexpr int contentMargin = 16;
    /// A field is at least this wide (below that the labels move above the fields)
    constexpr int minFieldWidth = 120;
    /// Free space that a window leaves around itself at each side (also the fit decision uses it)
    constexpr int windowMargin = 8;
    /// Space between two columns of fields (a page on a wide, low screen)
    constexpr int columnGap = 16;
    /// A full screen page shows a heading if it is at least this high
    constexpr int titleMinHeight = 560;
    /// Lines of the status text the window keeps room for (a longer text makes the page grow)
    constexpr int statusLines = 1;
    /// Space between a label and its field below it
    constexpr int labelGap = 4;
    /// Space between a label and its field right of it
    constexpr int labelFieldGap = 8;

    void setPos(Window& wnd, const DrawPoint& pos)
    {
        if(wnd.getPos() != pos)
            wnd.setPos(pos);
    }

    Extent size(const int w, const int h)
    {
        return Extent(static_cast<unsigned>(std::max(1, w)), static_cast<unsigned>(std::max(1, h)));
    }

    /// How the labels and the fields are arranged
    struct Plan
    {
        /// Every label above its field (a narrow screen whose labels are too wide to stand beside the fields)
        bool labelsAbove = false;
        /// Two fields side by side (a wide, low screen: the page in the landscape of a phone)
        bool twoColumns = false;
        /// Width of the column (and of the window content), without the insets and margins
        int columnWidth = 0;
        /// Width available for the controls inside the column
        int width = 0;
        /// Width of the labels (and the gap to the field) if they are left of their fields
        int labelColumn = 0;
        /// Lines of the status text
        int lines = statusLines;
        /// Smaller vertical gaps (the page uses them when two columns still need to be squeezed in)
        bool tight = false;
        /// Height of the content (the fields, the status text and the row of the buttons)
        int height = 0;
    };

    int labelWidth(const IngameWindow& wnd, const unsigned id)
    {
        const auto* label = wnd.getCtrl<ctrlText>(id);
        return label && label->getFont() ? static_cast<int>(label->getFont()->getWidth(label->getText())) : 0;
    }

    /// Width the two buttons of an option group need each (the wider text, with space around)
    int groupButtonWidth(const IngameWindow& wnd, const unsigned groupId)
    {
        int result = 0;
        if(const auto* group = wnd.getCtrl<ctrlOptionGroup>(groupId))
        {
            for(unsigned i = 0; i < 2; ++i)
            {
                if(const auto* button = group->getCtrl<ctrlTextButton>(i))
                    result = std::max(result, static_cast<int>(buttonTextWidth(*button)));
            }
        }
        return result;
    }

    /// Work out how the rows are arranged and how high the content is. `available` is the width of the column at most.
    /// With `preferLabelsAbove` the labels go above the fields (the roomy, listed form), else they stay left of the
    /// fields unless they are too wide for that. With `twoColumns` two fields stand side by side (a wide, low screen).
    Plan makePlan(const IngameWindow& wnd, const ConnectSpec& spec, const std::string& rawStatus, const int available,
                  const bool preferLabelsAbove, const bool twoColumns)
    {
        const int h = static_cast<int>(pageControlHeight());
        const int lineHeight = static_cast<int>(NormalFont->getHeight());
        Plan plan;
        plan.twoColumns = twoColumns;
        plan.tight = twoColumns;
        const int margin = twoColumns ? pageMargin : contentMargin;
        plan.columnWidth = std::clamp(available, minFieldWidth + 2 * margin, maxColumnWidth);
        const int inset = static_cast<int>(ScrollPanel::insetFor(pageMargin));
        plan.width = std::max(1, plan.columnWidth - 2 * inset - 2 * margin);
        const int cellWidth = twoColumns ? std::max(1, (plan.width - columnGap) / 2) : plan.width;

        int widest = 0;
        for(const ConnectRow& row : spec.rows)
            widest = std::max(widest, labelWidth(wnd, row.labelId));
        plan.labelColumn = widest + labelFieldGap;
        const int fieldWidth = cellWidth - plan.labelColumn;
        // Labels stay left of the fields as long as the fields (and the two buttons of every group) still fit; only
        // then do they move above the fields (the taller, listed form)
        bool groupFits = true;
        for(const ConnectRow& row : spec.rows)
        {
            if(row.isGroup && (fieldWidth - pageGap) / 2 < groupButtonWidth(wnd, row.controlId))
                groupFits = false;
        }
        plan.labelsAbove = preferLabelsAbove || fieldWidth < minFieldWidth || !groupFits;

        const int textLines = countLines(wrapText(*NormalFont, rawStatus, plan.width));
        plan.lines = std::max(statusLines, textLines);

        const int rowsInLayout =
          twoColumns ? static_cast<int>((spec.rows.size() + 1) / 2) : static_cast<int>(spec.rows.size());
        const int rowHeight = plan.labelsAbove ? lineHeight + labelGap + h : h;
        const int gap = plan.tight ? pageGap / 2 : pageGap;
        const int edgeMargin = plan.tight ? gap : contentMargin;
        int height = edgeMargin;
        for(int i = 0; i < rowsInLayout; ++i)
        {
            if(i > 0)
                height += gap;
            height += rowHeight;
        }
        if(spec.statusId)
            height += gap + plan.lines * lineHeight;
        height += gap + h + edgeMargin;
        plan.height = height;
        return plan;
    }

    /// Place the controls of the scrolling middle for the plan, in the coordinates of the content. Returns the height
    /// of the content. The buttons are placed into the same middle: right below the fields, never stranded at the
    /// bottom.
    int placeControls(IngameWindow& wnd, const ConnectSpec& spec, const std::string& rawStatus,
                      std::string& wrappedStatus, const Plan& plan, const bool showBack)
    {
        const int h = static_cast<int>(pageControlHeight());
        const int lineHeight = static_cast<int>(NormalFont->getHeight());
        const int gap = plan.tight ? pageGap / 2 : pageGap;
        const int edgeMargin = plan.tight ? gap : contentMargin;
        const int x = plan.tight ? pageMargin : contentMargin;
        const int width = plan.width;
        int y = edgeMargin;

        const auto placeLabel = [&](const unsigned id, const int labelX, const int labelY, const int maxWidth) {
            if(auto* label = wnd.getCtrl<ctrlText>(id))
            {
                setPos(*label, DrawPoint(labelX, labelY));
                label->setMaxWidth(static_cast<unsigned short>(std::clamp(maxWidth, 1, 65535)));
            }
        };
        const auto placeField = [&](const unsigned id, const int fieldX, const int fieldY, const int w) {
            if(auto* edit = wnd.getCtrl<ctrlEdit>(id))
                place(*edit, DrawPoint(fieldX, fieldY), size(w, h));
        };
        const auto placeGroup = [&](const unsigned id, const int groupX, const int groupY, const int w) {
            if(auto* group = wnd.getCtrl<ctrlOptionGroup>(id))
            {
                const int each = std::max(1, (w - pageGap) / 2);
                place(*group->getCtrl<Window>(0), DrawPoint(groupX, groupY), size(each, h));
                place(*group->getCtrl<Window>(1), DrawPoint(groupX + w - each, groupY), size(each, h));
            }
        };

        const int cellWidth = plan.twoColumns ? std::max(1, (width - columnGap) / 2) : width;
        const int rowHeight = plan.labelsAbove ? lineHeight + labelGap + h : h;
        for(size_t i = 0; i < spec.rows.size(); ++i)
        {
            const ConnectRow& row = spec.rows[i];
            // A new row of cells starts at the first column (or at every row without two columns)
            if((!plan.twoColumns || i % 2 == 0) && i > 0)
                y += gap;
            const int cellX = (plan.twoColumns && i % 2 == 1) ? x + width - cellWidth : x;
            if(plan.labelsAbove)
            {
                placeLabel(row.labelId, cellX, y, cellWidth);
                const int fieldY = y + lineHeight + labelGap;
                if(row.isGroup)
                    placeGroup(row.controlId, cellX, fieldY, cellWidth);
                else
                    placeField(row.controlId, cellX, fieldY, cellWidth);
            } else
            {
                placeLabel(row.labelId, cellX, y + (h - lineHeight) / 2, plan.labelColumn - labelFieldGap);
                const int fieldX = cellX + plan.labelColumn;
                if(row.isGroup)
                    placeGroup(row.controlId, fieldX, y, cellWidth - plan.labelColumn);
                else
                    placeField(row.controlId, fieldX, y, cellWidth - plan.labelColumn);
            }
            // The height of the row is added once the last cell of the row was placed
            if(!plan.twoColumns || i % 2 == 1 || i + 1 == spec.rows.size())
                y += rowHeight;
        }

        if(spec.statusId)
        {
            auto* status = wnd.getCtrl<ctrlText>(spec.statusId);
            const std::string text = wrapText(*NormalFont, rawStatus, width);
            if(status->getText() != text)
                status->setText(text);
            wrappedStatus = text;
            status->setMaxWidth(static_cast<unsigned short>(std::clamp(width, 1, 65535)));
            y += gap;
            setPos(*status, DrawPoint(x + width / 2, y));
            y += plan.lines * lineHeight;
        }

        y += gap; // the gap before the button row
        std::vector<ctrlTextButton*> buttons;
        if(auto* primary = wnd.getCtrl<ctrlTextButton>(spec.primaryId))
            buttons.push_back(primary);
        if(spec.secondaryId)
        {
            if(auto* secondary = wnd.getCtrl<ctrlTextButton>(spec.secondaryId))
                buttons.push_back(secondary);
        }
        if(showBack && spec.backId)
        {
            if(auto* back = wnd.getCtrl<ctrlTextButton>(spec.backId))
                buttons.push_back(back);
        }
        const int count = static_cast<int>(buttons.size());
        if(count > 0)
        {
            const int each = std::max(1, (width - (count - 1) * pageGap) / count);
            int bx = x;
            for(ctrlTextButton* button : buttons)
            {
                place(*button, DrawPoint(bx, y), size(each, h));
                bx += each + pageGap;
            }
            y += h;
        }
        return y + edgeMargin;
    }

    /// Height of the heading of a full screen page (broken into lines if it is too wide for the column)
    int titleHeight(const IngameWindow& wnd, const int columnWidth)
    {
        const std::string headline = wrapText(*LargeFont, wnd.getTitle(), columnWidth - 2 * pageMargin);
        return countLines(headline) * static_cast<int>(LargeFont->getHeight()) + pageGap;
    }

    /// Place the dialog: a window centered above the room of a typical keyboard (it stays where it is when the keyboard
    /// comes), or a full screen page that ends above the real keyboard. Returns the rectangle for the content.
    Rect placeConnect(IngameWindow& wnd, const Extent& content, const bool asWindow)
    {
        ControlState& state = WindowAccess::state(wnd);
        const SkinMetrics metrics = getSkinMetrics();
        const Extent screen = VIDEODRIVER.getRenderSize();
        // Re-center when the screen changed (turning the device, dragging the window), not when the keyboard came
        const unsigned signature = screen.x * 100000u + screen.y;
        if(signature != state.placedKeyboard)
        {
            state.placedKeyboard = signature;
            state.selfPlaced = false;
        }
        if(asWindow)
        {
            const Rect safe = getSafeAreaAboveTypicalKeyboard();
            const Extent windowSize = content + Extent(2 * metrics.sideBorder, metrics.titleHeight + metrics.bottomBar);
            state.fullScreen = false;
            WindowAccess::contentOffset(wnd) = Extent(metrics.sideBorder, metrics.titleHeight);
            WindowAccess::contentOffsetEnd(wnd) = Extent(metrics.sideBorder, metrics.bottomBar);
            WindowAccess::contentHeight(wnd) = static_cast<unsigned short>(content.y);
            wnd.Window::resize(windowSize);
            if(!state.selfPlaced)
            {
                state.selfPlaced = true;
                wnd.setPos(
                  DrawPoint(safe.left + (static_cast<int>(safe.getSize().x) - static_cast<int>(windowSize.x)) / 2,
                            safe.top + (static_cast<int>(safe.getSize().y) - static_cast<int>(windowSize.y)) / 2),
                  false);
            }
            keepInWindowArea(wnd);
            return Rect(DrawPoint(static_cast<int>(metrics.sideBorder), static_cast<int>(metrics.titleHeight)),
                        content);
        }
        // Full screen page without a frame
        state.fullScreen = true;
        state.selfPlaced = false;
        WindowAccess::contentOffset(wnd) = WindowAccess::contentOffsetEnd(wnd) = Extent(0, 0);
        WindowAccess::contentHeight(wnd) = static_cast<unsigned short>(screen.y);
        wnd.Window::resize(screen);
        wnd.setPos(DrawPoint(0, 0), false);
        return getSafeAreaAboveKeyboard();
    }

    /// Lays the page out again when the status text or the keyboard changes (the status is broken into lines of the
    /// width of the page), and scrolls to the field that gets the focus
    class ConnectWatcher : public Window
    {
    public:
        explicit ConnectWatcher(IngameWindow& wnd) : Window(&wnd, connectWatcherId, DrawPoint(0, 0), Extent(0, 0)) {}

        PageBody body;
        ConnectSpec spec;
        std::string rawStatus, wrappedStatus;

    protected:
        void drawImpl() override
        {
            auto& wnd = static_cast<IngameWindow&>(*getParent());
            const auto* status = spec.statusId ? wnd.getCtrl<ctrlText>(spec.statusId) : nullptr;
            // The keyboard came, went or changed its height: the layout is the same (decided on the typical keyboard),
            // only a page takes the room above the real keyboard
            const unsigned keyboard = getKeyboardHeight();
            if((status && status->getText() != wrappedStatus) || keyboard != lastKeyboard_)
            {
                lastKeyboard_ = keyboard;
                layoutConnect(wnd, spec);
            }
            // Only when the focus moves (Tab, Enter in a field, a tap), not in every frame
            const ctrlEdit* focused = nullptr;
            for(const ConnectRow& row : spec.rows)
            {
                if(row.isGroup)
                    continue;
                if(const auto* edit = wnd.getCtrl<ctrlEdit>(row.controlId))
                {
                    if(edit->hasFocus())
                        focused = edit;
                }
            }
            if(focused != lastFocused_)
            {
                lastFocused_ = focused;
                if(focused)
                    body.panel().ensureVisible(*focused, true);
            }
        }

    private:
        const ctrlEdit* lastFocused_ = nullptr;
        unsigned lastKeyboard_ = 0;
    };
} // namespace

void setupConnectWindow(IngameWindow& wnd, const ConnectSpec& spec, const bool addBack)
{
    if(!isTouchDevice())
        return;
    if(addBack)
        wnd.addTextButton(connectBackId, DrawPoint(0, 0), Extent(100, 40), TextureColor::Red1, _("Back"), NormalFont);
    wnd.addText(connectTitleId, DrawPoint(0, 0), wnd.getTitle(), COLOR_YELLOW, FontStyle::CENTER, LargeFont);
    auto* watcher = wnd.addCtrl(std::make_unique<ConnectWatcher>(wnd));
    watcher->spec = spec;
    // The labels, fields, groups, the status text and the buttons are in the scrolling middle, the heading and (in a
    // window) the close button of the frame stay where they are.
    std::vector<unsigned> ids;
    for(const ConnectRow& row : spec.rows)
    {
        ids.push_back(row.labelId);
        ids.push_back(row.controlId);
    }
    if(spec.statusId)
        ids.push_back(spec.statusId);
    ids.push_back(spec.primaryId);
    if(spec.secondaryId)
        ids.push_back(spec.secondaryId);
    if(spec.backId)
        ids.push_back(spec.backId);
    watcher->body.create(wnd, pageBodyId, ids);
    WindowAccess::state(wnd).selfLayout = [&wnd, spec] { layoutConnect(wnd, spec); };
    layoutConnect(wnd, spec);
}

bool handleConnectButton(IngameWindow& wnd, const unsigned ctrlId)
{
    if(ctrlId != connectBackId)
        return false;
    wnd.close();
    return true;
}

void layoutConnect(IngameWindow& wnd, const ConnectSpec& spec)
{
    auto* watcher = wnd.getCtrl<ConnectWatcher>(connectWatcherId);
    auto* title = wnd.getCtrl<ctrlText>(connectTitleId);
    auto* back = spec.backId ? wnd.getCtrl<ctrlTextButton>(spec.backId) : nullptr;
    auto* status = spec.statusId ? wnd.getCtrl<ctrlText>(spec.statusId) : nullptr;
    if(!watcher || !title || !wnd.getCtrl<ctrlTextButton>(spec.primaryId))
        return;
    // The text of the status as the window set it (the page breaks it into lines)
    if(status && status->getText() != watcher->wrappedStatus)
        watcher->rawStatus = status->getText();
    const std::string& rawStatus = watcher->rawStatus;

    const SkinMetrics metrics = getSkinMetrics();
    const Extent frame(2 * metrics.sideBorder, metrics.titleHeight + metrics.bottomBar);
    // The decision is made on the room above a TYPICAL keyboard (not the real one), so it does not change when the
    // keyboard comes. It only depends on the size of the screen: a window if it fits, else a full screen page.
    const Rect windowArea = getSafeAreaAboveTypicalKeyboard();
    const int available =
      std::max(1, static_cast<int>(windowArea.getSize().x) - static_cast<int>(frame.x) - 2 * windowMargin);
    Plan windowPlan = makePlan(wnd, spec, rawStatus, available, /*preferLabelsAbove=*/false, /*twoColumns=*/false);
    const bool windowFits =
      windowPlan.columnWidth + static_cast<int>(frame.x) + 2 * windowMargin <= static_cast<int>(windowArea.getSize().x)
      && windowPlan.height + static_cast<int>(frame.y) + 2 * windowMargin <= static_cast<int>(windowArea.getSize().y);
    if(windowFits)
    {
        // The roomier, listed form (labels above the fields) if it still fits, otherwise the compact one
        const Plan roomy = makePlan(wnd, spec, rawStatus, available, /*preferLabelsAbove=*/true, /*twoColumns=*/false);
        if(roomy.columnWidth + static_cast<int>(frame.x) + 2 * windowMargin <= static_cast<int>(windowArea.getSize().x)
           && roomy.height + static_cast<int>(frame.y) + 2 * windowMargin <= static_cast<int>(windowArea.getSize().y))
            windowPlan = roomy;
    }

    const Rect content = placeConnect(
      wnd, Extent(static_cast<unsigned>(windowPlan.columnWidth), static_cast<unsigned>(windowPlan.height)), windowFits);
    const bool fullScreen = isFullScreenWindow(wnd);
    const int contentWidth = static_cast<int>(content.getSize().x);

    Plan plan = windowPlan;
    if(fullScreen)
    {
        // The page decides on the typical keyboard room (fixed), so it does not change when the keyboard comes. A
        // single column if it fits; a wide, low screen gets two columns side by side instead of scrolling.
        plan = makePlan(wnd, spec, rawStatus, contentWidth, /*preferLabelsAbove=*/false, /*twoColumns=*/false);
        const int typicalHeight = static_cast<int>(getSafeAreaAboveTypicalKeyboard().getSize().y);
        if(plan.height > typicalHeight - pageTopMargin - pageBottomMargin)
            plan = makePlan(wnd, spec, rawStatus, contentWidth, /*preferLabelsAbove=*/false, /*twoColumns=*/true);
    }

    const int columnWidth = plan.columnWidth;
    const int columnLeft = content.left + (contentWidth - columnWidth) / 2;

    // Heading of a full screen page (a window has the title bar), broken into lines if it is too wide
    int top = content.top + (fullScreen ? pageTopMargin : 0);
    const bool showTitle = fullScreen && static_cast<int>(content.getSize().y) >= titleMinHeight;
    title->setVisible(showTitle);
    if(showTitle)
    {
        const std::string headline = wrapText(*LargeFont, wnd.getTitle(), columnWidth - 2 * pageMargin);
        if(title->getText() != headline)
            title->setText(headline);
        title->setMaxWidth(static_cast<unsigned short>(std::clamp(columnWidth, 1, 65535)));
        setPos(*title, DrawPoint(content.left + contentWidth / 2, top));
        top += titleHeight(wnd, columnWidth);
    }

    // Back is only in the page (a window has the close button of its frame) unless the window closes with it
    const bool showBack = fullScreen || spec.backAlwaysShown;
    if(back)
        back->setVisible(showBack);

    // The scrolling middle: everything (rows, status, buttons, Back) close together, no empty space
    const Rect bounds(columnLeft, top, static_cast<unsigned>(columnWidth),
                      static_cast<unsigned>(std::max(1, static_cast<int>(content.bottom) - top)));
    watcher->body.setBounds(bounds);
    const int height = placeControls(wnd, spec, rawStatus, watcher->wrappedStatus, plan, showBack);
    watcher->body.setContentHeight(static_cast<unsigned>(std::max(1, height)));
}

} // namespace touch
