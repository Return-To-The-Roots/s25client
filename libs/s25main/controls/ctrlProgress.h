// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "controls/ctrlBaseTooltip.h"
#include <optional>
struct MouseCoords;

class ctrlProgress : public Window, public ctrlBaseTooltip
{
public:
    ctrlProgress(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                 unsigned short buttonMinus, unsigned short buttonPlus, unsigned short maximum, const Extent& padding,
                 unsigned force_color, const std::string& tooltip, const std::string& button_minus_tooltip = "",
                 const std::string& button_plus_tooltip = "", unsigned short* write_val = nullptr);

    void resize(const Extent& newSize) override;
    void setActive(bool activate = true) override;
    void setPosition(unsigned short position);
    const unsigned short& getPosition() const { return position; }
    /// Name of what the slider sets, shown with the value while it is swiped (touch). Defaults to the tooltip, or to
    /// the tooltips of the buttons
    void setCaption(const std::string& caption) { caption_ = caption; }

    void msgButtonClick(unsigned ctrl_id) override;
    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgWheelUp(const MouseCoords& mc) override;
    bool msgWheelDown(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;

protected:
    void drawImpl() override;

private:
    TextureColor tc;

    unsigned short position;
    unsigned short maximum;

    // Abstand vom Button zur Leiste (Leiste wird entsprechend verkleinert!)
    Extent padding_;

    /// Falls der Balken immer eine bestimmte Farben haben soll, ansonsten 0 setzen!
    unsigned force_color;

    unsigned calcBarWidth() const;
    /// Hit area of the progress bar (expanded vertically for fingers on touch devices)
    Rect getBarHitRect() const;
    /// Value of the position of the pointer, limited to the range of the slider
    unsigned short calcPositionAt(int x) const;
    /// The pointer set a new position: tell the parent
    void setPositionByPointer(unsigned short newPosition);
    /// Start dragging the slider to pointerX and show the value tooltip
    void startDrag(int pointerX);
    /// Shows the value and the caption above the finger while the slider is swiped
    void showValueTooltip() const;

    /// Slider is swiped with the pointer
    bool isDragging_ = false;
    /// Where a finger went down on the bar (touch): wait for a swipe or single-finger tap release
    std::optional<Position> barDownPos_;
    /// Where a finger went down on one of the buttons (touch): a sideways swipe from there moves the slider
    std::optional<Position> buttonDownPos_;
    std::string caption_;
    /// Texts of the buttons (without the defaults), the caption if there is nothing else
    std::string buttonCaption_;
};
