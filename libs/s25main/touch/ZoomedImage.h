// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlImage.h"

namespace touch {

/// Image that is drawn zoom times larger (hard pixels): the images in the windows with the skin (WindowSkin)
class ZoomedImage : public ctrlImage
{
public:
    ZoomedImage(Window* parent, unsigned id, const DrawPoint& pos, ITexture* image, const std::string& tooltip);

    /// Zoom of the image, 1 as long as the window has not got the skin yet
    void setZoom(float zoom) { zoom_ = zoom; }
    float getZoom() const { return zoom_; }

    Rect getBoundaryRect() const override;

protected:
    void drawImpl() override;

private:
    /// Size of the image after the zoom
    Extent getZoomedSize() const;

    float zoom_ = 1.f;
};

} // namespace touch
