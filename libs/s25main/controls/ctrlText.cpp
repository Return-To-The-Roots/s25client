// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ctrlText.h"

#include "ogl/glFont.h"
#include "touch/TouchUi.h"
#include <utility>

ctrlBaseText::ctrlBaseText(std::string text, const unsigned color, const glFont* font)
    : text(std::move(text)), color_(color), font(font)
{}

void ctrlBaseText::setText(const std::string& text)
{
    this->text = text;
}

void ctrlBaseText::setFont(glFont* font)
{
    this->font = font;
}

ctrlText::ctrlText(Window* parent, unsigned id, const DrawPoint& pos, const std::string& text, unsigned color,
                   FontStyle format, const glFont* font)
    : Window(parent, id, pos), ctrlBaseText(text, color, font), format_(format),
      maxWidth_(static_cast<unsigned short>(-1))
{}

Rect ctrlText::getBoundaryRect() const
{
    if(text.empty())
        return Rect(getDrawPos(), 0, 0);
    else
    {
        Rect bounds = font->getBounds(getDrawPos(), text, format_);
        if(bounds.getSize().x > maxWidth_)
        {
            // glFont::Draw cuts the text and aligns what is left: texts aligned to the right or the center keep their
            // anchor, so the visible part is not at the left end of the full text
            const unsigned cut = bounds.getSize().x - maxWidth_;
            if(format_.is(FontStyle::RIGHT))
                bounds.left += static_cast<int>(cut);
            else if(format_.is(FontStyle::CENTER))
                bounds.left += static_cast<int>(cut / 2);
            bounds.setSize(Extent(maxWidth_, bounds.getSize().y));
        }
        return bounds;
    }
}

void ctrlText::drawImpl()
{
    if(text.empty())
        return;
    // Text that is enlarged in the windows with the skin of the touch UI
    touch::TextZoomScope scope(*this);
    font->draw(getDrawPos(), text, format_, color_, maxWidth_);
}
