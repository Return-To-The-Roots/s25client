// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef RTTR_TOUCH_UI
#    include <functional>
#    include <map>
#    include <memory>
#    include <vector>
#endif

class Window;

namespace touch {

/// Gives the touch module access to the touch state and the scale flag of a Window
struct WindowAccess;

#ifdef RTTR_TOUCH_UI

class MenuPage;

/// Touch layout state of a control, stored in each Window
struct ControlState
{
    // Defined in MenuPage.cpp where MenuPage is a complete type (for the unique_ptr)
    ControlState();
    ~ControlState();
    ControlState(const ControlState&) = delete;
    ControlState& operator=(const ControlState&) = delete;

    /// Set if a scroll panel took the control over (Adopt): it is drawn, clipped and hit inside of this window (the
    /// content of the panel), while its parent still gets all of its messages
    Window* layoutParent = nullptr;
    /// Owner side: controls of this window that a scroll panel took over, by id, and the window that holds them now
    std::map<unsigned, Window*> adoptedHosts;
    /// Owner side: ids of controls that are taken over by this panel as soon as they are added (e.g. rows that are
    /// rebuilt)
    std::function<bool(unsigned)> autoAdopt;
    Window* autoAdoptHost = nullptr;
    /// Owner side: the touch layout of a desktop (MenuPage), if it has one
    std::unique_ptr<MenuPage> page;
    /// The page of the desktop was looked for (it may be none)
    bool pageCreated = false;

    /// Height added so a finger can hit the control, 0 if none
    unsigned extraHeight = 0;
    /// Vertical shift by the touch layout of the parent
    int shiftY = 0;
    /// Give the minimum height also to a control that is not in the list of controls for fingers
    bool forceMinHeight = false;
    /// Controls were added or removed since the last layout (only used by the top level window)
    bool layoutDirty = false;
    /// Zoom of the content of a window with the skin (WindowSkin), 0 for all others
    float skinZoom = 0.f;
    /// The window covers the whole screen without a frame (IsFullScreenWindow)
    bool fullScreen = false;
    /// A window that lays itself out (SkinKind::SelfLaidOut): called when it is shown and when the screen changes
    std::function<void()> selfLayout;
    /// Such a window was put on the screen as a window (centered the first time) and keeps its place from then on
    bool selfPlaced = false;
    /// Height of the on-screen keyboard that the window was placed for (PlaceSelfLaidOutWindow with aboveKeyboard)
    unsigned placedKeyboard = 0;
    /// The window got the skin when it was created but is built with the sizes of the classic window until it is
    /// shown (ApplySkin)
    bool skinPending = false;
    /// Zoom of the text of a text control in a window with the skin: -1 while the window is not converted yet, 0 for
    /// no zoom (the default)
    float textZoom = 0.f;
    /// Where the cursor is to be moved to (relative to the window as the classic window was built) when the window
    /// is converted: the window asked for it before. Valid if hasPendingCursor
    bool hasPendingCursor = false;
    int pendingCursorX = 0, pendingCursorY = 0;
    /// Size of the window as the classic window, after the skin was applied
    unsigned classicWidth = 0, classicHeight = 0;
    /// Width and height of the frame of the classic window (both borders, upper and lower bar)
    unsigned classicFrameWidth = 0, classicFrameHeight = 0;
    /// Origin of the content of a window with the skin (where the controls start), before and after it was applied.
    /// Set when the skin was applied
    int skinClassicOriginX = 0, skinClassicOriginY = 0;
    int skinOriginX = 0, skinOriginY = 0;
    /// The window was created with an automatic placement (last-or-center, center, next to the mouse): it is centered
    /// on the screen when its skin is applied, regardless of a remembered or mouse position
    bool centerOnShow = false;
    /// Position of the window when its title bar was pressed (to tell a tap from dragging)
    int titlePressX = 0, titlePressY = 0;
    /// Where the window was put when the screen last changed its size (KeepWindowPlace) and the share of the free
    /// space of the screen in front of it, so turning the device back brings the window back to the same place
    bool hasPlace = false;
    int placedX = 0, placedY = 0;
    double placeShareX = 0.5, placeShareY = 0.5;
};

/// Called after ctrl was added to parent: Makes it high enough for fingers if needed
void onControlAdded(Window& parent, Window& ctrl);

// Adopted controls (Adopt.h): the hooks of Window use these to find controls that a scroll panel holds for the owner
/// The control with the id that a panel took over from owner, or nullptr
const Window* findAdoptedCtrl(const Window& owner, unsigned id);
/// All controls that panels took over from owner
std::vector<Window*> adoptedCtrls(const Window& owner);
/// Delete the control with the id that a panel took over from owner
void deleteAdoptedCtrl(Window& owner, unsigned id);

#else

struct ControlState
{};

inline void onControlAdded(Window&, Window&) {}

#endif

} // namespace touch
