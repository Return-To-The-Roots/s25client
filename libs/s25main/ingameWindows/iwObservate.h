// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "gameTypes/MapCoordinates.h"
#include <boost/signals2.hpp>

class GameWorldView;
struct MouseCoords;
struct ScreenResizeEvent;

/// Observing window (shows a part of the world in an extra window)
class iwObservate : public IngameWindow
{
    /// View of parent GUI element
    GameWorldView& parentView;
    /// View shown in this window
    GameWorldView* view;

    const MapPoint selectedPt;
    DrawPoint lastWindowPos;

    // Scrolling
    bool isScrolling;
    Position scrollOrigin;

    unsigned zoomLvl;

    /// id of object currently followed or INVALID_ID
    unsigned followMovableId;

    boost::signals2::scoped_connection gwvSettingsConnection;

public:
    iwObservate(GameWorldView& gwv, MapPoint selectedPt);

private:
    void drawBackground() override;
    void msgButtonClick(unsigned ctrl_id) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    bool msgRightDown(const MouseCoords& mc) override;
    bool msgRightUp(const MouseCoords& mc) override;
    void msgTimer(unsigned ctrl_id) override;
    void msgScreenResize(const ScreenResizeEvent& sr) override;
    /// Index (0 small, 1 medium, 2 big) of the current size of the window
    unsigned getSizeIndex() const;
    /// Does the window with the size of the index fit on the screen? (With the skin of the touch UI the sizes are
    /// larger, a narrow screen has no space for the big ones)
    bool sizeFitsOnScreen(unsigned sizeIdx) const;
    /// Change the size of the window to the one of the index
    void changeSize(unsigned sizeIdx);
    /// Move view to the object we currently follow, return true if it can still be found
    bool moveToFollowedObj();
    bool moveToFollowedObj(MapPoint ptToCheck);
};
