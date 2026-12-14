// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// Running in the background on iOS: The system suspends an app shortly after it was moved to the background.
/// A background task grants some time (about 30s) to save the game and keep network games running.
namespace iosBackground {
/// Request background execution time. Safe to call repeatedly
void beginTask();
/// Give back the background execution time
void endTask();
/// True once when the granted background time is almost over
bool isTimeRunningOut();
/// Use an audio session category which lets the system keep the app running in the background while it plays sound
/// (requires the background mode "audio"). Otherwise use a category which mixes with other apps and lets the system
/// suspend the app
void setAudioKeepsAppAlive(bool keepAlive);
} // namespace iosBackground
