// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace iosDisplayLoop {

/// Run the game loop driven by CADisplayLink on the main run loop so UIKit stays responsive between frames.
/// Calls step(userdata) once per display refresh until it returns false.
void run(bool (*step)(void*), void* userdata, int maxFps);

/// Update the preferred frame rate of the active display link (0 resets to the display maximum).
void setPreferredFrameRate(int fps);

} // namespace iosDisplayLoop
