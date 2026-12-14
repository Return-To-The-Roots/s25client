// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "RectOutput.h"
#include "touch/BuildingIcons.h"
#include "touch/SkinCache.h"
#include <boost/test/unit_test.hpp>
#include <string>

// Only calculations with artificial sizes: no graphics of the game are needed (and none may be in the repository)

BOOST_AUTO_TEST_SUITE(TouchBuildingIcons)

BOOST_AUTO_TEST_CASE(SpriteGetsTheSizeOfTheIconTimesZoom)
{
    // Visible part of the icon: 20x20 at (2, 2), anchor (10, 10). The sprite is flat, so its width limits the size
    const touch::IconFit fit =
      touch::fitIcon(Rect(2, 2, 20, 20), Position(10, 10), Extent(100, 50), Extent(100, 50), 54, 1.5f);
    // Factor 20 / 100 * 1.5
    BOOST_TEST(fit.size == Extent(30, 15));
    // Center of the icon: 27 + (2 + 10 - 10) * 1.5 = 30 in both directions. 22.5 is rounded up
    BOOST_TEST(fit.topLeft == Position(15, 23));
}

BOOST_AUTO_TEST_CASE(TallSpriteIsLimitedByTheHeight)
{
    const touch::IconFit fit =
      touch::fitIcon(Rect(0, 0, 30, 20), Position(15, 10), Extent(40, 80), Extent(40, 80), 54, 1.5f);
    // Factor min(30 / 40, 20 / 80) * 1.5 = 0.375
    BOOST_TEST(fit.size == Extent(15, 30));
    // The icon is centered at its anchor: the sprite is centered in the cell (27)
    BOOST_TEST(fit.topLeft == Position(20, 12));
}

BOOST_AUTO_TEST_CASE(NoZoomKeepsTheSizeOfAnEqualSprite)
{
    const touch::IconFit fit =
      touch::fitIcon(Rect(0, 0, 40, 30), Position(0, 0), Extent(40, 30), Extent(40, 30), 100, 1.f);
    BOOST_TEST(fit.size == Extent(40, 30));
    // The anchor is at the center of the cell (50) and the visible part starts at it
    BOOST_TEST(fit.topLeft == Position(50, 50));
}

BOOST_AUTO_TEST_CASE(VisiblePartOfTheIconMovesTheSprite)
{
    // Visible part left of and above the anchor: the sprite is centered there
    const touch::IconFit fit =
      touch::fitIcon(Rect(-14, -24, 20, 20), Position(0, 0), Extent(20, 20), Extent(20, 20), 54, 1.5f);
    BOOST_TEST(fit.size == Extent(30, 30));
    // Center: 27 + (-14 + 10) * 1.5 = 21 and 27 + (-24 + 10) * 1.5 = 6, which would be above the cell (-9): the image
    // stays inside with a margin of one pixel
    BOOST_TEST(fit.topLeft == Position(6, 1));
}

BOOST_AUTO_TEST_CASE(AddedPartsDoNotShrinkTheBuilding)
{
    // The icon shows 20x20 for a building of 40x40, the sails make the sprite 60x40: the building gets the size it
    // would have without them (factor 20 / 40 * 1.5), the sprite is larger
    const touch::IconFit fit =
      touch::fitIcon(Rect(0, 0, 20, 20), Position(10, 10), Extent(40, 40), Extent(60, 40), 100, 1.5f);
    BOOST_TEST(fit.size == Extent(45, 30));
}

BOOST_AUTO_TEST_CASE(SpriteWithAddedPartsStaysInTheCell)
{
    // Like the mill: icon 19x32, building 47x76, with the sails 56x99, in a cell of 54
    const touch::IconFit fit =
      touch::fitIcon(Rect(0, 0, 19, 32), Position(9, 16), Extent(47, 76), Extent(56, 99), 54, 1.5f);
    // Limited by the cell without the margin of one pixel on each side: 52 / 99
    BOOST_TEST(fit.size == Extent(29, 52));
    BOOST_TEST(fit.topLeft.y == 1);
    BOOST_TEST(fit.topLeft.x + static_cast<int>(fit.size.x) <= 53);
}

BOOST_AUTO_TEST_CASE(SpriteIsAtLeastOnePixelLarge)
{
    const touch::IconFit fit =
      touch::fitIcon(Rect(0, 0, 1, 1), Position(0, 0), Extent(200, 100), Extent(200, 100), 54, 1.f);
    BOOST_TEST(fit.size == Extent(1, 1));
}

BOOST_AUTO_TEST_CASE(ClassicCellsKeepTheOriginalIcon)
{
    // No Loader needed: the answer does not depend on any graphics
    BOOST_TEST(touch::getFineBuildingIcon(Nation::Romans, BuildingType::Mill, touch::classicBuildingCellSize).texture
               == nullptr);
    BOOST_TEST(touch::getFineBuildingIcon(Nation::Romans, BuildingType::Mill, 20).texture == nullptr);
}

BOOST_AUTO_TEST_CASE(CachedThingsAreMadeOnceForTheSameGraphics)
{
    int summerFiles = 0;
    touch::TokenCache<int, std::string> cache;
    const touch::GraphicsToken summer{&summerFiles, false};
    int made = 0;
    const auto make = [&](const char* name) {
        return [&made, name] {
            ++made;
            return std::string(name);
        };
    };
    BOOST_TEST(cache.get(1, summer, make("one")) == "one");
    BOOST_TEST(cache.get(1, summer, make("other")) == "one");
    BOOST_TEST(made == 1);
    // Other keys are independent
    BOOST_TEST(cache.get(2, summer, make("two")) == "two");
    BOOST_TEST(made == 2);
}

BOOST_AUTO_TEST_CASE(NothingOfAnotherWorldTypeIsShown)
{
    int files = 0;
    touch::TokenCache<int, std::string> cache;
    const touch::GraphicsToken summer{&files, false};
    const touch::GraphicsToken winter{&files, true};
    BOOST_TEST(cache.get(1, summer, [] { return std::string("summer"); }) == "summer");
    // A winter world loads the winter graphics: nothing of the game before is kept ...
    BOOST_TEST(cache.get(1, winter, [] { return std::string("winter"); }) == "winter");
    BOOST_TEST(cache.get(1, winter, [] { return std::string("not made"); }) == "winter");
    // ... and the other way round
    BOOST_TEST(cache.get(1, summer, [] { return std::string("summer again"); }) == "summer again");
}

BOOST_AUTO_TEST_CASE(LoadingTheFilesAgainRenewsTheCache)
{
    int firstFiles = 0, secondFiles = 0;
    touch::TokenCache<int, std::string> cache;
    BOOST_TEST(cache.get(1, {&firstFiles, false}, [] { return std::string("first game"); }) == "first game");
    BOOST_TEST(cache.get(1, {&secondFiles, false}, [] { return std::string("second game"); }) == "second game");
    const touch::GraphicsToken first{&firstFiles, false};
    BOOST_TEST((first != touch::GraphicsToken{&secondFiles, false}));
    BOOST_TEST((first == touch::GraphicsToken{&firstFiles, false}));
    BOOST_TEST((first != touch::GraphicsToken{&firstFiles, true}));
}

BOOST_AUTO_TEST_SUITE_END()
