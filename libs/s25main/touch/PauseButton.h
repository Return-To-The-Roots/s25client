// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlButton.h"

namespace touch {

/// Button that shows the pause symbol (two bars) as large as the button allows
class PauseButton : public ctrlButton
{
public:
    PauseButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                const std::string& tooltip);

protected:
    void drawContent() const override;
};

} // namespace touch
