// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ReplayEvent.h"
#include "ReplayStatisticSample.h"
#include <optional>
#include <set>
#include <utility>
#include <vector>

class GameWorld;

/// Collects events and statistics of a replay while it is played, to show them on the timeline
class ReplayTimeline
{
public:
    /// Prepare the world before the first GF: Attacks are recognized by the post messages players get
    static void addPostBoxes(GameWorld& world);

    /// Record what happened in the GF the world just executed. Must be called after every GF
    void update(const GameWorld& world);

    /// GF the recording started at, empty before the first update
    std::optional<unsigned> getStartGF() const
    {
        return statistics_.empty() ? std::nullopt : std::optional<unsigned>(statistics_.front().gf);
    }
    /// Sorted by GF
    const std::vector<ReplayEvent>& getEvents() const { return events_; }
    /// Sorted by GF, one sample at the start and then one each time the game updates its statistics
    const std::vector<ReplayStatisticSample>& getStatistics() const { return statistics_; }
    /// The latest sample taken at or before the given GF, nullptr if there is none
    const ReplayStatisticSample* getStatisticAt(unsigned gf) const;

private:
    /// Add an event for each pair of players where one attacked the other for the first time in this GF
    void checkAttacks(const GameWorld& world, unsigned gf);

    std::vector<ReplayEvent> events_;
    std::vector<ReplayStatisticSample> statistics_;
    /// Pairs of attacker and attacked player that were reported already
    std::set<std::pair<unsigned, unsigned>> attacks_;
    /// Indexed by player id
    std::vector<bool> wasDefeated_;
};
