// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"

class Desktop;
class Window;
class dskMenuBase;

/// Layout of menus for fingers: minimum heights of controls and the distances between them.
/// Only part of the touch module (RTTR_TOUCH_UI), the core uses the hooks in TouchUi.h
namespace touch {

/// Minimum height of buttons and input fields in GUI pixels (0 if not a touch device). Depends on the GUI scale
unsigned minControlHeight();
/// The part of the screen that the notch, the Dynamic Island and the home indicator leave free (GUI pixels). At least
/// one pixel in each direction
Rect getSafeArea();
/// The safe area without the part that the on-screen keyboard covers (the same as GetSafeArea() while it is hidden).
/// A page that has text fields uses it to stay completely visible and compact above the keyboard instead of letting the
/// system push it out of the screen. At least one pixel high.
Rect getSafeAreaAboveKeyboard();
/// Height of the on-screen keyboard from the bottom edge of the screen in GUI pixels (0 while it is hidden)
unsigned getKeyboardHeight();
/// The height that a page with text fields keeps free at the bottom whether the keyboard is shown or not: the height of
/// the keyboard, at least the one that a typical keyboard has. A window placed above it does not move when the
/// keyboard comes or goes (0 on devices without touch).
unsigned getReservedKeyboardHeight();
/// The safe area without the reserved keyboard height (see GetReservedKeyboardHeight)
Rect getSafeAreaAboveReservedKeyboard();
/// Height of a typical on-screen keyboard, independent of the real one (0 on devices without touch). A layout decided
/// with it does not change when the keyboard comes and goes.
unsigned getTypicalKeyboardHeight();
/// The safe area above the typical keyboard (see GetTypicalKeyboardHeight)
Rect getSafeAreaAboveTypicalKeyboard();
/// Does the control need the minimum height to be hit with a finger? (buttons, check boxes, combo boxes, input fields
/// and progress bars)
bool wantsMinHeight(const Window& ctrl);
/// Do controls added to this window get the minimum height? (menus: windows scaling their controls, groups in them)
bool appliesMinHeights(const Window& parent);
/// Does this desktop keep its enlarged controls apart (see Arrange)? Not for desktops placing their controls themselves
bool arrangesControls(const Desktop& desktop);

/// Make the control at least MinControlHeight() high, grown around its center. Done only once until BeforeRescale
void applyMinHeight(Window& ctrl);
/// Height added by ApplyMinHeight, 0 if none
unsigned getExtraHeight(const Window& ctrl);
/// Move the control vertically as part of the layout of its parent
void shiftControl(Window& ctrl, int dy);
/// Undo ShiftControl
void resetShift(Window& ctrl);
/// Arrange the controls of the window (see Arrange) and clear the request from added or removed controls
void arrangeControls(Window& wnd);

/// Re-arrange the controls of a menu after they were enlarged for fingers (ApplyMinHeight).
///
/// The controls grow around their center, so buttons that were close together in the original design would touch or
/// overlap. This keeps the distances of the original: Controls below an enlarged one are pushed down (and, if the
/// bottom of the screen is reached, the ones above up). The distance between two controls grows with the height of
/// the controls, but never drops below a minimum, so buttons that belong together stay closer than unrelated ones.
/// Controls on the same line (e.g. a label and its input field, or buttons next to each other) move together.
/// Groups of controls (e.g. option groups) are arranged separately. If everything does not fit on the screen, the
/// distances are reduced step by step. Idempotent: Previous shifts are undone first.
void arrange(Window& parent, int screenHeight);

/// Place the version, address and copyright at the very bottom of a menu (just above the home indicator, inside the
/// safe area at the sides). Returns the top of the footer (everything of the menu has to stay above it). Without a
/// touch device it does nothing and returns the screen height.
int layoutMenuFooter(dskMenuBase& menu);

} // namespace touch
