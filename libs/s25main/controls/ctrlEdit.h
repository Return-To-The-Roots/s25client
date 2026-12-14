// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include <string>

struct MouseCoords;
class glFont;
class ctrlTextDeepening;
struct KeyEvent;

enum class EditType
{
    Text,
    Number,
    Filename
};

enum class FileNameStatus
{
    Empty,
    Invalid,
    Valid
};
struct GetFileNameResult
{
    FileNameStatus status;
    std::string name; // only set when status == Valid
};

class ctrlEdit : public Window
{
public:
    ctrlEdit(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc, const glFont* font,
             unsigned short maxlength = 0, bool password = false, bool disabled = false, bool notify = false);
    /// setzt den Text.
    void setText(const std::string& text);
    void setText(unsigned text);

    std::string getText() const;
    /// Trims leading whitespace (and trailing whitespace only if ext is empty), appends a non-empty ext,
    /// validates; returns Empty/Invalid/Valid with filename. Requires EditType::Filename.
    GetFileNameResult getFileName(const std::string& ext = "") const;
    void setFocus(bool focus = true);
    bool hasFocus() const { return focus_; }
    /// Show the on-screen keyboard while this field has the focus, without waiting for a tap on the field
    void showScreenKeyboard() { useScreenKeyboard_ = true; }
    bool isScreenKeyboardRequested() const { return useScreenKeyboard_; }
    /// Opt out of SDL's hidden text field when a platform native UITextField handles editing directly
    void setExternalKeyboardManaged(bool managed) { externalKeyboardManaged_ = managed; }
    void setDisabled(bool disabled = true) { this->isDisabled_ = disabled; }
    void setNotify(bool notify = true) { this->notify_ = notify; }
    void setType(EditType type) { this->editType_ = type; }

    void resize(const Extent& newSize) override;

    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgKeyDown(const KeyEvent& ke) override;

protected:
    void drawImpl() override;

private:
    void addChar(char32_t c);
    void removeChar();
    void notify();
    void updateInternalText();

    void cursorLeft();
    void cursorRight();

    unsigned short maxLength_;
    ctrlTextDeepening* txtCtrl;
    bool isPassword_;
    bool isDisabled_;
    bool focus_ = false;
    /// Show an on-screen keyboard while focused (touch input)
    bool useScreenKeyboard_ = false;
    bool externalKeyboardManaged_ = false;
    bool notify_;

    std::u32string text_;
    /// Position of cursor in text (in UTF32 chars)
    unsigned cursorPos_ = 0;
    /// Offset of the cursor from the start of the text start position
    unsigned cursorOffsetX_ = 0;
    unsigned viewStart_ = 0;

    EditType editType_ = EditType::Text;
};
