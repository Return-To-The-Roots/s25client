// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WindowManager.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "PlatformFeatures.h"
#include "Point.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "Window.h"
#include "commonDefines.h"
#include "desktops/Desktop.h"
#include "driver/MouseCoords.h"
#include "driver/VideoInterface.h"
#include "drivers/ScreenResizeEvent.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "helpers/pointerContainerUtils.h"
#include "helpers/reverse.h"
#include "ingameWindows/IngameWindow.h"
#include "ogl/FontStyle.h"
#include "ogl/SoundEffectItem.h"
#include "ogl/glFont.h"
#include "ogl/saveBitmap.h"
#include "touch/TouchUi.h"
#include "gameData/const_gui_ids.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "s25util/Log.h"
#include "s25util/MyTime.h"
#include <algorithm>
#include <type_traits>

namespace {
template<typename T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
constexpr std::make_unsigned_t<T> square(T x)
{
    return x * x;
}
} // namespace

WindowManager::WindowManager()
    : cursor_(Cursor::Hand), disable_mouse(false), lastMousePos(Position::invalid()), curRenderSize(0, 0),
      lastLeftClickTime(0), lastLeftClickPos(0, 0)
{}

WindowManager::~WindowManager() = default;

void WindowManager::cleanUp()
{
    windows.clear();
    curDesktop.reset();
    nextdesktop.reset();
}

void WindowManager::setCursor(Cursor cursor)
{
    cursor_ = cursor;
}

void WindowManager::drawCursor()
{
    if(touch::hidesCursor())
        return;

    auto resId = static_cast<unsigned>(cursor_);
    switch(cursor_)
    {
        case Cursor::Hand:
        case Cursor::remove: resId += VIDEODRIVER.isLeftDown() ? 1 : 0; break;
        default: break;
    }
    if(resId)
        LOADER.getImageN("resource", resId)->drawFull(VIDEODRIVER.getMousePos());
}

/**
 *  Zeichenfunktion WindowManager-Klasse.
 *  Zeichnet Desktop und alle Fenster.
 */
void WindowManager::draw()
{
    // ist ein neuer Desktop eingetragen? Wenn ja, wechseln
    if(nextdesktop)
        doDesktopSwitch();

    if(!curDesktop)
        return;

    // Changes with the state of the desktop (e.g. a game is paused), the wrapper ignores an unchanged value
    VIDEODRIVER.setDeferSystemGestures(curDesktop->defersSystemGestures());

    curDesktop->msgPaintBefore();
    curDesktop->draw();
    curDesktop->msgPaintAfter();

    // First close all marked windows
    closeMarkedIngameWnds();
    for(auto& wnd : windows)
    {
        // If the window is not minimized, call paintAfter
        if(!wnd->isMinimized())
            wnd->msgPaintBefore();
        wnd->draw();
        // If the window is not minimized, call paintAfter
        if(!wnd->isMinimized())
            wnd->msgPaintAfter();
    }

    drawToolTip();
    drawCursor();
}

bool WindowManager::isDesktopActive() const
{
    if(curDesktop)
        return curDesktop->isActive();
    return false;
}

void WindowManager::relayKeyboardMessage(KeyboardMsgHandler msg, const KeyEvent& ke)
{
    // When there is no desktop, don't check it or any window
    if(!curDesktop)
        return;
    if(curDesktop->isActive())
    {
        // Desktop active -> relay msg to desktop
        CALL_MEMBER_FN(*curDesktop, msg)(ke);
        curDesktop->relayKeyboardMessage(msg, ke);
        return;
    }

    if(windows.empty())
        return; // No windows -> nothing to do

    // ESC or ALT+W closes the active window
    const auto escape = (ke.kt == KeyType::Escape);
    if(escape || (ke.c == 'w' && ke.alt))
    {
        // Find one which isn't yet marked for closing so multiple ESC in between draw calls can close multiple windows
        // ESC doesn't close pinned windows
        const auto itActiveWnd = std::find_if(windows.rbegin(), windows.rend(), [escape](const auto& wnd) {
            return !wnd->shouldBeClosed() && !(escape && wnd->isPinned());
        });
        if(itActiveWnd != windows.rend() && (*itActiveWnd)->getCloseBehavior() != CloseBehavior::Custom)
            (*itActiveWnd)->close();
    } else if(!CALL_MEMBER_FN(*windows.back(), msg)(ke)) // send to active window
    {
        // If not handled yet, relay to active window
        if(!windows.back()->relayKeyboardMessage(msg, ke))
        {
            // If message was not handled send to desktop
            CALL_MEMBER_FN(*curDesktop, msg)(ke);
            curDesktop->relayKeyboardMessage(msg, ke);
        }
    }
}

void WindowManager::relayMouseMessage(MouseMsgHandler msg, const MouseCoords& mc, Window* window)
{
    if(!window)
        window = getActiveWindow();
    if(window)
    {
        // If no sub-window/control handled the message, let the window itself handle it
        if(!window->relayMouseMessage(msg, mc))
            CALL_MEMBER_FN(*window, msg)(mc);
    }
}

/**
 *  Öffnet ein IngameWindow und fügt es zur Fensterliste hinzu.
 */
IngameWindow& WindowManager::doShow(std::unique_ptr<IngameWindow> window, bool mouse)
{
    RTTR_Assert(window);
    RTTR_Assert(!helpers::contains(windows, window));
    // No desktop -> Out
    if(!curDesktop)
        throw std::runtime_error("No desktop active for window to be shown on");

    setToolTip(nullptr, "");

    // A window with the skin of the touch UI that was built with the sizes of the classic window is converted
    touch::applySkin(*window);
    touch::onWindowShown(*window);

    // New modal window goes on top, non-modal window goes behind all modals
    const auto itInsert = window->isModal() ?
                            windows.end() :
                            helpers::findIf(windows, [](const auto& curWnd) { return curWnd->isModal(); });
    auto& result = **windows.emplace(itInsert, std::move(window));

    // Make the new window active (special cases handled in the function)
    setActiveWindow(result);

    // Maus deaktivieren, bis sie losgelassen wurde (Fix des Switch-Anschließend-Drück-Bugs)
    if(!VIDEODRIVER.isTouch())
        disable_mouse = mouse;
    return result;
}

IngameWindow* WindowManager::showAfterSwitch(std::unique_ptr<IngameWindow> window)
{
    RTTR_Assert(window);
    nextWnds.emplace_back(std::move(window));
    return nextWnds.back().get();
}

/**
 *  merkt einen Desktop zum Wechsel vor.
 *
 *  @param[in] desktop       Pointer zum neuen Desktop, auf dem gewechselt werden soll
 *  @param[in] data          Daten für den neuen Desktop
 */
Desktop* WindowManager::switchTo(std::unique_ptr<Desktop> desktop)
{
    nextdesktop = std::move(desktop);
    // Disable the mouse till the next desktop is shown to avoid e.g. double-switching
    disable_mouse = true;
    return nextdesktop.get();
}

IngameWindow* WindowManager::findWindowAtPos(const Position& pos) const
{
    // Fenster durchgehen ( von hinten nach vorn, da die vordersten ja zuerst geprüft werden müssen !! )
    for(const auto& window : helpers::reverse(windows))
    {
        // FensterRect für Kollisionsabfrage
        Rect windowRect = window->getDrawRect();

        // trifft die Maus auf ein Fenster?
        if(isPointInRect(pos, windowRect))
        {
            return window.get();
        }
        // Check also if we are in the locked area of a window (e.g. dropdown extends outside of window)
        if(window->isInLockedRegion(pos))
            return window.get();
    }
    return touch::findWindowByButtonArea(windows, pos);
}

IngameWindow* WindowManager::findNonModalWindow(unsigned id) const
{
    auto itWnd = helpers::findIf(
      windows, [id](const auto& wnd) { return !wnd->shouldBeClosed() && !wnd->isModal() && wnd->getID() == id; });
    return itWnd == windows.end() ? nullptr : itWnd->get();
}

Window* WindowManager::findAndActivateWindow(const Position mousePos)
{
    Window* activeWindow = nullptr;
    if(!windows.empty())
    {
        if(windows.back()->isModal())
            activeWindow = windows.back().get();
        else
            activeWindow = findWindowAtPos(mousePos);
    }
    if(!activeWindow)
        activeWindow = curDesktop.get();
    if(activeWindow && !activeWindow->isActive())
        setActiveWindow(*activeWindow);
    return activeWindow;
}

Window* WindowManager::getActiveWindow() const
{
    if(isDesktopActive())
        return curDesktop.get();
    if(!windows.empty())
        return windows.back().get();
    return nullptr;
}

void WindowManager::playClickSound() const
{
    SoundEffectItem* sound = LOADER.getSoundN("sound", 112);
    if(sound)
        sound->play(255, false);
}

void WindowManager::msgLeftDown(MouseCoords mc)
{
    touch::updateInput(mc);
    if(touch::clickSoundOnDown(mc))
        playClickSound();
    // The tooltip of a tap disappears when the next touch begins, it must not jump to the new touch first
    if(touch::consumeCancelledTappedTooltip())
        setToolTip(nullptr, "");

    if(touch::isFinger(mc))
    {
        // A finger that holds still shows the tooltip of the touched control at its position
        lastMousePos = mc.pos;
        if(mc.num_tfingers == 1)
            touch::resetTooltipDelay();
        if(handleTapFingerDown(mc))
            return;
    }
    Window* activeWindow = findAndActivateWindow(mc.pos);
    // Ignore mouse message, e.g. right after switching desktop, to avoid unwanted clicks
    if(!disable_mouse && activeWindow)
        relayMouseMessage(&Window::msgLeftDown, mc, activeWindow);
}

bool WindowManager::handleTapFingerDown(const MouseCoords& mc)
{
    const bool wasInGesture = touch::inWindowGesture();
    Position firstPos;
    if(touch::onTapFingerDown(mc, VIDEODRIVER.getTickCount(), firstPos))
    {
        // 2 fingers on the same window can be a tap that closes it. Until the end of the touch the window does not get
        // the events of the fingers, so the first finger can not click or move it
        IngameWindow* wnd = findWindowAtPos(firstPos);
        if(wnd && wnd == findWindowAtPos(mc.pos))
            touch::startWindowGesture();
    }
    if(!wasInGesture && touch::inWindowGesture())
    {
        // Release what the previous fingers have pressed, without a click
        MouseCoords release = mc;
        release.pos = Position(-100000, -100000);
        release.ldown = false;
        release.num_tfingers = 2;
        relayMouseMessage(&Window::msgLeftUp, release, getActiveWindow());
        if(curDesktop && getActiveWindow() != curDesktop.get())
            relayMouseMessage(&Window::msgLeftUp, release, curDesktop.get());
    }
    return touch::inWindowGesture();
}

bool WindowManager::handleTapFingerUp(const MouseCoords& mc, unsigned timeNow)
{
    const bool inWindowGesture = touch::inWindowGesture();
    Position firstPos, secondPos;
    const touch::TwoFingerTapResult tap = touch::onTapFingerUp(mc, timeNow, firstPos, secondPos);
    if(tap == touch::TwoFingerTapResult::WindowTap)
    {
        IngameWindow* wnd = findWindowAtPos(firstPos);
        // Same as the right mouse button: Only regular windows that are not pinned, and no other window above a modal
        // window
        if(wnd && wnd == findWindowAtPos(secondPos) && wnd->getCloseBehavior() == CloseBehavior::Regular
           && !wnd->isPinned() && (!windows.back()->isModal() || wnd == windows.back().get()))
            wnd->close();
    } else if(tap == touch::TwoFingerTapResult::FieldTap && curDesktop)
    {
        const bool modalOpen = !windows.empty() && windows.back()->isModal();
        const bool onEmptyField = !modalOpen && !findWindowAtPos(firstPos) && !findWindowAtPos(secondPos)
                                  && touch::isEmptyGameField(*curDesktop, firstPos, secondPos);
        if(touch::onEmptyFieldTwoFingerTap(*curDesktop, onEmptyField, timeNow, (firstPos + secondPos) / 2))
            touch::moveToLastPosition(*curDesktop);
    }
    return inWindowGesture;
}

void WindowManager::msgLeftUp(MouseCoords mc)
{
    touch::updateInput(mc);
    // Any desktop active?
    if(!curDesktop)
        return;

    unsigned timeNow = VIDEODRIVER.getTickCount();

    // The tooltip of a touched control is only shown while the finger is on it
    if(touch::isFinger(mc))
    {
        setToolTip(nullptr, "");
        touch::resetTooltipDelay();
        if(handleTapFingerUp(mc, timeNow))
            return;
    }

    if(VIDEODRIVER.isTouch())
    {
        if(touch::takeTapClick(mc, timeNow))
            playClickSound();

        if(timeNow - lastLeftClickTime < TOUCH_DOUBLE_CLICK_INTERVAL)
        {
            // Calculate distance between two points
            const Point<int> diff = mc.pos - lastLeftClickPos;
            if(square(diff.x) + square(diff.y) <= square(TOUCH_MAX_DOUBLE_CLICK_DISTANCE))
                mc.dbl_click = true;
        }

    } else if(timeNow - lastLeftClickTime < DOUBLE_CLICK_INTERVAL && mc.pos == lastLeftClickPos)
        mc.dbl_click = true;

    if(!mc.dbl_click)
    {
        // Save values for next potential dbl click
        lastLeftClickPos = mc.pos;
        lastLeftClickTime = timeNow;
    }

    // Don't relay message if mouse is disabled (e.g. right after desktop switch)
    if(!disable_mouse)
        relayMouseMessage(&Window::msgLeftUp, mc);
    else if(!nextdesktop)
        disable_mouse = false;
}

void WindowManager::msgRightDown(const MouseCoords& mc)
{
    touch::updateInput(mc);
    if(!curDesktop)
        return;

    // Right-click closes (most) windows, so handle that first
    if(!windows.empty())
    {
        IngameWindow* foundWindow = findWindowAtPos(mc.pos);
        if(windows.back()->isModal())
        {
            // We have a modal window -> Activate it
            setActiveWindow(*windows.back());
            // Ignore actions in all other windows
            if(foundWindow != getTopMostWindow())
                return;
        }
        if(foundWindow)
        {
            // Close it if requested (unless pinned)
            if(foundWindow->getCloseBehavior() == CloseBehavior::Regular)
            {
                if(!foundWindow->isPinned())
                    foundWindow->close();
                return;
            }
        }
    }
    relayMouseMessage(&Window::msgRightDown, mc, findAndActivateWindow(mc.pos));
}

void WindowManager::msgRightUp(const MouseCoords& mc)
{
    relayMouseMessage(&Window::msgRightUp, mc);
}

void WindowManager::msgMiddleDown(const MouseCoords& mc)
{
    Window* activeWindow = findAndActivateWindow(mc.pos);

    if(activeWindow)
        relayMouseMessage(&Window::msgMiddleDown, mc, activeWindow);
}

void WindowManager::msgMiddleUp(const MouseCoords& mc)
{
    relayMouseMessage(&Window::msgMiddleUp, mc);
}

void WindowManager::msgWheelUp(const MouseCoords& mc)
{
    if(mc.num_tfingers > 0) // Pinch
    {
        touch::onTapPinchStep();
        // The window of a tap with 2 fingers does not get the events of the fingers until the end of the touch
        if(touch::inWindowGesture())
            return;
    }
    relayMouseMessage(&Window::msgWheelUp, mc, findAndActivateWindow(mc.pos));
}

void WindowManager::msgWheelDown(const MouseCoords& mc)
{
    if(mc.num_tfingers > 0) // Pinch
    {
        touch::onTapPinchStep();
        // The window of a tap with 2 fingers does not get the events of the fingers until the end of the touch
        if(touch::inWindowGesture())
            return;
    }
    relayMouseMessage(&Window::msgWheelDown, mc, findAndActivateWindow(mc.pos));
}

void WindowManager::msgMouseMove(const MouseCoords& mc)
{
    touch::onPointerMoved(mc);
    if(touch::isFinger(mc))
    {
        if(touch::onTapFingerMoved(mc) && curDesktop)
            touch::moveToLastPosition(*curDesktop);
        if(touch::inWindowGesture())
            return;
    }
    touch::updateInput(mc);
    lastMousePos = mc.pos;
    relayMouseMessage(&Window::msgMouseMove, mc);
}

void WindowManager::msgKeyDown(const KeyEvent& ke)
{
    if(ke.alt && (ke.kt == KeyType::Return))
    {
        // Switch Fullscreen/Windowed
        const auto newMode =
          (SETTINGS.video.displayMode == DisplayMode::Fullscreen) ? DisplayMode::Windowed : DisplayMode::Fullscreen;
        const auto newScreenSize =
          (newMode == DisplayMode::Fullscreen) ? SETTINGS.video.fullscreenSize : SETTINGS.video.windowedSize;
        VIDEODRIVER.resizeScreen(newScreenSize, newMode);

        SETTINGS.video.displayMode = VIDEODRIVER.getDisplayMode();
    } else if(ke.kt == KeyType::Print)
        takeScreenshot();
    else
        relayKeyboardMessage(&Window::msgKeyDown, ke);
}

/**
 *  Handle resize of the window or change of resolution
 */
void WindowManager::windowResized()
{
    VIDEODRIVER.renewViewport();
    msgScreenResize(VIDEODRIVER.getRenderSize());
}

void WindowManager::msgAppLifecycle(AppLifecycleEvent event)
{
    // Mobile systems do not allow rendering in the background
    if(event == AppLifecycleEvent::Deactivated)
    {
        VIDEODRIVER.setRenderingSuspended(true);
        SETTINGS.save();
    } else if(event == AppLifecycleEvent::Activated)
        VIDEODRIVER.setRenderingSuspended(false);
    if(curDesktop)
        curDesktop->msgAppLifecycle(event);
}

/**
 *  React to change of the render size
 */
void WindowManager::msgScreenResize(const Extent& newSize)
{
    // Don't handle it if nothing changed
    if(newSize == curRenderSize)
        return;

    // Screens that fill the device have no minimum size: a phone in portrait is narrower than 800 pixels.
    // Only the desktop needs the minimum window size to keep the classic menus usable.
    constexpr Extent minSize(VideoDriverWrapper::MinWindowSize.width, VideoDriverWrapper::MinWindowSize.height);
    const bool enforceMinSize = platform::hasDisplayModes && !touch::isTouchDevice();
    ScreenResizeEvent sr(curRenderSize, enforceMinSize ? elMax(minSize, newSize) : newSize);
    curRenderSize = sr.newSize;

    // Don't change fullscreen size (only in menu)
    if(SETTINGS.video.displayMode == DisplayMode::Windowed)
        SETTINGS.video.windowedSize = VIDEODRIVER.getWindowSize();

    // Desktop (still) valid?
    if(!curDesktop)
        return;

    curDesktop->msgScreenResize(sr);

    // Move IngameWindows so they are completely visible
    for(const auto& window : windows)
    {
        const DrawPoint oldPos = window->getPos();
        const Extent oldSize = window->getSize();
        // On a touch device the windows keep their relative place when the device is turned (see below). Otherwise they
        // are only pushed back onto the screen.
        if(!touch::isTouchDevice())
        {
            DrawPoint delta = window->getPos() + DrawPoint(window->getSize()) - DrawPoint(sr.newSize);
            if(delta.x > 0 || delta.y > 0)
                window->setPos(window->getPos() - elMax(delta, DrawPoint(0, 0)));
        }
        window->msgScreenResize(sr);
        // A window with the skin of the touch UI that does not fit on the narrower screen gets smaller controls
        touch::onScreenResized(*window);
        touch::keepWindowPlace(*window, oldPos, oldSize, sr.oldSize);
    }
}

IngameWindow* WindowManager::getTopMostWindow() const
{
    if(windows.empty())
        return nullptr;
    else
        return windows.back().get();
}

void WindowManager::doClose(IngameWindow* window)
{
    const auto it = helpers::findPtr(windows, window);

    RTTR_Assert(it != windows.end());

    setToolTip(nullptr, "");

    // Store if this was the active window
    const bool isActiveWnd = window == getTopMostWindow();

    // Remove from list and notify parent, hold onto it till parent is notified
    const auto tmpHolder = std::move(*it);
    windows.erase(it);
    if(isActiveWnd)
    {
        if(windows.empty())
            setActiveWindow(*curDesktop);
        else
            setActiveWindow(*windows.back());
    }
    curDesktop->msgWindowClosed(*tmpHolder);
}

/**
 *  Closes _ALL_ windows with the given ID
 *
 *  @param[in] id ID of the window to be closed
 */
void WindowManager::close(unsigned id)
{
    for(auto& wnd : windows)
    {
        if(wnd->getID() == id && !wnd->shouldBeClosed())
            wnd->close();
    }
}

void WindowManager::closeNow(IngameWindow* window)
{
    if(!window->shouldBeClosed())
        window->close();
    doClose(window);
}

/**
 *  Actually process the desktop change
 */
void WindowManager::doDesktopSwitch()
{
    RTTR_Assert(nextdesktop);
    VIDEODRIVER.clearScreen();

    setToolTip(nullptr, "");

    // If we have a current desktop close all windows
    if(curDesktop)
        windows.clear();

    // Do the switch
    curDesktop = std::move(nextdesktop);
    // The desktop may have been created before the last resize (e.g. while another desktop was active)
    if(curDesktop->getSize() != curRenderSize)
        curDesktop->msgScreenResize(ScreenResizeEvent(curDesktop->getSize(), curRenderSize));
    VIDEODRIVER.setIdleFramerate(curDesktop->getIdleFramerate());
    VIDEODRIVER.setKeepScreenOn(curDesktop->keepsScreenOn());
    VIDEODRIVER.setKeepRunningInBackground(curDesktop->runsInBackground());
    touch::onDesktopActivated(*curDesktop);
    curDesktop->setActive(true);

    for(auto& nextWnd : nextWnds)
        show(std::move(nextWnd));
    nextWnds.clear();

    if(!VIDEODRIVER.isLeftDown())
        disable_mouse = false;

    // Dummy mouse move to init hovering etc
    const MouseCoords mc(VIDEODRIVER.getMousePos());
    touch::keepTouchInput(mc);
    msgMouseMove(mc);
}

void WindowManager::closeMarkedIngameWnds()
{
    auto isWndMarkedForClose = [](const auto& wnd) { return wnd->shouldBeClosed(); };
    auto it = helpers::findIf(windows, isWndMarkedForClose);
    while(it != windows.end())
    {
        doClose(it->get());
        it = helpers::findIf(windows, isWndMarkedForClose);
    }
}

template<class T_Windows>
void setActiveWindowImpl(const Window& wnd, Desktop& desktop, T_Windows& windows)
{
    auto itWnd = helpers::findIf(windows, [&wnd](const auto& it) { return it.get() == &wnd; });
    if(itWnd != windows.end())
    {
        // If we have a modal window, don't make this active unless it is the top most one
        if(&wnd != windows.back().get() && helpers::containsIf(windows, [](const auto& it) { return it->isModal(); }))
        {
            return;
        }
        desktop.setActive(false);
        // Move window to the end (itWnd+1 -> itWnd -> end())
        std::rotate(itWnd, std::next(itWnd), windows.end());
    } else if(&wnd == &desktop)
        desktop.setActive(true);
    else
        return;
    for(const auto& curWnd : windows)
        curWnd->setActive(&wnd == curWnd.get());
}

void WindowManager::setActiveWindow(Window& wnd)
{
    if(curDesktop)
        setActiveWindowImpl(wnd, *curDesktop, windows);
    if(nextdesktop) // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move)
        setActiveWindowImpl(wnd, *nextdesktop, nextWnds);
}

void WindowManager::takeScreenshot() const
{
    const auto windowSize = VIDEODRIVER.getWindowSize();
    libsiedler2::PixelBufferBGRA buffer(windowSize.width, windowSize.height);
    glReadPixels(0, 0, windowSize.width, windowSize.height, GL_BGRA, GL_UNSIGNED_BYTE, buffer.getPixelPtr());
    flipVertical(buffer);
    const bfs::path outFilepath =
      RTTRCONFIG.expandPath(s25::folders::screenshots) / (s25util::Time::formatTime("%Y-%m-%d_%H-%i-%s") + ".bmp");
    try
    {
        saveBitmap(buffer, outFilepath);
        LOG.write(_("Screenshot saved to %1%\n")) % outFilepath;
    } catch(const std::runtime_error& e)
    {
        LOG.write(_("Error writing screenshot: %1%\n")) % e.what();
    }
}

class WindowManager::Tooltip
{
    static constexpr unsigned BORDER_SIZE = 2;
    const ctrlBaseTooltip* showingCtrl;
    const glFont* font;
    std::vector<std::string> lines;
    unsigned width = 0, height = 0;
    unsigned short maxWidth;
    /// Time the tooltip was requested
    const unsigned timeShown = VIDEODRIVER.getTickCount();

public:
    Tooltip(const ctrlBaseTooltip* showingCtrl, const std::string& text, unsigned short maxWidth)
        : showingCtrl(showingCtrl), font(NormalFont), maxWidth(maxWidth)
    {
        setText(text);
    }

    auto getShowingCtrl() const { return showingCtrl; }
    auto getWidth() const { return width; }
    auto getHeight() const { return height; }
    auto getTimeShown() const { return timeShown; }

    void setText(const std::string& text)
    {
        lines = font->getWrapInfo(text, maxWidth, maxWidth).createSingleStrings(text);
        if(lines.empty())
            return;
        width = 0;
        for(const auto& line : lines)
            width = std::max(width, font->getWidth(line));
        width += BORDER_SIZE * 2;
        height = lines.size() * font->getHeight() + BORDER_SIZE * 2;
    }

    void draw(DrawPoint pos) const
    {
        Window::drawRectangle(Rect(pos, width, height), 0x9F000000);
        pos += DrawPoint::all(BORDER_SIZE);
        const auto fontHeight = font->getHeight();
        for(const auto& line : lines)
        {
            font->draw(pos, line, FontStyle::TOP, COLOR_YELLOW);
            pos.y += fontHeight;
        }
    }
};

void WindowManager::setToolTip(const ctrlBaseTooltip* ttw, const std::string& tooltip, bool updateCurrent)
{
    // Max width of tooltip
    constexpr unsigned short MAX_TOOLTIP_WIDTH = 260;

    if(tooltip.empty())
    {
        if(curTooltip && (!ttw || curTooltip->getShowingCtrl() == ttw))
            curTooltip.reset();
    } else if(updateCurrent)
    {
        if(curTooltip && curTooltip->getShowingCtrl() == ttw)
            curTooltip->setText(tooltip);
    } else if(curTooltip && curTooltip->getShowingCtrl() == ttw)
        curTooltip->setText(tooltip); // Same control again (e.g. the finger moved a bit): keep the time it was shown
    else
        curTooltip = std::make_unique<Tooltip>(ttw, tooltip, MAX_TOOLTIP_WIDTH);
}

void WindowManager::drawToolTip()
{
    // Tooltip zeichnen
    if(curTooltip && lastMousePos.isValid())
    {
        const unsigned timeNow = VIDEODRIVER.getTickCount();
        if(touch::isTooltipExpired(curTooltip->getShowingCtrl(), timeNow))
        {
            curTooltip.reset();
            return;
        }
        if(!touch::isTooltipDue(curTooltip->getTimeShown(), timeNow))
            return;
        DrawPoint fingerPos(0, 0);
        if(touch::placeTappedTooltip(curTooltip->getShowingCtrl(),
                                     Extent(curTooltip->getWidth(), curTooltip->getHeight()), curRenderSize, fingerPos))
        {
            curTooltip->draw(fingerPos);
            return;
        }
        if(touch::placeTooltip(lastMousePos, Extent(curTooltip->getWidth(), curTooltip->getHeight()), curRenderSize,
                               fingerPos))
        {
            curTooltip->draw(fingerPos);
            return;
        }
        constexpr unsigned cursorWidth = 32;
        constexpr unsigned cursorPadding = 5;
        // Horizontal space between mouse position and tooltip border
        constexpr unsigned rightSpacing = cursorWidth + cursorPadding;
        constexpr unsigned leftSpacing = cursorPadding;
        DrawPoint ttPos = DrawPoint(lastMousePos.x + rightSpacing, lastMousePos.y);
        unsigned rightEdge = ttPos.x + curTooltip->getWidth();

        // links neben der Maus, wenn es über den Rand gehen würde
        if(rightEdge > curRenderSize.x)
            ttPos.x = lastMousePos.x - leftSpacing - curTooltip->getWidth();
        curTooltip->draw(ttPos);
    }
}

SnapOffset WindowManager::snapWindow(Window* wnd, const Rect& wndRect) const
{
    const auto snapDistance = static_cast<int>(SETTINGS.interface.windowSnapDistance);
    if(snapDistance == 0)
        return SnapOffset::all(0); // No snapping

    /// Progressive minimum distance to another window edge; initial value limits to at most snapDistance
    auto minDist = Extent::all(snapDistance + 1);
    /// (Smallest) offset (signed distance) the window should be moved; initially zero, so no snapping
    SnapOffset minOffset = SnapOffset::all(0);

    const auto setOffsetIfLowerDist = [](int a, int b, unsigned& minDist, int& minOffset) {
        const int offset = b - a;
        const unsigned dist = std::abs(offset);
        if(dist < minDist)
        {
            minDist = dist;
            minOffset = offset;
        }
    };
    const auto setOffsetIfLowerDistX = [&](int x1, int x2) { setOffsetIfLowerDist(x1, x2, minDist.x, minOffset.x); };
    const auto setOffsetIfLowerDistY = [&](int y1, int y2) { setOffsetIfLowerDist(y1, y2, minDist.y, minOffset.y); };

    for(const auto& curWnd : windows)
    {
        if(curWnd.get() == wnd)
            continue;

        const Rect curWndRect = curWnd->getBoundaryRect();

        // Calculate smallest offset for each parallel pair of window edges, iff the windows overlap along the
        // orthogonal axis (± snap distance)
        if(wndRect.top <= (curWndRect.bottom + snapDistance) && wndRect.bottom >= (curWndRect.top - snapDistance))
        {
            setOffsetIfLowerDistX(wndRect.left, curWndRect.left);
            setOffsetIfLowerDistX(wndRect.left, curWndRect.right);
            setOffsetIfLowerDistX(wndRect.right, curWndRect.left);
            setOffsetIfLowerDistX(wndRect.right, curWndRect.right);
        }

        if(wndRect.left <= (curWndRect.right + snapDistance) && wndRect.right >= (curWndRect.left - snapDistance))
        {
            setOffsetIfLowerDistY(wndRect.top, curWndRect.top);
            setOffsetIfLowerDistY(wndRect.top, curWndRect.bottom);
            setOffsetIfLowerDistY(wndRect.bottom, curWndRect.top);
            setOffsetIfLowerDistY(wndRect.bottom, curWndRect.bottom);
        }
    }

    return minOffset;
}
