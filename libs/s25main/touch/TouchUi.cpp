// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/TouchUi.h"
#include <boost/predef/os.h>

namespace touch {
namespace {
    bool& touchDevice()
    {
        static bool value = BOOST_OS_IOS != 0;
        return value;
    }
} // namespace

bool isTouchDevice()
{
    return touchDevice();
}

TouchDeviceOverride::TouchDeviceOverride(bool isTouchDevice) : oldValue_(touchDevice())
{
    touchDevice() = isTouchDevice;
}

TouchDeviceOverride::~TouchDeviceOverride()
{
    touchDevice() = oldValue_;
}

} // namespace touch
