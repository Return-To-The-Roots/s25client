// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/SkinGraphics.h"
#include "Loader.h"
#include "helpers/EnumRange.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "touch/SkinCache.h"
#include "gameTypes/BuildingType.h"
#include "libsiedler2/ArchivItem_BitmapBase.h"
#include "libsiedler2/enumTypes.h"
#include <array>
#include <cstdint>
#include <unordered_set>
#include <utility>

namespace touch {
namespace {
    /// Graphics of io.dat the window consists of: textures, 3D borders and the symbols of the tabs
    constexpr std::array<unsigned, 17> ioGraphics = {0, 1, 2, 3, 4, 5, 12, 13, 14, 18, 36, 45, 67, 68, 69, 70, 76};
    /// Graphics of resource.dat: frame pieces, title bar and the buttons in all states
    constexpr std::array<unsigned, 14> resourceGraphics = {36, 37, 38, 39, 40, 42, 43, 44, 45, 47, 48, 51, 55, 56};
    /// Sprite of a building on the map, same numbering as Loader::GetBuildingTex
    constexpr unsigned buildingSprite(BuildingType bld) { return 250 + 5 * static_cast<unsigned>(bld); }
    /// Sails of the mill, drawn on the sprite of the building
    constexpr unsigned millSails = 250 + 5 * 49;
    /// Catapult on the roof of the catapult building
    constexpr unsigned catapultOnRoof = 1776;

    /// Collects the opaque colors of graphics, every one once in the order of appearance
    class PaletteBuilder
    {
    public:
        /// Starts with the given colors
        explicit PaletteBuilder(const Palette& colors = Palette()) : palette_(colors)
        {
            for(const libsiedler2::ColorRGB& clr : palette_)
                seen_.insert((clr.r << 16) | (clr.g << 8) | clr.b);
        }
        void add(const libsiedler2::ArchivItem_BitmapBase* bitmap)
        {
            const SourceImage src = readBitmap(bitmap);
            for(const libsiedler2::ColorBGRA clr : src.image)
            {
                constexpr unsigned minAlpha = 200;
                if(clr.getAlpha() <= minAlpha)
                    continue;
                const uint32_t key = (clr.getRed() << 16) | (clr.getGreen() << 8) | clr.getBlue();
                if(seen_.insert(key).second)
                    palette_.emplace_back(clr.getRed(), clr.getGreen(), clr.getBlue());
            }
        }
        Palette release() { return std::move(palette_); }

    private:
        Palette palette_;
        std::unordered_set<uint32_t> seen_;
    };
} // namespace

SourceImage readBitmap(const libsiedler2::ArchivItem_BitmapBase* bitmap)
{
    SourceImage result{Image(), Position(0, 0)};
    if(!bitmap || bitmap->getWidth() == 0 || bitmap->getHeight() == 0)
        return result;
    // Without a palette the colors of paletted graphics are unknown
    if(bitmap->getFormat() == libsiedler2::TextureFormat::Paletted && !bitmap->getPalette())
        return result;
    result.image = Image(bitmap->getWidth(), bitmap->getHeight());
    result.anchor = Position(bitmap->getNx(), bitmap->getNy());
    for(unsigned y = 0; y < bitmap->getHeight(); ++y)
    {
        for(unsigned x = 0; x < bitmap->getWidth(); ++x)
            result.image.set(static_cast<uint16_t>(x), static_cast<uint16_t>(y),
                             bitmap->getPixel(static_cast<uint16_t>(x), static_cast<uint16_t>(y)));
    }
    return result;
}

const Palette& getFramePalette()
{
    static const Palette palette = [] {
        PaletteBuilder builder;
        for(const unsigned nr : ioGraphics)
            builder.add(LOADER.getImageN("io", nr));
        for(const unsigned nr : resourceGraphics)
            builder.add(LOADER.getImageN("resource", nr));
        return builder.release();
    }();
    return palette;
}

GraphicsToken getGraphicsToken(const Nation nation)
{
    GraphicsToken token;
    // Every game loads the files of the buildings again (the winter ones for a winter world)
    token.buildings = LOADER.getNationImageN(nation, buildingSprite(BuildingType::Headquarters));
    token.winter = LOADER.isWinterGFX();
    return token;
}

const Palette& getWindowPalette(const Nation nation)
{
    static TokenCache<Nation, Palette> palettes;
    return palettes.get(nation, getGraphicsToken(nation), [nation] {
        PaletteBuilder builder(getFramePalette());
        for(const auto bld : helpers::enumRange<BuildingType>())
        {
            // The charburner is in its own file with different numbers
            if(bld == BuildingType::Charburner)
                continue;
            builder.add(LOADER.getNationIcon(nation, bld));
            builder.add(LOADER.getNationImageN(nation, buildingSprite(bld)));
        }
        builder.add(LOADER.getNationImageN(nation, millSails));
        builder.add(LOADER.getPlayerImage("rom_bobs", catapultOnRoof));
        return builder.release();
    });
}

std::unique_ptr<glArchivItem_Bitmap_Raw> createTexture(const Image& image)
{
    auto texture = std::make_unique<glArchivItem_Bitmap_Raw>();
    texture->create(image);
    return texture;
}

} // namespace touch
