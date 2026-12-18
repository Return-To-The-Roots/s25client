// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "RectOutput.h"
#include "touch/PixelOps.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <ostream>
#include <set>

// Only synthetic images: no graphics of the game are needed (and none may be in the repository)

namespace libsiedler2 {
std::ostream& operator<<(std::ostream& os, const ColorBGRA& clr)
{
    return os << "BGRA(" << unsigned(clr.getBlue()) << "," << unsigned(clr.getGreen()) << "," << unsigned(clr.getRed())
              << "," << unsigned(clr.getAlpha()) << ")";
}
} // namespace libsiedler2

namespace {
using libsiedler2::ColorBGRA;
using libsiedler2::ColorRGB;
using touch::Image;

Image makeImage(const unsigned w, const unsigned h, const ColorBGRA clr)
{
    return Image(static_cast<uint16_t>(w), static_cast<uint16_t>(h), clr);
}

constexpr ColorBGRA red(0, 0, 255, 255);
constexpr ColorBGRA blue(255, 0, 0, 255);
constexpr ColorBGRA black(0, 0, 0, 255);
constexpr ColorBGRA white(255, 255, 255, 255);
constexpr ColorBGRA clear(0, 0, 0, 0);

/// Whether a value of an image is the expected one, up to a rounding error
bool isNear(unsigned value, unsigned expected, unsigned maxDifference)
{
    return static_cast<unsigned>(std::abs(static_cast<int>(value) - static_cast<int>(expected))) <= maxDifference;
}
} // namespace

BOOST_AUTO_TEST_SUITE(TouchPixelOps)

BOOST_AUTO_TEST_CASE(ResizeAreaKeepsSingleColor)
{
    const Image src = makeImage(8, 8, red);
    for(const auto size : {Extent(3, 5), Extent(8, 8), Extent(20, 11)})
    {
        const Image dst = touch::resizeArea(src, size.x, size.y);
        BOOST_TEST_REQUIRE(dst.getWidth() == size.x);
        BOOST_TEST_REQUIRE(dst.getHeight() == size.y);
        for(unsigned y = 0; y < size.y; ++y)
        {
            for(unsigned x = 0; x < size.x; ++x)
                BOOST_TEST_REQUIRE(dst.get(x, y) == red);
        }
    }
}

BOOST_AUTO_TEST_CASE(ResizeAreaAveragesCheckerboard)
{
    Image src = makeImage(2, 2, black);
    src.set(1, 0, white);
    src.set(0, 1, white);
    const Image dst = touch::resizeArea(src, 1, 1);
    BOOST_TEST_REQUIRE(dst.getWidth() == 1u);
    BOOST_TEST(isNear(dst.get(0, 0).getRed(), 128, 2));
    BOOST_TEST(isNear(dst.get(0, 0).getGreen(), 128, 2));
    BOOST_TEST(isNear(dst.get(0, 0).getBlue(), 128, 2));
    BOOST_TEST(dst.get(0, 0).getAlpha() == 255);
}

BOOST_AUTO_TEST_CASE(ResizeAreaWeightsColorByAlpha)
{
    // The transparent pixel is black. It must not darken the red one, it only makes the result more transparent
    Image src = makeImage(2, 1, clear);
    src.set(0, 0, red);
    const Image dst = touch::resizeArea(src, 1, 1);
    BOOST_TEST(dst.get(0, 0).getRed() == 255);
    BOOST_TEST(dst.get(0, 0).getGreen() == 0);
    BOOST_TEST(dst.get(0, 0).getBlue() == 0);
    BOOST_TEST(isNear(dst.get(0, 0).getAlpha(), 128, 8));
    // Nothing visible stays nothing
    const Image nothing = touch::resizeArea(makeImage(4, 4, clear), 2, 2);
    BOOST_TEST(nothing.get(1, 1).getAlpha() == 0);
}

BOOST_AUTO_TEST_CASE(ResizeSharpKeepsEdgesHard)
{
    // Left half black, right half white, as 16x16 image like the buttons of the window
    Image src = makeImage(16, 16, black);
    for(unsigned y = 0; y < 16; ++y)
    {
        for(unsigned x = 8; x < 16; ++x)
            src.set(x, y, white);
    }
    const Image dst = touch::resizeSharp(src, 27, 27);
    BOOST_TEST_REQUIRE(dst.getWidth() == 27u);
    BOOST_TEST_REQUIRE(dst.getHeight() == 27u);
    // Far from the edge nothing changes ...
    BOOST_TEST(dst.get(2, 13) == black);
    BOOST_TEST(dst.get(25, 13) == white);
    // ... and the transition takes at most 2 pixels
    unsigned numMixed = 0;
    for(unsigned x = 0; x < 27; ++x)
    {
        const unsigned value = dst.get(x, 13).getRed();
        numMixed += (value > 10 && value < 245) ? 1 : 0;
    }
    BOOST_TEST(numMixed <= 2u);
}

BOOST_AUTO_TEST_CASE(SnapToPaletteThresholdOfAlpha)
{
    const touch::Palette palette = {ColorRGB(0, 0, 0), ColorRGB(255, 255, 255)};
    Image src = makeImage(2, 1, white);
    src.set(0, 0, ColorBGRA(255, 255, 255, 127));
    src.set(1, 0, ColorBGRA(255, 255, 255, 128));
    const Image dst = touch::snapToPalette(src, palette);
    BOOST_TEST(dst.get(0, 0).getAlpha() == 0);
    BOOST_TEST(dst.get(1, 0).getAlpha() == 255);
}

BOOST_AUTO_TEST_CASE(SnapToPaletteUsesOnlyPaletteColors)
{
    const touch::Palette palette = {ColorRGB(0, 0, 0), ColorRGB(255, 255, 255), ColorRGB(200, 0, 0),
                                    ColorRGB(10, 20, 220)};
    Image src(16, 16);
    for(unsigned y = 0; y < 16; ++y)
    {
        for(unsigned x = 0; x < 16; ++x)
            src.set(x, y, ColorBGRA(uint8_t(x * 16), uint8_t(y * 16), uint8_t(x * y), 255));
    }
    const Image dst = touch::snapToPalette(src, palette);
    std::set<std::array<unsigned, 3>> used;
    for(unsigned y = 0; y < 16; ++y)
    {
        for(unsigned x = 0; x < 16; ++x)
        {
            const ColorBGRA clr = dst.get(x, y);
            BOOST_TEST_REQUIRE(clr.getAlpha() == 255);
            used.insert({clr.getRed(), clr.getGreen(), clr.getBlue()});
        }
    }
    for(const auto& clr : used)
    {
        BOOST_TEST_CONTEXT("color " << clr[0] << "," << clr[1] << "," << clr[2])
        {
            BOOST_TEST(std::count(palette.begin(), palette.end(), ColorRGB(clr[0], clr[1], clr[2])) == 1);
        }
    }
}

BOOST_AUTO_TEST_CASE(SnapToPaletteFindsNearestColor)
{
    const touch::Palette palette = {ColorRGB(0, 0, 0), ColorRGB(255, 255, 255), ColorRGB(200, 0, 0)};
    Image src = makeImage(4, 1, black);
    src.set(0, 0, ColorBGRA(10, 10, 190, 255));   // reddish
    src.set(1, 0, ColorBGRA(190, 200, 200, 255)); // light
    src.set(2, 0, ColorBGRA(5, 5, 5, 255));
    src.set(3, 0, ColorBGRA(250, 250, 250, 255));
    const Image dst = touch::snapToPalette(src, palette);
    BOOST_TEST(dst.get(0, 0) == ColorBGRA(0, 0, 200, 255));
    BOOST_TEST(dst.get(1, 0) == white);
    BOOST_TEST(dst.get(2, 0) == black);
    BOOST_TEST(dst.get(3, 0) == white);
}

BOOST_AUTO_TEST_CASE(SnapToPaletteTakesFirstOfEqualColors)
{
    // (5,0,0) is exactly as far from the first as from the second color
    const touch::Palette palette = {ColorRGB(0, 0, 0), ColorRGB(10, 0, 0)};
    Image src = makeImage(1, 1, ColorBGRA(0, 0, 5, 255));
    BOOST_TEST(touch::snapToPalette(src, palette).get(0, 0) == black);
    const touch::Palette reversed = {ColorRGB(10, 0, 0), ColorRGB(0, 0, 0)};
    BOOST_TEST(touch::snapToPalette(src, reversed).get(0, 0) == ColorBGRA(0, 0, 10, 255));
}

BOOST_AUTO_TEST_CASE(StretchVerticallyMirrorsTheBand)
{
    // One column, the gray value shows the source row
    Image src(3, 8);
    for(unsigned y = 0; y < 8; ++y)
    {
        for(unsigned x = 0; x < 3; ++x)
            src.set(x, y, ColorBGRA(uint8_t(y), uint8_t(y), uint8_t(y), 255));
    }
    // Top 2 rows and bottom row fixed, rows 2 and 3 are the band
    const Image dst = touch::stretchVertically(src, 1, 2, 10, 2, 1, 2, 4);
    BOOST_TEST_REQUIRE(dst.getWidth() == 2u);
    BOOST_TEST_REQUIRE(dst.getHeight() == 10u);
    const std::array<unsigned, 10> expected = {0, 1, 2, 3, 3, 2, 2, 3, 3, 7};
    for(unsigned y = 0; y < 10; ++y)
    {
        BOOST_TEST_CONTEXT("row " << y)
        {
            for(unsigned x = 0; x < 2; ++x)
                BOOST_TEST(dst.get(x, y).getRed() == expected[y]);
        }
    }
}

BOOST_AUTO_TEST_CASE(StretchVerticallyUsesOnlyTheGivenColumns)
{
    Image src(4, 6, clear);
    src.set(1, 3, red);
    src.set(3, 3, blue);
    src.set(1, 4, red);
    // Columns 1 and 2 only, as high as before: nothing changes
    const Image same = touch::stretchVertically(src, 1, 2, 6, 2, 2, 2, 4);
    BOOST_TEST_REQUIRE(same.getWidth() == 2u);
    for(unsigned y = 0; y < 6; ++y)
    {
        for(unsigned x = 0; x < 2; ++x)
            BOOST_TEST(same.get(x, y) == src.get(x + 1, y));
    }
    // As high as the parts that stay: the band is dropped (row 3), the rows below it (4, 5) follow the top ones
    const Image smaller = touch::stretchVertically(src, 0, 4, 4, 2, 2, 2, 4);
    BOOST_TEST(smaller.get(1, 1).getAlpha() == 0);
    BOOST_TEST(smaller.get(1, 2) == red);
    BOOST_TEST(smaller.get(1, 3).getAlpha() == 0);
}

BOOST_AUTO_TEST_CASE(ComposePlacesImagesRelativeToTheAnchor)
{
    const Image a = makeImage(4, 4, red);
    const Image b = makeImage(2, 2, blue);
    const touch::Composite result = touch::compose({{&a, Position(-2, -3)}, {&b, Position(3, 1)}});
    // x: -2..5, y: -3..3
    BOOST_TEST_REQUIRE(result.image.getWidth() == 7u);
    BOOST_TEST_REQUIRE(result.image.getHeight() == 6u);
    BOOST_TEST(result.anchor == Position(2, 3));
    BOOST_TEST(result.image.get(0, 0) == red);
    BOOST_TEST(result.image.get(3, 3) == red);
    BOOST_TEST(result.image.get(5, 4) == blue);
    BOOST_TEST(result.image.get(6, 5) == blue);
    // Between the images
    BOOST_TEST(result.image.get(4, 0).getAlpha() == 0);
    BOOST_TEST(result.image.get(0, 5).getAlpha() == 0);
}

BOOST_AUTO_TEST_CASE(ComposeCoversWhatIsBelow)
{
    const Image bottom = makeImage(2, 2, white);
    Image top(2, 2, clear);
    top.set(0, 0, blue);
    top.set(1, 0, ColorBGRA(0, 0, 0, 128));
    const touch::Composite result = touch::compose({{&bottom, Position(0, 0)}, {&top, Position(0, 0)}});
    BOOST_TEST(result.anchor == Position(0, 0));
    BOOST_TEST(result.image.get(0, 0) == blue);
    // Half transparent black over white: gray, opaque
    BOOST_TEST(isNear(result.image.get(1, 0).getRed(), 127, 2));
    BOOST_TEST(result.image.get(1, 0).getAlpha() == 255);
    // Transparent pixels leave what is below
    BOOST_TEST(result.image.get(0, 1) == white);
    BOOST_TEST(touch::compose({}).image.getWidth() == 0u);
}

BOOST_AUTO_TEST_CASE(OpaqueBoundsIgnoresFaintPixels)
{
    Image img(10, 8, clear);
    BOOST_TEST(touch::opaqueBounds(img) == Rect());
    img.set(1, 1, ColorBGRA(0, 0, 0, 40)); // not enough
    BOOST_TEST(touch::opaqueBounds(img) == Rect());
    img.set(2, 3, ColorBGRA(0, 0, 0, 41));
    BOOST_TEST(touch::opaqueBounds(img) == Rect(2, 3, 1, 1));
    img.set(7, 5, red);
    BOOST_TEST(touch::opaqueBounds(img) == Rect(2, 3, 6, 3));
}

BOOST_AUTO_TEST_CASE(CropAllowsAreasOutsideOfTheImage)
{
    Image img = makeImage(3, 3, clear);
    img.set(0, 0, red);
    img.set(2, 2, blue);
    const Image inside = touch::crop(img, Rect(1, 1, 2, 2));
    BOOST_TEST_REQUIRE(inside.getWidth() == 2u);
    BOOST_TEST(inside.get(0, 0).getAlpha() == 0);
    BOOST_TEST(inside.get(1, 1) == blue);
    // Starts left of and above the image, ends beyond it
    const Image around = touch::crop(img, Rect(-1, -1, 6, 6));
    BOOST_TEST_REQUIRE(around.getWidth() == 6u);
    BOOST_TEST_REQUIRE(around.getHeight() == 6u);
    BOOST_TEST(around.get(0, 0).getAlpha() == 0);
    BOOST_TEST(around.get(1, 1) == red);
    BOOST_TEST(around.get(3, 3) == blue);
    BOOST_TEST(around.get(5, 5).getAlpha() == 0);
}

BOOST_AUTO_TEST_SUITE_END()
