// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class iwSaveLoad;

namespace touch {

// IDs of the controls of iwSaveLoad (the anonymous enum in iwSave.cpp, repeated here and checked by a test)
constexpr unsigned saveLoadTableId = 0;
constexpr unsigned saveLoadFilenameId = 1;
constexpr unsigned saveLoadButtonId = 2;
/// Only in iwSave
constexpr unsigned saveLoadAutoSaveTextId = 3;
/// Only in iwSave
constexpr unsigned saveLoadAutoSaveComboId = 4;
constexpr unsigned saveLoadFolderTextId = 5;

// IDs of the controls that the touch page adds (behind the enum of iwSaveLoad)
/// "Back" of the full screen page (not visible in a window, which has the close button of its frame)
constexpr unsigned saveLoadBackId = 200;
/// Heading of a full screen page
constexpr unsigned saveLoadTitleId = 201;

/// Place all controls of the window for the current screen: a window if it fits, else a full screen page. Normally
/// called by the window itself when it is shown and when the screen changes.
void layoutSaveLoad(iwSaveLoad& wnd);

} // namespace touch
