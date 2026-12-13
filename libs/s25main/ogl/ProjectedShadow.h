// Copyright (C) 2026 Settlers Freaks
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "glArchivItem_Bitmap_Raw.h"
#include "libsiedler2/ArchivItem_Bitmap_Player.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include <algorithm>
#include <memory>
#include <vector>

/// Project the current sprite's opaque columns onto the isometric ground plane.
/// This is a 2.5D cache-time projection: there is no hidden 3D building mesh.
/// Crucially, contact points and silhouette come from the actual seasonal/addon
/// sprite, rather than a Roman shadow whose architecture no longer matches.
inline std::unique_ptr<glArchivItem_Bitmap_Raw>
MakeProjectedShadow(const libsiedler2::ArchivItem_BitmapBase& source,
                      const libsiedler2::ArchivItem_Palette* palette)
{
    const int width = source.getWidth(), height = source.getHeight();
    auto result = std::make_unique<glArchivItem_Bitmap_Raw>();
    if(width == 0 || height == 0)
        return result;
    libsiedler2::PixelBufferBGRA pixels(width, height);
    if(const auto* player = dynamic_cast<const libsiedler2::ArchivItem_Bitmap_Player*>(&source))
        player->print(pixels, palette, 128);
    else if(const auto* bitmap = dynamic_cast<const libsiedler2::baseArchivItem_Bitmap*>(&source))
        bitmap->print(pixels, palette);
    else
        return result;
    std::vector<int> bottom(width, -1);
    int lowest = -1;
    for(int x = 0; x < width; ++x)
        for(int y = height - 1; y >= 0; --y)
            if(pixels.get(x, y).getAlpha() >= 128)
            {
                bottom[x] = y;
                lowest = std::max(lowest, y);
                break;
            }

    // High, overhanging columns (e.g. a finial) must project from the ground,
    // never from an apparent floating contact point near the top of the sprite.
    const int groundFloor = lowest - std::max(4, width / 4);
    const int paddingTop = height / 5 + 2;
    libsiedler2::PixelBufferBGRA mask(width + (height * 9 + 19) / 20 + 2, height + paddingTop + 2);
    for(int x = 0; x < width; ++x)
    {
        if(bottom[x] < 0)
            continue;
        const int ground = std::max(bottom[x], groundFloor);
        for(int y = 0; y <= bottom[x]; ++y)
        {
            if(pixels.get(x, y).getAlpha() < 128)
                continue;
            const int elevation = ground - y;
            // Fill the ray from the ground contact to its projected point.
            // Integer sampling keeps the native pixel-art edge crisp and closed.
            for(int step = 0; step <= elevation; ++step)
            {
                const int sx = x + (step * 9 + 10) / 20;
                const int sy = ground - step / 5 + paddingTop;
                mask.set(sx, sy, libsiedler2::ColorBGRA(255, 255, 255, 255));
            }
        }
    }
    result->create(mask);
    result->setNx(source.getNx());
    result->setNy(source.getNy() + paddingTop);
    return result;
}
