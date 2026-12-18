// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DynamicFramerate.h"
#include <algorithm>

DynamicFramerate::DynamicFramerate(int maxFramerate) : maxFramerate_(maxFramerate), idleFramerate_(maxFramerate) {}

void DynamicFramerate::setIdleFramerate(int fps)
{
    idleFramerate_ = std::clamp(fps, 1, maxFramerate_);
}

void DynamicFramerate::requestHigh(clock::time_point curTime)
{
    lastHighRequest_ = curTime;
}

int DynamicFramerate::getTargetFramerate(clock::time_point curTime) const
{
    if(lastHighRequest_ && curTime - *lastHighRequest_ < holdTime)
        return maxFramerate_;
    return idleFramerate_;
}
