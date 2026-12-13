// Copyright (C) 2026 Settlers Freaks
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "DrawPoint.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/IRenderer.h"

// Native troop flag images contain fabric only. Brood buildings deliberately
// keep the mast separate so its position follows the nation-specific roof mount.
inline void DrawTroopFlagMast(const DrawPoint firstFlagPos)
{
    const auto top = firstFlagPos + DrawPoint(1, -3);
    const auto foot = firstFlagPos + DrawPoint(1, 14);
    VIDEODRIVER.GetRenderer()->DrawLine(top, foot, 1, 0xFF644A2C);
}
