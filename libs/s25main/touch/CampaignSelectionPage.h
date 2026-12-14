// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/MenuPage.h"
#include "touch/PageTools.h"
#include <optional>

class dskCampaignSelection;

namespace touch {

/// Touch page of the campaign selection (dskCampaignSelection). On wide screens the table is on the left and the
/// preview (map or image), the name and the description of the campaign are on the right; on narrow ones everything
/// is below each other in a scrolling middle. "Back" and "Continue" are always visible at the bottom.
class CampaignSelectionPage : public MenuPage
{
public:
    explicit CampaignSelectionPage(dskCampaignSelection& desktop);
    void layout(Desktop& desktop) override;
    /// The place of the preview on the screen and the visible part of the middle
    std::optional<std::pair<Rect, Rect>> imageRect() const override;
    /// The scrolling middle (for tests)
    ScrollPanel& panel() { return body_.panel(); }

private:
    dskCampaignSelection& dsk_;
    PageBody body_;
    /// The preview in the coordinates of the content of the middle
    Rect preview_;
};

} // namespace touch
