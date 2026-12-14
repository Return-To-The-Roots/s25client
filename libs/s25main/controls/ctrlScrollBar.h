// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
struct MouseCoords;

class ctrlScrollBar final : public Window
{
public:
    ctrlScrollBar(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, unsigned short button_height,
                  TextureColor tc, unsigned short pagesize);
    void resize(const Extent& newSize) override;
    void setScrollPos(unsigned short scroll_pos);
    void setRange(unsigned short scroll_range);
    void setPageSize(unsigned short pagesize);

    unsigned short getPageSize() const { return pagesize; }
    unsigned short getScrollPos() const { return scroll_pos; }
    /// The scroll position is whole elements (lines). Touch devices scroll pixel by pixel: the part of an element
    /// that is scrolled in addition (0 <= fraction < 1) moves the slider by pixels instead of by whole elements.
    /// Whoever scrolls in pixels (touch::Scroller) sets it, the slider can set it as well (dragged by a finger).
    void setScrollFraction(float fraction);
    float getScrollFraction() const { return scroll_fraction; }
    unsigned short getScrollRange() const { return scroll_range; }
    /// Position of the slider in the scroll area, in pixels from the top of the area between the buttons
    unsigned short getSliderPos() const { return sliderPos; }
    unsigned short getSliderHeight() const { return sliderHeight; }
    /// Step of the up/down buttons. Touch panels scroll in pixels, so one step is one row there.
    void setStep(unsigned step) { step_ = step > 0 ? step : 1; }
    /// Scrolls by the given distance (less than 0 = up, else down)
    void scroll(int distance);

    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    void msgButtonClick(unsigned ctrl_id) override;

protected:
    void drawImpl() override;

private:
    void updatePosFromSlider();
    void updateSliderFromPos();
    void recalculateSizes();

    unsigned short button_height;
    TextureColor tc;
    /// (max) Number of elements/lines visible
    unsigned short pagesize;
    /// Total number of elements
    unsigned short scroll_range;
    /// Current element at top
    unsigned short scroll_pos;
    /// Height of the actual area in which we can move the slider
    unsigned short scroll_height;
    /// Size of the slider
    unsigned short sliderHeight;
    /// Position of the slider in the scroll area (in [0, scroll_height - sliderHeight] )
    unsigned short sliderPos;

    bool isMouseScrolling;
    int last_y;
    unsigned step_ = 1;
    /// Part of an element above scroll_pos that is scrolled as well (see setScrollFraction)
    float scroll_fraction = 0.f;
};
