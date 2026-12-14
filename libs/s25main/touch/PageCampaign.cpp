// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlMapSelection.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "desktops/dskCampaignMissionSelection.h"
#include "desktops/dskCampaignSelection.h"
#include "ogl/ITexture.h"
#include "ogl/glFont.h"
#include "touch/CampaignMissionPage.h"
#include "touch/CampaignSelectionPage.h"
#include "touch/ClipScope.h"
#include "touch/ScrollPanel.h"
#include "touch/Scroller.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include <algorithm>
#include <vector>

namespace touch {

namespace {
    // IDs of dskCampaignSelection (dskCampaignSelection.cpp enum)
    constexpr unsigned idCampaignTitle = 0;
    constexpr unsigned idCampaignTable = 1;
    constexpr unsigned idPreviewTitle = 2;
    constexpr unsigned idPreviewDescription = 3;
    constexpr unsigned idCampaignBack = 4;
    constexpr unsigned idCampaignNext = 5;
    constexpr unsigned idCampaignMap = 7;

    // IDs of dskCampaignMissionSelection (dskCampaignMissionSelection.cpp enum)
    constexpr unsigned idMissionBack = 0;
    constexpr unsigned idMissionStart = 1;
    constexpr unsigned idMissionMap = 2;
    constexpr unsigned idFirstPage = 3;
    constexpr unsigned idNextPage = 4;
    constexpr unsigned idPageLabel = 5;
    constexpr unsigned idPrevPage = 6;
    constexpr unsigned idLastPage = 7;
    constexpr unsigned idChooseMission = 8;
    constexpr unsigned idFirstPageGroup = 9;
    /// Groups of mission pages have ids from idFirstPageGroup below this (the fps display and the panel are above)
    constexpr unsigned idPageGroupsEnd = idFirstPageGroup + 1000;
    /// A page of missions has at most this many buttons (missionsPerPage_ of the desktop)
    constexpr unsigned missionsPerPage = 10;

    /// From this width of the content on the table is left of the preview and the description (the iPhone in
    /// landscape has 694 between the insets and gets the columns as well)
    constexpr int wideBodyWidth = 640;
    /// Part of the width (without the margins) that the table gets on a wide screen
    constexpr float tableShare = 0.58f;
    /// Aspect ratio of the preview (width / height, as in the design: 280x220)
    constexpr float previewAspect = 280.f / 220.f;
    /// The preview is at least this high on a wide screen, so a low screen does not make it vanish
    constexpr int minPreviewHeight = 100;
    /// The preview is at most this high on a narrow screen
    constexpr int maxNarrowPreviewHeight = 240;
    /// Part of the height of the middle that the table gets on a narrow screen (at least minTableRows rows)
    constexpr float narrowTableShare = 0.45f;
    /// The table shows at least this many rows
    constexpr unsigned minTableRows = 5;
    /// The description shows at least this many lines
    constexpr unsigned minDescriptionLines = 4;
    /// On a wide screen the description gets at least this part of the height of the middle (the preview gets smaller
    /// on a low screen)
    constexpr float wideDescriptionShare = 0.35f;
    /// Extra height of the description besides its lines (padding of ctrlMultiline)
    constexpr int descriptionPadding = 8;
    /// A narrow table shows a campaign as a card: its title, below it the number of maps, the difficulty, the author
    /// and the short description (columns of dskCampaignSelection)
    const CardColumns campaignCards{0, {3, 4, 2, 1}};
    /// Widest mission button and widest "Back" button of the mission list
    constexpr int maxMissionButtonWidth = 420;
    constexpr int maxMissionBackWidth = 260;

    void setPos(Window& wnd, const DrawPoint& pos)
    {
        if(wnd.getPos() != pos)
            wnd.setPos(pos);
    }

    /// Place the centered title of a page at the top of the safe area if the screen is high enough. Returns the y
    /// below it.
    int placePageTitle(ctrlText* title, const Rect& safe)
    {
        int bottom = safe.top + pageTopMargin;
        if(!title)
            return bottom;
        const bool show = safe.getSize().y >= lowPageHeight;
        title->setVisible(show);
        if(show)
        {
            setPos(*title, DrawPoint(safe.left + static_cast<int>(safe.getSize().x) / 2, bottom));
            bottom += static_cast<int>(LargeFont->getHeight()) + pageGap;
        }
        return bottom;
    }

    /// The groups of the mission pages that the desktop created so far (it creates them when a page is shown first)
    std::vector<ctrlGroup*> pageGroups(Window& desktop)
    {
        std::vector<ctrlGroup*> groups;
        for(ctrlGroup* group : desktop.getCtrls<ctrlGroup>())
        {
            if(group->getID() >= idFirstPageGroup && group->getID() < idPageGroupsEnd)
                groups.push_back(group);
        }
        return groups;
    }
} // namespace

CampaignSelectionPage::CampaignSelectionPage(dskCampaignSelection& desktop) : dsk_(desktop)
{
    body_.create(desktop, pageBodyId, {idCampaignTable, idPreviewTitle, idPreviewDescription});
    // The preview map is created anew for every selected campaign
    body_.autoAdopt([](const unsigned id) noexcept { return id == idCampaignMap; });
}

void CampaignSelectionPage::layout(Desktop&)
{
    const Rect safe = getSafeArea();
    const int headerBottom = placePageTitle(dsk_.getCtrl<ctrlText>(idCampaignTitle), safe);

    // "Back" left, "Continue" right
    const FooterResult footer = layoutFooter(safe, {ctrls(dsk_, {idCampaignBack, idCampaignNext})}, true);

    const int bodyHeight = std::max(1, footer.top - pageGap - headerBottom);
    body_.setBounds(Rect(safe.left, headerBottom, safe.getSize().x, static_cast<unsigned>(bodyHeight)));
    const int width = static_cast<int>(body_.width());

    // The name of the campaign: in the large font if it fits, else in the normal one
    auto* title = dsk_.getCtrl<ctrlText>(idPreviewTitle);
    const auto titleHeight = [title](const int columnWidth) {
        if(!title)
            return 0;
        const bool large = textWidth(*LargeFont, title->getText()) <= static_cast<unsigned>(std::max(1, columnWidth));
        glFont* font = large ? LargeFont : NormalFont;
        if(title->getFont() != font)
            title->setFont(font);
        title->setMaxWidth(static_cast<unsigned short>(std::clamp(columnWidth, 1, 65535)));
        return static_cast<int>(font->getHeight());
    };
    const int lineHeight = static_cast<int>(NormalFont->getHeight());
    const int minDescriptionHeight = static_cast<int>(minDescriptionLines) * lineHeight + descriptionPadding;
    // A table that is too narrow for its columns shows cards; this also gives the height it needs at least
    auto* tableCtrl = dsk_.getCtrl<ctrlTable>(idCampaignTable);
    const auto prepareTableRows = [tableCtrl](const int tableWidth, const unsigned rows) {
        return tableCtrl ? prepareTable(*tableCtrl, tableWidth < cardRowsBelowWidth, campaignCards, rows) : 0;
    };
    const auto prepareTable = [&prepareTableRows](const int tableWidth) {
        return prepareTableRows(tableWidth, minTableRows);
    };

    Rect table, description;
    int titleX, titleY, contentBottom;
    if(width >= wideBodyWidth)
    {
        // Table left over the whole height, preview, name and description right of it
        const int tableWidth = static_cast<int>(static_cast<float>(width - 3 * pageMargin) * tableShare);
        const int columnX = 2 * pageMargin + tableWidth;
        const int columnWidth = std::max(1, width - tableWidth - 3 * pageMargin);
        // The table fills the height (it scrolls itself): more than that would make the whole page scroll
        prepareTable(tableWidth);
        const int tableHeight = std::max(1, bodyHeight - pageGap);
        table = Rect(pageMargin, 0, static_cast<unsigned>(tableWidth), static_cast<unsigned>(tableHeight));

        const int nameHeight = titleHeight(columnWidth);
        // The preview keeps its aspect ratio unless the description would not get its lines then
        const int fullPreviewHeight = static_cast<int>(static_cast<float>(columnWidth) / previewAspect);
        const int wideDescriptionHeight =
          std::max(minDescriptionHeight, static_cast<int>(wideDescriptionShare * static_cast<float>(bodyHeight)));
        const int spare = bodyHeight - pageGap - nameHeight - 2 * pageGap - wideDescriptionHeight;
        const int previewHeight = std::max(minPreviewHeight, std::min(fullPreviewHeight, spare));
        preview_ = Rect(columnX, 0, static_cast<unsigned>(columnWidth), static_cast<unsigned>(previewHeight));

        titleX = columnX + columnWidth / 2;
        titleY = preview_.bottom + pageGap;
        const int descriptionY = titleY + nameHeight + pageGap;
        const int descriptionHeight = std::max(minDescriptionHeight, bodyHeight - pageGap - descriptionY);
        description =
          Rect(columnX, descriptionY, static_cast<unsigned>(columnWidth), static_cast<unsigned>(descriptionHeight));
        contentBottom = std::max(table.bottom, description.bottom);
    } else
    {
        // Below each other: table, preview, name, description
        const int columnWidth = std::max(1, width - 2 * pageMargin);
        // The table gets its share of the height, but no more than it needs for all its campaigns (there are only a
        // few): the rest goes to the preview and the description, so the page does not scroll
        const unsigned rows = tableCtrl ? std::max(1u, static_cast<unsigned>(tableCtrl->getNumRows())) : minTableRows;
        const int allRowsHeight = prepareTableRows(columnWidth, rows);
        const int tableHeight =
          std::min(allRowsHeight, std::max(prepareTable(columnWidth),
                                           static_cast<int>(narrowTableShare * static_cast<float>(bodyHeight))));
        table = Rect(pageMargin, 0, static_cast<unsigned>(columnWidth), static_cast<unsigned>(tableHeight));

        const int previewHeight =
          std::min(maxNarrowPreviewHeight, static_cast<int>(static_cast<float>(columnWidth) / previewAspect));
        preview_ = Rect(pageMargin, table.bottom + pageGap, static_cast<unsigned>(columnWidth),
                        static_cast<unsigned>(std::max(1, previewHeight)));

        const int nameHeight = titleHeight(columnWidth);
        titleX = pageMargin + columnWidth / 2;
        titleY = preview_.bottom + pageGap;
        const int descriptionY = titleY + nameHeight + pageGap;
        const int descriptionHeight = std::max(minDescriptionHeight, bodyHeight - pageGap - descriptionY);
        description =
          Rect(pageMargin, descriptionY, static_cast<unsigned>(columnWidth), static_cast<unsigned>(descriptionHeight));
        contentBottom = description.bottom;
    }

    if(tableCtrl)
        place(*tableCtrl, table.getOrigin(), table.getSize());
    if(title)
        setPos(*title, DrawPoint(titleX, titleY));
    if(auto* ctrl = dsk_.getCtrl<ctrlMultiline>(idPreviewDescription))
    {
        place(*ctrl, description.getOrigin(), description.getSize());
        // ctrlMultiline does not always wrap its text anew when it gets narrower (seen after turning the device):
        // toggling the scroll bar wraps it again
        if(ctrl->getContentSize().x > ctrl->getSize().x)
        {
            ctrl->setScrollBarAllowed(false);
            ctrl->setScrollBarAllowed(true);
        }
    }
    if(auto* map = dsk_.getCtrl<ctrlMapSelection>(idCampaignMap))
        place(*map, preview_.getOrigin(), preview_.getSize());

    body_.setContentHeight(static_cast<unsigned>(std::max(1, contentBottom + pageGap)));
}

std::optional<std::pair<Rect, Rect>> CampaignSelectionPage::imageRect() const
{
    const ScrollPanel& panel = const_cast<PageBody&>(body_).panel();
    const Rect target(panel.content().getDrawPos() + preview_.getOrigin(), preview_.getSize());
    return std::make_pair(target, panel.getViewport());
}

CampaignMissionPage::CampaignMissionPage(dskCampaignMissionSelection& desktop)
    : dsk_(desktop), hasMap_(desktop.getCtrl<ctrlMapSelection>(idMissionMap) != nullptr)
{
    if(hasMap_)
        return;
    std::vector<unsigned> ids{idChooseMission};
    for(const ctrlGroup* group : pageGroups(desktop))
        ids.push_back(group->getID());
    body_.create(desktop, pageBodyId, ids);
    // The groups of the other pages are created when the page is shown first
    body_.autoAdopt([](const unsigned id) noexcept { return id >= idFirstPageGroup && id < idPageGroupsEnd; });
}

void CampaignMissionPage::layout(Desktop&)
{
    if(hasMap_)
        layoutMap();
    else
        layoutList();
}

void CampaignMissionPage::layoutMap()
{
    const Rect safe = getSafeArea();
    // "Back" left, "Start" right; the map fits itself into the rest (evenly, centered)
    const FooterResult footer = layoutFooter(safe, {ctrls(dsk_, {idMissionBack, idMissionStart})}, true);
    if(auto* map = dsk_.getCtrl<ctrlMapSelection>(idMissionMap))
    {
        const int top = safe.top + pageTopMargin;
        const int height = std::max(1, footer.top - pageGap - top);
        const int width = std::max(1, static_cast<int>(safe.getSize().x) - 2 * pageMargin);
        place(*map, DrawPoint(safe.left + pageMargin, top),
              Extent(static_cast<unsigned>(width), static_cast<unsigned>(height)));
    }
}

void CampaignMissionPage::layoutList()
{
    const Rect safe = getSafeArea();
    const int safeWidth = static_cast<int>(safe.getSize().x);
    const int h = static_cast<int>(pageControlHeight());
    const int centerX = safe.left + safeWidth / 2;

    // Footer: "Back" centered at the bottom, the page navigation in a row above it
    const int backWidth = std::max(1, std::min(maxMissionBackWidth, safeWidth - 2 * pageMargin));
    const int backY = safe.bottom - pageBottomMargin - h;
    if(auto* back = dsk_.getCtrl<Window>(idMissionBack))
    {
        place(*back, DrawPoint(centerX - backWidth / 2, backY),
              Extent(static_cast<unsigned>(backWidth), static_cast<unsigned>(h)));
    }
    const int navY = backY - pageGap - h;
    auto* pageLabel = dsk_.getCtrl<ctrlText>(idPageLabel);
    const int labelWidth =
      std::max(h, pageLabel ? static_cast<int>(textWidth(*LargeFont, pageLabel->getText())) + 2 * pageGap : 0);
    const Extent buttonSize(static_cast<unsigned>(h), static_cast<unsigned>(h));
    // |first|gap|prev|gap| label |gap|next|gap|last|
    const int leftOfLabel = centerX - labelWidth / 2;
    const int rightOfLabel = leftOfLabel + labelWidth;
    if(auto* bt = dsk_.getCtrl<Window>(idPrevPage))
        place(*bt, DrawPoint(leftOfLabel - pageGap - h, navY), buttonSize);
    if(auto* bt = dsk_.getCtrl<Window>(idFirstPage))
        place(*bt, DrawPoint(leftOfLabel - 2 * (pageGap + h), navY), buttonSize);
    if(auto* bt = dsk_.getCtrl<Window>(idNextPage))
        place(*bt, DrawPoint(rightOfLabel + pageGap, navY), buttonSize);
    if(auto* bt = dsk_.getCtrl<Window>(idLastPage))
        place(*bt, DrawPoint(rightOfLabel + 2 * pageGap + h, navY), buttonSize);
    if(pageLabel)
        setPos(*pageLabel, DrawPoint(centerX, navY + h / 2));

    // Middle: heading and the buttons of the shown page
    const int top = safe.top + pageTopMargin;
    const int bodyHeight = std::max(1, navY - pageGap - top);
    body_.setBounds(Rect(safe.left, top, safe.getSize().x, static_cast<unsigned>(bodyHeight)));
    const int width = static_cast<int>(body_.width());

    int y = 0;
    if(auto* heading = dsk_.getCtrl<ctrlText>(idChooseMission))
    {
        setPos(*heading, DrawPoint(width / 2, y));
        y += static_cast<int>(LargeFont->getHeight()) + pageGap;
    }
    const int buttonWidth = std::max(1, std::min(maxMissionButtonWidth, width - 2 * pageMargin));
    const int buttonX = (width - buttonWidth) / 2;
    int contentBottom = y;
    unsigned shownGroup = 0;
    for(ctrlGroup* group : pageGroups(dsk_))
    {
        // All groups are at the same place, only the one of the current page is visible
        int buttonY = y;
        for(unsigned i = 0; i < missionsPerPage; ++i)
        {
            if(auto* button = group->getCtrl<ctrlButton>(i))
            {
                place(*button, DrawPoint(buttonX, buttonY),
                      Extent(static_cast<unsigned>(buttonWidth), static_cast<unsigned>(h)));
                buttonY += h + pageGap;
            }
        }
        place(*group, DrawPoint(0, 0), Extent(static_cast<unsigned>(width), static_cast<unsigned>(buttonY)));
        if(group->isVisible())
        {
            shownGroup = group->getID();
            contentBottom = std::max(contentBottom, buttonY);
        }
    }
    body_.setContentHeight(static_cast<unsigned>(std::max(1, contentBottom)));
    // Another page starts at its top
    if(shownGroup != shownGroup_)
    {
        if(shownGroup_ != 0)
            body_.panel().scrollToTop();
        shownGroup_ = shownGroup;
    }
}

bool drawPageImage(Desktop& desktop, ITexture& image)
{
    const MenuPage* page = getMenuPage(desktop);
    const auto rects = page ? page->imageRect() : std::nullopt;
    if(!rects)
        return false;
    const Extent imageSize = image.getSize();
    const Rect& target = rects->first;
    if(imageSize.x == 0 || imageSize.y == 0 || target.getSize().x == 0 || target.getSize().y == 0)
        return true;
    // Fit the image evenly and center it
    const float zoom = std::min(static_cast<float>(target.getSize().x) / static_cast<float>(imageSize.x),
                                static_cast<float>(target.getSize().y) / static_cast<float>(imageSize.y));
    const Extent size(std::max(1u, static_cast<unsigned>(static_cast<float>(imageSize.x) * zoom + 0.5f)),
                      std::max(1u, static_cast<unsigned>(static_cast<float>(imageSize.y) * zoom + 0.5f)));
    const DrawPoint pos = target.getOrigin()
                          + DrawPoint((static_cast<int>(target.getSize().x) - static_cast<int>(size.x)) / 2,
                                      (static_cast<int>(target.getSize().y) - static_cast<int>(size.y)) / 2);
    const ClipScope clip(rects->second);
    image.draw(Rect(pos, size), Rect(Position(0, 0), imageSize));
    return true;
}

} // namespace touch
