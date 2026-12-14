// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "touch/GraphicsToken.h"
#include "touch/PixelOps.h"
#include "gameTypes/Nation.h"
#include <memory>

class glArchivItem_Bitmap_Raw;
namespace libsiedler2 {
class ArchivItem_BitmapBase;
}

namespace touch {

/// An original graphic read into memory
struct SourceImage
{
    Image image;
    /// The "null point" of the graphic: the point of it that is drawn at the given position
    Position anchor;
};

/// Pixels and anchor of a graphic of the game. Empty image if there is none (or it has no usable pixels)
SourceImage readBitmap(const libsiedler2::ArchivItem_BitmapBase* bitmap);

/// The colors of the graphics of the window itself: the textures, frame pieces, buttons and tab symbols.
/// Everything derived from the originals is snapped to the colors of the game, so it fits in. Built once from the
/// loaded files
const Palette& getFramePalette();

/// Which graphics of the buildings of the nation are loaded (and if they are those of a winter world)
GraphicsToken getGraphicsToken(Nation nation);

/// The colors of the window graphics and of the icons and graphics of all buildings of the nation (with the sails
/// of the mill and the catapult on the roof). Built from the loaded files and kept until other files are loaded
const Palette& getWindowPalette(Nation nation);

/// Texture with the pixels of the image. Its anchor is the top left corner
std::unique_ptr<glArchivItem_Bitmap_Raw> createTexture(const Image& image);

} // namespace touch
