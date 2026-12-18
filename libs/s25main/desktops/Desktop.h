// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Window.h"
#include "driver/AppLifecycleEvent.h"

class IngameWindow;
class glArchivItem_Bitmap;
struct ScreenResizeEvent;

/// Desktopklasse für Spielmenü-Haupthintergrundflächen.
class Desktop : public Window
{
public:
    Desktop(glArchivItem_Bitmap* background);
    ~Desktop();
    void msgScreenResize(const ScreenResizeEvent& sr) override;
    /// Callback when a window was closed
    virtual void msgWindowClosed(IngameWindow&){};
    /// Show or hide the fps
    void setFpsDisplay(bool show);
    /// Frame rate while nothing moves, if the display rate is dynamic (see VideoDriverWrapper::setIdleFramerate).
    /// Menus barely change, so a low rate saves battery
    virtual int getIdleFramerate() const { return 30; }
    /// Whether the display must not go to sleep, e.g. in a game or while waiting for other players (mobile systems)
    virtual bool keepsScreenOn() const { return false; }
    /// Whether the game should keep running while the app is in the background, e.g. a network game (mobile systems)
    virtual bool runsInBackground() const { return false; }
    /// Whether leaving the app by a swipe from the screen edge (home indicator) needs a second swipe, so it does not
    /// happen by accident, e.g. while a game is running (mobile systems)
    virtual bool defersSystemGestures() const { return false; }
    /// The app was moved to the background or foreground (mobile systems)
    virtual void msgAppLifecycle(AppLifecycleEvent /*event*/) {}

    /// ID of the fps display text
    static const unsigned fpsDisplayId;

protected:
    void drawImpl() override;

    glArchivItem_Bitmap* background;

private:
    void updateFps(unsigned newFps);

    unsigned lastFPS_;
};
