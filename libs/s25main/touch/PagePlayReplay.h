// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class iwPlayReplay;

namespace touch {

// IDs of the controls of iwPlayReplay (the numbers used in iwPlayReplay.cpp, checked by a test)
constexpr unsigned replayTableId = 0;
constexpr unsigned replayStartId = 1;
constexpr unsigned replayClearId = 2;
constexpr unsigned replayDeleteSelectedId = 3;
constexpr unsigned replayBackId = 4;
constexpr unsigned replayDeleteInvalidId = 5;

// IDs of the controls that the touch page adds
/// Heading of a full screen page
constexpr unsigned replayTitleId = 200;
/// Invisible control that lays the page out again when the button "Delete Invalid" appears or changes its text
constexpr unsigned replayWatcherId = 201;

/// Place all controls of the window for the current screen: a window if it fits, else a full screen page. Normally
/// called by the window itself when it is shown and when the screen changes.
void layoutPlayReplay(iwPlayReplay& wnd);

} // namespace touch
