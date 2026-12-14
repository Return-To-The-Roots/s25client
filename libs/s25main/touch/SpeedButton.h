// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/ZoomedImageButton.h"

namespace touch {

/// Button with the runner of the speed indicator. Shows the current game speed as a number on it: yellow and
/// positive if faster than normal, red and negative if slower, nothing at normal speed
class SpeedButton : public ZoomedImageButton
{
public:
    using ZoomedImageButton::ZoomedImageButton;

protected:
    void drawContent() const override;
};

} // namespace touch
