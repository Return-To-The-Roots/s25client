// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DriverWrapper.h"
#include "Point.h"
#include "Rect.h"
#include "driver/GuiScale.h"
#include "driver/KeyEvent.h"
#include "driver/VideoInterface.h"
#include "driver/VideoMode.h"
#include "s25util/Singleton.h"
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

class IVideoDriver;
class IRenderer;
class FrameCounter;
class FrameLimiter;
class DynamicFramerate;

///////////////////////////////////////////////////////////////////////////////
// DriverWrapper
class VideoDriverWrapper : public Singleton<VideoDriverWrapper, SingletonPolicies::WithLongevity>
{
public:
    static constexpr unsigned Longevity = 30;

    VideoDriverWrapper();
    ~VideoDriverWrapper();

    /// Loads a new driver.
    /// Do not use this class unless this returned true!
    bool loadDriver(IVideoDriver* existingDriver);
    bool loadDriver(std::string& preference);
    void unloadDriver();
    IVideoDriver* getDriver() const { return videodriver.get(); }

    /// Erstellt das Fenster.
    bool createScreen(VideoMode size, DisplayMode displayMode);
    /// Verändert Auflösung, Fenster/Fullscreen
    bool resizeScreen(VideoMode size, DisplayMode displayMode);
    /// Viewport (neu) setzen
    void renewViewport();
    /// zerstört das Fenster.
    bool destroyScreen();
    /// räumt die Texturen auf
    void cleanUp();
    /// erstellt eine Textur
    unsigned generateTexture();
    void bindTexture(unsigned t);
    void deleteTexture(unsigned t);

    IRenderer* getRenderer() { return renderer_.get(); }

    /// Swapped den Buffer
    void swapBuffers();
    /// Clears the screen (glClear)
    void clearScreen() const;
    // Should only be used to draw the mouse. For everything else use the events
    Position getMousePos() const;

    /// Get supported resolutions
    std::set<VideoMode> listVideoModes() const;
    std::set<VideoMode> getDefaultWindowSizes() const;
    bool hasVSync() const;

    /// Gibt Pointer auf ein Fenster zurück (device-dependent!), HWND unter Windows
    void* getMapPointer() const;
    /// Get the size/resolution of the window in screen coordinates
    VideoMode getWindowSize() const;
    /// Get the renderer size in pixels
    Extent getRenderSize() const;
    /// Get the size of the framebuffer in pixels, differs from the window size with High DPI
    Extent getFramebufferSize() const;
    DisplayMode getDisplayMode() const;
    /// Get the parts of the screen covered by system UI, in view coordinates
    ScreenInsets getScreenInsets() const;

    /// Get the factor required to scale "normal" DPI to the display DPI
    float getDpiScale() const;

    /// Get the scale applied to the user interface
    const GuiScale& getGuiScale() const;

    /// Set the scale applied to the user interface in percent
    void setGuiScalePercent(unsigned percent);

    /// Get minimum, maximum, and recommended GUI scale percentages for the current window and render size
    GuiScaleRange getGuiScaleRange() const;

    bool isLeftDown();
    bool isRightDown();
    bool isTouch();
    // setzt den Mausstatus
    void setMousePos(const Position& newPos);
    void setMouseWarping(bool enabled) { enableMouseWarping = enabled; }
    /// Get state of the modifier keys
    KeyEvent getModKeyState() const;

    // Nachrichtenschleife
    bool run();
    /// Run a platform-native frame-driven main loop if supported by the driver; returns false to use the default loop
    bool runMainLoop(bool (*step)(void*), void* userdata);

    void showErrorMessage(const std::string& title, const std::string& message);

    unsigned getTickCount();
    /// Set framerate target (FPS)
    /// negative for unlimited, 0 for hardware VSync. Ignored if the display rate is dynamic
    void setTargetFramerate(int target);
    /// The display rate follows the content (the display supports changing its refresh rate, e.g. ProMotion)
    bool hasDynamicFramerate() const { return dynamicFramerate_ != nullptr; }
    /// If the display supports changing its refresh rate (e.g. ProMotion): Rate to use while nothing moves
    void setIdleFramerate(int fps);
    /// If the display supports changing its refresh rate: Use the maximum rate for this and the next frames.
    /// To be called every frame while something should move smoothly (scrolling, zooming)
    void requestHighFramerate();
    unsigned getFPS() const;

    std::string getName() const;
    bool isLoaded() const { return videodriver != nullptr; }

    /// Request text input (on-screen keyboard) for the text field at textArea in this frame.
    /// Must be called every frame while the text field needs it, so the keyboard hides when the field disappears
    void requestTextInput(const Rect& textArea);
    /// Enable text input again on the next request, e.g. after the user hid the on-screen keyboard
    void restartTextInput() { textInputEnabled_ = false; }

    /// Stop drawing while the app is inactive or in the background (mobile systems, which forbid rendering there)
    void setRenderingSuspended(bool suspended) { renderingSuspended_ = suspended; }
    bool isRenderingSuspended() const { return renderingSuspended_; }
    /// Prevent the display from going to sleep (mobile systems)
    void setKeepScreenOn(bool keepOn);
    /// Keep the game running while the app is in the background (mobile systems)
    void setKeepRunningInBackground(bool keepRunning);
    /// A swipe from the screen edge needs a second swipe to leave the app (mobile systems)
    void setDeferSystemGestures(bool defer);

    /// Calculate the size of the texture which is optimal for the driver and at least minSize
    Extent calcPreferredTextureSize(const Extent& minSize) const;

    static constexpr VideoMode MinWindowSize{800, 600};

private:
    bool initialize();
    bool setHwVSync(bool enabled);
    /// Enable or disable text input depending on the requests of the last frame
    void updateTextInput();
    /// Change the frame and display rate if the dynamic rate changed
    void updateDynamicFramerate();

    // lädt eine Funktion aus den Extensions
    void* loadExtension(const std::string& extension);

    // Alle (im Programm benutzen) Extensions laden
    bool loadAllExtensions();

    using Handle = std::unique_ptr<IVideoDriver, void (*)(IVideoDriver*)>;

    drivers::DriverWrapper driver_wrapper;
    Handle videodriver;
    std::unique_ptr<IRenderer> renderer_;
    std::unique_ptr<FrameCounter> frameCtr_;
    std::unique_ptr<FrameLimiter> frameLimiter_;
    /// Set if the display rate is dynamic
    std::unique_ptr<DynamicFramerate> dynamicFramerate_;
    int curDynamicFramerate_ = 0;
    bool enableMouseWarping;
    bool textInputRequested_ = false;
    bool textInputEnabled_ = false;
    Rect textInputArea_, enabledTextInputArea_;
    bool renderingSuspended_ = false;
    bool managedMainLoop_ = false;
    /// Last values passed to the driver, unset until the first call
    std::optional<bool> keepScreenOn_, keepRunningInBackground_, deferSystemGestures_;

    std::vector<unsigned> texture_list;
    unsigned texture_current;
};

#define VIDEODRIVER VideoDriverWrapper::inst()
