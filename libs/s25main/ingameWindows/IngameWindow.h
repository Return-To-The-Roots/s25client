// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "SnapOffset.h"
#include "Window.h"
#include "helpers/EnumArray.h"
#include "gameData/const_gui_ids.h"
#include <array>
#include <vector>

class glArchivItem_Bitmap;
struct MouseCoords;
struct PersistentWindowSettings;
template<typename T>
struct Point;

enum CloseBehavior
{
    /// Closeable via right-click, button, keyboard (ESC, ALT+W)
    Regular,
    /// Close behavior is managed by window, e.g. explicit button
    Custom,
    /// Same as Regular, but doesn't (auto-)close on right-click
    NoRightClick,
};

enum class IwButton
{
    Close,
    Title, /// Pseudo-button to respond to double-clicks on the title bar
    PinOrMinimize
};
constexpr auto maxEnumValue(IwButton)
{
    return IwButton::PinOrMinimize;
}

class IngameWindow : public Window
{
public:
    /// Special position that gets translated to the last know position or screen center when passed to the ctor
    static const DrawPoint posLastOrCenter;
    /// Special position that gets translated to the screen center when passed to the ctor
    static const DrawPoint posCenter;
    /// Special position that gets translated to the mouse position when passed to the ctor
    static const DrawPoint posAtMouse;

    static const Extent borderSize;

    IngameWindow(unsigned id, const DrawPoint& pos, const Extent& size, std::string title,
                 glArchivItem_Bitmap* background, bool modal = false,
                 CloseBehavior closeBehavior = CloseBehavior::Regular, Window* parent = nullptr);

    /// Set background image
    void setBackground(glArchivItem_Bitmap* background) { this->background = background; }
    /// Get background image
    glArchivItem_Bitmap* getBackground() const { return background; }

    /// Set window title
    void setTitle(const std::string& title) { this->title_ = title; }
    /// Get window title
    const std::string& getTitle() const { return title_; }

    void resize(const Extent& newSize) override;
    /// Set the size of the (expanded) content area
    void setIwSize(const Extent& newSize);
    /// Get the size of the (expanded) content area
    Extent getIwSize() const;
    /// Get the full size of the window, even when minimized
    Extent getFullSize() const;
    /// Get the current lower right corner of the content area
    DrawPoint getRightBottomBoundary();

    /// Set the position for the window after adjusting newPos so the window is in the visible area
    void setPos(DrawPoint newPos, bool saveRestorePos = true);
    /// Move the mouse cursor to pos (e.g. a default button).
    /// On a touchscreen move the window instead, so that pos is under the finger.
    void moveCursorTo(const DrawPoint& pos);

    /// Queue the window for closing, will be done in next draw cycle
    virtual void close();
    /// Return if the window will be closes
    bool shouldBeClosed() const { return closeme; }

    /// Minimize window (only title bar and bottom border remains)
    void setMinimized(bool minimized = true);
    /// Return whether the window is minimized
    bool isMinimized() const { return isMinimized_; }

    void setPinned(bool pinned = true);
    bool isPinned() const { return isPinned_; }

    CloseBehavior getCloseBehavior() const { return closeBehavior_; }

    /// Modal windows cannot be minimized, are always active and stay on top of non-modal ones
    bool isModal() const { return isModal_; }

    /// Whether pos hits the enlarged area of the title bar, close or pin button outside the window (touch only)
    bool isInButtonTouchArea(const Position& pos) const;

    GUI_ID getGUIID() const { return static_cast<GUI_ID>(Window::getID()); }

    bool msgLeftDown(const MouseCoords&) override;
    bool msgLeftUp(const MouseCoords&) override;
    bool msgMiddleDown(const MouseCoords&) override;
    bool msgMiddleUp(const MouseCoords&) override;
    bool msgMouseMove(const MouseCoords&) override;

protected:
    void drawImpl() final;
    /// Called when not minimized before drawing the frame
    virtual void drawBackground();
    /// Called when not minimized after the frame and background have been drawn
    virtual void drawContent() {}

    /// Move window to center of screen
    void moveToCenter();
    /// Move window next to current cursor position
    void moveNextToMouse();

    /// Return if events (mouse move...) should be passed to controls of the window
    bool isMessageRelayAllowed() const override;

    void saveOpenStatus(bool isOpen) const;

    void startDragging(const Position& pos);

    // Return true if dragging stopped
    bool stopDragging();

    unsigned short iwHeight;
    std::string title_;
    glArchivItem_Bitmap* background;
    DrawPoint lastMousePos;

    /// Offset from left and top to actual content
    Extent contentOffset;
    /// Offset from content to right and bottom boundary
    Extent contentOffsetEnd;
    CloseBehavior closeBehavior_;

private:
    friend struct touch::WindowAccess;
    /// Draw the frame: title bar, buttons, borders
    void drawFrame();
    /// Get bounds of given button
    Rect getButtonBounds(IwButton btn) const;
    /// Get the area that activates the given button, larger than the button itself on touch screens
    Rect getButtonHitBounds(IwButton btn) const;

    bool isModal_;
    bool closeme;
    bool isPinned_;
    bool isMinimized_;
    bool isMoving;
    SnapOffset snapOffset_;
    helpers::EnumArray<ButtonState, IwButton> buttonStates_;
    PersistentWindowSettings* windowSettings_;
    DrawPoint restorePos_;
};
