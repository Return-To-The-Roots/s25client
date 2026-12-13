// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "glArchivItem_BitmapBase.h"
#include "glArchivItem_Bitmap_Raw.h"
#include "libsiedler2/ArchivItem_Bitmap_Player.h"
#include "s25util/colors.h"
#include <memory>

/// Klasse für GL-Player-Bitmaps.
class glArchivItem_Bitmap_Player : public libsiedler2::ArchivItem_Bitmap_Player, public glArchivItem_BitmapBase
{
public:
    glArchivItem_Bitmap_Player() = default;
    ~glArchivItem_Bitmap_Player() override = default;
    glArchivItem_Bitmap_Player(const glArchivItem_Bitmap_Player& item)
        : ArchivItem_BitmapBase(item), ArchivItem_Bitmap_Player(item), glArchivItem_BitmapBase(item)
    {}
    RTTR_CLONEABLE(glArchivItem_Bitmap_Player)

    /// Opt-in for Brood action sprites; other player art is unchanged.
    void EnableProjectedWorkShadow(const libsiedler2::ArchivItem_Palette* palette);
    bool HasProjectedWorkShadow() const { return bool(projectedWorkShadow_); }

    /// Draw the texture in the given rect, stretching if required
    /// equivalent to Draw(destArea, {0, 0, 0, 0}, color)
    void DrawFull(const Rect& destArea, unsigned color, unsigned player_color = COLOR_WHITE);
    /// Draw the texture to the given position with full size
    /// equivalent to Draw({dst, 0, 0}, {0, 0, 0, 0}, color, player_color)
    void DrawFull(const DrawPoint& dst, unsigned color, unsigned player_color);
    virtual void DrawFull(const Position& dstPos, unsigned color = COLOR_WHITE) override;
    /// Draw in player colors
    void drawForPlayer(const DrawPoint& dst, unsigned playerColor);
    void Draw(Rect dstArea, Rect srcArea, unsigned color = COLOR_WHITE) override;

protected:
    void Draw(Rect dstArea, Rect srcArea, unsigned color = COLOR_WHITE, unsigned player_color = COLOR_WHITE);
    void FillTexture() override;
    Extent CalcTextureSize() const override;

private:
    std::unique_ptr<glArchivItem_Bitmap_Raw> projectedWorkShadow_;
};
