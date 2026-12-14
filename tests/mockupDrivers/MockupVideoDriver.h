// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "driver/VideoDriver.h"

class MockupVideoDriver : public VideoDriver
{
public:
    MockupVideoDriver(VideoDriverLoaderInterface* CallBack);
    ~MockupVideoDriver() override;
    const char* getName() const override;
    bool initialize() override;
    bool createScreen(const std::string& title, VideoMode newSize, DisplayMode displayMode) override;
    bool resizeScreen(VideoMode newSize, DisplayMode displayMode) override;
    void destroyScreen() override {}
    bool swapBuffers() override
    {
        ++numSwaps_;
        return true;
    }
    bool messageLoop() override;
    unsigned long getTickCount() const override;
    OpenGL_Loader_Proc getLoaderFunction() const override;
    std::vector<VideoMode> listVideoModes() const override;
    void setMousePos(Position pos) override;
    KeyEvent getModKeyState() const override;
    void* getMapPointer() const override;
    bool isOpenGL() const override { return false; }
    ScreenInsets getScreenInsets() const override { return screenInsets_; }
    void showErrorMessage(const std::string& title, const std::string& message) override;
    void setTextInput(bool enable, const Rect& textArea) override
    {
        textInputEnabled_ = enable;
        textInputArea_ = textArea;
    }
    int getMaxDisplayFramerate() const override { return maxDisplayFramerate_; }
    void setDisplayFramerate(int fps) override { displayFramerate_ = fps; }
    void setKeepScreenOn(bool keepOn) override { keepScreenOn_ = keepOn; }
    void setKeepRunningInBackground(bool keepRunning) override { keepRunningInBackground_ = keepRunning; }
    void setDeferSystemGestures(bool defer) override { defersSystemGestures_ = defer; }
    using VideoDriver::findClosestVideoMode;
    using VideoDriver::setNewSize;
    bool isTouchEvent() const override;

    KeyEvent modKeyState_;
    unsigned long tickCount_;
    unsigned numTfinger_;
    std::vector<VideoMode> video_modes_;
    bool textInputEnabled_ = false;
    Rect textInputArea_;
    int maxDisplayFramerate_ = 0;
    int displayFramerate_ = 0;
    unsigned numSwaps_ = 0;
    bool keepScreenOn_ = false;
    bool keepRunningInBackground_ = false;
    bool defersSystemGestures_ = false;
    /// Parts of the screen covered by system UI, returned by GetScreenInsets()
    ScreenInsets screenInsets_;
};
