// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/PageSaveLoad.h"
#include "Loader.h"
#include "Window.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "ingameWindows/iwSave.h"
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
#include <mygettext/mygettext.h>

namespace touch {

namespace {
    // Measures of the page (all in GUI pixels). The shared ones (margins, gaps) are in PageTools.h.
    /// Size of the content when the window is shown as a window (as large as the classic window): loading, saving
    /// (which has the row for the auto-save interval in addition)
    constexpr Extent loadContent(696, 385);
    constexpr Extent saveContent(696, 415);
    constexpr int windowContentMargin = 16;
    /// The table shows at least the header and this many rows
    constexpr unsigned minTableRows = 3;
    /// The rows of a full screen page are cards: the name of the file, below it the map and the times
    const CardColumns saveCards{0, {1, 2, 3}};
    /// The "Back" button of a full screen page is at most this wide (it is centered)
    constexpr unsigned backButtonMaxWidth = 240;
    /// The combo box for the interval is at least / at most this wide. Narrower: its label is above it.
    constexpr int comboMinWidth = 130;
    constexpr int comboMaxWidth = 260;
    /// A full screen page shows a heading if it is at least this high
    constexpr int titleMinHeight = 560;

    void setPos(Window& wnd, const DrawPoint& pos)
    {
        if(wnd.getPos() != pos)
            wnd.setPos(pos);
    }

    Extent size(const int w, const int h)
    {
        return Extent(static_cast<unsigned>(std::max(1, w)), static_cast<unsigned>(std::max(1, h)));
    }
} // namespace

void setupSaveLoadWindow(iwSaveLoad& wnd)
{
    if(!isTouchDevice())
        return;
    wnd.addTextButton(saveLoadBackId, DrawPoint(0, 0), Extent(100, 40), TextureColor::Red1, _("Back"), NormalFont);
    wnd.addText(saveLoadTitleId, DrawPoint(0, 0), wnd.getTitle(), COLOR_YELLOW, FontStyle::CENTER, LargeFont);
    // The cards of the full screen page have no header to sort by
    if(auto* table = wnd.getCtrl<ctrlTable>(saveLoadTableId))
        addSortBar(wnd, *table);
    WindowAccess::state(wnd).selfLayout = [&wnd] { layoutSaveLoad(wnd); };
    layoutSaveLoad(wnd);
}

bool handleSaveLoadButton(iwSaveLoad& wnd, const unsigned ctrlId)
{
    if(ctrlId != saveLoadBackId)
        return false;
    wnd.close();
    return true;
}

void layoutSaveLoad(iwSaveLoad& wnd)
{
    auto* table = wnd.getCtrl<ctrlTable>(saveLoadTableId);
    auto* filename = wnd.getCtrl<Window>(saveLoadFilenameId);
    auto* button = wnd.getCtrl<Window>(saveLoadButtonId);
    auto* folder = wnd.getCtrl<ctrlText>(saveLoadFolderTextId);
    auto* autoSaveText = wnd.getCtrl<ctrlText>(saveLoadAutoSaveTextId);
    auto* autoSaveCombo = wnd.getCtrl<Window>(saveLoadAutoSaveComboId);
    auto* title = wnd.getCtrl<ctrlText>(saveLoadTitleId);
    auto* back = wnd.getCtrl<ctrlTextButton>(saveLoadBackId);
    if(!table || !filename || !button || !folder || !title || !back)
        return;
    // Only the window for saving has the interval (it adds it after the base class was built)
    const bool isSave = autoSaveText && autoSaveCombo;

    const Rect content = placeSelfLaidOutWindow(wnd, isSave ? saveContent : loadContent, isSave);
    const bool fullScreen = isFullScreenWindow(wnd);
    const int h = static_cast<int>(pageControlHeight());
    const int lineHeight = static_cast<int>(NormalFont->getHeight());
    const int margin = fullScreen ? pageMargin : windowContentMargin;
    const int x = content.left + margin;
    const int width = std::max(1, static_cast<int>(content.getSize().x) - 2 * margin);

    // The lower block, from the bottom up: Back (full screen only), interval (save only), file name with its button,
    // the folder
    back->setVisible(fullScreen);
    int bottom;
    if(fullScreen)
        bottom = layoutFooter(content, {ctrls(wnd, {saveLoadBackId})}, false, backButtonMaxWidth).top - pageGap;
    else
        bottom = content.bottom - margin;

    if(isSave)
    {
        // "Auto-Save every:" and the combo box in a row, the label above the box if there is not enough room
        const int labelWidth = static_cast<int>(NormalFont->getWidth(autoSaveText->getText()));
        const bool stacked = labelWidth + pageGap + comboMinWidth > width;
        const int rowHeight = stacked ? lineHeight + 4 + h : h;
        const int y = bottom - rowHeight;
        // The label is aligned to the right and centered vertically at its position (as in the classic window)
        if(stacked)
        {
            setPos(*autoSaveText, DrawPoint(x + labelWidth, y + lineHeight / 2));
            place(*autoSaveCombo, DrawPoint(x, y + lineHeight + 4), size(std::min(width, comboMaxWidth), h));
        } else
        {
            setPos(*autoSaveText, DrawPoint(x + labelWidth, y + h / 2));
            place(*autoSaveCombo, DrawPoint(x + labelWidth + pageGap, y),
                  size(std::min(width - labelWidth - pageGap, comboMaxWidth), h));
        }
        bottom = y - pageGap;
    }

    // The file name is as wide as possible, its button is square
    const int rowY = bottom - h;
    place(*button, DrawPoint(x + width - h, rowY), size(h, h));
    place(*filename, DrawPoint(x, rowY), size(width - h - pageGap, h));
    bottom = rowY - pageGap;

    // The table gets all the rest, at least its header and a few rows. The heading and the folder are only there if
    // they leave that room (the folder is only an information).
    TableSortBar* sortBar = findSortBar(wnd);
    // Cards are sorted with the dropdown above the table, a table with headers by tapping them
    const int sortRowHeight = fullScreen && sortBar ? h + pageGap : 0;
    const int minTableHeight = prepareTable(*table, fullScreen, saveCards, minTableRows) + sortRowHeight;
    int top = content.top + (fullScreen ? pageTopMargin : margin);
    const int folderHeight = static_cast<int>(SmallFont->getHeight()) + pageGap;
    const bool folderFits = static_cast<int>(SmallFont->getWidth(folder->getText())) <= width;
    const bool showFolder = folderFits && bottom - folderHeight - top >= minTableHeight;
    folder->setVisible(showFolder);
    if(showFolder)
    {
        bottom -= folderHeight;
        setPos(*folder, DrawPoint(x, bottom + pageGap));
        folder->setMaxWidth(static_cast<unsigned short>(std::clamp(width, 1, 65535)));
    }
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
    place(*table, DrawPoint(x, top), size(width, bottom - top));
}

} // namespace touch
