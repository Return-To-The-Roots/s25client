// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlImageButton.h"

namespace touch {

/// Image button that draws its image zoom times larger (not cropped), centered in the button
class ZoomedImageButton : public ctrlImageButton
{
public:
    ZoomedImageButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                      ITexture* image, const std::string& tooltip, float zoom);

    /// Changes the zoom of the image (a button of a window that gets the skin when it is shown starts with 1)
    void setZoom(float zoom) { zoom_ = zoom; }
    float getZoom() const { return zoom_; }
    /// Centers the image vertically in the upper part of the button of this height instead of the whole button
    /// (the lower part is covered by something else, e.g. the strip below the tabs). 0 for the whole button
    void setImageAreaHeight(unsigned height) { areaHeight_ = height; }
    /// The image is only enlarged as far as it fits inside the 3D border of the button (and its image area), so it
    /// never covers the border. The zoom is the largest one
    void setFitInside(bool fit) { fitInside_ = fit; }

protected:
    void drawContent() const override;

private:
    float zoom_;
    unsigned areaHeight_ = 0;
    bool fitInside_ = false;
};

} // namespace touch
