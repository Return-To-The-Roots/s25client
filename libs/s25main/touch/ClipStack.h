// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include <vector>

namespace touch {

/// A rectangle in view units (the units of Window coordinates), half open: [left, right) x [top, bottom)
struct ClipRect
{
    int left, top, right, bottom;
};

/// Convert a Rect to a normalized half-open ClipRect
ClipRect makeClipRect(const Rect& rect);
/// Return the intersection of two ClipRects
ClipRect intersectClipRects(const ClipRect& first, const ClipRect& second);

/// Box for glScissor in pixels, origin at the bottom left
struct ScissorBox
{
    int x, y, width, height;
};
/// Convert a view rectangle to pixels and mirror y. Rounds outwards, so no partly visible pixel is cut off.
ScissorBox toScissorBox(const ClipRect& rect, float scaleFactor, int framebufferWidth, int framebufferHeight);

/// Nested clip rectangles in view units. Every new rectangle is intersected with the previous one.
class ClipStack
{
public:
    /// Push rect intersected with the current clip rectangle onto the stack
    void push(const Rect& rect);
    /// Pop the top clip rectangle from the stack
    void pop();
    /// True if no clip rectangle is active
    bool isEmpty() const { return rects_.empty(); }
    /// Return the active clip rectangle
    const ClipRect& getCurrent() const;

private:
    std::vector<ClipRect> rects_;
};

} // namespace touch
