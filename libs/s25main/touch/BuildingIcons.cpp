// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/BuildingIcons.h"
#include "Loader.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "touch/PixelOps.h"
#include "touch/SkinCache.h"
#include "touch/SkinGraphics.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace touch {
namespace {
    /// Sails of the mill, same number for every nation (nobUsual::Draw)
    constexpr unsigned millSails = 250 + 5 * 49;
    /// Catapult on the roof of the catapult building: image in rom_bobs and its offset to the building (nobUsual::Draw)
    constexpr unsigned catapultOnRoof = 1776;
    constexpr Position catapultOffset(-7, -19);

    /// Free space between the image of a building and the border of its cell
    constexpr unsigned cellMargin = 1;

    struct Entry
    {
        std::unique_ptr<glArchivItem_Bitmap_Raw> texture;
        Position topLeft = Position(0, 0);
    };

    /// The sprite of the building with everything the small icon shows as well
    Composite composeSprite(const Nation nation, const BuildingType type, const SourceImage& base,
                            std::vector<SourceImage>& extras)
    {
        std::vector<PlacedImage> parts = {{&base.image, Position(0, 0) - base.anchor}};
        if(type == BuildingType::Mill)
        {
            extras.push_back(readBitmap(LOADER.getNationImageN(nation, millSails)));
            parts.push_back({&extras.back().image, Position(0, 0) - extras.back().anchor});
        } else if(type == BuildingType::Catapult)
        {
            extras.push_back(readBitmap(LOADER.getPlayerImage("rom_bobs", catapultOnRoof)));
            parts.push_back({&extras.back().image, catapultOffset - extras.back().anchor});
        }
        return compose(parts);
    }

    Entry createEntry(const Nation nation, const BuildingType type, const unsigned cellSize)
    {
        // The charburner has its own file with different numbers
        if(type == BuildingType::Charburner)
            return {};
        const SourceImage icon = readBitmap(LOADER.getNationIcon(nation, type));
        const SourceImage sprite = readBitmap(LOADER.getNationImageN(nation, 250 + 5 * static_cast<unsigned>(type)));
        if(icon.image.getWidth() == 0 || sprite.image.getWidth() == 0)
            return {};
        // The images of the extras have to stay alive until the sprite is composed
        std::vector<SourceImage> extras;
        extras.reserve(1);
        const Composite composite = composeSprite(nation, type, sprite, extras);
        const Rect spriteBounds = opaqueBounds(composite.image);
        const Rect iconBounds = opaqueBounds(icon.image);
        if(spriteBounds == Rect() || iconBounds == Rect())
            return {};

        const Image visibleSprite = crop(composite.image, spriteBounds);
        const float zoom = static_cast<float>(cellSize) / classicBuildingCellSize;
        const Extent spriteSize(visibleSprite.getWidth(), visibleSprite.getHeight());
        const Rect baseBounds = opaqueBounds(sprite.image);
        const Extent baseSize = baseBounds == Rect() ? spriteSize : baseBounds.getSize();
        const IconFit fit = fitIcon(iconBounds, icon.anchor, baseSize, spriteSize, cellSize, zoom);
        Entry entry;
        entry.texture =
          createTexture(snapToPalette(resizeArea(visibleSprite, fit.size.x, fit.size.y), getWindowPalette(nation)));
        entry.topLeft = fit.topLeft;
        return entry;
    }
} // namespace

IconFit fitIcon(const Rect& iconBounds, const Position& iconAnchor, const Extent& baseSize, const Extent& spriteSize,
                const unsigned cellSize, const float zoom)
{
    const Extent iconSize = iconBounds.getSize();
    double factor =
      std::min(static_cast<double>(iconSize.x) / baseSize.x, static_cast<double>(iconSize.y) / baseSize.y) * zoom;
    // Keep a small margin to the border of the cell
    const double maxSize = cellSize > 2 * cellMargin ? cellSize - 2.0 * cellMargin : 1.0;
    factor = std::min(factor, std::min(maxSize / spriteSize.x, maxSize / spriteSize.y));
    IconFit fit;
    fit.size = Extent(static_cast<unsigned>(std::max(1L, std::lround(spriteSize.x * factor))),
                      static_cast<unsigned>(std::max(1L, std::lround(spriteSize.y * factor))));
    // The icon is drawn with its anchor in the middle of the cell: where is the middle of its visible part?
    const double centerX = cellSize / 2.0 + (iconBounds.left + iconSize.x / 2.0 - iconAnchor.x) * zoom;
    const double centerY = cellSize / 2.0 + (iconBounds.top + iconSize.y / 2.0 - iconAnchor.y) * zoom;
    const auto place = [cellSize](const double center, const unsigned size) {
        const long pos = std::lround(center - size / 2.0);
        const long minPos = cellSize > size ? static_cast<long>(cellMargin) : 0;
        const long maxPos = cellSize > size ? static_cast<long>(cellSize - size) - static_cast<long>(cellMargin) : 0;
        return static_cast<int>(maxPos >= minPos ? std::clamp(pos, minPos, maxPos) : pos);
    };
    fit.topLeft = Position(place(centerX, fit.size.x), place(centerY, fit.size.y));
    return fit;
}

FineIcon getFineBuildingIcon(const Nation nation, const BuildingType type, const unsigned cellSize)
{
    // The classic cell is made for the small icon
    if(cellSize <= classicBuildingCellSize)
        return FineIcon();
    // Also remember what could not be made, it is not tried again every frame. Everything is made again when the
    // graphics of another game (e.g. of a winter world) are loaded
    static TokenCache<std::tuple<Nation, BuildingType, unsigned>, Entry> cache;
    const Entry& entry = cache.get(std::make_tuple(nation, type, cellSize), getGraphicsToken(nation),
                                   [&] { return createEntry(nation, type, cellSize); });
    FineIcon icon;
    icon.texture = entry.texture.get();
    icon.topLeft = entry.topLeft;
    return icon;
}

} // namespace touch
