// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "FrameCounter.h"
#include <chrono>
#include <optional>

/// Chooses the frame rate for displays whose refresh rate can change while running (e.g. ProMotion):
/// The idle rate of the current screen while nothing moves, the maximum rate while something is animated that
/// should be smooth (scrolling, zooming, dragging) and shortly after that.
class DynamicFramerate
{
public:
    using clock = FrameCounter::clock;
    /// How long the maximum rate is kept after the last request, so it does not switch back and forth
    static constexpr std::chrono::milliseconds holdTime{250};

    explicit DynamicFramerate(int maxFramerate);

    int getMaxFramerate() const { return maxFramerate_; }
    /// Set the rate used while nothing moves. Limited to the maximum rate
    void setIdleFramerate(int fps);
    /// Use the maximum rate now and for holdTime
    void requestHigh(clock::time_point curTime);
    /// Get the rate to use for the frame at curTime
    int getTargetFramerate(clock::time_point curTime) const;

private:
    int maxFramerate_;
    int idleFramerate_;
    std::optional<clock::time_point> lastHighRequest_;
};
