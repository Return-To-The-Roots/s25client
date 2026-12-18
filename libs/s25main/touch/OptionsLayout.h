// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include <utility>
#include <vector>

class Window;

namespace touch {

#ifdef RTTR_TOUCH_UI

class ScrollPanel;

/// Layout of a settings menu for fingers (the options): a heading, pages of option lines that scroll, and a footer with
/// buttons. Everything stays out of the parts of the screen covered by system UI and follows every change of the screen
/// size. A line is a label with its controls: next to each other if there is room, else the label above the controls.
/// The lines come from the classic positions of the controls: controls at the same height form a line.
class OptionsPage
{
public:
    /// Touch devices: create the scroll panel for the pages and return its content, the parent of the page groups.
    /// Elsewhere the menu itself, where nothing changes.
    Window& createBody(Window& menu, unsigned panelId);
    /// The parent of the page groups (see CreateBody)
    Window& body(Window& menu) const;
    void setHeader(Window* title) { title_ = title; }
    /// The buttons of the footer, row by row from the top
    void setFooter(std::vector<std::vector<Window*>> rows) { footerRows_ = std::move(rows); }
    /// Place everything for the current screen size and the visible page. Call it after each change of the screen
    /// size and after a page was shown or hidden.
    void layout();
    /// Another page is shown: lay it out and start at its top
    void showPage();

private:
    struct Item
    {
        Window* wnd;
        /// Position relative to its page and size before the first layout
        DrawPoint classicPos;
        Extent classicSize;
    };
    struct Page
    {
        Window* group;
        std::vector<Item> items;
    };

    /// Record the classic positions and sizes of all controls on each page before the first layout
    void recordPages();

    Window* menu_ = nullptr;
    ScrollPanel* panel_ = nullptr;
    Window* title_ = nullptr;
    std::vector<std::vector<Window*>> footerRows_;
    std::vector<Page> pages_;
};

#else

class OptionsPage
{
public:
    Window& createBody(Window& menu, unsigned) { return menu; }
    Window& body(Window& menu) const { return menu; }
    void setHeader(Window*) {}
    void setFooter(const std::vector<std::vector<Window*>>&) {}
    void layout() {}
    void showPage() {}
};

#endif

} // namespace touch
