// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "SnapOffset.h"
#include "driver/VideoDriverLoaderInterface.h"
#include "s25util/Singleton.h"
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class Window;
class Desktop;
class IngameWindow;
struct MouseCoords;
struct KeyEvent;
class ctrlBaseTooltip;

// Cursor types with values equal to indices in resource.idx
enum class Cursor : unsigned
{
    None,
    Hand = 30,
    Scroll = 32,
    Moon = 33,
    remove = 34
};

/// Verwaltet alle (offenen) Fenster bzw Desktops samt ihren Controls und Messages
class WindowManager : public Singleton<WindowManager>, public VideoDriverLoaderInterface
{
public:
    using KeyboardMsgHandler = bool (Window::*)(const KeyEvent&);
    using MouseMsgHandler = bool (Window::*)(const MouseCoords&);

    WindowManager();
    ~WindowManager();
    void cleanUp();

    /// Zeichnet Desktop und alle Fenster.
    void draw();
    /// liefert ob der aktuelle Desktop den Focus besitzt oder nicht.
    bool isDesktopActive() const;

    /// schickt eine Nachricht an das aktive Fenster bzw den aktiven Desktop.
    /// Sendet eine Tastaturnachricht an die Steuerelemente.
    void relayKeyboardMessage(KeyboardMsgHandler msg, const KeyEvent& ke);
    /// Sendet eine Mausnachricht weiter an alle Steuerelemente
    void relayMouseMessage(MouseMsgHandler msg, const MouseCoords& mc, Window* window = nullptr);

    /// Öffnet ein IngameWindow und fügt es zur Fensterliste hinzu.
    IngameWindow& doShow(std::unique_ptr<IngameWindow> window, bool mouse = false);
    template<typename T>
    T& show(std::unique_ptr<T> window, bool mouse = false)
    {
        return static_cast<T&>(doShow(std::move(window), mouse));
    }
    template<typename T>
    T& replaceWindow(std::unique_ptr<T> window)
    {
        auto* oldWnd = findNonModalWindow(window->getID());
        if(oldWnd)
            oldWnd->close();
        return show(std::move(window));
    }
    template<typename T>
    T* toggleWindow(std::unique_ptr<T> window)
    {
        auto* oldWnd = findNonModalWindow(window->getID());
        if(oldWnd)
        {
            oldWnd->close();
            return nullptr;
        } else
            return &show(std::move(window));
    }
    /// Registers a window to be shown after a desktop switch
    IngameWindow* showAfterSwitch(std::unique_ptr<IngameWindow> window);
    /// Sucht ein Fenster mit der entsprechenden Fenster-ID und schließt es (falls es so eins gibt)
    void close(unsigned id);
    /// Close the window right away and free it.
    void closeNow(IngameWindow* window);
    /// merkt einen Desktop zum Wechsel vor.
    Desktop* switchTo(std::unique_ptr<Desktop> desktop);
    /// Process press of left mouse button
    void msgLeftDown(MouseCoords mc) override;
    /// Process release of left mouse button
    void msgLeftUp(MouseCoords mc) override;
    /// Process press of right mouse button
    void msgRightDown(const MouseCoords& mc) override;
    /// Process release of right mouse button
    void msgRightUp(const MouseCoords& mc) override;
    /// Process press of middle mouse button
    void msgMiddleDown(const MouseCoords& mc) override;
    /// Process release of middle mouse button
    void msgMiddleUp(const MouseCoords& mc) override;
    /// Verarbeitung des Drückens des Rad hoch.
    void msgWheelUp(const MouseCoords& mc) override;
    /// Verarbeitung Rad runter.
    void msgWheelDown(const MouseCoords& mc) override;
    /// Verarbeitung des Verschiebens der Maus.
    void msgMouseMove(const MouseCoords& mc) override;
    /// Verarbeitung Keyboard-Event
    void msgKeyDown(const KeyEvent& ke) override;
    // Show a tooltip
    // ttw: Window that the tooltip is for, used when updating current tooltip
    // tooltip: The tooltip text, empty to hide
    // updateCurrent: If true, only update if the current tooltip is for ttw
    void setToolTip(const ctrlBaseTooltip* ttw, const std::string& tooltip, bool updateCurrent = false);

    /// Verarbeitung Spielfenstergröße verändert (vom Betriebssystem aus)
    void windowResized() override;
    /// App moved to the background or foreground (mobile systems)
    void msgAppLifecycle(AppLifecycleEvent event) override;
    /// Verarbeitung Spielfenstergröße verändert (vom Spiel aus)
    // Achtung: nicht dieselbe Nachricht, die die Window-Klasse empfängt
    void msgScreenResize(const Extent& newSize);

    /// Return the window currently on the top (probably active)
    IngameWindow* getTopMostWindow() const;
    IngameWindow* findWindowAtPos(const Position& pos) const;
    IngameWindow* findNonModalWindow(unsigned id) const;

    Desktop* getCurrentDesktop() { return curDesktop.get(); }
    /// Makes the given window (desktop or ingame window) active and all others inactive
    void setActiveWindow(Window&);

    void setCursor(Cursor cursor = Cursor::Hand);
    Cursor getCursor() const { return cursor_; }

    SnapOffset snapWindow(Window* wnd, const Rect& wndRect) const;

private:
    class Tooltip;

    /// Find the active window (desktop or ingame window)
    /// If mc is given get the window at the mouse position unless a modal window is active
    Window* findAndActivateWindow(Position mousePos);
    /// Get the active window (desktop or ingame window)
    Window* getActiveWindow() const;

    void drawCursor();
    void drawToolTip();
    /// Touch: 2 fingers tapping a window close it (touch module). Return true if the window holds back the event
    bool handleTapFingerDown(const MouseCoords& mc);
    bool handleTapFingerUp(const MouseCoords& mc, unsigned timeNow);
    /// Play the mouse click sound
    void playClickSound() const;

    void takeScreenshot() const;
    /// wechselt einen Desktop
    void doDesktopSwitch();
    /// Actually close all ingame windows marked for closing
    void closeMarkedIngameWnds();
    /// Close the window and remove it from the window list
    void doClose(IngameWindow* window);

    Cursor cursor_;
    std::unique_ptr<Desktop> curDesktop;  /// aktueller Desktop
    std::unique_ptr<Desktop> nextdesktop; /// der nächste Desktop
    bool disable_mouse;                   /// Mausdeaktivator, zum beheben des "Switch-Anschließend-Drück-Bug"s

    std::list<std::unique_ptr<IngameWindow>> windows; /// Fensterliste
    /// Windows that will be shown after desktop switch
    /// Otherwise the window will not be shown, if it was added after a switch request
    std::vector<std::unique_ptr<IngameWindow>> nextWnds;
    Position lastMousePos;
    std::unique_ptr<Tooltip> curTooltip;
    Extent curRenderSize; /// current render size

    // Für Doppelklick merken:
    unsigned lastLeftClickTime; /// Zeit des letzten Links-Klicks
    Position lastLeftClickPos;  /// Position beim letzten Links-Klick
};

#define WINDOWMANAGER WindowManager::inst()
