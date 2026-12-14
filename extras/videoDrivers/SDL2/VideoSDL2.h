// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "driver/VideoDriver.h"
#include <SDL.h>
#include <optional>
#ifdef RTTR_TOUCH_UI
#    include "TouchPinch.h"
#endif

class VideoDriverLoaderInterface;
struct VideoMode;

class VideoSDL2 final : public VideoDriver
{
    void cleanUp();

public:
    VideoSDL2(VideoDriverLoaderInterface* CallBack);

    ~VideoSDL2() override;

    /// Get the name of the driver
    const char* getName() const override;

    bool initialize() override;

    bool createScreen(const std::string& title, VideoMode size, DisplayMode displayMode) override;
    bool resizeScreen(VideoMode newSize, DisplayMode displayMode) override;

    void destroyScreen() override;

    /// Swap the OpenGL buffer
    bool swapBuffers() override;

    bool messageLoop() override;

    void showErrorMessage(const std::string& title, const std::string& message) override;

    void setTextInput(bool enable, const Rect& textArea) override;
    void updateTextInputRect(const Rect& textArea) override;

    int getMaxDisplayFramerate() const override;
    void setDisplayFramerate(int fps) override;
    bool runMainLoop(bool (*step)(void*), void* userdata) override;

    void setKeepScreenOn(bool keepOn) override;
    void setKeepRunningInBackground(bool keepRunning) override;
    void setDeferSystemGestures(bool defer) override;

    /// Get a timestamp
    unsigned long getTickCount() const override;

    OpenGL_Loader_Proc getLoaderFunction() const override;

    /// Get supported video modes
    std::vector<VideoMode> listVideoModes() const override;

    /// Set mouse position
    void setMousePos(Position pos) override;

    /// Get state of the modifier keys
    KeyEvent getModKeyState() const override;

    /// Get (device-dependent!) window pointer, HWND in Windows
    void* getMapPointer() const override;

    /// Get the parts of the screen covered by system UI, in view coordinates
    ScreenInsets getScreenInsets() const override;

    static void printError();
    static void printError(const std::string& msg);

private:
    void handlePaste();
    void updateCurrentSizes();
    void moveWindowToCenter();
    void updateCurrentDisplayMode();
    /// Translate a position in window coordinates (mouse and touch events) to view space
    Position windowToView(Position windowPos) const;
    /// Translate a position in view space to window coordinates
    Position viewToWindow(Position viewPos) const;
    /// Translate the position of a finger to view space
    Position fingerToView(const SDL_TouchFingerEvent& ev) const;

    SDL_Window* window;
    SDL_GLContext context;
#ifdef __IPHONEOS__
    int pendingSwapsBeforeShow_ = -1;
    std::optional<SDL_Rect> lastTextInputRect_;
#endif
#ifdef RTTR_TOUCH_UI
    touch::TouchPinch pinch_;
#endif
};
