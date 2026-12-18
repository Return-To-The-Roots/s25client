// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "driver/ScreenInsets.h"

/// System UI of iOS around the game window
namespace iosScreen {
/// Parts of the window covered by the notch, the Dynamic Island, the home indicator or the on-screen keyboard, in
/// window points (UIKit coordinates). Zero when no window is available.
ScreenInsets getSafeAreaInsets();
/// Start to watch the on-screen keyboard (shown, hidden, changed size); getSafeAreaInsets() reports its height from
/// then on. Call it once, on the main thread, before a keyboard can appear.
void startObservingKeyboard();
} // namespace iosScreen
