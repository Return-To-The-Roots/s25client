// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "gameTypes/StatisticTypes.h"
#include <chrono>
#include <functional>
#include <optional>
#include <vector>

class GameWorldView;
class ctrlText;
struct ReplayEvent;

/// Controls for playing a replay: Play/pause, speed, view & fog of war, a timeline to jump forward with markers
/// for notable events and the statistics of the whole replay below it
class iwReplayControl final : public IngameWindow
{
public:
    /// Called when the fog of war shall be hidden (true) or shown (false)
    using FoWSetter = std::function<void(bool hideFoW)>;

    iwReplayControl(GameWorldView& gwv, FoWSetter setFoWHidden);
    ~iwReplayControl() override;

private:
    iwReplayControl(GameWorldView& gwv, FoWSetter setFoWHidden, bool hasSavedPos);

    void msgButtonClick(unsigned ctrlId) override;
    void msgComboSelectItem(unsigned ctrlId, unsigned selection) override;
    void msgCheckboxChange(unsigned ctrlId, bool checked) override;
    void msgOptionGroupChange(unsigned ctrlId, unsigned selection) override;
    bool msgLeftDown(const MouseCoords& mc) override;
    void msgMsgBoxResult(unsigned msgboxId, MsgboxResult mbr) override;
    void msgPaintBefore() override;
    void drawContent() override;

    /// Update the controls to match changes done elsewhere, e.g. by keyboard shortcuts
    void updateControls();
    /// Expand or collapse the statistics part, keeping the bottom edge of the window in place
    void setStatisticsShown(bool show);

    /// Absolute rectangle of the bar showing the timeline
    Rect getTimelineRect() const;
    /// Area that reacts to clicks on the timeline, including the event markers
    Rect getTimelineClickRect() const;
    /// Remember the mouse position if it is above the timeline or the diagram
    void updateHoverPos();
    /// Absolute rectangle of the statistic diagram, has the same horizontal extent as the timeline
    Rect getDiagramRect() const;
    /// Absolute x coordinate of the GF on the timeline, clamped to the timeline
    int gfToX(unsigned gf) const;
    /// GF at the absolute x coordinate on the timeline, clamped to the replay length
    unsigned xToGF(int x) const;
    /// GF at the start of the timeline: Where recording started, which may be later than 0 for savegames
    unsigned getFirstGF() const;
    /// GF at the end of the timeline, always after getFirstGF()
    unsigned getEndGF() const;
    /// The event whose marker is at the given position, if any
    const ReplayEvent* getEventAt(const Position& pos) const;
    /// Absolute rectangle of the marker of the event
    Rect getMarkerRect(const ReplayEvent& event) const;
    /// Text for the info line, including the time of the event
    std::string describeEvent(const ReplayEvent& event) const;
    /// Ask whether to fast forward to the GF and do so if confirmed
    void askFastForward(unsigned gf);
    /// Fast forward to the GF while showing the progress. Blocks until done
    void jumpTo(unsigned gf);

    /// Draw the bar with the played part, ticks, event markers and the current position
    void drawTimeline();
    /// Draw a vertical line through the timeline at the absolute x coordinate
    void drawCursor(const Rect& timeline, int x, unsigned color);
    /// Draw the diagram of the selected statistic and the legend with the values at the current or hovered GF
    void drawStatistics();

    GameWorldView& gwv_;
    FoWSetter setFoWHidden_;
    /// Player ids of the entries of the view combobox
    std::vector<unsigned> viewPlayers_;
    /// GF length of each speed button
    std::vector<std::chrono::milliseconds> speeds_;

    ctrlText* txtTime_;
    ctrlText* txtInfo_;
    ctrlText* txtStatHeader_;
    StatisticType statType_;
    bool showStatistics_;
    Extent collapsedSize_;
    Extent expandedSize_;
    /// Mouse position if it is above the timeline or diagram
    std::optional<Position> hoverPos_;
    /// GF to fast forward to once the user confirmed it
    std::optional<unsigned> pendingSkipGF_;
    /// GF being fast forwarded to right now
    std::optional<unsigned> skipTargetGF_;
};
