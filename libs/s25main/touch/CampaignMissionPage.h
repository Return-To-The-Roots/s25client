// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/MenuPage.h"
#include "touch/PageTools.h"

class dskCampaignMissionSelection;

namespace touch {

/// Touch page of the mission selection (dskCampaignMissionSelection). With a selection map the map fills the screen
/// above "Back" and "Start". Without it the missions of the current page are a column of buttons in a scrolling
/// middle, the page navigation and "Back" are fixed at the bottom.
class CampaignMissionPage : public MenuPage
{
public:
    explicit CampaignMissionPage(dskCampaignMissionSelection& desktop);
    void layout(Desktop& desktop) override;

private:
    void layoutMap();
    void layoutList();

    dskCampaignMissionSelection& dsk_;
    /// The campaign has a selection map
    const bool hasMap_;
    PageBody body_;
    /// Id of the group of the page that was shown in the last frame
    unsigned shownGroup_ = 0;
};

} // namespace touch
