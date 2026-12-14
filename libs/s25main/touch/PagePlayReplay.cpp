// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/PagePlayReplay.h"
#include "Loader.h"
#include "Window.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "ingameWindows/iwPlayReplay.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "touch/PageTools.h"
#include "touch/Scroller.h"
#include "touch/TableSort.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "touch/WindowAccess.h"
#include "touch/WindowSkin.h"
#include "s25util/colors.h"
#include <algorithm>
#include <memory>
#include <string>

namespace touch {

namespace {
    // Measures of the page (all in GUI pixels). The shared ones (margins, gaps) are in PageTools.h.
    /// Size of the content when the window is shown as a window
    constexpr Extent preferredContent(596, 315);
    constexpr int windowContentMargin = 16;
    /// The table shows at least the header and this many rows
    constexpr unsigned minTableRows = 3;
    /// The rows of a full screen page are cards: the name of the file, below it the date, the length and the players
    const CardColumns replayCards{0, {1, 3, 2}};
    /// A full screen page shows a heading if it is at least this high
    constexpr int titleMinHeight = 560;

    void setPos(Window& wnd, const DrawPoint& pos)
    {
        if(wnd.getPos() != pos)
            wnd.setPos(pos);
    }

    /// Lays the page out again when "Delete Invalid" appears, disappears or gets a new text (iwPlayReplay changes it
    /// when it reads the replays again after something was deleted)
    class ReplayWatcher : public Window
    {
    public:
        explicit ReplayWatcher(iwPlayReplay& wnd) : Window(&wnd, replayWatcherId, DrawPoint(0, 0), Extent(0, 0)) {}

    protected:
        void drawImpl() override
        {
            auto& wnd = static_cast<iwPlayReplay&>(*getParent());
            const auto* invalid = wnd.getCtrl<ctrlTextButton>(replayDeleteInvalidId);
            if(!invalid)
                return;
            const bool visible = invalid->isVisible();
            if(visible != lastVisible_ || invalid->getText() != lastText_)
            {
                lastVisible_ = visible;
                lastText_ = invalid->getText();
                layoutPlayReplay(wnd);
            }
        }

    private:
        bool lastVisible_ = false;
        std::string lastText_;
    };
} // namespace

void setupPlayReplayWindow(iwPlayReplay& wnd)
{
    if(!isTouchDevice())
        return;
    wnd.addText(replayTitleId, DrawPoint(0, 0), wnd.getTitle(), COLOR_YELLOW, FontStyle::CENTER, LargeFont);
    wnd.addCtrl(std::make_unique<ReplayWatcher>(wnd));
    // The cards of the full screen page have no header to sort by
    if(auto* table = wnd.getCtrl<ctrlTable>(replayTableId))
        addSortBar(wnd, *table);
    WindowAccess::state(wnd).selfLayout = [&wnd] { layoutPlayReplay(wnd); };
    layoutPlayReplay(wnd);
}

void layoutPlayReplay(iwPlayReplay& wnd)
{
    auto* table = wnd.getCtrl<ctrlTable>(replayTableId);
    auto* title = wnd.getCtrl<ctrlText>(replayTitleId);
    if(!table || !title)
        return;
    const Rect content = placeSelfLaidOutWindow(wnd, preferredContent);
    const bool fullScreen = isFullScreenWindow(wnd);
    const int margin = fullScreen ? pageMargin : windowContentMargin;
    const int x = content.left + margin;
    const int width = std::max(1, static_cast<int>(content.getSize().x) - 2 * margin);

    const int footerExtraMargin = fullScreen ? 0 : (windowContentMargin - pageMargin);
    const Rect footerArea(
      content.left + footerExtraMargin, content.top,
      static_cast<unsigned>(std::max(1, static_cast<int>(content.getSize().x) - 2 * footerExtraMargin)),
      static_cast<unsigned>(std::max(1, static_cast<int>(content.getSize().y) - footerExtraMargin)));
    // Footer: all buttons in one row if they fit, else Clear, Delete Invalid and Delete selected above Back and Start
    const FooterResult footer =
      layoutFooter(footerArea,
                   {ctrls(wnd, {replayClearId, replayDeleteInvalidId, replayDeleteSelectedId}),
                    ctrls(wnd, {replayBackId, replayStartId})},
                   true);

    // The table gets all the rest, at least its header and a few rows; the heading only if that leaves the room
    TableSortBar* sortBar = findSortBar(wnd);
    // Cards are sorted with the dropdown above the table, a table with headers by tapping them
    const int h = static_cast<int>(pageControlHeight());
    const int sortRowHeight = fullScreen && sortBar ? h + pageGap : 0;
    const int minTableHeight = prepareTable(*table, fullScreen, replayCards, minTableRows) + sortRowHeight;
    const int bottom = footer.top - pageGap;
    int top = content.top + (fullScreen ? pageTopMargin : margin);
    const int titleHeight = static_cast<int>(LargeFont->getHeight()) + pageGap;
    const bool showTitle = fullScreen && static_cast<int>(content.getSize().y) >= titleMinHeight
                           && bottom - titleHeight - top >= minTableHeight;
    title->setVisible(showTitle);
    if(showTitle)
    {
        setPos(*title, DrawPoint(content.left + static_cast<int>(content.getSize().x) / 2, top));
        top += titleHeight;
    }
    if(sortBar)
    {
        sortBar->setVisible(sortRowHeight > 0);
        if(sortRowHeight > 0)
        {
            sortBar->placeRow(x, top, static_cast<unsigned>(width), static_cast<unsigned>(h));
            top += sortRowHeight;
        }
    }
    place(*table, DrawPoint(x, top),
          Extent(static_cast<unsigned>(width), static_cast<unsigned>(std::max(1, bottom - top))));
}

} // namespace touch
