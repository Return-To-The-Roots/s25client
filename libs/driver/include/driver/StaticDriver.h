// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Interface.h"
#include <vector>

namespace driver {

/// Generic function pointer, cast to the real type before calling
using StaticDriverFunction = void (*)();

/// A driver linked into the executable instead of being loaded at runtime (RTTR_STATIC_DRIVERS)
struct StaticDriver
{
    /// "video" or "audio"
    const char* type;
    GetDriverName_t* getName;
    /// Create{Video,Audio}Instance
    StaticDriverFunction createInstance;
    /// Free{Video,Audio}Instance
    StaticDriverFunction freeInstance;
};

/// Return all statically linked drivers. Implemented by the generated rttrStaticDrivers library
const std::vector<StaticDriver>& getStaticDrivers();

} // namespace driver
