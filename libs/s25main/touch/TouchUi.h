// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "Window.h"
#include "driver/MouseCoords.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/Nation.h"
#include <array>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class Desktop;
class GameWorldView;
class ITexture;
class ctrlButton;
class ctrlImage;
class dskMenuBase;
class glArchivItem_Bitmap;
class IngameWindow;
class ctrlEdit;
class iwChat;
class iwMapGenerator;
class iwSaveLoad;
class iwPlayReplay;
class iwLobbyConnect;

/// Hooks of the touch screen user interface (CMake option RTTR_TOUCH_UI). Only include this from source files.
/// Without the option all of them are empty and compiled away, so the core behaves as without this file.
namespace touch {

struct ConnectSpec;

enum class TwoFingerTapResult
{
    None,
    WindowTap,
    FieldTap
};

#ifdef RTTR_TOUCH_UI

constexpr bool enabled = true;

/// True if the device is mainly operated by fingers, so controls and windows get a layout for touch
bool isTouchDevice();

/// Overrides the result of IsTouchDevice() during its lifetime (for tests)
class TouchDeviceOverride
{
public:
    explicit TouchDeviceOverride(bool isTouchDevice);
    ~TouchDeviceOverride();
    TouchDeviceOverride(const TouchDeviceOverride&) = delete;
    TouchDeviceOverride& operator=(const TouchDeviceOverride&) = delete;

private:
    bool oldValue_;
};

// Input (InputTracker): touch or mouse, click sound only for taps
/// The last input came from a finger, so there is no cursor to show and nothing hovers
bool isTouchInput();
/// The event comes from a finger
bool isFinger(const MouseCoords& mc);
/// Remember whether the event came from a finger or the mouse
void updateInput(const MouseCoords& mc);
/// Should the click sound be played when pressing? Not for a finger, which might still start a swipe
bool clickSoundOnDown(const MouseCoords& mc);
/// A finger moving too far is no tap anymore
void onPointerMoved(const MouseCoords& mc);
/// Lifting the finger: true if it was a tap, which plays the click sound
bool takeTapClick(const MouseCoords& mc, unsigned timeNow);
/// The generated mouse move after switching the desktop does not count as mouse input
void keepTouchInput(const MouseCoords& mc);
/// Do not draw the cursor after touch input
bool hidesCursor();

// Multi-finger gestures (TwoFingerTap): a 2-finger tap closes the window both fingers touch; a 2-finger double tap on
// the empty game field or a horizontal 3-finger swipe jumps to the last map position in the game
/// A finger touched the screen. Returns true if it is the second finger of a possible tap and passes the position of
/// the first one. A third finger starts a 3-finger gesture (InWindowGesture becomes true)
bool onTapFingerDown(const MouseCoords& mc, unsigned timeNow, Position& firstPos);
/// A finger or the center of the fingers moved. Moving too far is no tap anymore. Returns true once when 3 fingers
/// swipe horizontally far enough
bool onTapFingerMoved(const MouseCoords& mc);
/// Jumps to the last map position if the desktop is the game interface (horizontal 3-finger swipe / 2-finger double
/// tap)
void moveToLastPosition(Desktop& desktop);
/// True if desktop is the game interface and neither finger hit a desktop control or dock bar
bool isEmptyGameField(const Desktop& desktop, const Position& firstPos, const Position& secondPos);
/// Records a 2-finger tap outside windows and returns true when it completes a double tap on the empty game field
bool onEmptyFieldTwoFingerTap(const Desktop& desktop, bool onEmptyField, unsigned timeNow, const Position& center);
/// The touch is no tap (e.g. because the fingers zoom)
void cancelTap();
/// The distance between the fingers changed by a zoom step. Two fingers never touch and leave the screen at exactly
/// the same distance, so a few steps still count as a tap; more are a pinch and no tap anymore
void onTapPinchStep();
/// The fingers perform a gesture (2 fingers on the same window, or 3 fingers anywhere), whose events are held back
/// from windows and the map until the end of the touch
void startWindowGesture();
/// True while a multi-finger window or 3-finger gesture is active
bool inWindowGesture();
/// A finger was lifted. Returns whether the touch ended as a 2-finger window tap or a 2-finger tap outside windows,
/// passing the positions of both fingers. The touch is over after the last finger
TwoFingerTapResult onTapFingerUp(const MouseCoords& mc, unsigned timeNow, Position& firstPos, Position& secondPos);

// Tooltips (TooltipPlacement): a finger covers what is right next to it, so the text goes above it
/// Upper left corner of a tooltip of the given size for a finger at pointer on a screen of the given size: centered
/// above the finger, kept on the screen and below the finger if there is no space above. Returns false if the last
/// input was not a finger (the caller places it next to the cursor then)
bool placeTooltip(const Position& pointer, const Extent& tooltipSize, const Extent& screenSize, DrawPoint& pos);
/// May a tooltip that was requested at timeShown be drawn at timeNow? A finger touching a control only shows it after
/// a short delay, so a tap does not make it flash. Once one was shown, the tooltips of the controls the finger moves
/// to are due at once, until the finger is lifted (ResetTooltipDelay). Always true for the mouse
bool isTooltipDue(unsigned timeShown, unsigned timeNow);
/// A touch starts or ends: the next tooltip has to wait for the delay again
void resetTooltipDelay();
/// The tooltip that is requested next is due at once, e.g. the value of a slider that is swiped
void showTooltipNow();
/// A tooltip shown by a tap (e.g. on an info button), not by holding the finger. Returns false if the same control
/// showed its tapped tooltip until this touch began: the tap hides it then. Otherwise the tooltip is shown at once
/// The tooltip is placed next to anchor (the control, in screen coordinates), and stays long enough to read a text of
/// textLength characters.
bool toggleTappedTooltip(const void* ctrl, const Rect& anchor, unsigned textLength, unsigned timeNow);
/// A finger touches the screen: a tooltip shown by a tap disappears (see ToggleTappedTooltip)
void onTooltipTouchDown();
/// True once after a touch hid a tooltip that a tap had shown, so the window manager removes it at once
bool consumeCancelledTappedTooltip();
/// A tooltip shown by a tap disappears by itself after a time that depends on the length of its text
bool isTooltipExpired(const void* ctrl, unsigned timeNow);
/// Where the tooltip of the control that a tap showed is drawn: next to the control, not at the finger. Returns false
/// for any other tooltip.
bool placeTappedTooltip(const void* ctrl, const Extent& tooltipSize, const Extent& screenSize, DrawPoint& pos);

// Sliders (Sliders): swiped with a finger
/// A slider (ctrlProgress) follows the pointer while it is pressed on it, and can be pressed on its whole height
bool dragsSliders();

// Windows: larger hit areas for fingers
/// Called when the window is shown: zoomed windows are kept on the screen, others get higher controls
void onWindowShown(IngameWindow& wnd);
/// Area that hits a button of the window: larger than the button for fingers
Rect extendHitBounds(const Rect& bounds, bool isTitle);
/// The topmost window whose enlarged button area outside of the window contains pos
IngameWindow* findWindowByButtonArea(const std::list<std::unique_ptr<IngameWindow>>& windows, const Position& pos);
/// The title bar of the window was pressed. Remember the position so a short tap can nudge a stuck top bar down
void onTitlePressed(IngameWindow& wnd);
/// The title bar of the window was released. If it was tapped near the top edge, nudge it down so it can be grabbed
void onTitleReleased(IngameWindow& wnd);
/// Touch equivalent of moving the cursor to pos (e.g. a default button): move the window under the finger instead.
/// Return false for the mouse
bool moveWindowUnderFinger(IngameWindow& wnd, const DrawPoint& pos);

// Window skin (WindowSkin): the frame, tabs and building icons of some windows (the action window) are drawn in the
// pixel size of the menus with larger controls for fingers
/// Called when the window is created: Decides if it gets the skin (never changed later, the controls are placed
/// accordingly). Then the sizes of its frame are set (the classic ones are passed in) and the size of the window is
/// returned, else the unchanged size
Extent initSkin(IngameWindow& wnd, const Extent& size, Extent& contentOffset, Extent& contentOffsetEnd);
/// Called when the window is shown. A window that is built with the sizes of the classic window and got the skin when
/// it was created is converted now: the frame is made thin and the controls are placed with the zoom
void applySkin(IngameWindow& wnd);
/// Marks a window that was created with an automatic placement (last-or-center, center, next to the mouse) to be
/// centered on the screen when its skin is applied, instead of the remembered place or the mouse. Touch screens have no
/// meaningful "next to the mouse", and a remembered place can be off-center from a previous, different screen size.
void centerOnShow(IngameWindow& wnd);
/// The screen got another size: A window with the skin gets the zoom for it (smaller if it does not fit anymore, larger
/// again if there is space), its controls stay as large as possible
void onScreenResized(IngameWindow& wnd);
/// The screen got another size (turned device): the window keeps its relative place in the free space of the screen,
/// so a window at the right stays at the right and a centered one stays centered, instead of all being pushed to the
/// left. It stays inside the usable area (not under the notch or the home indicator). oldPos and oldSize are the
/// position and size of the window before the change, oldScreen the previous screen size. Returns false (and does
/// nothing) without a touch device.
bool keepWindowPlace(IngameWindow& wnd, const DrawPoint& oldPos, const Extent& oldSize, const Extent& oldScreen);
/// The part of the screen a new window is placed in: on a touch device without what the notch, the Dynamic Island and
/// the home indicator cover, else the whole screen
Rect getWindowArea(const Extent& screenSize);
/// Moves a window that is (partly) under the notch, the Dynamic Island or the home indicator into GetWindowArea. Only
/// for the place a window starts at: the player may drag it anywhere on the screen afterwards
void keepInWindowArea(IngameWindow& wnd);
/// A window with the skin gets the layout of another classic size (e.g. the music player for the other orientation):
/// it is made a window that is built with the sizes of the classic window again. The caller places its controls
/// with classic positions and sizes and calls ApplySkin().
void restartSkin(IngameWindow& wnd, const Extent& classicFullSize);
/// Is the window (or the window the control belongs to) built with the sizes of the classic window and converted
/// when it is shown?
bool isSkinPending(const Window& wnd);
/// A position in the window (relative to its upper left corner) as in the classic window, placed in the window with
/// the skin. For windows that draw or move something with fixed coordinates after they were converted
DrawPoint skinPos(const Window& wnd, const DrawPoint& classicPos);
/// A length of the classic window in the window with the skin
unsigned skinLength(const Window& wnd, unsigned classicLength);
/// Same for a value that may be negative (an offset)
int skinValue(const Window& wnd, int classicValue);
/// Size of the window (including its frame) with the skin for the size it has as the classic window. For windows that
/// change their size after they were built
Extent skinWindowSize(const Window& wnd, const Extent& classicSize);
/// The size the window has as the classic window (its size when the window was built), also after it was converted
Extent classicSize(const Window& wnd);
/// The classic size of a window (as it is built), reduced so that its skin fits the screen at zoom 1. For windows
/// whose content cannot shrink (text that wraps at the width it is built with), so they are not wider than the screen
/// on a narrow device. Unchanged on a bigger screen.
Extent fitClassicWindowSize(const Extent& classicSize);
/// Same as SkinPos for a position on the screen: the window's position plus the classic position relative to it
DrawPoint skinPosAbs(const Window& wnd, const DrawPoint& classicScreenPos);
/// Draws what is drawn with the coordinates of the classic window (lines, rectangles, sprites) in the window with the
/// skin during its lifetime: Scales them with the zoom of the skin. Not for text, which has to stay fine
class SkinDrawScope
{
public:
    explicit SkinDrawScope(const Window& wnd);
    ~SkinDrawScope();
    SkinDrawScope(const SkinDrawScope&) = delete;
    SkinDrawScope& operator=(const SkinDrawScope&) = delete;

private:
    bool scaled_;
};
/// Makes the text of a text control as large as in the classic window enlarged by the zoom of the skin (for texts that
/// would look too small next to the large symbols, e.g. the amounts in the stock). Has an effect once the window
/// with the skin is converted
void enableTextZoom(Window& textCtrl);
/// Draws the text of the control enlarged around its position while it lives
class TextZoomScope
{
public:
    explicit TextZoomScope(const Window& textCtrl);
    ~TextZoomScope();
    TextZoomScope(const TextZoomScope&) = delete;
    TextZoomScope& operator=(const TextZoomScope&) = delete;

private:
    bool scaled_;
};
/// Adds an image button to a window that is converted when it is shown: its image is enlarged with it. Returns
/// nullptr for all other windows
ctrlButton* addSkinImageButton(Window& parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                               ITexture* image, const std::string& tooltip);
/// Same for an image. Returns nullptr for all other windows
ctrlImage* addSkinImage(Window& parent, unsigned id, const DrawPoint& pos, ITexture* image, const std::string& tooltip);
/// Zoom of the controls of the window with the skin, 1 for windows without it
float getSkinZoom(const Window& wnd);
/// A length of the classic window multiplied with a zoom, rounded to whole pixels
unsigned zoomLength(unsigned length, float zoom);
/// Size of the close and minimize buttons of a window with the skin, 0 for windows without it
unsigned getSkinButtonSize(const IngameWindow& wnd);
/// What the frame of the window shows. The states of the buttons are 0 (normal), 1 (the cursor is on it), 2 (pressed)
struct SkinFrameState
{
    bool isMoving;
    unsigned closeButton;
    unsigned pinOrMinimizeButton;
};
/// Draws the frame of a window with the skin (title bar, buttons, borders). Returns false for windows without it,
/// whose frame has to be drawn as always
bool drawSkinFrame(IngameWindow& wnd, const SkinFrameState& state);
/// A window without a frame that covers the whole screen (the addon settings on touch devices): no title bar, no
/// borders, and it can not be moved
bool isFullScreenWindow(const IngameWindow& wnd);
/// Adds the button of a tab. In the skin the image is centered in the upper part of the button (imageAreaHeight, the
/// strip below the tabs covers the rest) and enlarged like the button (hard pixels, as large as in the original
/// window). 0 for the whole button as always
ctrlButton* addTabButton(Window& tabs, unsigned id, const DrawPoint& pos, const Extent& size, ITexture* image,
                         const std::string& tooltip, unsigned imageAreaHeight);
/// Adds a button whose image is enlarged by the zoom (hard pixels). Zoom 1 is an ordinary image button
ctrlButton* addZoomedImageButton(Window& parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                                 ITexture* image, const std::string& tooltip, float zoom);
/// Adds the button of a player portrait: the image at its own size (hard pixels), centered
ctrlButton* addPortraitButton(Window& parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                              ITexture* image);
/// Draws the building in a cell of the skin with its large image. Returns false if there is none (in a classic window
/// or for a building made differently): the caller draws its small icon
bool drawFineBuildingIcon(Nation nation, BuildingType type, const Rect& cell, unsigned color);

// Controls (TouchLayout): minimum heights for fingers and the distances between controls
/// Clean up touch layout metadata when a child control is removed from parent
void onControlRemoved(Window& parent);
/// Called before a control is scaled to a new screen size
void beforeRescale(Window& ctrl);
/// Called after a control was scaled to a new screen size to restore touch minimum sizes
void afterRescale(Window& ctrl);
/// Give the control the minimum height for fingers, although it is no button (e.g. a read-only field next to buttons)
void forceMinHeight(Window& ctrl);
/// Maximum height of the list of a combo box: rows larger than the font show as many items as with the font height,
unsigned short comboListMaxHeight(unsigned short maxHeight, unsigned rowHeight, unsigned fontHeight);

/// Where the list of a combo box goes: how high it is and whether it opens above the combo box
struct ComboListPlace
{
    unsigned short height;
    bool above;
};
/// Place the list of a combo box (whose box spans comboTop to comboBottom on the screen) so that all of it is inside
/// the safe area of the screen: below the box if it fits, else on the side with more space, with whole rows only.
/// The list scrolls itself if it has more rows than fit there, also on a small screen. Without a touch device the list
/// keeps its wanted height below the box.
ComboListPlace placeComboList(unsigned wantedHeight, unsigned rowHeight, int comboTop, int comboBottom);

// On-screen keyboard (TouchKeyboard)
/// Area that has to stay visible above the on-screen keyboard: the window of the field, as far as possible
Rect areaAboveKeyboard(const ctrlEdit& edit);

// Desktops: keep the enlarged controls apart
/// Called when desktop becomes active to create and apply its touch page
void onDesktopActivated(Desktop& desktop);
/// Called before drawing desktop to refresh touch layout if needed
void onDesktopDraw(Desktop& desktop);
/// Called when the screen size changed to re-layout the active desktop page
void onDesktopResized(Desktop& desktop);
/// Draw the background so narrow (portrait) screens cut off the sides instead of compressing the image.
/// Returns false if the caller has to draw it
bool drawBackground(const Desktop& desktop, glArchivItem_Bitmap& background);
/// Where dskCredits draws what it draws at fixed positions on desktops: the title of a page, its lines in two columns
/// and the picture. On a narrow touch screen the credits are laid out for it (smaller font for the lines, columns
/// within the safe area, the picture below the text).
struct CreditsMetrics
{
    /// Narrow screen: the lines use the normal font, the picture comes below the text
    bool compact;
    int titleX, titleY;
    /// x of the two columns of lines
    std::array<int, 2> columnX;
    /// y of the first line
    int lineY;
    /// Right end of the area for the title, and the lowest y the picture may reach (the "Back" button)
    int right, bottom;
};
/// The metrics for a screen and its safe area (a pure function), and for the screen of the video driver
CreditsMetrics computeCreditsMetrics(const Extent& screenSize, const Rect& safeArea, unsigned largeFontHeight);
CreditsMetrics getCreditsMetrics();
/// Where the picture of a credits page goes (its upper left corner) when the text above it ends at textBottom, nothing
/// if it has no room
std::optional<DrawPoint> placeCreditsPicture(const CreditsMetrics& metrics, const Extent& screenSize, int textBottom,
                                             const Extent& pictureSize);
/// Screen x of the left edge of the ship in the background of the RTTR menus (see DrawBackground) for a desktop that
/// covers `desktopArea`. Menu pages keep their logo and buttons left of it (minus menuShipGap) where there is room.
int menuShipLeftEdge(const Rect& desktopArea);
/// Distance the logo and the buttons keep to the left edge of the ship
constexpr int menuShipGap = 8;

// Game borders (GameBorders): the border graphics can only be built for at least 640x480, but a phone in portrait
// has a narrower view
/// Size to build the borders for: at least 640x480
Extent getBorderBuildSize(const Extent& viewSize);
/// Draws the upper or lower border (placed at y) if it is wider than the screen: the left and the right half, so both
/// corners are visible. Returns false if it fits (or without the touch UI), the caller draws it as always
bool drawNarrowBorder(glArchivItem_Bitmap& border, int y, int screenWidth);
/// Keep the size of the menu buttons (design y positions with their IDs) and hide texts that do not fit
void layoutMenuButtons(dskMenuBase& menu, const std::vector<std::pair<unsigned, int>>& buttons);

// Chat window: send button and keyboard right away
/// Add the send button and focus the chat input for touch keyboards
void onChatCreated(iwChat& chat, ctrlEdit& edit);
/// Draw/update touch chat input state before painting the edit control
void onChatPaint(ctrlEdit& edit);

// Options page (OptionsLayout): higher rows for fingers
/// Row height and positions on the pages as on the desktop: Adapt them for fingers
void adaptOptionsMetrics(int& rowHeight, DrawPoint& optionRowsStartPosition, DrawPoint& tabButtonsStartPosition);

// Main selection (MainMenuTiles): pause and game speed right of the scroll (diplomacy)
/// Height the window grows by for the extra row (building sequence and economic progress, if there)
unsigned mainMenuRowHeight(const GameWorldView& gwv);
/// Position of the button of iwMainMenu with this ID: the scroll moves left, two others move into the extra row
DrawPoint mainMenuButtonPos(unsigned ctrlId, const DrawPoint& classicPos);
/// Add the pause and game-speed buttons to the extra row of iwMainMenu
void addMainMenuRow(IngameWindow& wnd, GameWorldView& gwv);
/// A button of the extra row was clicked
bool handleMainMenuButton(unsigned ctrlId, GameWorldView& gwv);

/// Action window (HouseLabels): the button for house names and productivity steps through nothing, names,
/// productivity, both. Returns true if it did (the window stays open), false to use the upstream behavior
bool cycleHouseLabels(GameWorldView& gwv);

// Map generator (PageMapGenerator): a window or a full screen page with a preview of the map
/// Called at the end of the constructor of the window: adds the preview, the button for a random map and the
/// scrolling page (touch devices only)
void setupMapGenerator(iwMapGenerator& wnd);
/// A button of the window was clicked. Returns true if the touch page handled it (the "Random Map" button), false to
/// use the upstream behavior
bool handleMapGeneratorButton(iwMapGenerator& wnd, unsigned ctrlId);

// Load and save game (PageSaveLoad) and replay list (PagePlayReplay): a window or a full screen page
/// Called at the end of the constructor of iwSaveLoad (the window for loading and saving): adds the Back button of the
/// full screen page and lays the window out (touch devices only)
void setupSaveLoadWindow(iwSaveLoad& wnd);
/// A button of the window was clicked. Returns true if the touch page handled it (Back), false to use the upstream
/// behavior
bool handleSaveLoadButton(iwSaveLoad& wnd, unsigned ctrlId);
/// Called at the end of the constructor of iwPlayReplay (touch devices only)
void setupPlayReplayWindow(iwPlayReplay& wnd);

// Connect dialogs (PageConnect): login to the online lobby, "Create Game" and "Join Game". A window with large controls
// if it fits above the room of a typical keyboard, else a full screen page.
/// Called at the end of the constructor: adds the touch controls (Back only if `addBack`) and lays the window out
void setupConnectWindow(IngameWindow& wnd, const ConnectSpec& spec, bool addBack);
/// A button of the window was clicked. Returns true if the touch page handled it (Back), false to use the upstream
/// behavior
bool handleConnectButton(IngameWindow& wnd, unsigned ctrlId);
/// Lay the window out for the current screen (also called by the watcher when the status or the keyboard changes)
void layoutConnect(IngameWindow& wnd, const ConnectSpec& spec);

// Campaign selection (PageCampaign): the image of a campaign that the desktop draws itself
/// Draw the image at the place the page of the desktop has for it (see MenuPage::ImageRect): fitted into it with its
/// aspect ratio, centered and clipped to the visible part of the page. Returns false if the desktop has no such page,
/// the caller draws the image as always then
bool drawPageImage(Desktop& desktop, ITexture& image);

/// Load saved lobby credentials from platform-native secure storage, if present
void loadLobbyCredentials(std::string& name, std::string& password);
/// Save or clear lobby credentials in platform-native secure storage. Returns true if the password is stored natively
bool saveLobbyCredentials(const std::string& name, const std::string& password, bool savePassword);

#else

constexpr bool enabled = false;

constexpr bool isTouchDevice()
{
    return false;
}

constexpr bool isTouchInput()
{
    return false;
}
constexpr bool isFinger(const MouseCoords&)
{
    return false;
}
inline void updateInput(const MouseCoords&) {}
constexpr bool clickSoundOnDown(const MouseCoords&)
{
    return true;
}
inline void onPointerMoved(const MouseCoords&) {}
constexpr bool takeTapClick(const MouseCoords&, unsigned)
{
    return false;
}
inline void keepTouchInput(const MouseCoords&) {}
constexpr bool hidesCursor()
{
    return false;
}

constexpr bool onTapFingerDown(const MouseCoords&, unsigned, Position&)
{
    return false;
}
constexpr bool onTapFingerMoved(const MouseCoords&)
{
    return false;
}
inline void moveToLastPosition(Desktop&) {}
constexpr bool isEmptyGameField(const Desktop&, const Position&, const Position&)
{
    return false;
}
constexpr bool onEmptyFieldTwoFingerTap(const Desktop&, bool, unsigned, const Position&)
{
    return false;
}
inline void cancelTap() {}
inline void onTapPinchStep() {}
inline void startWindowGesture() {}
constexpr bool inWindowGesture()
{
    return false;
}
constexpr TwoFingerTapResult onTapFingerUp(const MouseCoords&, unsigned, Position&, Position&)
{
    return TwoFingerTapResult::None;
}

constexpr bool placeTooltip(const Position&, const Extent&, const Extent&, DrawPoint&)
{
    return false;
}
constexpr bool isTooltipDue(unsigned, unsigned)
{
    return true;
}
inline void resetTooltipDelay() {}
inline void showTooltipNow() {}
constexpr bool toggleTappedTooltip(const void*, const Rect&, unsigned, unsigned)
{
    return true;
}
inline void onTooltipTouchDown() {}
constexpr bool consumeCancelledTappedTooltip()
{
    return false;
}
constexpr bool placeTappedTooltip(const void*, const Extent&, const Extent&, DrawPoint&)
{
    return false;
}
constexpr bool isTooltipExpired(const void*, unsigned)
{
    return false;
}

constexpr bool dragsSliders()
{
    return false;
}

inline void onWindowShown(IngameWindow&) {}
inline Rect extendHitBounds(const Rect& bounds, bool)
{
    return bounds;
}
inline IngameWindow* findWindowByButtonArea(const std::list<std::unique_ptr<IngameWindow>>&, const Position&)
{
    return nullptr;
}
inline void onTitlePressed(IngameWindow&) {}
inline void onTitleReleased(IngameWindow&) {}
constexpr bool moveWindowUnderFinger(IngameWindow&, const DrawPoint&)
{
    return false;
}

inline Extent initSkin(IngameWindow&, const Extent& size, Extent&, Extent&)
{
    return size;
}
constexpr void applySkin(IngameWindow&) {}
inline void centerOnShow(IngameWindow&) {}
constexpr void onScreenResized(IngameWindow&) {}
constexpr bool keepWindowPlace(IngameWindow&, const DrawPoint&, const Extent&, const Extent&)
{
    return false;
}
constexpr void restartSkin(IngameWindow&, const Extent&) {}
inline Rect getWindowArea(const Extent& screenSize)
{
    return Rect(DrawPoint(0, 0), screenSize);
}
constexpr void keepInWindowArea(IngameWindow&) {}
constexpr bool isSkinPending(const Window&)
{
    return false;
}
constexpr DrawPoint skinPos(const Window&, const DrawPoint& classicPos)
{
    return classicPos;
}
constexpr unsigned skinLength(const Window&, unsigned classicLength)
{
    return classicLength;
}
constexpr int skinValue(const Window&, int classicValue)
{
    return classicValue;
}
inline Extent skinWindowSize(const Window&, const Extent& classicSize)
{
    return classicSize;
}
inline Extent classicSize(const Window& wnd)
{
    return wnd.getSize();
}
inline Extent fitClassicWindowSize(const Extent& classicSize)
{
    return classicSize;
}
constexpr DrawPoint skinPosAbs(const Window&, const DrawPoint& classicScreenPos)
{
    return classicScreenPos;
}
class SkinDrawScope
{
public:
    explicit SkinDrawScope(const Window&) {}
    ~SkinDrawScope() = default;
    SkinDrawScope(const SkinDrawScope&) = delete;
    SkinDrawScope& operator=(const SkinDrawScope&) = delete;
};
constexpr void enableTextZoom(Window&) {}
class TextZoomScope
{
public:
    explicit TextZoomScope(const Window&) {}
    ~TextZoomScope() = default;
    TextZoomScope(const TextZoomScope&) = delete;
    TextZoomScope& operator=(const TextZoomScope&) = delete;
};
constexpr ctrlButton* addSkinImageButton(Window&, unsigned, const DrawPoint&, const Extent&, TextureColor, ITexture*,
                                         const std::string&)
{
    return nullptr;
}
constexpr ctrlImage* addSkinImage(Window&, unsigned, const DrawPoint&, ITexture*, const std::string&)
{
    return nullptr;
}
constexpr float getSkinZoom(const Window&)
{
    return 1.f;
}
constexpr unsigned zoomLength(unsigned length, float)
{
    return length;
}
constexpr unsigned getSkinButtonSize(const IngameWindow&)
{
    return 0;
}
constexpr bool isFullScreenWindow(const IngameWindow&)
{
    return false;
}
struct SkinFrameState
{
    bool isMoving;
    unsigned closeButton;
    unsigned pinOrMinimizeButton;
};
constexpr bool drawSkinFrame(IngameWindow&, const SkinFrameState&)
{
    return false;
}
inline ctrlButton* addTabButton(Window& tabs, unsigned id, const DrawPoint& pos, const Extent& size, ITexture* image,
                                const std::string& tooltip, unsigned)
{
    return tabs.addImageButton(id, pos, size, TextureColor::Red1, image, tooltip);
}
inline ctrlButton* addZoomedImageButton(Window& parent, unsigned id, const DrawPoint& pos, const Extent& size,
                                        TextureColor tc, ITexture* image, const std::string& tooltip, float)
{
    return parent.addImageButton(id, pos, size, tc, image, tooltip);
}
inline ctrlButton* addPortraitButton(Window& parent, unsigned id, const DrawPoint& pos, const Extent& size,
                                     TextureColor tc, ITexture* image)
{
    return parent.addImageButton(id, pos, size, tc, image);
}
constexpr bool drawFineBuildingIcon(Nation, BuildingType, const Rect&, unsigned)
{
    return false;
}

inline void onControlRemoved(Window&) {}
inline void beforeRescale(Window&) {}
inline void afterRescale(Window&) {}
inline void forceMinHeight(Window&) {}
constexpr unsigned short comboListMaxHeight(unsigned short maxHeight, unsigned, unsigned)
{
    return maxHeight;
}
struct ComboListPlace
{
    unsigned short height;
    bool above;
};
constexpr ComboListPlace placeComboList(unsigned wantedHeight, unsigned, int, int)
{
    return {static_cast<unsigned short>(wantedHeight), false};
}

inline Rect areaAboveKeyboard(const Window& edit)
{
    return edit.getDrawRect();
}

inline void onDesktopActivated(Desktop&) {}
inline void onDesktopDraw(Desktop&) {}
inline void onDesktopResized(Desktop&) {}
constexpr bool drawBackground(const Desktop&, glArchivItem_Bitmap&)
{
    return false;
}
/// The credits of the desktops: the fixed positions of the original
struct CreditsMetrics
{
    bool compact;
    int titleX, titleY;
    std::array<int, 2> columnX;
    int lineY;
    int right, bottom;
};
constexpr CreditsMetrics getCreditsMetrics()
{
    return CreditsMetrics{false, 40, 100, {60, 410}, 150, 0, 0};
}
inline std::optional<DrawPoint> placeCreditsPicture(const CreditsMetrics&, const Extent& screenSize, int, const Extent&)
{
    return DrawPoint(static_cast<int>(screenSize.x) - 300, 70);
}
constexpr Extent getBorderBuildSize(const Extent& viewSize)
{
    return viewSize;
}
constexpr bool drawNarrowBorder(glArchivItem_Bitmap&, int, int)
{
    return false;
}
inline void layoutMenuButtons(dskMenuBase&, const std::vector<std::pair<unsigned, int>>&) {}

inline void onChatCreated(iwChat&, ctrlEdit&) {}
inline void onChatPaint(ctrlEdit&) {}

inline void adaptOptionsMetrics(int&, DrawPoint&, DrawPoint&) {}

constexpr unsigned mainMenuRowHeight(const GameWorldView&)
{
    return 0;
}
inline DrawPoint mainMenuButtonPos(unsigned, const DrawPoint& classicPos)
{
    return classicPos;
}
inline void addMainMenuRow(IngameWindow&, GameWorldView&) {}
constexpr bool handleMainMenuButton(unsigned, GameWorldView&)
{
    return false;
}
constexpr bool cycleHouseLabels(GameWorldView&)
{
    return false;
}

inline void setupMapGenerator(iwMapGenerator&) {}
constexpr bool handleMapGeneratorButton(iwMapGenerator&, unsigned)
{
    return false;
}

inline void setupSaveLoadWindow(iwSaveLoad&) {}
constexpr bool handleSaveLoadButton(iwSaveLoad&, unsigned)
{
    return false;
}
inline void setupPlayReplayWindow(iwPlayReplay&) {}
inline void setupConnectWindow(IngameWindow&, const ConnectSpec&, bool) {}
constexpr bool handleConnectButton(IngameWindow&, unsigned)
{
    return false;
}
inline void layoutConnect(IngameWindow&, const ConnectSpec&) {}

constexpr bool drawPageImage(Desktop&, ITexture&)
{
    return false;
}

inline void loadLobbyCredentials(std::string&, std::string&) {}
constexpr bool saveLobbyCredentials(const std::string&, const std::string&, bool)
{
    return false;
}

#endif

} // namespace touch
