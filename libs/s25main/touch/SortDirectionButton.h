// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlButton.h"
#include "controls/ctrlTable.h"
#include <functional>

namespace touch {

/// A small button that shows a triangle: up for ascending, down for descending. It calls `onClick` when it is tapped.
/// No text: a triangle needs no translation and the fonts of the game have no such character.
class SortDirectionButton : public ctrlButton
{
public:
    SortDirectionButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc);

    /// Set the sort direction indicated by the triangle
    void setDirection(TableSortDir dir) { dir_ = dir; }
    /// Current sort direction indicated by the triangle
    TableSortDir getDirection() const { return dir_; }
    std::function<void()> onClick;

    /// Trigger onClick when released inside the button
    bool msgLeftUp(const MouseCoords& mc) override;

protected:
    /// Draw the direction triangle centered inside the button
    void drawContent() const override;

private:
    TableSortDir dir_ = TableSortDir::Ascending;
};

} // namespace touch
