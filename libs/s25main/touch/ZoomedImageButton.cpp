// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/ZoomedImageButton.h"
#include "ogl/ITexture.h"
#include <algorithm>
#include <cmath>

namespace touch {

ZoomedImageButton::ZoomedImageButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size,
                                     TextureColor tc, ITexture* image, const std::string& tooltip, float zoom)
    : ctrlImageButton(parent, id, pos, size, tc, image, tooltip), zoom_(zoom)
{}

void ZoomedImageButton::drawContent() const
{
    // Drawing does not change the image, ctrlBaseImage only offers const access to it
    auto* image = const_cast<ITexture*>(getImage());
    if(!image)
        return;
    // Same area as ctrlImageButton
    auto pos = getDrawPos();
    auto size = getSize();
    if(hasBorder)
    {
        const unsigned borderThickness = 2;
        pos += DrawPoint::all(borderThickness);
        size -= Extent::all(2 * borderThickness);
    }
    if(areaHeight_ > 0)
    {
        // The area ends at the edge of what covers the lower part of the button (it has a border of its own)
        const unsigned borderThickness = hasBorder ? 2 : 0;
        pos.y = getDrawPos().y + borderThickness;
        size.y = areaHeight_ > 2 * borderThickness ? areaHeight_ - 2 * borderThickness : 0;
    }
    // The size of the image does not change when the button is pressed
    const Extent fitSize = size;
    if((state == ButtonState::Pressed || isChecked) && isEnabled)
    {
        pos += DrawPoint::all(2);
        size -= Extent::all(2);
    }
    const unsigned color = !isEnabled && getModulationColor() == COLOR_WHITE ? 0xFF555555 : getModulationColor();

    const Extent imgSize = image->getSize();
    float zoom = zoom_;
    if(fitInside_ && imgSize.x > 0 && imgSize.y > 0)
        zoom = std::min(zoom,
                        std::min(static_cast<float>(fitSize.x) / imgSize.x, static_cast<float>(fitSize.y) / imgSize.y));
    const Extent scaled(static_cast<unsigned>(std::lround(imgSize.x * zoom)),
                        static_cast<unsigned>(std::lround(imgSize.y * zoom)));
    if(scaled.x == 0 || scaled.y == 0)
        return;
    // Centered
    const DrawPoint topLeft = pos
                              + DrawPoint(static_cast<int>(size.x) - static_cast<int>(scaled.x),
                                          static_cast<int>(size.y) - static_cast<int>(scaled.y))
                                  / 2;
    // Adding of the origin compensates for its subtraction inside ITexture::Draw()
    image->draw(Rect(topLeft + image->getOrigin(), scaled), Rect(DrawPoint::all(0), imgSize), color);
}

} // namespace touch
