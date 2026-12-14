// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "driver/ScreenInsets.h"
#include <vector>

/// Screen sizes that the layout tests of the touch UI run at (shared by the survey and the tests of single pages)
namespace layoutSizes {

struct Size
{
    unsigned x, y;
    const char* name;
};

/// iPad Pro 11" (portrait/landscape), halves and thirds of it, the smallest iPad window, iPhone 13 mini, and flat or
/// narrow windows as they come up when a window is dragged
inline const std::vector<Size> sizes = {
  {1194, 834, "iPad landscape"}, {834, 1194, "iPad portrait"},  {597, 834, "iPad half"},
  {420, 834, "iPad narrow"},     {375, 812, "iPhone portrait"}, {812, 375, "iPhone landscape"},
  {375, 375, "smallest window"}, {600, 375, "flat 600"},        {1194, 375, "flat 1194"},
  {1194, 500, "low 1194"},       {520, 700, "mid portrait"},    {1194, 1668, "iPad tall"},
};

/// Sizes with the parts of the screen that the notch, the Dynamic Island and the home indicator cover. The usable area
/// is the safe area then.
struct InsetCase
{
    Size size;
    ScreenInsets insets;
};
inline const std::vector<InsetCase> insetCases = {
  {{375, 812, "iPhone portrait insets"}, ScreenInsets{47, 0, 34, 0}},
  {{812, 375, "iPhone landscape insets"}, ScreenInsets{0, 47, 21, 47}},
  {{834, 1194, "iPad portrait insets"}, ScreenInsets{24, 0, 20, 0}},
};

} // namespace layoutSizes
