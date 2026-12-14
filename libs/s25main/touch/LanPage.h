// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/MenuPage.h"

class dskLAN;

namespace touch {

// IDs of dskLAN (dskLAN.cpp enum, checked by a test)
constexpr unsigned lanBackId = 3;
constexpr unsigned lanConnectId = 4;
constexpr unsigned lanAddServerId = 5;
constexpr unsigned lanServerTableId = 6;

/// Touch page of the list of LAN games (dskLAN). On wide screens the table is on the left and the buttons are a
/// column on the right as in the design. Otherwise the table fills the screen above the buttons, which are a footer of
/// one or two rows. The table scrolls itself.
class LanPage : public MenuPage
{
public:
    explicit LanPage(dskLAN& desktop);
    void layout(Desktop& desktop) override;

private:
    dskLAN& dsk_;
};

} // namespace touch
