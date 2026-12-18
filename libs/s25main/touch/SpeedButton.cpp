// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/SpeedButton.h"
#include "Loader.h"
#include "helpers/toString.h"
#include "network/GameClient.h"
#include "ogl/glFont.h"
#include "gameData/GameConsts.h"
#include <chrono>
#include <cstdlib>

namespace touch {

void SpeedButton::drawContent() const
{
    ZoomedImageButton::drawContent();

    // Same steps as the speed indicator in the upper right corner of the game
    using namespace std::chrono_literals;
    const int speedStep = static_cast<int>(REFERENCE_SPEED / 10ms) - static_cast<int>(GAMECLIENT.getGFLength() / 10ms);
    if(speedStep == 0)
        return;
    const std::string text = (speedStep > 0 ? "+" : "-") + helpers::toString(std::abs(speedStep));
    const bool pressed = (state == ButtonState::Pressed || isChecked) && isEnabled;
    const int shift = pressed ? 2 : 0;
    // The large font, as the number has to be readable at a glance
    const DrawPoint textPos(static_cast<int>(getSize().x) - 6 + shift, static_cast<int>(getSize().y) - 4 + shift);
    LargeFont->draw(getDrawPos() + textPos, text, FontStyle::RIGHT | FontStyle::BOTTOM,
                    speedStep > 0 ? COLOR_YELLOW : COLOR_RED);
}

} // namespace touch
