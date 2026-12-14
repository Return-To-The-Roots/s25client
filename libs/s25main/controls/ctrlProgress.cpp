// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ctrlProgress.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/mathFuncs.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "touch/TouchUi.h"
#include <algorithm>
#include <cstdlib>
#include <string>

namespace {
bool isSidewaysSwipe(const Position& start, const Position& current)
{
    const Position moved = current - start;
    return std::abs(moved.x) >= static_cast<int>(TOUCH_SCROLL_THRESHOLD) && std::abs(moved.x) * 2 >= std::abs(moved.y);
}
} // namespace

ctrlProgress::ctrlProgress(Window* parent, const unsigned id, const DrawPoint& pos, const Extent& size,
                           const TextureColor tc, unsigned short buttonMinus, unsigned short buttonPlus,
                           const unsigned short maximum, const Extent& padding, const unsigned force_color,
                           const std::string& tooltip, const std::string& button_minus_tooltip,
                           const std::string& button_plus_tooltip, unsigned short* const /*write_val*/)
    : Window(parent, id, pos, size), ctrlBaseTooltip(tooltip), tc(tc), position(0), maximum(maximum), padding_(padding),
      force_color(force_color)
{
    ResourceId btMinusRes = "io", btPlusRes = "io";
    if(buttonMinus >= 1000)
    {
        btMinusRes = "io_new";
        buttonMinus -= 1000;
    }
    if(buttonPlus >= 1000)
    {
        btPlusRes = "io_new";
        buttonPlus -= 1000;
    }

    Extent btSize = Extent::all(size.y);
    addImageButton(0, DrawPoint(0, 0), btSize, tc, LOADER.getImageN(btMinusRes, buttonMinus),
                   (!button_minus_tooltip.empty() ? button_minus_tooltip : _("Less")));
    addImageButton(1, DrawPoint(size.x - btSize.x, 0), btSize, tc, LOADER.getImageN(btPlusRes, buttonPlus),
                   (!button_plus_tooltip.empty() ? button_plus_tooltip : _("More")));
    if(!button_minus_tooltip.empty() && !button_plus_tooltip.empty())
    {
        buttonCaption_ = button_minus_tooltip;
        if(button_plus_tooltip != button_minus_tooltip)
            buttonCaption_ += " / " + button_plus_tooltip;
    }

    // Hide left and right 3D border by making the buttons overlap the bar
    padding_.x -= 2;
}

/**
 *  setzt die Position an den angegebenen Wert.
 */
void ctrlProgress::setPosition(unsigned short position)
{
    this->position = std::min(position, maximum);
}

/**
 *  Zeichenmethode.
 *
 *  @return @p true bei Erfolg, @p false bei Fehler
 */
void ctrlProgress::drawImpl()
{
    DrawPoint barPos = getDrawPos() + DrawPoint(padding_);
    // Offset by button size
    barPos.x += getSize().y;
    Extent barSize(calcBarWidth(), getSize().y - 2 * padding_.y);
    draw3D(Rect(barPos, barSize), tc, false);

    // Buttons
    Window::drawImpl();

    const DrawPoint innerPadding(4, 4);
    unsigned percentage = position * 100 / maximum;
    unsigned progress = (calcBarWidth() - innerPadding.x * 2) * position / maximum;

    // Farbe herausfinden
    unsigned color = 0xFFD70000;

    // Feste Farbe?
    if(force_color)
        color = force_color;
    else
    {
        // Farbe wählen je nachdem wie viel Prozent
        if(percentage >= 60)
            color = 0xFF71B63C;
        else if(percentage >= 30)
            color = 0xFFFFBF33;
        else if(percentage >= 20)
            color = 0xFFDB7428;
    }

    // Leiste
    drawRectangle(Rect(barPos + innerPadding, progress, getSize().y - 2 * (innerPadding.y + padding_.y)), color);

    // Prozentzahlen zeichnen
    SmallFont->draw(getDrawPos() + DrawPoint(getSize()) / 2, std::to_string(percentage) + "%",
                    FontStyle::CENTER | FontStyle::VCENTER, COLOR_YELLOW);
}

void ctrlProgress::resize(const Extent& newSize)
{
    Window::resize(newSize);

    auto* lessBt = getCtrl<Window>(0);
    auto* moreBt = getCtrl<Window>(1);
    Extent btSize(newSize.y, newSize.y);
    lessBt->resize(btSize);
    moreBt->resize(btSize);
    moreBt->setPos(DrawPoint(newSize.x - btSize.x, 0));
}

void ctrlProgress::setActive(const bool activate)
{
    Window::setActive(activate);
    if(!activate)
    {
        barDownPos_.reset();
        buttonDownPos_.reset();
        if(isDragging_)
        {
            isDragging_ = false;
            hideTooltip();
        }
    }
}

unsigned ctrlProgress::calcBarWidth() const
{
    return getSize().x - 2 * (padding_.x + getSize().y);
}

Rect ctrlProgress::getBarHitRect() const
{
    const DrawPoint progressOrigin = getDrawPos() + DrawPoint(padding_) + DrawPoint(getSize().y + 2, 4);
    const Extent progressSize = getSize() - Extent((getSize().y + 1) * 2, 8) - padding_ * 2u;
    Rect hitRect(progressOrigin, progressSize);
    // The bar is thin, a finger may hit anywhere in the height of the slider
    if(touch::dragsSliders())
    {
        hitRect.top = getDrawPos().y;
        hitRect.bottom = getDrawPos().y + static_cast<int>(getSize().y);
    }
    return hitRect;
}

unsigned short ctrlProgress::calcPositionAt(const int x) const
{
    const DrawPoint progressOrigin = getDrawPos() + DrawPoint(padding_) + DrawPoint(getSize().y + 2, 4);
    const Extent progressSize = getSize() - Extent((getSize().y + 1) * 2, 8) - padding_ * 2u;
    const auto value =
      helpers::iround<int>(static_cast<double>((x - progressOrigin.x) * static_cast<int>(maximum)) / progressSize.x);
    return static_cast<unsigned short>(std::clamp(value, 0, static_cast<int>(maximum)));
}

void ctrlProgress::setPositionByPointer(const unsigned short newPosition)
{
    position = newPosition;
    if(getParent())
        getParent()->msgProgressChange(getID(), position);
}

void ctrlProgress::startDrag(const int pointerX)
{
    isDragging_ = true;
    const unsigned short newPosition = calcPositionAt(pointerX);
    if(newPosition != position)
        setPositionByPointer(newPosition);
    VIDEODRIVER.requestHighFramerate();
    showValueTooltip();
}

void ctrlProgress::showValueTooltip() const
{
    const std::string& caption = !caption_.empty() ? caption_ : (!tooltip_.empty() ? tooltip_ : buttonCaption_);
    std::string text = std::to_string(position * 100u / maximum) + "%";
    if(!caption.empty())
        text += "\n" + caption;
    // Right away, the value is what the finger is looking for
    touch::showTooltipNow();
    WINDOWMANAGER.setToolTip(this, text);
}

void ctrlProgress::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case 0: // Minus
        {
            if(position)
                --position;
            if(getParent())
                getParent()->msgProgressChange(getID(), position);
        }
        break;
        case 1: // Plus
        {
            if(position < maximum)
                ++position;
            if(getParent())
                getParent()->msgProgressChange(getID(), position);
        }
        break;
    }
}

bool ctrlProgress::msgLeftDown(const MouseCoords& mc)
{
    // Test if clicked on progress bar
    if(isPointInRect(mc.pos, getBarHitRect()))
    {
        buttonDownPos_.reset();
        if(touch::dragsSliders() && touch::isFinger(mc))
        {
            // A finger on the bar may become a two-finger window tap: wait for a swipe or single-finger tap release
            if(mc.num_tfingers == 1)
                barDownPos_ = mc.pos;
            return true;
        }
        barDownPos_.reset();
        setPositionByPointer(calcPositionAt(mc.pos.x));
        // The value follows the pointer until it is released (touch)
        isDragging_ = touch::dragsSliders();
        if(isDragging_)
            showValueTooltip();
        return true;
    }
    barDownPos_.reset();
    // A finger on a button may turn into a swipe of the slider (see Msg_MouseMove)
    if(touch::dragsSliders() && touch::isFinger(mc) && mc.num_tfingers == 1 && isPointInRect(mc.pos, getDrawRect()))
        buttonDownPos_ = mc.pos;
    return relayMouseMessage(&Window::msgLeftDown, mc);
}

bool ctrlProgress::msgLeftUp(const MouseCoords& mc)
{
    const auto barDownPos = barDownPos_;
    barDownPos_.reset();
    buttonDownPos_.reset();
    if(isDragging_)
    {
        isDragging_ = false;
        hideTooltip();
        return true;
    }
    if(barDownPos && mc.num_tfingers <= 1 && isPointInRect(mc.pos, getBarHitRect()))
    {
        setPositionByPointer(calcPositionAt(mc.pos.x));
        return true;
    }
    return relayMouseMessage(&Window::msgLeftUp, mc);
}

bool ctrlProgress::msgWheelUp(const MouseCoords& mc)
{
    // If mouse is over the controls, simulate button click
    if(isPointInRect(mc.pos, getDrawRect()))
    {
        msgButtonClick(1);
        return true;
    }
    return false;
}

bool ctrlProgress::msgWheelDown(const MouseCoords& mc)
{
    // If mouse is over the controls, simulate button click
    if(isPointInRect(mc.pos, getDrawRect()))
    {
        msgButtonClick(0);
        return true;
    }
    return false;
}

bool ctrlProgress::msgMouseMove(const MouseCoords& mc)
{
    if(isDragging_)
    {
        if(mc.num_tfingers > 1)
        {
            isDragging_ = false;
            hideTooltip();
            return false;
        }
        const unsigned short newPosition = calcPositionAt(mc.pos.x);
        if(newPosition != position)
        {
            setPositionByPointer(newPosition);
            VIDEODRIVER.requestHighFramerate();
        }
        showValueTooltip();
        return true;
    }
    if(barDownPos_)
    {
        if(mc.num_tfingers > 1)
        {
            barDownPos_.reset();
            return false;
        }
        if(isSidewaysSwipe(*barDownPos_, mc.pos))
        {
            barDownPos_.reset();
            startDrag(mc.pos.x);
            return true;
        }
    }
    if(buttonDownPos_)
    {
        if(mc.num_tfingers > 1)
        {
            buttonDownPos_.reset();
            return false;
        }
        // A finger that went down on a button and moves mostly sideways swipes the slider: the buttons are released
        // without a click and the value follows the finger
        if(isSidewaysSwipe(*buttonDownPos_, mc.pos))
        {
            buttonDownPos_.reset();
            for(const unsigned id : {0u, 1u})
                getCtrl<ctrlButton>(id)->setEnabled(true);
            startDrag(mc.pos.x);
            return true;
        }
    }
    // an Buttons weiterleiten
    relayMouseMessage(&Window::msgMouseMove, mc);

    Extent offset(getSize().y + padding_.x, 0);
    DrawPoint rectOrig = getDrawPos() + DrawPoint(offset);
    Extent rectSize = getSize() - offset * 2u;
    if(isPointInRect(mc.pos, Rect(rectOrig, rectSize)))
    {
        WINDOWMANAGER.setToolTip(this, tooltip_);
        return true;
    } else
    {
        WINDOWMANAGER.setToolTip(this, "");
        return false;
    }
}
