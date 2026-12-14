// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include <array>

namespace touch {

/// Cuts all drawing to the given rectangle for its lifetime. Nested scopes intersect and restore the previous scissor
/// box.
class ClipScope
{
public:
    /// Intersect the active clip region with viewRect and update glScissor
    explicit ClipScope(const Rect& viewRect);
    ~ClipScope();
    ClipScope(const ClipScope&) = delete;
    ClipScope& operator=(const ClipScope&) = delete;

private:
    bool active_;
    std::array<int, 4> oldBox_ = {0, 0, 0, 0};
};

} // namespace touch
