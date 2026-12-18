// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ctrlMinimap.h"
#include <optional>

class GameWorldView;
class IngameMinimap;
struct MouseCoords;
class Window;

/// Minimap-Control für Ingame
class ctrlIngameMinimap : public ctrlMinimap
{
    /// Zeiger auf Minimap (die im Spiel dauerhaft!! gespeichert werden muss)
    IngameMinimap& minimap;
    /// Referenz auf GameWorldView, für das Gescrolle
    GameWorldView& gwv;
    /// Finger drag is actively panning the map
    bool isDragging_ = false;
    /// Where a finger went down on the map (touch): wait for a drag or single-finger tap release
    std::optional<Position> fingerDownPos_;

    void moveTo(const Position& pos);

public:
    ctrlIngameMinimap(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, const Extent& padding,
                      IngameMinimap& minimap, GameWorldView& gwv);

    /// Zeichnet die MapPreview
    void drawImpl() override;

    void setActive(bool activate = true) override;
    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;

    /// Die einzelnen Dinge umschalten
    void toggleTerritory();
    void toggleHouses();
    void toggleRoads();
};
