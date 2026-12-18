// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/ZoomedImage.h"
#include "ogl/ITexture.h"
#include <cmath>

namespace touch {

ZoomedImage::ZoomedImage(Window* parent, unsigned id, const DrawPoint& pos, ITexture* image, const std::string& tooltip)
    : ctrlImage(parent, id, pos, image, tooltip)
{}

Extent ZoomedImage::getZoomedSize() const
{
    const Extent size = getImageRect().getSize();
    return Extent(static_cast<unsigned>(std::lround(size.x * zoom_)),
                  static_cast<unsigned>(std::lround(size.y * zoom_)));
}

void ZoomedImage::drawImpl()
{
    const auto* image = getImage();
    if(!image)
        return;
    const Extent size = getZoomedSize();
    if(size.x == 0 || size.y == 0)
        return;
    // The image is drawn at the position minus its origin like in a ctrlImage, with the origin zoomed too.
    // ITexture::Draw() subtracts the unzoomed origin itself
    const DrawPoint origin(image->getOrigin());
    const DrawPoint zoomedOrigin(static_cast<int>(std::lround(origin.x * zoom_)),
                                 static_cast<int>(std::lround(origin.y * zoom_)));
    const_cast<ITexture*>(image)->draw(Rect(getDrawPos() + origin - zoomedOrigin, size),
                                       Rect(DrawPoint::all(0), image->getSize()), getModulationColor());
}

Rect ZoomedImage::getBoundaryRect() const
{
    if(!getImage())
        return Rect();
    const DrawPoint origin(static_cast<int>(std::lround(-getImage()->getOrigin().x * zoom_)),
                           static_cast<int>(std::lround(-getImage()->getOrigin().y * zoom_)));
    return Rect::move(Rect(origin, getZoomedSize()), getDrawPos());
}

} // namespace touch
