// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "GuiScale.h"
#include "KeyEvent.h"
#include "Point.h"
#include "Rect.h"
#include "ScreenInsets.h"
#include "VideoMode.h"
#include "exportImport.h"
#include <string>
#include <type_traits>
#include <vector>

/// Function type for loading OpenGL methods
using OpenGL_Loader_Proc = void* (*)(const char*);

class BOOST_SYMBOL_VISIBLE IVideoDriver
{
public:
    virtual ~IVideoDriver() = 0;

    /// Funktion zum Auslesen des Treibernamens.
    virtual const char* getName() const = 0;

    virtual bool initialize() = 0;

    /// Erstellt das Fenster mit entsprechenden Werten.
    virtual bool createScreen(const std::string& title, VideoMode newSize, DisplayMode displayMode) = 0;

    virtual bool resizeScreen(VideoMode newSize, DisplayMode displayMode) = 0;

    /// Schliesst das Fenster.
    virtual void destroyScreen() = 0;

    /// Wechselt die OpenGL-Puffer.
    virtual bool swapBuffers() = 0;

    /// Die Nachrichtenschleife.
    virtual bool messageLoop() = 0;

    /// Return the current tick count (time since epoch in ms)
    virtual unsigned long getTickCount() const = 0;

    /// Funktion zum Holen einer Subfunktion.
    virtual OpenGL_Loader_Proc getLoaderFunction() const = 0;

    virtual std::vector<VideoMode> listVideoModes() const = 0;

    /// Funktion zum Auslesen der Mauskoordinaten.
    virtual Position getMousePos() const = 0;

    /// Funktion zum Setzen der Mauskoordinaten.
    virtual void setMousePos(Position pos) = 0;

    /// Return true when left mouse button is pressed
    virtual bool getMouseStateL() const = 0;
    /// Return true when right mouse button is pressed
    virtual bool getMouseStateR() const = 0;
    /// Return true if at least 1 finger is on screen
    virtual bool isTouchEvent() const = 0;

    /// Get the size of the window in screen coordinates
    virtual VideoMode getWindowSize() const = 0;
    /// Get the size of the render region in pixels
    virtual Extent getRenderSize() const = 0;
    virtual DisplayMode getDisplayMode() const = 0;

    /// Get the parts of the screen covered by system UI (including the height of an on-screen keyboard), in view
    /// coordinates. Zero where the whole screen is usable.
    virtual ScreenInsets getScreenInsets() const { return {}; }

    /// Get the factor required to scale "normal" DPI to the display DPI
    virtual float getDpiScale() const = 0;

    /// Get the scale applied to the user interface
    virtual const GuiScale& getGuiScale() const = 0;

    /// Set the scale applied to the user interface in percent
    virtual void setGuiScalePercent(unsigned percent) = 0;

    /// Get minimum, maximum, and recommended GUI scale percentages for the current window and render size
    virtual GuiScaleRange getGuiScaleRange() const = 0;

    /// Get state of the modifier keys
    virtual KeyEvent getModKeyState() const = 0;

    /// Get pointer to window (device-dependent!), HWND unter Windows
    virtual void* getMapPointer() const = 0;

    virtual bool isInitialized() const = 0;
    /// Shall we support OpenGL? (Disabled for tests)
    virtual bool isOpenGL() const = 0;

    // Display the problem to the gamer
    virtual void showErrorMessage(const std::string& title, const std::string& message) = 0;

    /// Enable or disable text input, which shows an on-screen keyboard on touch devices.
    /// textArea is the text field in view coordinates, which should stay visible.
    virtual void setTextInput(bool enable, const Rect& textArea) = 0;
    /// Update the active text field area without re-opening a keyboard that the user dismissed.
    virtual void updateTextInputRect(const Rect& /*textArea*/) {}

    /// Highest refresh rate of a display with variable refresh rate (e.g. ProMotion), or 0 if not supported.
    /// When non-zero, the caller can lower the display rate via setDisplayFramerate() while idle.
    virtual int getMaxDisplayFramerate() const = 0;
    /// Set the preferred refresh rate of the display (only if GetMaxDisplayFramerate() > 0)
    virtual void setDisplayFramerate(int fps) = 0;

    /// Run a platform-native frame-driven loop (e.g. CADisplayLink on iOS) instead of a busy while loop.
    /// Calls step(userdata) once per frame until it returns false. Returns false if not used by this driver.
    virtual bool runMainLoop(bool (*)(void*), void*) { return false; }

    /// Prevent the display from dimming and going to sleep (mobile systems only)
    virtual void setKeepScreenOn(bool keepOn) = 0;
    /// Keep the game running while the app is in the background, e.g. for network games (mobile systems only)
    virtual void setKeepRunningInBackground(bool keepRunning) = 0;
    /// Defer the system gestures at the screen edges, so a swipe from the edge needs a second swipe to leave the app,
    /// e.g. the swipe up from the home indicator while a game runs (mobile systems only)
    virtual void setDeferSystemGestures(bool defer) = 0;
};

class VideoDriverLoaderInterface;

/// Instanzierungsfunktion der Treiber.
RTTR_DECL IVideoDriver* CreateVideoInstance(VideoDriverLoaderInterface* CallBack);
RTTR_DECL void FreeVideoInstance(IVideoDriver* driver);

using CreateVideoInstance_t = decltype(CreateVideoInstance);
using FreeVideoInstance_t = decltype(FreeVideoInstance);
