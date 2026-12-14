// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "VideoSDL2.h"
#include "RTTR_Assert.h"
#include "driver/Interface.h"
#include "driver/VideoDriverLoaderInterface.h"
#include "driver/VideoInterface.h"
#include "enum_cast.hpp"
#include "helpers/LSANUtils.h"
#include "helpers/containerUtils.h"
#include "icon.h"
#include "openglCfg.hpp"
#include <s25util/utf8.h>
#include <boost/nowide/iostream.hpp>
#include <SDL.h>
#include <SDL_hints.h>
#include <SDL_video.h>
#include <algorithm>
#include <cmath>
#include <memory>

#ifdef __IPHONEOS__
#    include "iosBackground.h"
#    include "iosDisplayLoop.h"
#    include "iosMetalPresenter.h"
#    include "iosScreen.h"
#endif

#ifdef _WIN32
#    include <boost/nowide/convert.hpp>
#    ifndef WIN32_LEAN_AND_MEAN
#        define WIN32_LEAN_AND_MEAN
#    endif
#    include <windows.h> // Avoid "Windows headers require the default packing option" due to SDL2
#    include <SDL_syswm.h>
#endif // _WIN32
#if RTTR_OGL_GL4ES
#    include <gl4esinit.h>
#endif

namespace {

/// Check that the (SDL) call returns success or print the error
/// Can be used in conditions: if(CHECK_SDL(SDL_Foo()))
bool CHECK_SDL(int sdlResult)
{
    if(sdlResult >= 0)
        return true;
    VideoSDL2::printError();
    return false;
}

template<typename T>
struct SDLMemoryDeleter
{
    void operator()(T* p) const { SDL_free(p); }
};

template<typename T>
using SDL_memory = std::unique_ptr<T, SDLMemoryDeleter<T>>;

void setSpecialKeys(KeyEvent& ke, const SDL_Keymod mod)
{
    ke.ctrl = (mod & KMOD_CTRL);
    ke.shift = (mod & KMOD_SHIFT);
    ke.alt = (mod & KMOD_ALT);
}
void setSpecialKeys(KeyEvent& ke)
{
    setSpecialKeys(ke, SDL_GetModState());
}
} // namespace

IVideoDriver* CreateVideoInstance(VideoDriverLoaderInterface* CallBack)
{
    return new VideoSDL2(CallBack);
}

void FreeVideoInstance(IVideoDriver* driver)
{
    delete driver;
}

const char* GetDriverName()
{
#if RTTR_OGL_GL4ES
    return "(SDL2) OpenGL-ES gl4es via SDL2-Library";
#else
    return "(SDL2) OpenGL via SDL2-Library";
#endif
}

VideoSDL2::VideoSDL2(VideoDriverLoaderInterface* CallBack) : VideoDriver(CallBack), window(nullptr), context(nullptr) {}

VideoSDL2::~VideoSDL2()
{
    cleanUp();
}

const char* VideoSDL2::getName() const
{
    return GetDriverName();
}

#ifdef __IPHONEOS__
namespace {
/// Called directly when SDL receives the event, i.e. during the notification of the system.
/// The background time has to be requested before the app enters the background
int beginBackgroundTaskWatch(void* /*userdata*/, SDL_Event* ev)
{
    if(ev->type == SDL_APP_WILLENTERBACKGROUND)
        iosBackground::beginTask();
    return 0;
}
} // namespace
#endif

bool VideoSDL2::initialize()
{
    initialized = false;
    rttr::ScopedLeakDisabler _;
    // Do not emulate mouse events using touch, nor touch events using mouse (the latter defaults to on for iOS/Android
    // and would make real mouse clicks synthesize finger events that hide the cursor and double-fire clicks)
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#ifdef SDL_HINT_MOUSE_TOUCH_EVENTS
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
#endif
    if(CHECK_SDL(SDL_InitSubSystem(SDL_INIT_VIDEO)))
        initialized = true;
#ifdef __IPHONEOS__
    if(initialized)
    {
        SDL_AddEventWatch(beginBackgroundTaskWatch, nullptr);
        // GetScreenInsets() reports the height of the on-screen keyboard
        iosScreen::startObservingKeyboard();
    }
#endif

    return initialized;
}

void VideoSDL2::cleanUp()
{
    if(!initialized)
        return;

#ifdef __IPHONEOS__
    SDL_DelEventWatch(beginBackgroundTaskWatch, nullptr);
    iosBackground::endTask();
    iosMetalPresenter::detach();
#endif
    if(context)
        SDL_GL_DeleteContext(context);
    if(window)
        SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    initialized = false;
}

void VideoSDL2::updateCurrentSizes()
{
    int w, h, w2, h2;
    SDL_GetWindowSize(window, &w, &h);
    SDL_GL_GetDrawableSize(window, &w2, &h2);
    setNewSize(VideoMode(w, h), Extent(w2, h2));
#ifdef __IPHONEOS__
    iosMetalPresenter::resize();
#endif
}

ScreenInsets VideoSDL2::getScreenInsets() const
{
#ifdef __IPHONEOS__
    const ScreenInsets insets = iosScreen::getSafeAreaInsets();
    // UIKit reports points. Convert them like a window position to view units, which are the units of GetRenderSize()
    const auto toView = [this](const unsigned value) {
        const float screenPixels = static_cast<float>(value) * getDpiScale();
        return static_cast<unsigned>(std::ceil(getGuiScale().screenToView(screenPixels)));
    };
    return {toView(insets.top), toView(insets.left), toView(insets.bottom), toView(insets.right),
            toView(insets.keyboard)};
#else
    return {};
#endif
}

static VideoMode getDesktopSize(SDL_Window* window, VideoMode fallback)
{
    const int display = window ? std::max(0, SDL_GetWindowDisplayIndex(window)) : 0;
    SDL_DisplayMode dskSize;
    if(CHECK_SDL(SDL_GetDesktopDisplayMode(display, &dskSize)))
        return VideoMode(dskSize.w, dskSize.h);
    return fallback;
}

bool VideoSDL2::createScreen(const std::string& title, const VideoMode size, DisplayMode displayMode)
{
    if(!initialized)
        return false;

    // GL-Attributes
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, RTTR_OGL_MAJOR));
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, RTTR_OGL_MINOR));
    SDL_GLprofile profile;
    if(RTTR_OGL_ES || RTTR_OGL_GL4ES)
        profile = SDL_GL_CONTEXT_PROFILE_ES;
    else if(RTTR_OGL_COMPAT)
        profile = SDL_GL_CONTEXT_PROFILE_COMPATIBILITY;
    else
        profile = SDL_GL_CONTEXT_PROFILE_CORE;

    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, profile));

    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8));
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8));
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8));
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1));

    const int wndPos = SDL_WINDOWPOS_CENTERED;
    unsigned commonFlags = SDL_WINDOW_OPENGL;
    // TODO: Enable High DPI support on all platforms (input is translated in WindowToView).
    // See https://github.com/Return-To-The-Roots/s25client/issues/1621
#ifdef __IPHONEOS__
    commonFlags |= SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_HIDDEN;
    // Skip the initial empty SwapBuffers() in VideoDriverWrapper::CreateScreen so the launch screen stays visible
    // until the first real desktop frame is drawn
    pendingSwapsBeforeShow_ = 1;
#endif

    unsigned windowTypeFlag = 0;
    auto requestedSize = size;
    if(displayMode == DisplayMode::Fullscreen)
    {
        windowTypeFlag = SDL_WINDOW_FULLSCREEN;
        requestedSize = findClosestVideoMode(size);
    } else if(displayMode == DisplayMode::BorderlessWindow)
    {
        windowTypeFlag = SDL_WINDOW_BORDERLESS;
        requestedSize = getDesktopSize(nullptr, size);
    } else if(displayMode.resizeable)
        windowTypeFlag = SDL_WINDOW_RESIZABLE;

    window = SDL_CreateWindow(title.c_str(), wndPos, wndPos, requestedSize.width, requestedSize.height,
                              commonFlags | windowTypeFlag);

    if(!window)
    {
        printError();
        // Fallback to borderless fullscreen if unable to set resolution
        if(displayMode == DisplayMode::Fullscreen)
            return createScreen(title, size, DisplayMode::BorderlessWindow);
        // No borderless -> Resizable window as last fallback to at least show something
        if(displayMode == DisplayMode::BorderlessWindow)
            return createScreen(title, size, DisplayMode::Windowed);
        printError();
        return false;
    }

    updateCurrentDisplayMode();
    updateCurrentSizes();

    if(displayMode != DisplayMode::Fullscreen)
        moveWindowToCenter();

    SDL_Surface* iconSurf =
      SDL_CreateRGBSurfaceFrom(image.data(), 48, 48, 32, 48 * 4, 0xFF000000, 0x00FF0000, 0x0000FF00, 0x000000FF);
    if(iconSurf)
    {
        SDL_SetWindowIcon(window, iconSurf);
        SDL_FreeSurface(iconSurf);
    } else
        printError();

    context = SDL_GL_CreateContext(window);
#if RTTR_OGL_GL4ES && defined(__APPLE__)
    // gl4es has no init constructor on Apple and tests the hardware on the current context
    static bool gl4esInitialized = false;
    if(context && !gl4esInitialized)
    {
        set_getprocaddress(SDL_GL_GetProcAddress);
        set_getmainfbsize(
          [](int* width, int* height) { SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(), width, height); });
        initialize_gl4es();
        gl4esInitialized = true;
    }
#endif
#ifdef __IPHONEOS__
    // iOS knows the drawable size only with a GL context
    updateCurrentSizes();
    // Present via CAMetalLayer so ProMotion iPhones reach 120 Hz without CAEAGLLayer throttling
    iosMetalPresenter::attach(window);
    // SDL_VideoInit starts text input by default; stop it so it matches VideoDriverWrapper::textInputEnabled_ = false
    if(SDL_HasScreenKeyboardSupport() && SDL_IsTextInputActive())
        SDL_StopTextInput();
#endif

#ifdef _WIN32
    SetWindowTextW(GetConsoleWindow(), boost::nowide::widen(title).c_str());
#endif

    std::fill(keyboard.begin(), keyboard.end(), false);

    SDL_ShowCursor(0);

    return true;
}

bool VideoSDL2::resizeScreen(VideoMode newSize, DisplayMode displayMode)
{
    if(!initialized)
        return false;

    bool centerWindow = false;

    if(displayMode_ != displayMode)
    {
        if(displayMode_ == DisplayMode::Fullscreen || displayMode == DisplayMode::Fullscreen)
        {
            if(!CHECK_SDL(
                 SDL_SetWindowFullscreen(window, (displayMode == DisplayMode::Fullscreen) ? SDL_WINDOW_FULLSCREEN : 0)))
            {
                if(displayMode == DisplayMode::Fullscreen)
                    displayMode = DisplayMode::BorderlessWindow;
            }
        }
        SDL_SetWindowResizable(window,
                               static_cast<SDL_bool>(displayMode == DisplayMode::Windowed && displayMode.resizeable));
        SDL_SetWindowBordered(window, static_cast<SDL_bool>(displayMode == DisplayMode::Windowed));

        updateCurrentDisplayMode();
        centerWindow = true;
    }
    if(displayMode_ == DisplayMode::BorderlessWindow)
        newSize = getDesktopSize(nullptr, newSize);
    if(newSize != getWindowSize())
    {
        if(displayMode_ == DisplayMode::Fullscreen)
        {
            auto const targetMode = findClosestVideoMode(newSize);
            SDL_DisplayMode target;
            target.w = targetMode.width;
            target.h = targetMode.height;
            target.format = 0;       // don't care
            target.refresh_rate = 0; // don't care
            target.driverdata = nullptr;
            // Explicitly change the window size to avoid a bug with SDL reporting the wrong size until alt+tab
            SDL_SetWindowSize(window, target.w, target.h);
            if(!CHECK_SDL(SDL_SetWindowDisplayMode(window, &target)))
                return false;
        } else
        {
            SDL_SetWindowSize(window, newSize.width, newSize.height);
            centerWindow = true;
        }
        updateCurrentSizes();
    }
    if(centerWindow)
        moveWindowToCenter();

    return true;
}

void VideoSDL2::printError()
{
    printError(SDL_GetError());
}

void VideoSDL2::printError(const std::string& msg)
{
    boost::nowide::cerr << msg << std::endl;
}

void VideoSDL2::showErrorMessage(const std::string& title, const std::string& message)
{
#ifdef __IPHONEOS__
    if(pendingSwapsBeforeShow_ >= 0)
    {
        SDL_ShowWindow(window);
        pendingSwapsBeforeShow_ = -1;
    }
#endif
    // window==nullptr is okay too ("no parent")
#ifdef __linux__
    // When using window, SDL will try to use a system tool like "zenity" which isn't always installed on every distro
    // so rttr will crash. But without a window it will use an x11 backend that should be available on x11 AND wayland
    // for compatibility reasons
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), nullptr);
#else
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), window);
#endif
}

void VideoSDL2::handlePaste()
{
    if(!SDL_HasClipboardText())
        return;

    SDL_memory<char> text(SDL_GetClipboardText());
    if(!text || *text == '\0') // empty string indicates error
        printError(text ? SDL_GetError() : "Paste failed.");

    for(const char32_t c : s25util::utf8to32(text.get()))
        CallBack->msgKeyDown(KeyEvent(c));
}

void VideoSDL2::destroyScreen()
{
    cleanUp();
}

bool VideoSDL2::swapBuffers()
{
#ifdef __IPHONEOS__
    if(iosMetalPresenter::isActive())
    {
        static auto glFinishFn = reinterpret_cast<void (*)()>(SDL_GL_GetProcAddress("glFinish"));
        if(glFinishFn)
            glFinishFn();
        iosMetalPresenter::present();
    } else
    {
        SDL_GL_SwapWindow(window);
    }
    if(pendingSwapsBeforeShow_ >= 0)
    {
        if(pendingSwapsBeforeShow_ == 0)
            SDL_ShowWindow(window);
        --pendingSwapsBeforeShow_;
    }
#else
    SDL_GL_SwapWindow(window);
#endif
    return true;
}

bool VideoSDL2::messageLoop()
{
    SDL_Event ev;
    while(SDL_PollEvent(&ev))
    {
        switch(ev.type)
        {
            default: break;

            case SDL_QUIT: return false;
#ifdef __IPHONEOS__
            case SDL_APP_WILLENTERBACKGROUND:
                iosMetalPresenter::waitForGpuIdle();
                CallBack->msgAppLifecycle(AppLifecycleEvent::Deactivated);
                break;
            case SDL_APP_DIDENTERBACKGROUND:
                iosMetalPresenter::waitForGpuIdle();
                CallBack->msgAppLifecycle(AppLifecycleEvent::EnteredBackground);
                break;
            case SDL_APP_DIDENTERFOREGROUND:
                iosBackground::endTask();
                CallBack->msgAppLifecycle(AppLifecycleEvent::Activated);
                break;
#endif
            case SDL_WINDOWEVENT:
            {
                if(ev.window.event == SDL_WINDOWEVENT_RESIZED)
                {
                    updateCurrentDisplayMode();
                    VideoMode newSize(ev.window.data1, ev.window.data2);
                    if(newSize != getWindowSize())
                    {
                        updateCurrentSizes();
                        CallBack->windowResized();
                    }
                }
            }
            break;

            case SDL_KEYDOWN:
            {
                KeyEvent ke;

                switch(ev.key.keysym.sym)
                {
                    default:
                    {
                        // Die 12 F-Tasten
                        if(ev.key.keysym.sym >= SDLK_F1 && ev.key.keysym.sym <= SDLK_F12)
                            ke.kt = static_cast<KeyType>(rttr::enumCast(KeyType::F1) + ev.key.keysym.sym - SDLK_F1);
                    }
                    break;
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER: ke.kt = KeyType::Return; break;
                    case SDLK_SPACE: ke.kt = KeyType::Space; break;
                    case SDLK_LEFT: ke.kt = KeyType::Left; break;
                    case SDLK_RIGHT: ke.kt = KeyType::Right; break;
                    case SDLK_UP: ke.kt = KeyType::Up; break;
                    case SDLK_DOWN: ke.kt = KeyType::Down; break;
                    case SDLK_BACKSPACE: ke.kt = KeyType::Backspace; break;
                    case SDLK_DELETE: ke.kt = KeyType::Delete; break;
                    case SDLK_LSHIFT:
                    case SDLK_RSHIFT: ke.kt = KeyType::Shift; break;
                    case SDLK_TAB: ke.kt = KeyType::Tab; break;
                    case SDLK_HOME: ke.kt = KeyType::Home; break;
                    case SDLK_END: ke.kt = KeyType::End; break;
                    case SDLK_ESCAPE: ke.kt = KeyType::Escape; break;
                    case SDLK_PRINTSCREEN: ke.kt = KeyType::Print; break;
                    // case SDLK_BACKQUOTE: ev.key.keysym.scancode = '^'; break;
                    case SDLK_v:
                        if(SDL_GetModState() & KMOD_CTRL)
                        {
                            handlePaste();
                            continue;
                        }
                        break;
                }

                setSpecialKeys(ke, SDL_Keymod(ev.key.keysym.mod));

                if(ke.kt != KeyType::Invalid)
                    CallBack->msgKeyDown(ke);
                else if(ke.alt || ke.ctrl)
                {
                    // Handle shortcuts (CTRL+x, ALT+y)
                    // but not possible combinations (ALT+0054)
                    const SDL_Keycode keycode = ev.key.keysym.sym;
                    if(keycode >= 'a' && keycode <= 'z')
                    {
                        ke.kt = KeyType::Char;
                        ke.c = static_cast<char32_t>(keycode);
                        CallBack->msgKeyDown(ke);
                    }
                }
            }
            break;
            case SDL_TEXTINPUT:
            {
                const std::u32string text = s25util::utf8to32(ev.text.text);
                KeyEvent ke(0);
                setSpecialKeys(ke);
                for(char32_t c : text)
                {
                    ke.c = c;
                    CallBack->msgKeyDown(ke);
                }
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
                mouse_xy.pos = windowToView(Position(ev.button.x, ev.button.y));
                mouse_xy.timestamp.reset();

                switch(ev.button.button)
                {
                    case SDL_BUTTON_LEFT:
                        mouse_xy.ldown = true;
                        CallBack->msgLeftDown(mouse_xy);
                        break;

                    case SDL_BUTTON_RIGHT:
                        mouse_xy.rdown = true;
                        CallBack->msgRightDown(mouse_xy);
                        break;

                    case SDL_BUTTON_MIDDLE:
                        mouse_xy.mdown = true;
                        CallBack->msgMiddleDown(mouse_xy);
                        break;
                }
                break;
            case SDL_MOUSEBUTTONUP:
                mouse_xy.pos = windowToView(Position(ev.button.x, ev.button.y));
                mouse_xy.timestamp.reset();

                switch(ev.button.button)
                {
                    case SDL_BUTTON_LEFT:
                        mouse_xy.ldown = false;
                        CallBack->msgLeftUp(mouse_xy);
                        break;

                    case SDL_BUTTON_RIGHT:
                        mouse_xy.rdown = false;
                        CallBack->msgRightUp(mouse_xy);
                        break;

                    case SDL_BUTTON_MIDDLE:
                        mouse_xy.mdown = false;
                        CallBack->msgMiddleUp(mouse_xy);
                        break;
                }
                break;
            case SDL_MOUSEWHEEL:
            {
                int y = ev.wheel.y;
                if(ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
                    y = -y;
                if(y > 0)
                    CallBack->msgWheelUp(mouse_xy);
                else if(y < 0)
                    CallBack->msgWheelDown(mouse_xy);
            }
            break;
            case SDL_MOUSEMOTION:
            {
                const auto newPos = windowToView(Position(ev.motion.x, ev.motion.y));
                // Avoid duplicate events especially when warping the mouse
                if(newPos != mouse_xy.pos)
                {
                    mouse_xy.pos = newPos;
                    mouse_xy.timestamp.reset();
                    CallBack->msgMouseMove(mouse_xy);
                }
            }
            break;
            case SDL_FINGERDOWN:
            {
                mouse_xy.pos = fingerToView(ev.tfinger);
                mouse_xy.timestamp = ev.tfinger.timestamp;
#ifdef RTTR_TOUCH_UI
                pinch_.fingerDown(ev.tfinger.fingerId, touch::getFingerPos(ev.tfinger, getWindowSize()));
#endif
                mouse_xy.ldown = true;
                mouse_xy.num_tfingers++;
                CallBack->msgLeftDown(mouse_xy);
                break;
            }
            case SDL_FINGERUP:
            {
                mouse_xy.pos = fingerToView(ev.tfinger);
                mouse_xy.timestamp = ev.tfinger.timestamp;
                mouse_xy.ldown = false;
                CallBack->msgLeftUp(mouse_xy);
                mouse_xy.num_tfingers--; // Dirty way to count leftUp as touch event without extra isTouch bool
#ifdef RTTR_TOUCH_UI
                pinch_.fingerUp(ev.tfinger.fingerId);
#endif
                break;
            }
            case SDL_FINGERMOTION:
            {
                mouse_xy.timestamp = ev.tfinger.timestamp;
#ifdef RTTR_TOUCH_UI
                if(pinch_.fingerMotion(ev.tfinger.fingerId, touch::getFingerPos(ev.tfinger, getWindowSize())))
                {
                    // Moving the center between the fingers drags the map (first), zooming happens at the center
                    mouse_xy.pos = windowToView(Position(pinch_.getCenter()));
                    CallBack->msgMouseMove(mouse_xy);
                    int steps = pinch_.takeZoomSteps();
                    for(; steps > 0; --steps)
                        CallBack->msgWheelUp(mouse_xy);
                    for(; steps < 0; ++steps)
                        CallBack->msgWheelDown(mouse_xy);
                    break;
                }
#endif
                const auto newPos = fingerToView(ev.tfinger);

                if(newPos != mouse_xy.pos)
                {
                    mouse_xy.pos = newPos;
                    CallBack->msgMouseMove(mouse_xy);
                }
                break;
            }
#ifndef RTTR_TOUCH_UI
            case SDL_MULTIGESTURE:
            {
                if(std::fabs(ev.mgesture.dDist) > 0.001)
                {
                    if(ev.mgesture.dDist > 0)
                        CallBack->msgWheelUp(mouse_xy);
                    else
                        CallBack->msgWheelDown(mouse_xy);
                }
                break;
            }
#endif
        }
    }

#ifdef __IPHONEOS__
    if(iosBackground::isTimeRunningOut())
    {
        CallBack->msgAppLifecycle(AppLifecycleEvent::BackgroundTimeRunningOut);
        // Everything is done, so let the system suspend the app now instead of waiting for the end of the time
        iosBackground::endTask();
    }
#endif

    return true;
}

Position VideoSDL2::windowToView(Position windowPos) const
{
    // Window coordinates differ from render (screen) coordinates with High DPI
    return getGuiScale().screenToView(Position(PointF(windowPos) * getDpiScale()));
}

Position VideoSDL2::viewToWindow(Position viewPos) const
{
    return Position(PointF(getGuiScale().viewToScreen(viewPos)) / getDpiScale());
}

Position VideoSDL2::fingerToView(const SDL_TouchFingerEvent& ev) const
{
#ifdef RTTR_TOUCH_UI
    return windowToView(Position(touch::getFingerPos(ev, getWindowSize())));
#else
    const VideoMode wnSize = getWindowSize();
    return getGuiScale().screenToView(
      Position(static_cast<int>(ev.x * wnSize.width), static_cast<int>(ev.y * wnSize.height)));
#endif
}

unsigned long VideoSDL2::getTickCount() const
{
    return SDL_GetTicks();
}

std::vector<VideoMode> VideoSDL2::listVideoModes() const
{
    int display = SDL_GetWindowDisplayIndex(window);
    if(display < 0)
        display = 0;
    std::vector<VideoMode> videoModes;
    for(int i = SDL_GetNumDisplayModes(display) - 1; i >= 0; --i)
    {
        SDL_DisplayMode mode;
        if(SDL_GetDisplayMode(display, i, &mode) != 0)
            printError();
        else
        {
            VideoMode vm(mode.w, mode.h);
            if(!helpers::contains(videoModes, vm))
                videoModes.push_back(vm);
        }
    }
    return videoModes;
}

OpenGL_Loader_Proc VideoSDL2::getLoaderFunction() const
{
#if RTTR_OGL_GL4ES
    return gl4es_GetProcAddress;
#else
    return SDL_GL_GetProcAddress;
#endif
}

void VideoSDL2::setMousePos([[maybe_unused]] Position pos)
{
#ifdef __IPHONEOS__
    // iOS can't move the pointer, warping would only generate a mouse motion event to pos
#else
    const auto windowPos = viewToWindow(pos);
    mouse_xy.pos = pos;
    SDL_WarpMouseInWindow(window, windowPos.x, windowPos.y);
#endif
}

void VideoSDL2::updateTextInputRect([[maybe_unused]] const Rect& textArea)
{
#ifdef __IPHONEOS__
    if(!SDL_HasScreenKeyboardSupport() || !SDL_IsTextInputActive())
        return;
    // The system keeps this area visible above the keyboard
    const Position origin = viewToWindow(textArea.getOrigin());
    const Position endPt = viewToWindow(textArea.getEndPt());
    const SDL_Rect rect{origin.x, origin.y, endPt.x - origin.x, endPt.y - origin.y};
    if(!lastTextInputRect_ || lastTextInputRect_->x != rect.x || lastTextInputRect_->y != rect.y
       || lastTextInputRect_->w != rect.w || lastTextInputRect_->h != rect.h)
    {
        SDL_SetTextInputRect(&rect);
        lastTextInputRect_ = rect;
    }
#endif
}

void VideoSDL2::setTextInput([[maybe_unused]] bool enable, [[maybe_unused]] const Rect& textArea)
{
#ifdef __IPHONEOS__
    // Without an on-screen keyboard text input stays always enabled (SDL default)
    if(!SDL_HasScreenKeyboardSupport())
        return;
    if(!enable)
    {
        lastTextInputRect_.reset();
        if(SDL_IsTextInputActive() || (window && SDL_IsScreenKeyboardShown(window)))
            SDL_StopTextInput();
        return;
    }
    // The system keeps this area visible above the keyboard
    const Position origin = viewToWindow(textArea.getOrigin());
    const Position endPt = viewToWindow(textArea.getEndPt());
    const SDL_Rect rect{origin.x, origin.y, endPt.x - origin.x, endPt.y - origin.y};
    if(!lastTextInputRect_ || lastTextInputRect_->x != rect.x || lastTextInputRect_->y != rect.y
       || lastTextInputRect_->w != rect.w || lastTextInputRect_->h != rect.h)
    {
        SDL_SetTextInputRect(&rect);
        lastTextInputRect_ = rect;
    }
    if(!SDL_IsTextInputActive() || (window && !SDL_IsScreenKeyboardShown(window)))
        SDL_StartTextInput();
#endif
}

int VideoSDL2::getMaxDisplayFramerate() const
{
#ifdef __IPHONEOS__
    // SDL reports the maximum rate of the screen (120 Hz with ProMotion)
    SDL_DisplayMode mode;
    if(SDL_GetDesktopDisplayMode(0, &mode) == 0 && mode.refresh_rate > 0)
        return mode.refresh_rate;
#endif
    return 0;
}

void VideoSDL2::setDisplayFramerate([[maybe_unused]] int fps)
{
#ifdef __IPHONEOS__
    iosDisplayLoop::setPreferredFrameRate(fps);
    // Hint added by the RTTR patch ios/sdl2/uikit-preferred-frame-rate.patch: Sets the rate of SDL's display link
    SDL_SetHint("SDL_IOS_PREFERRED_FRAME_RATE", std::to_string(fps).c_str());
#endif
}

bool VideoSDL2::runMainLoop([[maybe_unused]] bool (*step)(void*), [[maybe_unused]] void* userdata)
{
#ifdef __IPHONEOS__
    iosDisplayLoop::run(step, userdata, getMaxDisplayFramerate());
    return true;
#else
    return false;
#endif
}

void VideoSDL2::setKeepScreenOn([[maybe_unused]] bool keepOn)
{
    // SDL disables the screen saver by default. Only change that on iOS, where the display also turns off
    // while the menu is shown, but keep the default elsewhere.
#ifdef __IPHONEOS__
    if(keepOn)
        SDL_DisableScreenSaver();
    else
        SDL_EnableScreenSaver();
#endif
}

void VideoSDL2::setKeepRunningInBackground([[maybe_unused]] bool keepRunning)
{
#ifdef __IPHONEOS__
    iosBackground::setAudioKeepsAppAlive(keepRunning);
#endif
}

void VideoSDL2::setDeferSystemGestures([[maybe_unused]] bool defer)
{
#ifdef __IPHONEOS__
    // Values 3 and 4 are added by ios/sdl2/uikit-home-indicator-bottom-edge.patch and uikit-defer-top-edge.patch:
    // auto-hide the home indicator and defer the system gestures at the bottom and the top edge. The first swipe up
    // from the bottom only shows the indicator, the second one leaves the app. 0: normal behavior of iOS. SDL applies
    // a changed hint to the view controller at once.
    SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, defer ? "4" : "0");
#endif
}

KeyEvent VideoSDL2::getModKeyState() const
{
    KeyEvent ke;
    setSpecialKeys(ke);
    return ke;
}

void* VideoSDL2::getMapPointer() const
{
#ifdef WIN32
    SDL_SysWMinfo wmInfo;
    SDL_VERSION(&wmInfo.version);
    SDL_GetWindowWMInfo(window, &wmInfo);
    // return (void*)wmInfo.info.win.window;
    return (void*)wmInfo.info.win.window;
#else
    return nullptr;
#endif
}

void VideoSDL2::moveWindowToCenter()
{
    SDL_PumpEvents(); // Let window system run update events/initialization
    const int display = window ? std::max(0, SDL_GetWindowDisplayIndex(window)) : 0;

    SDL_Rect usableBounds;
    CHECK_SDL(SDL_GetDisplayUsableBounds(display, &usableBounds));
    int top, left, bottom, right;
    if(!CHECK_SDL(SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right)))
        top = left = bottom = right = 0;
    auto wndOuterSize = getWindowSize();
    wndOuterSize.width += left + right;
    wndOuterSize.height += top + bottom;
    if(usableBounds.w < wndOuterSize.width || usableBounds.h < wndOuterSize.height)
    {
        SDL_SetWindowSize(window, usableBounds.w - left - right, usableBounds.h - top - bottom);
        updateCurrentSizes();
        wndOuterSize.width = usableBounds.w;
        wndOuterSize.height = usableBounds.h;
    }
    const int x = usableBounds.x + (usableBounds.w - wndOuterSize.width) / 2 + left;
    const int y = usableBounds.y + (usableBounds.h - wndOuterSize.height) / 2 + top;
    SDL_SetWindowPosition(window, x, y);
}

void VideoSDL2::updateCurrentDisplayMode()
{
    RTTR_Assert(window);
    const auto flags = SDL_GetWindowFlags(window);
    if(flags & SDL_WINDOW_FULLSCREEN)
        displayMode_ = DisplayMode::Fullscreen;
    else if((flags & SDL_WINDOW_BORDERLESS) != 0)
        displayMode_ = DisplayMode::BorderlessWindow;
    else
        displayMode_ = DisplayMode::Windowed;
    displayMode_.resizeable = (flags & SDL_WINDOW_RESIZABLE) != 0;
}
