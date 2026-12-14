// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/WindowSkin.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlTab.h"
#include "desktops/dskGameInterface.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "ogl/glFont.h"
#include "resources/ResourceId.h"
#include "touch/BuildingIcons.h"
#include "touch/PixelOps.h"
#include "touch/SkinGraphics.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "touch/WindowAccess.h"
#include "touch/ZoomedImage.h"
#include "touch/ZoomedImageButton.h"
#include "gameData/const_gui_ids.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <utility>

namespace touch {
namespace {
    // The frame of the classic window (graphics of resource.dat), which the skin keeps as thin as it is
    constexpr unsigned classicTitleHeight = 20;
    constexpr unsigned classicTabWidth = 36;
    constexpr unsigned classicTabHeight = 45;
    constexpr unsigned classicTabStripTop = 32;
    constexpr unsigned classicSideBorder = 10;
    constexpr unsigned classicBottomBar = 11;
    /// FitClassicWindowSize leaves this much room at each side of the screen
    constexpr unsigned fitWindowRoom = 4;

    /// Parts of the classic upper bar: left of the title bar are the close button (16 pixels wide) and then the rest of
    /// the corner piece of the frame (19 wide), right of it the rest of the corner piece (18 wide) and the button
    constexpr unsigned leftPieceResource = 36, leftPieceStart = 16, leftPieceWidth = 19;
    constexpr unsigned classicButtonWidth = 16;
    constexpr unsigned rightPieceResource = 37, rightPieceStart = 0, rightPieceWidth = 18;
    /// The title bar in the states of the window: inactive, active, being moved
    constexpr std::array<unsigned, 3> titleBarResources = {42, 43, 44};
    /// The buttons in the states normal, cursor on it, pressed
    constexpr std::array<unsigned, 3> closeResources = {47, 55, 51};
    constexpr std::array<unsigned, 3> minimizeResources = {48, 56, 52};
    constexpr std::array<unsigned, 3> pinBaseResources = {47, 47, 51};
    constexpr std::array<unsigned, 3> pinOverlayResources = {15, 16, 17};
    constexpr std::array<unsigned, 3> unpinOverlayResources = {18, 19, 20};
    constexpr unsigned sideBarLeftResource = 38, sideBarRightResource = 39, bottomBarResource = 40,
                       bottomCornerResource = 45;

    /// How a window gets the skin
    enum class SkinKind
    {
        /// The window has no skin: the debug windows of the developers
        None,
        /// The window places its controls itself for the skin (the action window): decided when the window is created
        Manual,
        /// The window places its controls itself and covers the whole screen without a frame (the addon settings)
        FullScreen,
        /// The window is built with the sizes of the classic window and converted when it is shown (ApplySkin)
        Converted,
        /// The window lays itself out for the screen (ControlState::selfLayout): a window with the frame as long as it
        /// fits, else a full screen page (the map generator). Its controls are never zoomed.
        SelfLaidOut
    };

    SkinKind getSkinKind(const unsigned guiId)
    {
        switch(guiId)
        {
            case CGI_AI_DEBUG:
            case CGI_MAP_DEBUG: return SkinKind::None;
            case CGI_ACTION: return SkinKind::Manual;
            // The addon settings arrange their controls themselves for the screen (touch/AddonsLayout)
            case CGI_ADDONS: return SkinKind::FullScreen;
            // The map generator is a window or a full screen page (touch/PageMapGenerator)
            case CGI_MAP_GENERATOR: return SkinKind::SelfLaidOut;
            // Load/save game and the replay list are windows or full screen pages as well
            // (touch/PageSaveLoad, touch/PagePlayReplay)
            case CGI_SAVE:
            case CGI_PLAYREPLAY: return SkinKind::SelfLaidOut;
            // The login window of the online lobby and the two Direct IP dialogs (touch/PageConnect) as well
            case CGI_LOBBYCONNECT:
            case CGI_DIRECTIPCREATE:
            case CGI_DIRECTIPCONNECT: return SkinKind::SelfLaidOut;
            default: return SkinKind::Converted;
        }
    }

    /// The file with the graphic of a button: resource.dat, the overlays of the pin are in io_new
    enum class ButtonSource
    {
        Resource,
        IoNew
    };

    /// Pieces of the frame made for a height of the upper bar
    struct FrameTextures
    {
        std::unique_ptr<glArchivItem_Bitmap_Raw> leftPiece, rightPiece;
        /// The frame below the close and the minimize button, shown when the window has no such button
        std::unique_ptr<glArchivItem_Bitmap_Raw> leftButtonBackground, rightButtonBackground;
        std::array<std::unique_ptr<glArchivItem_Bitmap_Raw>, 3> titleBar;
        /// Buttons by source and number. May be empty if the graphic is missing
        std::map<std::pair<ButtonSource, unsigned>, std::unique_ptr<glArchivItem_Bitmap_Raw>> buttons;
    };

    /// A piece of the classic frame stretched to the height of the upper bar. Missing if the graphic does not have the
    /// expected size
    std::unique_ptr<glArchivItem_Bitmap_Raw> makeBarPiece(const unsigned resource, const unsigned x0,
                                                          const unsigned width, const unsigned height,
                                                          const unsigned top, const unsigned bottom,
                                                          const unsigned bandFrom, const unsigned bandTo)
    {
        const SourceImage src = readBitmap(LOADER.getImageN("resource", resource));
        if(src.image.getWidth() < x0 + width || src.image.getHeight() < bandTo + bottom || bandFrom >= bandTo
           || top > bandFrom)
            return nullptr;
        return createTexture(stretchVertically(src.image, x0, width, height, top, bottom, bandFrom, bandTo));
    }

    /// The part of a classic corner piece below a button, enlarged to a square button of the skin. Empty if the graphic
    /// is missing
    std::unique_ptr<glArchivItem_Bitmap_Raw> makeButtonBackground(const unsigned resource, const int x0,
                                                                  const unsigned size)
    {
        const SourceImage src = readBitmap(LOADER.getImageN("resource", resource));
        if(src.image.getWidth() < static_cast<unsigned>(x0) + 1 || src.image.getHeight() == 0)
            return nullptr;
        const unsigned imageWidth = src.image.getWidth();
        const unsigned imageHeight = src.image.getHeight();
        const unsigned width = std::min(classicButtonWidth, imageWidth - static_cast<unsigned>(x0));
        const unsigned height = std::min(classicTitleHeight, imageHeight);
        const Image area = crop(src.image, Rect(DrawPoint(x0, 0), Extent(width, height)));
        return createTexture(snapToPalette(resizeSharp(area, size, size), getFramePalette()));
    }

    FrameTextures* getFrameTextures(const unsigned titleHeight)
    {
        static std::map<unsigned, FrameTextures> cache;
        auto it = cache.find(titleHeight);
        if(it != cache.end())
            return it->second.leftPiece ? &it->second : nullptr;
        FrameTextures textures;
        // The corner pieces keep the rows of the frame (stone edges), the rows between are repeated mirrored
        textures.leftPiece = makeBarPiece(leftPieceResource, leftPieceStart, leftPieceWidth, titleHeight, 8, 4, 10, 15);
        textures.rightPiece =
          makeBarPiece(rightPieceResource, rightPieceStart, rightPieceWidth, titleHeight, 8, 4, 10, 15);
        textures.leftButtonBackground = makeButtonBackground(leftPieceResource, 0, titleHeight);
        textures.rightButtonBackground =
          makeButtonBackground(rightPieceResource, static_cast<int>(rightPieceStart + rightPieceWidth), titleHeight);
        bool complete = textures.leftPiece && textures.rightPiece;
        for(unsigned i = 0; i < titleBarResources.size(); ++i)
        {
            // Texture of the title: the top and bottom 4 rows are the edge, rows 4 to 15 the pattern
            textures.titleBar[i] = makeBarPiece(titleBarResources[i], 0, 64, titleHeight, 4, 4, 4, 16);
            complete = complete && textures.titleBar[i];
        }
        if(!complete)
            textures.leftPiece.reset();
        it = cache.emplace(titleHeight, std::move(textures)).first;
        return it->second.leftPiece ? &it->second : nullptr;
    }

    /// A button of the frame (or its overlay) as large as the buttons of the skin: the small graphic enlarged with hard
    /// edges and snapped to the colors of the game
    glArchivItem_Bitmap* getButtonTexture(FrameTextures& textures, const ButtonSource source, const unsigned nr,
                                          const unsigned size)
    {
        auto it = textures.buttons.find({source, nr});
        if(it == textures.buttons.end())
        {
            std::unique_ptr<glArchivItem_Bitmap_Raw> texture;
            const SourceImage src = readBitmap(
              LOADER.getImageN(source == ButtonSource::Resource ? ResourceId("resource") : ResourceId("io_new"), nr));
            if(src.image.getWidth() > 0)
                texture = createTexture(snapToPalette(resizeSharp(src.image, size, size), getFramePalette()));
            it = textures.buttons.emplace(std::make_pair(source, nr), std::move(texture)).first;
        }
        return it->second.get();
    }

    /// Draws the texture repeated horizontally, the last one is cut
    void tileHorizontally(glArchivItem_Bitmap& texture, DrawPoint pos, unsigned width)
    {
        const unsigned tileWidth = texture.getWidth();
        for(; width >= tileWidth; width -= tileWidth)
        {
            texture.drawFull(pos);
            pos.x += tileWidth;
        }
        if(width > 0)
            texture.drawPart(Rect(pos, width, texture.getHeight()));
    }

    /// Draws the texture repeated vertically, the last one is cut
    void tileVertically(glArchivItem_Bitmap& texture, DrawPoint pos, unsigned height)
    {
        const unsigned tileHeight = texture.getHeight();
        for(; height >= tileHeight; height -= tileHeight)
        {
            texture.drawFull(pos);
            pos.y += tileHeight;
        }
        if(height > 0)
            texture.drawPart(Rect(pos, texture.getWidth(), height));
    }

    /// The window the control belongs to (the top level one)
    const Window& rootOf(const Window& wnd)
    {
        const Window* root = &wnd;
        while(root->getParent())
            root = root->getParent();
        return *root;
    }

    /// Zooms the positions and sizes of all controls of the window and their parts by the ratio. srcOrigin is where the
    /// controls start (relative to the window) before, dstOrigin where they start after the zoom. zoom is the new zoom
    /// of the content of the window as a whole (of the classic window), for what is zoomed itself (images, tabs)
    void zoomControls(Window& parent, const float ratio, const float zoom, const DrawPoint& srcOrigin,
                      const DrawPoint& dstOrigin)
    {
        for(Window* ctrl : parent.getCtrls<Window>())
        {
            // The parts of the control are relative to it. They are done first: Resize of some controls arranges
            // their parts for the new size
            zoomControls(*ctrl, ratio, zoom, DrawPoint(0, 0), DrawPoint(0, 0));
            if(WindowAccess::state(*ctrl).textZoom != 0.f)
                WindowAccess::state(*ctrl).textZoom = zoom;
            if(auto* image = dynamic_cast<ZoomedImageButton*>(ctrl))
                image->setZoom(zoom);
            else if(auto* picture = dynamic_cast<ZoomedImage*>(ctrl))
                picture->setZoom(zoom);
            else if(auto* tab = dynamic_cast<ctrlTab*>(ctrl))
            {
                // The buttons of the tabs are zoomed as every other part. Their images are centered in the part above
                // the strip. The strip and the header are drawn by the tabs control
                const Extent tabSize(zoomLength(classicTabWidth, zoom), zoomLength(classicTabHeight, zoom));
                const unsigned stripTop = zoomLength(classicTabStripTop, zoom);
                tab->setMetrics(tabSize, stripTop, tabSize.y - stripTop, stripTop);
                for(auto* button : tab->getCtrls<ZoomedImageButton>())
                    button->setImageAreaHeight(stripTop);
            }
            const Rect rect = zoomRect(Rect(ctrl->getPos() - srcOrigin, ctrl->getSize()), ratio);
            ctrl->setPos(dstOrigin + rect.getOrigin());
            ctrl->resize(rect.getSize());
        }
    }
} // namespace

unsigned zoomLength(const unsigned length, const float zoom)
{
    return static_cast<unsigned>(std::floor(static_cast<double>(length) * zoom + 0.5));
}

int zoomValue(const int value, const float zoom)
{
    return static_cast<int>(std::floor(static_cast<double>(value) * zoom + 0.5));
}

Rect zoomRect(const Rect& rect, const float zoom)
{
    const DrawPoint origin(zoomValue(rect.left, zoom), zoomValue(rect.top, zoom));
    const DrawPoint end(zoomValue(rect.right, zoom), zoomValue(rect.bottom, zoom));
    return Rect(origin, Extent(end - origin));
}

SkinMetrics getSkinMetrics()
{
    return SkinMetrics{zoomLength(classicTitleHeight, skinZoom), classicSideBorder, classicBottomBar};
}

Extent getSkinWindowSize(const Extent& classicSize, const Extent& classicFrame, const float zoom)
{
    const SkinMetrics metrics = getSkinMetrics();
    return Extent(2 * metrics.sideBorder + zoomLength(classicSize.x - classicFrame.x, zoom),
                  metrics.titleHeight + metrics.bottomBar + zoomLength(classicSize.y - classicFrame.y, zoom));
}

bool skinFitsOnScreen(const Extent& classicSize, const unsigned tallestClassicHeight, const Extent& classicFrame,
                      const float zoom, const Extent& screenSize)
{
    const Extent tallestSize = getSkinWindowSize(Extent(classicSize.x, tallestClassicHeight), classicFrame, zoom);
    return tallestSize.x <= screenSize.x && tallestSize.y <= screenSize.y;
}

float chooseSkinZoom(const Extent& classicSize, const Extent& classicFrame, const Extent& screenSize)
{
    // The largest zoom with which the window fits on the screen, in steps of 0.05 (so a smaller screen takes only as
    // much of the size of the controls as needed)
    const SkinMetrics metrics = getSkinMetrics();
    const double contentWidth = static_cast<double>(classicSize.x) - classicFrame.x;
    const double contentHeight = static_cast<double>(classicSize.y) - classicFrame.y;
    double zoom = skinZoom;
    if(contentWidth > 0)
        zoom = std::min(zoom, (static_cast<double>(screenSize.x) - 2 * metrics.sideBorder) / contentWidth);
    if(contentHeight > 0)
        zoom =
          std::min(zoom, (static_cast<double>(screenSize.y) - metrics.titleHeight - metrics.bottomBar) / contentHeight);
    int steps = static_cast<int>(std::floor(zoom * 20.0 + 1e-9));
    const int minSteps = static_cast<int>(std::lround(minSkinZoom * 20.f));
    // Rounding of the sizes may need one step more
    while(steps > minSteps
          && !skinFitsOnScreen(classicSize, classicSize.y, classicFrame, static_cast<float>(steps) / 20.f, screenSize))
        --steps;
    return static_cast<float>(std::max(steps, minSteps)) / 20.f;
}

bool hasSkin(const Window& wnd)
{
    return WindowAccess::state(wnd).skinZoom > 0.f;
}

void centerOnShow(IngameWindow& wnd)
{
    if(!isTouchDevice())
        return;
    WindowAccess::state(wnd).centerOnShow = true;
}

float getSkinZoom(const Window& wnd)
{
    return hasSkin(wnd) ? WindowAccess::state(wnd).skinZoom : 1.f;
}

Extent initSkin(IngameWindow& wnd, const Extent& size, Extent& contentOffset, Extent& contentOffsetEnd)
{
    const SkinKind kind = getSkinKind(wnd.getID());
    if(!isTouchDevice() || kind == SkinKind::None)
        return size;
    ControlState& state = WindowAccess::state(wnd);
    if(kind == SkinKind::Converted)
    {
        // The window builds itself with the sizes of the classic window. The zoom of its content and the conversion
        // are done when it is shown
        state.skinZoom = skinZoom;
        state.skinPending = true;
        return size;
    }
    if(kind == SkinKind::FullScreen)
    {
        // No frame: the content is the whole window. Its controls are already made for fingers (zoom 1)
        contentOffset = contentOffsetEnd = Extent(0, 0);
        state.skinZoom = 1.f;
        state.fullScreen = true;
        return size;
    }
    const Extent classicFrame = contentOffset + contentOffsetEnd;
    const SkinMetrics metrics = getSkinMetrics();
    contentOffset = Extent(metrics.sideBorder, metrics.titleHeight);
    contentOffsetEnd = Extent(metrics.sideBorder, metrics.bottomBar);
    if(kind == SkinKind::SelfLaidOut)
    {
        // The frame of a window; the controls are placed by the window itself and never zoomed. The window sets its
        // final size and mode (window or full screen) with PlaceSelfLaidOutWindow
        state.skinZoom = 1.f;
        return getSkinWindowSize(size, classicFrame, 1.f);
    }
    state.skinZoom = skinZoom;
    return getSkinWindowSize(size, classicFrame, state.skinZoom);
}

void onScreenResized(IngameWindow& wnd)
{
    ControlState& state = WindowAccess::state(wnd);
    // A window that lays itself out for the screen
    if(state.selfLayout)
    {
        state.selfLayout();
        return;
    }
    // Only windows that were converted (the ones that place themselves have a fixed size)
    if(state.skinZoom <= 0.f || state.skinPending || state.classicWidth == 0)
        return;
    const float oldZoom = state.skinZoom;
    const SkinMetrics metrics = getSkinMetrics();
    const Extent contentSize = wnd.getIwSize();
    // The size of the content as the classic window (the window may have changed its size since)
    const Extent classicFrame(state.classicFrameWidth, state.classicFrameHeight);
    const Extent classicSize = classicFrame
                               + Extent(static_cast<unsigned>(std::lround(contentSize.x / oldZoom)),
                                        static_cast<unsigned>(std::lround(contentSize.y / oldZoom)));
    const float zoom = chooseSkinZoom(classicSize, classicFrame, VIDEODRIVER.getRenderSize());
    // The controls and the content change by the ratio of the zooms. They stay as large as possible
    const float ratio = zoom / oldZoom;
    const Extent newContentSize(zoomLength(contentSize.x, ratio), zoomLength(contentSize.y, ratio));
    if(zoom == oldZoom)
        return;
    zoomControls(wnd, ratio, zoom, DrawPoint(static_cast<int>(metrics.sideBorder), metrics.titleHeight),
                 DrawPoint(static_cast<int>(metrics.sideBorder), metrics.titleHeight));
    state.skinZoom = zoom;
    state.classicWidth = classicSize.x;
    state.classicHeight = classicSize.y;
    state.skinOriginX = static_cast<int>(metrics.sideBorder);
    state.skinOriginY = metrics.titleHeight;
    WindowAccess::contentHeight(wnd) = static_cast<unsigned short>(newContentSize.y);
    const unsigned width = 2 * metrics.sideBorder + newContentSize.x;
    wnd.Window::resize(wnd.isMinimized() ? Extent(width, metrics.titleHeight + metrics.bottomBar) :
                                           Extent(width, metrics.titleHeight + metrics.bottomBar + newContentSize.y));
    // The window may be too large for the screen at its place
    wnd.setPos(wnd.getPos());
}

bool keepWindowPlace(IngameWindow& wnd, const DrawPoint& oldPos, const Extent& oldSize, const Extent& oldScreen)
{
    if(!isTouchDevice())
        return false;
    // A window without a frame covers the whole screen already
    if(isFullScreenWindow(wnd))
        return true;
    const Extent screen = VIDEODRIVER.getRenderSize();
    const ScreenInsets insets = VIDEODRIVER.getScreenInsets();
    const Extent size = wnd.getSize();

    // The share of the free space in front of the window. A window that was not moved since it was placed here keeps
    // its share, which turning the device back to the old orientation needs (the notch moved it a little).
    ControlState& state = WindowAccess::state(wnd);
    const auto shareOf = [](const int position, const int free) {
        return free > 0 ? std::clamp(static_cast<double>(position) / free, 0.0, 1.0) : 0.5;
    };
    const bool unmoved = state.hasPlace && oldPos == DrawPoint(state.placedX, state.placedY);
    const double shareX =
      unmoved ? state.placeShareX : shareOf(oldPos.x, static_cast<int>(oldScreen.x) - static_cast<int>(oldSize.x));
    const double shareY =
      unmoved ? state.placeShareY : shareOf(oldPos.y, static_cast<int>(oldScreen.y) - static_cast<int>(oldSize.y));

    // Place along one axis inside the usable area
    const auto place = [](const double share, const int low, const int high) {
        return low + static_cast<int>(std::lround(share * std::max(0, high - low)));
    };
    const int lowX = static_cast<int>(std::min(insets.left, screen.x));
    const int lowY = static_cast<int>(std::min(insets.top, screen.y));
    const int highX = static_cast<int>(screen.x) - static_cast<int>(size.x) - static_cast<int>(insets.right);
    const int highY = static_cast<int>(screen.y) - static_cast<int>(size.y) - static_cast<int>(insets.bottom);
    wnd.setPos(DrawPoint(place(shareX, lowX, highX), place(shareY, lowY, highY)));

    state.hasPlace = true;
    state.placedX = wnd.getPos().x;
    state.placedY = wnd.getPos().y;
    state.placeShareX = shareX;
    state.placeShareY = shareY;
    return true;
}

Rect getWindowArea(const Extent& screenSize)
{
    if(!isTouchDevice())
        return Rect(DrawPoint(0, 0), screenSize);
    const ScreenInsets insets = VIDEODRIVER.getScreenInsets();
    // Insets larger than the screen (during a transition) are ignored
    const unsigned left = std::min(screenSize.x, insets.left);
    const unsigned top = std::min(screenSize.y, insets.top);
    const unsigned right = std::min(screenSize.x - left, insets.right);
    const unsigned bottom = std::min(screenSize.y - top, insets.bottom);
    return Rect(DrawPoint(static_cast<int>(left), static_cast<int>(top)),
                Extent(screenSize.x - left - right, screenSize.y - top - bottom));
}

void keepInWindowArea(IngameWindow& wnd)
{
    // A window without a frame covers the whole screen and keeps the insets free by itself
    if(!isTouchDevice() || isFullScreenWindow(wnd))
        return;
    const Rect area = getWindowArea(VIDEODRIVER.getRenderSize());
    const DrawPoint pos = wnd.getPos();
    const auto size = wnd.getSize();
    // A window larger than the area keeps its upper left corner inside
    const DrawPoint placed(std::max(area.left, std::min(pos.x, area.right - static_cast<int>(size.x))),
                           std::max(area.top, std::min(pos.y, area.bottom - static_cast<int>(size.y))));
    if(placed != pos)
        wnd.setPos(placed);
}

void restartSkin(IngameWindow& wnd, const Extent& classicFullSize)
{
    ControlState& state = WindowAccess::state(wnd);
    // Only a window that got the skin before, and is not waiting for it
    if(state.skinZoom <= 0.f || state.skinPending || state.classicWidth == 0)
        return;
    // The frame of the classic window: ApplySkin takes it from the offsets
    const Extent classicOrigin(static_cast<unsigned>(state.skinClassicOriginX),
                               static_cast<unsigned>(state.skinClassicOriginY));
    const Extent classicFrame(state.classicFrameWidth, state.classicFrameHeight);
    WindowAccess::contentOffset(wnd) = classicOrigin;
    WindowAccess::contentOffsetEnd(wnd) = classicFrame - classicOrigin;
    WindowAccess::contentHeight(wnd) = static_cast<unsigned short>(classicFullSize.y - classicFrame.y);
    wnd.Window::resize(classicFullSize);
    state.skinPending = true;
}

bool isSkinPending(const Window& wnd)
{
    return WindowAccess::state(rootOf(wnd)).skinPending;
}

Rect placeSelfLaidOutWindow(IngameWindow& wnd, const Extent& preferredContent, const bool aboveKeyboard,
                            const bool reserveKeyboard)
{
    /// Free space around a window (in the safe area) that is shown as a window
    constexpr int windowMargin = 8;
    ControlState& state = WindowAccess::state(wnd);
    const bool keepKeyboardRoom = aboveKeyboard && reserveKeyboard;
    const Rect safe = keepKeyboardRoom ? getSafeAreaAboveReservedKeyboard() :
                                         (aboveKeyboard ? getSafeAreaAboveKeyboard() : getSafeArea());
    // The keyboard came or went: the window is centered in the free part again (a window that was moved by the user
    // stays where it was only as long as the keyboard does not change)
    const unsigned keyboard =
      keepKeyboardRoom ? getReservedKeyboardHeight() : (aboveKeyboard ? getKeyboardHeight() : 0u);
    if(keyboard != state.placedKeyboard)
    {
        state.placedKeyboard = keyboard;
        state.selfPlaced = false;
    }
    const SkinMetrics metrics = getSkinMetrics();
    const Extent frame(2 * metrics.sideBorder, metrics.titleHeight + metrics.bottomBar);
    const Extent windowSize = preferredContent + frame;
    const bool fits = static_cast<int>(windowSize.x) + 2 * windowMargin <= static_cast<int>(safe.getSize().x)
                      && static_cast<int>(windowSize.y) + 2 * windowMargin <= static_cast<int>(safe.getSize().y);
    Extent& contentOffset = WindowAccess::contentOffset(wnd);
    Extent& contentOffsetEnd = WindowAccess::contentOffsetEnd(wnd);
    if(!fits)
    {
        // Full screen page without a frame: the content is the whole window (as the addon settings)
        const Extent screen = VIDEODRIVER.getRenderSize();
        state.fullScreen = true;
        state.selfPlaced = false;
        contentOffset = contentOffsetEnd = Extent(0, 0);
        WindowAccess::contentHeight(wnd) = static_cast<unsigned short>(screen.y);
        wnd.Window::resize(screen);
        wnd.setPos(DrawPoint(0, 0), false);
        return safe;
    }

    // A window: the frame around the content. It starts centered in the safe area (also when it was a full screen page
    // a moment ago), afterwards it stays where it is and is only pushed back into the area
    state.fullScreen = false;
    contentOffset = Extent(metrics.sideBorder, metrics.titleHeight);
    contentOffsetEnd = Extent(metrics.sideBorder, metrics.bottomBar);
    WindowAccess::contentHeight(wnd) = static_cast<unsigned short>(preferredContent.y);
    wnd.Window::resize(windowSize);
    if(!state.selfPlaced)
    {
        state.selfPlaced = true;
        const DrawPoint centered(safe.left + (static_cast<int>(safe.getSize().x) - static_cast<int>(windowSize.x)) / 2,
                                 safe.top + (static_cast<int>(safe.getSize().y) - static_cast<int>(windowSize.y)) / 2);
        wnd.setPos(centered, false);
    }
    keepInWindowArea(wnd);
    return Rect(DrawPoint(static_cast<int>(metrics.sideBorder), static_cast<int>(metrics.titleHeight)),
                preferredContent);
}

void applySkin(IngameWindow& wnd)
{
    ControlState& state = WindowAccess::state(wnd);
    // A window that lays itself out for the screen
    if(state.selfLayout)
    {
        state.selfLayout();
        return;
    }
    if(!state.skinPending)
        return;
    state.skinPending = false;

    // The window as the classic window is built
    Extent& contentOffset = WindowAccess::contentOffset(wnd);
    Extent& contentOffsetEnd = WindowAccess::contentOffsetEnd(wnd);
    unsigned short& contentHeight = WindowAccess::contentHeight(wnd);
    const Extent classicFrame = contentOffset + contentOffsetEnd;
    const Extent classicFullSize = wnd.getFullSize();
    const Extent screenSize = VIDEODRIVER.getRenderSize();
    // The largest zoom with which the window fits on the screen (a window that is too large is moved onto it)
    const float zoom = chooseSkinZoom(classicFullSize, classicFrame, screenSize);
    state.skinZoom = zoom;
    const bool centered = state.centerOnShow || wnd.getPos() == DrawPoint(screenSize - wnd.getSize()) / 2;
    state.centerOnShow = false;

    const SkinMetrics metrics = getSkinMetrics();
    const Extent fullSize = getSkinWindowSize(classicFullSize, classicFrame, zoom);
    const DrawPoint srcOrigin(contentOffset);
    const DrawPoint dstOrigin(static_cast<int>(metrics.sideBorder), metrics.titleHeight);
    zoomControls(wnd, zoom, zoom, srcOrigin, dstOrigin);
    state.skinClassicOriginX = srcOrigin.x;
    state.skinClassicOriginY = srcOrigin.y;
    state.skinOriginX = dstOrigin.x;
    state.skinOriginY = dstOrigin.y;

    contentOffset = Extent(metrics.sideBorder, metrics.titleHeight);
    contentOffsetEnd = Extent(metrics.sideBorder, metrics.bottomBar);
    contentHeight = static_cast<unsigned short>(fullSize.y - metrics.titleHeight - metrics.bottomBar);
    wnd.Window::resize(wnd.isMinimized() ? Extent(fullSize.x, metrics.titleHeight + metrics.bottomBar) : fullSize);
    state.classicWidth = classicFullSize.x;
    state.classicFrameWidth = classicFrame.x;
    state.classicFrameHeight = classicFrame.y;
    state.classicHeight = classicFullSize.y;
    // A window that was centered stays centered
    if(centered)
        wnd.setPos(DrawPoint(screenSize - wnd.getSize()) / 2, false);
    // The window got its final size: it starts outside the notch, the Dynamic Island and the home indicator
    keepInWindowArea(wnd);
    // A window that wanted the cursor on a control (default button) when it was built
    if(state.hasPendingCursor)
    {
        state.hasPendingCursor = false;
        wnd.moveCursorTo(wnd.getDrawPos() + skinPos(wnd, DrawPoint(state.pendingCursorX, state.pendingCursorY)));
    }
}

DrawPoint skinPos(const Window& wnd, const DrawPoint& classicPos)
{
    const ControlState& state = WindowAccess::state(wnd);
    if(state.skinZoom <= 0.f || state.skinPending)
        return classicPos;
    const DrawPoint zoomed(zoomValue(classicPos.x - state.skinClassicOriginX, state.skinZoom),
                           zoomValue(classicPos.y - state.skinClassicOriginY, state.skinZoom));
    return DrawPoint(state.skinOriginX, state.skinOriginY) + zoomed;
}

int skinValue(const Window& wnd, const int classicValue)
{
    const ControlState& state = WindowAccess::state(wnd);
    if(state.skinZoom <= 0.f || state.skinPending)
        return classicValue;
    return zoomValue(classicValue, state.skinZoom);
}

Extent skinWindowSize(const Window& wnd, const Extent& classicSize)
{
    const ControlState& state = WindowAccess::state(wnd);
    if(state.skinZoom <= 0.f || state.skinPending || state.classicWidth == 0)
        return classicSize;
    return getSkinWindowSize(classicSize, Extent(state.classicFrameWidth, state.classicFrameHeight), state.skinZoom);
}

Extent classicSize(const Window& wnd)
{
    const ControlState& state = WindowAccess::state(wnd);
    if(state.skinZoom <= 0.f || state.skinPending || state.classicWidth == 0)
        return wnd.getSize();
    return Extent(state.classicWidth, state.classicHeight);
}

Extent fitClassicWindowSize(const Extent& classicSize)
{
    if(!isTouchDevice())
        return classicSize;
    // At zoom 1 the skin is as wide as the classic window and higher by the larger bars. A little room is left so
    // that the steps of the zoom (0.05) never get it below 1, which would make the controls narrower than their text.
    const Extent screen = VIDEODRIVER.getRenderSize();
    const SkinMetrics metrics = getSkinMetrics();
    const unsigned extraHeight = metrics.titleHeight + metrics.bottomBar - classicTitleHeight - classicBottomBar;
    const unsigned widthRoom = 2 * fitWindowRoom;
    const unsigned heightRoom = extraHeight + 2 * fitWindowRoom;
    return Extent(std::min(classicSize.x, screen.x > widthRoom ? screen.x - widthRoom : 1u),
                  std::min(classicSize.y, screen.y > heightRoom ? screen.y - heightRoom : 1u));
}

unsigned skinLength(const Window& wnd, const unsigned classicLength)
{
    const ControlState& state = WindowAccess::state(wnd);
    if(state.skinZoom <= 0.f || state.skinPending)
        return classicLength;
    return zoomLength(classicLength, state.skinZoom);
}

void enableTextZoom(Window& textCtrl)
{
    // Takes effect when the window is converted (ApplySkin)
    if(isSkinPending(textCtrl))
        WindowAccess::state(textCtrl).textZoom = -1.f;
}

TextZoomScope::TextZoomScope(const Window& textCtrl)
{
    const float zoom = WindowAccess::state(textCtrl).textZoom;
    scaled_ = zoom > 0.f;
    if(!scaled_)
        return;
    const DrawPoint origin = textCtrl.getDrawPos();
    glPushMatrix();
    glTranslatef(float(origin.x), float(origin.y), 0.f);
    glScalef(zoom, zoom, 1.f);
    glTranslatef(-float(origin.x), -float(origin.y), 0.f);
}

TextZoomScope::~TextZoomScope()
{
    if(scaled_)
        glPopMatrix();
}

DrawPoint skinPosAbs(const Window& wnd, const DrawPoint& classicScreenPos)
{
    const DrawPoint origin = wnd.getDrawPos();
    return origin + skinPos(wnd, classicScreenPos - origin);
}

ctrlButton* addSkinImageButton(Window& parent, const unsigned id, const DrawPoint& pos, const Extent& size,
                               const TextureColor tc, ITexture* const image, const std::string& tooltip)
{
    if(!isSkinPending(parent))
        return nullptr;
    // The zoom is set when the window is shown
    auto button = std::make_unique<ZoomedImageButton>(&parent, id, pos, size, tc, image, tooltip, 1.f);
    button->setFitInside(true);
    return parent.addCtrl(std::move(button));
}

ctrlImage* addSkinImage(Window& parent, const unsigned id, const DrawPoint& pos, ITexture* const image,
                        const std::string& tooltip)
{
    if(!isSkinPending(parent))
        return nullptr;
    return parent.addCtrl(std::make_unique<ZoomedImage>(&parent, id, pos, image, tooltip));
}

SkinDrawScope::SkinDrawScope(const Window& wnd)
{
    const ControlState& state = WindowAccess::state(wnd);
    scaled_ = state.skinZoom > 0.f && !state.skinPending;
    if(!scaled_)
        return;
    // A point of the classic window (absolute, in the coordinates of the window at its position) goes to the same
    // point relative to the content of the window with the skin, multiplied by the zoom
    const DrawPoint origin = wnd.getDrawPos();
    glPushMatrix();
    glTranslatef(float(origin.x + state.skinOriginX), float(origin.y + state.skinOriginY), 0.f);
    glScalef(state.skinZoom, state.skinZoom, 1.f);
    glTranslatef(-float(origin.x + state.skinClassicOriginX), -float(origin.y + state.skinClassicOriginY), 0.f);
}

SkinDrawScope::~SkinDrawScope()
{
    if(scaled_)
        glPopMatrix();
}

unsigned getSkinButtonSize(const IngameWindow& wnd)
{
    return hasSkin(wnd) ? getSkinMetrics().titleHeight : 0;
}

bool isFullScreenWindow(const IngameWindow& wnd)
{
    return WindowAccess::state(wnd).fullScreen;
}

bool drawSkinFrame(IngameWindow& wnd, const SkinFrameState& state)
{
    if(!hasSkin(wnd))
        return false;
    const SkinMetrics metrics = getSkinMetrics();
    FrameTextures* textures = getFrameTextures(metrics.titleHeight);
    if(!textures)
        return false;
    const DrawPoint pos = wnd.getPos();
    const Extent size = wnd.getSize();
    const unsigned buttonSize = metrics.titleHeight;

    // Upper bar: rest of the corner pieces left and right of the title bar, which fills the space between them
    textures->leftPiece->drawFull(pos + DrawPoint(buttonSize, 0));
    const unsigned rightPieceX = size.x - buttonSize - rightPieceWidth;
    textures->rightPiece->drawFull(pos + DrawPoint(rightPieceX, 0));
    unsigned titleIndex = 0;
    if(wnd.isActive())
        titleIndex = state.isMoving ? 2 : 1;
    const unsigned titleStart = buttonSize + leftPieceWidth;
    if(rightPieceX > titleStart)
        tileHorizontally(*textures->titleBar[titleIndex], pos + DrawPoint(titleStart, 0), rightPieceX - titleStart);
    NormalFont->draw(pos + DrawPoint(size.x, metrics.titleHeight) / 2, wnd.getTitle(),
                     FontStyle::CENTER | FontStyle::VCENTER, COLOR_YELLOW);

    // Borders left and right and the lower bar
    const glArchivItem_Bitmap& bottomCorner = *LOADER.getImageN("resource", bottomCornerResource);
    glArchivItem_Bitmap& bottomBar = *LOADER.getImageN("resource", bottomBarResource);
    if(!wnd.isMinimized())
    {
        const unsigned sideHeight = size.y - metrics.titleHeight - bottomCorner.getHeight();
        glArchivItem_Bitmap& leftSide = *LOADER.getImageN("resource", sideBarLeftResource);
        glArchivItem_Bitmap& rightSide = *LOADER.getImageN("resource", sideBarRightResource);
        tileVertically(leftSide, pos + DrawPoint(0, metrics.titleHeight), sideHeight);
        tileVertically(rightSide, pos + DrawPoint(size.x - rightSide.getWidth(), metrics.titleHeight), sideHeight);
    }
    tileHorizontally(bottomBar, pos + DrawPoint(bottomCorner.getWidth(), size.y - metrics.bottomBar),
                     size.x - 2 * bottomCorner.getWidth());

    // Buttons: close left, minimize or pin right
    const auto drawButton = [&](const DrawPoint& buttonPos, const ButtonSource source, const unsigned nr) {
        if(auto* texture = getButtonTexture(*textures, source, nr, buttonSize))
            texture->drawFull(buttonPos);
    };
    if(wnd.getCloseBehavior() != CloseBehavior::Custom)
        drawButton(pos, ButtonSource::Resource, closeResources[state.closeButton]);
    else if(textures->leftButtonBackground)
        textures->leftButtonBackground->drawFull(pos);
    if(wnd.isModal())
    {
        if(textures->rightButtonBackground)
            textures->rightButtonBackground->drawFull(pos + DrawPoint(size.x - buttonSize, 0));
    } else
    {
        const DrawPoint buttonPos = pos + DrawPoint(size.x - buttonSize, 0);
        if(SETTINGS.interface.enableWindowPinning)
        {
            drawButton(buttonPos, ButtonSource::Resource, pinBaseResources[state.pinOrMinimizeButton]);
            const auto& overlays = wnd.isPinned() ? unpinOverlayResources : pinOverlayResources;
            drawButton(buttonPos, ButtonSource::IoNew, overlays[state.pinOrMinimizeButton]);
        } else
            drawButton(buttonPos, ButtonSource::Resource, minimizeResources[state.pinOrMinimizeButton]);
    }
    return true;
}

ctrlButton* addTabButton(Window& tabs, const unsigned id, const DrawPoint& pos, const Extent& size, ITexture* image,
                         const std::string& tooltip, const unsigned imageAreaHeight)
{
    if(imageAreaHeight == 0)
        return tabs.addImageButton(id, pos, size, TextureColor::Red1, image, tooltip);
    // The image is as much larger as the button (the classic tab is 36 pixels wide), with hard pixels like the original
    const float zoom = static_cast<float>(size.x) / classicTabWidth;
    auto button = std::make_unique<ZoomedImageButton>(&tabs, id, pos, size, TextureColor::Red1, image, tooltip, zoom);
    button->setImageAreaHeight(imageAreaHeight);
    button->setFitInside(true);
    return tabs.addCtrl(std::move(button));
}

ctrlButton* addZoomedImageButton(Window& parent, const unsigned id, const DrawPoint& pos, const Extent& size,
                                 const TextureColor tc, ITexture* image, const std::string& tooltip, const float zoom)
{
    if(zoom == 1.f)
        return parent.addImageButton(id, pos, size, tc, image, tooltip);
    auto button = std::make_unique<ZoomedImageButton>(&parent, id, pos, size, tc, image, tooltip, zoom);
    button->setFitInside(true);
    return parent.addCtrl(std::move(button));
}

ctrlButton* addPortraitButton(Window& parent, const unsigned id, const DrawPoint& pos, const Extent& size,
                              const TextureColor tc, ITexture* image)
{
    // Not the ordinary image button: that one stretches the image by a pixel if the button is one pixel wider than the
    // image plus an even margin. This one draws the image exactly at its own size, centered.
    return parent.addCtrl(std::make_unique<ZoomedImageButton>(&parent, id, pos, size, tc, image, "", 1.f));
}

bool drawFineBuildingIcon(const Nation nation, const BuildingType type, const Rect& cell, const unsigned color)
{
    const FineIcon icon = getFineBuildingIcon(nation, type, cell.getSize().x);
    if(!icon.texture)
        return false;
    icon.texture->drawFull(cell.getOrigin() + icon.topLeft, color);
    return true;
}

} // namespace touch
