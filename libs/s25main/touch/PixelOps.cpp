// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/PixelOps.h"
#include "RTTR_Assert.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>

namespace touch {
namespace {
    using libsiedler2::ColorBGRA;
    using libsiedler2::ColorRGB;

    /// Pixel of the image, coordinates outside of it count as the nearest edge pixel
    ColorBGRA clampedPixel(const Image& img, int x, int y)
    {
        x = std::clamp(x, 0, static_cast<int>(img.getWidth()) - 1);
        y = std::clamp(y, 0, static_cast<int>(img.getHeight()) - 1);
        return img.get(static_cast<uint16_t>(x), static_cast<uint16_t>(y));
    }

    /// A pixel the new pixel is made of and how much it counts
    struct Tap
    {
        int x, y;
        double weight;
    };

    /// Averages the area of every new pixel by looking at samples * samples points of it (bilinear)
    Image resample(const Image& src, const unsigned width, const unsigned height, const unsigned samples)
    {
        Image out(static_cast<uint16_t>(width), static_cast<uint16_t>(height));
        if(src.getWidth() == 0 || src.getHeight() == 0 || width == 0 || height == 0)
            return out;
        const double srcW = src.getWidth();
        const double srcH = src.getHeight();
        const double numSamples = samples * samples;
        for(unsigned y = 0; y < height; ++y)
        {
            for(unsigned x = 0; x < width; ++x)
            {
                double sumR = 0, sumG = 0, sumB = 0, sumA = 0;
                for(unsigned j = 0; j < samples; ++j)
                {
                    for(unsigned i = 0; i < samples; ++i)
                    {
                        const double fx = (x + (i + 0.5) / samples) * srcW / width - 0.5;
                        const double fy = (y + (j + 0.5) / samples) * srcH / height - 0.5;
                        const int x0 = static_cast<int>(std::floor(fx));
                        const int y0 = static_cast<int>(std::floor(fy));
                        const double tx = fx - x0;
                        const double ty = fy - y0;
                        const std::array<Tap, 4> taps = {{{x0, y0, (1 - tx) * (1 - ty)},
                                                          {x0 + 1, y0, tx * (1 - ty)},
                                                          {x0, y0 + 1, (1 - tx) * ty},
                                                          {x0 + 1, y0 + 1, tx * ty}}};
                        for(const Tap& tap : taps)
                        {
                            const ColorBGRA clr = clampedPixel(src, tap.x, tap.y);
                            const double weight = clr.getAlpha() / 255.0 * tap.weight;
                            sumR += clr.getRed() * weight;
                            sumG += clr.getGreen() * weight;
                            sumB += clr.getBlue() * weight;
                            sumA += weight;
                        }
                    }
                }
                if(sumA <= 0)
                    continue;
                // Rounded, so a single color stays exactly as it is
                const auto toByte = [](double value) {
                    return static_cast<uint8_t>(std::clamp(std::round(value), 0., 255.));
                };
                out.set(static_cast<uint16_t>(x), static_cast<uint16_t>(y),
                        ColorBGRA(toByte(sumB / sumA), toByte(sumG / sumA), toByte(sumR / sumA),
                                  toByte(std::min(1., sumA / numSamples) * 255)));
            }
        }
        return out;
    }

    /// Source over destination (alpha not premultiplied)
    ColorBGRA over(const ColorBGRA& dst, const ColorBGRA& src)
    {
        const unsigned srcA = src.getAlpha();
        const unsigned dstA = dst.getAlpha();
        if(srcA == 0)
            return dst;
        if(srcA == 255 || dstA == 0)
            return src;
        // Alpha of the result in 1/255 steps
        const double dstWeight = dstA / 255.0 * (255 - srcA) / 255.0;
        const double srcWeight = srcA / 255.0;
        const double resultA = srcWeight + dstWeight;
        const auto mix = [&](uint8_t s, uint8_t d) {
            return static_cast<uint8_t>(std::lround((s * srcWeight + d * dstWeight) / resultA));
        };
        return ColorBGRA(mix(src.getBlue(), dst.getBlue()), mix(src.getGreen(), dst.getGreen()),
                         mix(src.getRed(), dst.getRed()), static_cast<uint8_t>(std::lround(resultA * 255)));
    }
} // namespace

Image resizeArea(const Image& src, const unsigned width, const unsigned height)
{
    return resample(src, width, height, 3);
}

Image resizeSharp(const Image& src, const unsigned width, const unsigned height)
{
    constexpr unsigned factor = 4;
    Image big(static_cast<uint16_t>(src.getWidth() * factor), static_cast<uint16_t>(src.getHeight() * factor));
    for(unsigned y = 0; y < big.getHeight(); ++y)
    {
        for(unsigned x = 0; x < big.getWidth(); ++x)
            big.set(static_cast<uint16_t>(x), static_cast<uint16_t>(y),
                    src.get(static_cast<uint16_t>(x / factor), static_cast<uint16_t>(y / factor)));
    }
    return resample(big, width, height, 2);
}

Image snapToPalette(const Image& src, const Palette& palette)
{
    Image out(src.getWidth(), src.getHeight());
    // Many pixels have the same color
    std::unordered_map<uint32_t, ColorRGB> nearest;
    const auto findNearest = [&](const ColorRGB& clr) {
        if(palette.empty())
            return clr;
        const uint32_t key = (clr.r << 16) | (clr.g << 8) | clr.b;
        const auto it = nearest.find(key);
        if(it != nearest.end())
            return it->second;
        int bestDistance = std::numeric_limits<int>::max();
        ColorRGB best = palette.front();
        for(const ColorRGB& candidate : palette)
        {
            const int dr = candidate.r - clr.r, dg = candidate.g - clr.g, db = candidate.b - clr.b;
            const int distance = dr * dr + dg * dg + db * db;
            if(distance < bestDistance)
            {
                bestDistance = distance;
                best = candidate;
            }
        }
        nearest.emplace(key, best);
        return best;
    };
    for(unsigned y = 0; y < src.getHeight(); ++y)
    {
        for(unsigned x = 0; x < src.getWidth(); ++x)
        {
            const ColorBGRA clr = src.get(static_cast<uint16_t>(x), static_cast<uint16_t>(y));
            if(clr.getAlpha() >= 128)
                out.set(static_cast<uint16_t>(x), static_cast<uint16_t>(y), ColorBGRA(findNearest(clr), 255));
        }
    }
    return out;
}

Image stretchVertically(const Image& src, const unsigned x0, const unsigned width, const unsigned newHeight,
                        const unsigned top, const unsigned bottom, const unsigned bandFrom, const unsigned bandTo)
{
    RTTR_Assert(x0 + width <= src.getWidth());
    RTTR_Assert(bandFrom < bandTo && bandTo <= src.getHeight());
    RTTR_Assert(top <= bandFrom && bandTo + bottom <= src.getHeight());
    Image out(static_cast<uint16_t>(width), static_cast<uint16_t>(newHeight));
    const unsigned bandHeight = bandTo - bandFrom;
    for(unsigned y = 0; y < newHeight; ++y)
    {
        unsigned srcY;
        if(y < top)
            srcY = y;
        else if(y + bottom >= newHeight)
            srcY = src.getHeight() - (newHeight - y);
        else
        {
            const unsigned step = (y - top) % (2 * bandHeight);
            srcY = bandFrom + (step < bandHeight ? step : 2 * bandHeight - 1 - step);
        }
        for(unsigned x = 0; x < width; ++x)
            out.set(static_cast<uint16_t>(x), static_cast<uint16_t>(y),
                    src.get(static_cast<uint16_t>(x0 + x), static_cast<uint16_t>(srcY)));
    }
    return out;
}

Composite compose(const std::vector<PlacedImage>& parts)
{
    if(parts.empty())
        return {Image(), Position(0, 0)};
    Position minPos = parts.front().pos;
    Position maxPos(minPos.x + parts.front().image->getWidth(), minPos.y + parts.front().image->getHeight());
    for(const PlacedImage& part : parts)
    {
        minPos.x = std::min(minPos.x, part.pos.x);
        minPos.y = std::min(minPos.y, part.pos.y);
        maxPos.x = std::max(maxPos.x, part.pos.x + static_cast<int>(part.image->getWidth()));
        maxPos.y = std::max(maxPos.y, part.pos.y + static_cast<int>(part.image->getHeight()));
    }
    Composite result{Image(static_cast<uint16_t>(maxPos.x - minPos.x), static_cast<uint16_t>(maxPos.y - minPos.y)),
                     Position(-minPos.x, -minPos.y)};
    for(const PlacedImage& part : parts)
    {
        for(unsigned y = 0; y < part.image->getHeight(); ++y)
        {
            for(unsigned x = 0; x < part.image->getWidth(); ++x)
            {
                const auto dstX = static_cast<uint16_t>(part.pos.x - minPos.x + static_cast<int>(x));
                const auto dstY = static_cast<uint16_t>(part.pos.y - minPos.y + static_cast<int>(y));
                result.image.set(dstX, dstY,
                                 over(result.image.get(dstX, dstY),
                                      part.image->get(static_cast<uint16_t>(x), static_cast<uint16_t>(y))));
            }
        }
    }
    return result;
}

Rect opaqueBounds(const Image& img)
{
    constexpr unsigned minAlpha = 40;
    int minX = std::numeric_limits<int>::max(), minY = minX, maxX = -1, maxY = -1;
    for(unsigned y = 0; y < img.getHeight(); ++y)
    {
        for(unsigned x = 0; x < img.getWidth(); ++x)
        {
            if(img.get(static_cast<uint16_t>(x), static_cast<uint16_t>(y)).getAlpha() <= minAlpha)
                continue;
            minX = std::min(minX, static_cast<int>(x));
            minY = std::min(minY, static_cast<int>(y));
            maxX = std::max(maxX, static_cast<int>(x));
            maxY = std::max(maxY, static_cast<int>(y));
        }
    }
    if(maxX < 0)
        return Rect();
    return Rect(minX, minY, static_cast<unsigned>(maxX - minX + 1), static_cast<unsigned>(maxY - minY + 1));
}

Image crop(const Image& img, const Rect& area)
{
    const Extent size = area.getSize();
    Image out(static_cast<uint16_t>(size.x), static_cast<uint16_t>(size.y));
    for(unsigned y = 0; y < size.y; ++y)
    {
        for(unsigned x = 0; x < size.x; ++x)
        {
            const int srcX = area.left + static_cast<int>(x);
            const int srcY = area.top + static_cast<int>(y);
            if(srcX < 0 || srcY < 0 || srcX >= static_cast<int>(img.getWidth())
               || srcY >= static_cast<int>(img.getHeight()))
                continue;
            out.set(static_cast<uint16_t>(x), static_cast<uint16_t>(y),
                    img.get(static_cast<uint16_t>(srcX), static_cast<uint16_t>(srcY)));
        }
    }
    return out;
}

} // namespace touch
