// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "touch/TableSort.h"

class ctrlTable;

namespace touch {

/// An invisible control that holds a sort bar and keeps it in sync every frame: for windows, which have no layout
/// function that runs every frame (desktops call Sync() from their page)
class SortBarHolder : public Window
{
public:
    SortBarHolder(Window& owner, unsigned id, ctrlTable& table);
    /// Access the managed sort bar
    TableSortBar& bar() { return bar_; }

protected:
    /// Synchronize the sort bar with the table on each frame
    void drawImpl() override { bar_.sync(); }

private:
    TableSortBar bar_;
};

} // namespace touch
