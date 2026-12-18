// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/Nation.h"

class ITexture;

namespace touch {

/// Size of a cell with a building in the classic windows. The icons of the originals are made for it
constexpr unsigned classicBuildingCellSize = 36;

/// Where the large image of a building goes in a cell
struct IconFit
{
    /// Size of the image
    Extent size;
    /// Top left corner of the image relative to the top left corner of the cell
    Position topLeft;
};

/// Calculates how the large image (sprite) of a building replaces its small icon in a larger cell.
/// The building itself (baseSize: the sprite without the parts added to it, e.g. the sails of the mill) gets as large
/// as the visible part of the icon (iconBounds) times the zoom, at most, so all buildings keep the same proportion to
/// their original icon. The added parts do not shrink it: the whole sprite (spriteSize) is only made smaller if it
/// would not fit in the cell. Its center goes to the center of the visible part of the icon, which is drawn with its
/// anchor in the middle of the cell, but the sprite stays in the cell. The proportions of the sprite stay
IconFit fitIcon(const Rect& iconBounds, const Position& iconAnchor, const Extent& baseSize, const Extent& spriteSize,
                unsigned cellSize, float zoom);

/// A building image for a cell and where it goes. No texture if there is none
struct FineIcon
{
    ITexture* texture = nullptr;
    /// Top left corner relative to the top left corner of the cell
    Position topLeft = Position(0, 0);
};

/// Image of the building for a cell of the given size, calculated from its large sprite on the map with the colors
/// of the game: sharp pixels instead of the small icon enlarged. The mill has its sails and the catapult building its
/// catapult as in the icon. Calculated once and kept. There is none (the caller has to draw the original icon) if the
/// sprite is missing or the building is made differently (charburner)
FineIcon getFineBuildingIcon(Nation nation, BuildingType type, unsigned cellSize);

} // namespace touch
