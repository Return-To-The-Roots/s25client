// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "libsiedler2/ColorRGB.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include <vector>

namespace touch {

/// Pixels with alpha (0 = transparent). Pure calculations without OpenGL: the window skin derives its images from the
/// original graphics in memory with them
using Image = libsiedler2::PixelBufferBGRA;
/// The colors an image may consist of
using Palette = std::vector<libsiedler2::ColorRGB>;

/// New size by averaging the area every new pixel covers. The colors are weighted with their alpha, so transparent
/// pixels do not darken the edge of a graphic
Image resizeArea(const Image& src, unsigned width, unsigned height);

/// Like ResizeArea, but keeps the edges of pixel art harder (every pixel is enlarged 4 times first)
Image resizeSharp(const Image& src, unsigned width, unsigned height);

/// Hard edges and only colors of the palette: alpha from 128 on becomes opaque, less becomes transparent.
/// Every color becomes the nearest color of the palette (the first one if two are equally near)
Image snapToPalette(const Image& src, const Palette& palette);

/// Makes a bar higher without distorting it: the top rows and the bottom rows stay, the rows bandFrom..bandTo-1 in
/// between are repeated mirrored (period 2 * (bandTo - bandFrom)), so no seam appears. Only the columns
/// x0..x0+width-1 of src are used
Image stretchVertically(const Image& src, unsigned x0, unsigned width, unsigned newHeight, unsigned top,
                        unsigned bottom, unsigned bandFrom, unsigned bandTo);

/// An image at a position relative to a common anchor point
struct PlacedImage
{
    const Image* image;
    /// Top left corner relative to the anchor
    Position pos;
};

/// Images combined into one, the first one at the bottom
struct Composite
{
    Image image;
    /// Position of the anchor inside the image (negative if the image starts at the anchor)
    Position anchor;
};

/// Puts the images on top of each other, the result is just large enough for all of them
Composite compose(const std::vector<PlacedImage>& parts);

/// Area of the pixels with an alpha larger than 40 (empty rectangle if there are none)
Rect opaqueBounds(const Image& img);

/// The part of the image inside of area. What is outside of the image is transparent
Image crop(const Image& img, const Rect& area);

} // namespace touch
