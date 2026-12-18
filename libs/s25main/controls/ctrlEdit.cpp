// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ctrlEdit.h"
#include "CollisionDetection.h"
#include "RTTR_Assert.h"
#include "ctrlTextDeepening.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/containerUtils.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "touch/TouchUi.h"
#include "s25util/StringConversion.h"
#include "s25util/fileFuncs.h"
#include <s25util/utf8.h>
#include <boost/algorithm/string/trim.hpp>
#include <boost/nowide/detail/utf.hpp>
#include <numeric>

ctrlEdit::ctrlEdit(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                   const glFont* font, unsigned short maxlength, bool password, bool disabled, bool notify)
    : Window(parent, id, pos, size), maxLength_(maxlength), isPassword_(password), isDisabled_(disabled),
      notify_(notify)
{
    txtCtrl = static_cast<ctrlTextDeepening*>(
      addTextDeepening(0, DrawPoint(0, 0), size, tc, "", font, COLOR_YELLOW, FontStyle::LEFT | FontStyle::VCENTER));
    updateInternalText();
}

/**
 *  setzt den Text.
 *
 *  @param[in] text Der Text.
 */
void ctrlEdit::setText(const std::string& text)
{
    text_ = s25util::utf8to32(text);
    if(editType_ == EditType::Number)
        helpers::eraseIf(text_, [](char32_t c) { return c < '0' || c > '9'; });
    if(editType_ == EditType::Filename)
        helpers::eraseIf(text_, [](char32_t c) { return !isValidFileNameChar(c); });
    if(maxLength_ > 0 && text_.size() > maxLength_)
        text_.resize(maxLength_);

    viewStart_ = 0;
    cursorPos_ = text_.length();
    updateInternalText();
    notify();
}

void ctrlEdit::setText(const unsigned text)
{
    setText(s25util::toStringClassic(text));
}

std::string ctrlEdit::getText() const
{
    return s25util::utf32to8(text_);
}

GetFileNameResult ctrlEdit::getFileName(const std::string& ext) const
{
    RTTR_Assert(editType_ == EditType::Filename);

    std::string name = getText();
    const auto isSpace = [](char c) { return c == ' '; };
    boost::algorithm::trim_left_if(name, isSpace);
    if(ext.empty())
        boost::algorithm::trim_right_if(name, isSpace);
    if(name.empty())
        return {FileNameStatus::Empty, {}};
    if(!ext.empty())
        name += ext;
    if(!isValidFileName(name))
        return {FileNameStatus::Invalid, {}};
    return {FileNameStatus::Valid, std::move(name)};
}

void ctrlEdit::setFocus(bool focus)
{
    if(focus_ != focus)
    {
        focus_ = focus;
        if(!focus_)
            useScreenKeyboard_ = false;
        txtCtrl->setTextColor(focus_ ? 0xFFFFA000 : COLOR_YELLOW);
        if(focus && getParent())
        {
            for(auto* edit : getParent()->getCtrls<ctrlEdit>())
            {
                if(edit != this)
                    edit->setFocus(false);
            }
        }
    }
}

static void removeFirstCharFromString(std::string& str)
{
    auto it = str.begin();
    boost::nowide::detail::utf::utf_traits<char>::decode_valid(it);
    str.erase(str.begin(), it);
}

void ctrlEdit::updateInternalText()
{
    if(text_.empty())
    {
        viewStart_ = 0;
        cursorPos_ = 0;
        cursorOffsetX_ = 0;
        txtCtrl->setText("");
    } else
    {
        std::u32string dtext = (isPassword_) ? std::u32string(text_.size(), '*') : text_;
        viewStart_ = std::min<unsigned>(viewStart_, dtext.length() - 1);
        const auto* font = txtCtrl->getFont();
        const unsigned maxWidth = getSize().x - ctrlTextDeepening::borderSize.x * 2;
        unsigned max;
        std::string curText = s25util::utf32to8(dtext.substr(viewStart_));
        font->getWidth(curText, maxWidth, &max);
        // Add chars at front as long as full text is shown
        while(viewStart_ > 0 && curText.length() <= max)
        {
            --viewStart_;
            curText = s25util::utf32to8(dtext.substr(viewStart_));
            font->getWidth(curText, maxWidth, &max);
        }
        // Remove chars from front until remaining string can be fully shown
        while(curText.length() > max)
        {
            ++viewStart_;
            removeFirstCharFromString(curText);
            font->getWidth(curText, maxWidth, &max);
        }

        // Show (up to) 5 chars before the cursor
        if(viewStart_ + 5 > cursorPos_)
        {
            viewStart_ = std::max(0, static_cast<int>(cursorPos_) - 5);
            curText = s25util::utf32to8(dtext.substr(viewStart_));
        }
        if(cursorPos_ > viewStart_)
            cursorOffsetX_ = font->getWidth(s25util::utf32to8(dtext.substr(viewStart_, cursorPos_ - viewStart_)));
        else
            cursorOffsetX_ = 0;
        txtCtrl->setText(curText);
    }
}

inline void ctrlEdit::cursorLeft()
{
    if(cursorPos_ == 0)
        return;
    --cursorPos_;
    updateInternalText();
}

inline void ctrlEdit::cursorRight()
{
    if(cursorPos_ == text_.length())
        return;
    ++cursorPos_;
    updateInternalText();
}

/**
 *  zeichnet das Fenster.
 *
 *  @todo muss alles überarbeitet werden
 */
void ctrlEdit::drawImpl()
{
    Window::drawImpl();
    if(focus_ && useScreenKeyboard_ && !externalKeyboardManaged_ && !isDisabled_)
        VIDEODRIVER.requestTextInput(touch::areaAboveKeyboard(*this));
    // Alle 500ms Cursor für 500ms anzeigen
    if(focus_ && !isDisabled_ && VIDEODRIVER.getTickCount() % 1000 < 500)
    {
        const auto fontHeight = txtCtrl->getFont()->getHeight();
        DrawPoint cursorDrawPos = getDrawPos();
        cursorDrawPos.x += cursorOffsetX_ + ctrlTextDeepening::borderSize.x;
        cursorDrawPos.y += (getSize().y - (fontHeight + 2)) / 2;

        drawRectangle(Rect(cursorDrawPos, Extent(1, fontHeight + 2)), 0xFFFFA000);
    }
}

/**
 *  fügt ein Zeichen zum Text hinzu
 *
 *  @param[in] text Das Zeichen
 */
void ctrlEdit::addChar(char32_t c)
{
    if(editType_ == EditType::Number && (c < '0' || c > '9'))
        return;
    if(editType_ == EditType::Filename && !isValidFileNameChar(c))
        return;

    if(maxLength_ > 0 && text_.size() >= maxLength_)
        return;

    text_.insert(cursorPos_, 1, c);
    cursorRight();
    notify();
}

/**
 *  entfernt ein Zeichen
 */
void ctrlEdit::removeChar()
{
    if(cursorPos_ > 0 && !text_.empty())
    {
        text_.erase(cursorPos_ - 1, 1);

        // View verschieben
        while(!text_.empty() && text_.length() <= viewStart_)
            --viewStart_;

        cursorLeft();
        notify();
    }
}

/**
 *  benachrichtigt das Parent ("OnChange")
 */
void ctrlEdit::notify()
{
    if(!notify_ || !getParent())
        return;

    getParent()->msgEditChange(getID());
}

void ctrlEdit::resize(const Extent& newSize)
{
    Window::resize(newSize);
    // The text field fills the whole control
    if(touch::enabled)
        txtCtrl->resize(newSize);
    updateInternalText();
}

/**
 *  Maustaste-gedrückt Callback
 */
bool ctrlEdit::msgLeftDown(const MouseCoords& mc)
{
    setFocus(isPointInRect(mc.pos, getDrawRect()));
    // Tapping a text field shows the on-screen keyboard (again)
    if(focus_ && touch::isFinger(mc) && !externalKeyboardManaged_)
    {
        useScreenKeyboard_ = true;
        VIDEODRIVER.restartTextInput();
    }
    return false; // "Unhandled" so other edits can handle this too and set their focus accordingly
}

/**
 *  Taste-gedrückt Callback
 */
bool ctrlEdit::msgKeyDown(const KeyEvent& ke)
{
    auto isDelimiter = [](char32_t c) {
        for(const auto cur : U" \t\n-+=")
        {
            if(cur == c)
                return true;
        }
        return false;
    };

    // hat das Steuerelement den Fokus?
    if(!focus_)
        return false;

    switch(ke.kt)
    {
        default: return false;

        case KeyType::Left: // Cursor nach Links
            // Blockweise nach links, falls Strg gedrückt
            if(ke.ctrl)
            {
                // Erst über alle Trennzeichen hinweg
                while(cursorPos_ > 0 && isDelimiter(text_[cursorPos_ - 1]))
                {
                    --cursorPos_;
                }

                // Und dann über alles, was kein Trenner ist
                while(cursorPos_ > 0 && !isDelimiter(text_[cursorPos_ - 1]))
                {
                    --cursorPos_;
                }
                updateInternalText();
            } else
                cursorLeft(); // just one step
            break;

        case KeyType::Right: // Cursor nach Rechts
            // Blockweise nach rechts, falls Strg gedrückt
            if(ke.ctrl)
            {
                // Erst über alle Trennzeichen hinweg
                while(cursorPos_ + 1 < text_.length() && isDelimiter(text_[cursorPos_ + 1]))
                {
                    ++cursorPos_;
                }
                // Und dann über alles, was kein Trenner ist
                while(cursorPos_ + 1 < text_.length() && !isDelimiter(text_[cursorPos_ + 1]))
                {
                    ++cursorPos_;
                }
                updateInternalText();
            } else
                cursorRight(); // just one step
            break;

        case KeyType::Char: // Zeichen eingegeben
            if(!isDisabled_ && txtCtrl->getFont()->charExist(ke.c))
                addChar(ke.c);
            break;

        case KeyType::Backspace: // Backspace gedrückt
            if(!isDisabled_)
                removeChar();
            break;

        case KeyType::Delete: // Entfernen gedrückt
            if(!isDisabled_ && cursorPos_ < text_.length())
            {
                cursorRight();
                removeChar();
            }
            break;

        case KeyType::Return: // Enter gedrückt
            if(!isDisabled_ && getParent())
                getParent()->msgEditEnter(getID());
            break;

        case KeyType::Home: // Pos1 gedrückt
            if(cursorPos_ > 0)
            {
                cursorPos_ = 0;
                updateInternalText();
            }
            break;

        case KeyType::End: // Ende gedrückt
            if(cursorPos_ < text_.length())
            {
                cursorPos_ = text_.length();
                updateInternalText();
            }
            break;
    }

    return true;
}
