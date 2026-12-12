// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// State changes of the app on mobile systems, which may suspend or kill the app in the background
enum class AppLifecycleEvent
{
    /// The app lost the focus (e.g. app switcher, incoming call). Rendering is no longer allowed
    Deactivated,
    /// The app is in the background and may be suspended or killed soon
    EnteredBackground,
    /// The time the system grants for running in the background is almost over
    BackgroundTimeRunningOut,
    /// The app is in the foreground and has the focus again
    Activated
};
