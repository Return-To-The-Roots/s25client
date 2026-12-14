// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwAddons.h"
#include "GlobalGameSettings.h"
#include "Loader.h"
#include "WindowManager.h"
#include "addons/Addon.h"
#include "commonDefines.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlText.h"
#include "drivers/ScreenResizeEvent.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/containerUtils.h"
#include "iwAddonPresets.h"
#include "touch/AddonsLayout.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchUi.h"
#include "gameData/const_gui_ids.h"
#include "s25util/colors.h"
#include <algorithm>
#include <array>
#include <utility>

namespace {
enum
{
    ID_txtAddFeatures,
    ID_btApply,
    ID_btAbort,
    ID_btS2Defaults,
    ID_btSavePreset,
    ID_btLoadPreset,
    ID_grpAddonGroup,
    ID_scroll,
    ID_txtTitle,
    ID_grpAddonsStart
};
/// The info button in the line of an addon (AddonGui)
constexpr unsigned ID_btAddonInfo = 1;
/// Breite der Scrollbar
constexpr unsigned SCROLLBAR_WIDTH = 20;
/// The footer buttons in the order of AddonsMetrics::footerPos
constexpr std::array<unsigned, 5> footerIds = {ID_btSavePreset, ID_btLoadPreset, ID_btS2Defaults, ID_btApply,
                                               ID_btAbort};
} // namespace

iwAddons::iwAddons(GlobalGameSettings& ggs, Window* parent, AddonChangeAllowed policy,
                   std::vector<AddonId> whitelistedAddons)
    : IngameWindow(CGI_ADDONS, IngameWindow::posLastOrCenter,
                   Extent(touch::getAddonsMetrics(policy != AddonChangeAllowed::None).windowWidth,
                          touch::getAddonsMetrics(policy != AddonChangeAllowed::None).windowHeight),
                   _("Addon Settings"), LOADER.getImageN("resource", 41), true, CloseBehavior::Custom, parent),
      ggs(ggs), policy_(policy), whitelistedAddons_(std::move(whitelistedAddons))
{
    const bool hasPresetButtons = policy != AddonChangeAllowed::None;
    const touch::AddonsMetrics metrics = touch::getAddonsMetrics(hasPresetButtons);
    addText(ID_txtAddFeatures, DrawPoint(20, 30), _("Additional features:"), COLOR_YELLOW, FontStyle{}, NormalFont);

    Extent btSize(metrics.footerWidth, metrics.controlHeight);
    if(hasPresetButtons)
    {
        addTextButton(ID_btSavePreset, metrics.footerPos[0], btSize, TextureColor::Green2, _("Save"), NormalFont,
                      _("Save Addon Preset"));
        addTextButton(ID_btLoadPreset, metrics.footerPos[1], btSize, TextureColor::Green2, _("Load"), NormalFont,
                      _("Load Addon Preset"));
        addTextButton(ID_btS2Defaults, metrics.footerPos[2], btSize, TextureColor::Grey, _("Default"), NormalFont,
                      _("Use S2 Defaults"));
        addTextButton(ID_btApply, metrics.footerPos[3], btSize, TextureColor::Green2, _("Apply"), NormalFont,
                      _("Apply Changes"));
    }

    addTextButton(ID_btAbort, metrics.footerPos[4], btSize, TextureColor::Red1, _("Abort"), NormalFont,
                  _("Close Without Saving"));

    if constexpr(touch::enabled)
    {
        // The full screen window has no title bar: its title is a heading
        addText(ID_txtTitle, metrics.titlePos, _("Addon Settings"), COLOR_YELLOW, FontStyle::CENTER, LargeFont);
        panel_ = addCtrl(std::make_unique<touch::ScrollPanel>(this, ID_scroll, metrics.listPos, metrics.listSize,
                                                              TextureColor::Green2));
    } else
    {
        // Full lines only
        const unsigned listHeight =
          (metrics.windowHeight - metrics.listTop - metrics.bottomSpace) / metrics.lineHeight * metrics.lineHeight;
        addScrollBar(ID_scroll, DrawPoint(metrics.windowWidth - SCROLLBAR_WIDTH - 20, metrics.listTop),
                     Extent(SCROLLBAR_WIDTH, listHeight), SCROLLBAR_WIDTH, TextureColor::Green2, 1);
    }

    // Kategorien
    ctrlOptionGroup* optiongroup = addOptionGroup(ID_grpAddonGroup, GroupSelectType::Check);
    btSize = Extent(metrics.categoryWidth, metrics.controlHeight);
    // "Alle"
    optiongroup->addTextButton(static_cast<unsigned>(AddonGroup::All), metrics.categoryPos[0], btSize,
                               TextureColor::Green2, _("All"), NormalFont);
    // "Militär"
    optiongroup->addTextButton(static_cast<unsigned>(AddonGroup::Military), metrics.categoryPos[1], btSize,
                               TextureColor::Green2, _("Military"), NormalFont);
    // "Wirtschaft"
    optiongroup->addTextButton(static_cast<unsigned>(AddonGroup::Economy), metrics.categoryPos[2], btSize,
                               TextureColor::Green2, _("Economy"), NormalFont);
    // "Spielverhalten"
    optiongroup->addTextButton(static_cast<unsigned>(AddonGroup::GamePlay), metrics.categoryPos[3], btSize,
                               TextureColor::Green2, _("Gameplay"), NormalFont);
    // "Sonstiges"
    optiongroup->addTextButton(static_cast<unsigned>(AddonGroup::Other), metrics.categoryPos[4], btSize,
                               TextureColor::Green2, _("Other"), NormalFont);

    for(unsigned i = 0; i < ggs.getNumAddons(); ++i)
    {
        const unsigned id = ID_grpAddonsStart + i;
        const Addon& addon = assertNonNull(ggs.getAddon(i));
        Window* rowParent = this;
        if constexpr(touch::enabled)
            rowParent = &panel_->content();
        ctrlGroup* row = rowParent->addGroup(id);
        addonGuis_.emplace_back(addon.createGui(*row, isReadOnly(addon.getId())));
        addonGuis_.back()->setStatus(ggs.getSelection(addon.getId()));
    }

    layout();

    optiongroup->setSelection(static_cast<unsigned>(AddonGroup::All), true);
}

iwAddons::~iwAddons() = default;

void iwAddons::layout()
{
    const bool hasPresetButtons = policy_ != AddonChangeAllowed::None;
    const touch::AddonsMetrics metrics = touch::getAddonsMetrics(hasPresetButtons);

    if constexpr(touch::enabled)
    {
        // Touch devices: the window covers the whole screen (touch::IsFullScreenWindow)
        resize(Extent(metrics.windowWidth, metrics.windowHeight));
        setPos(DrawPoint(0, 0), false);
        if(auto* title = getCtrl<Window>(ID_txtTitle))
        {
            title->setPos(metrics.titlePos);
            title->setVisible(metrics.showTitle);
        }
        panel_->setPos(metrics.listPos);
        panel_->resize(metrics.listSize);
        panel_->setSideInset(metrics.listInset);
        panel_->setLineStep(2 * metrics.lineHeight);
        for(const auto& gui : addonGuis_)
        {
            Window& row = gui->getWindow();
            row.resize(Extent(metrics.rowWidth, metrics.lineHeight));
            touch::layoutAddonRow(row, metrics, metrics.rowWidth);
        }
    } else
    {
        auto* scrollbar = getCtrl<ctrlScrollBar>(ID_scroll);
        const unsigned listHeight =
          (metrics.windowHeight - metrics.listTop - metrics.bottomSpace) / metrics.lineHeight * metrics.lineHeight;
        scrollbar->setPos(DrawPoint(metrics.windowWidth - SCROLLBAR_WIDTH - 20, metrics.listTop));
        scrollbar->resize(Extent(SCROLLBAR_WIDTH, listHeight));
        scrollbar->setPageSize(static_cast<unsigned short>(std::max(1u, listHeight / metrics.lineHeight)));
        for(const auto& gui : addonGuis_)
            touch::layoutAddonRow(gui->getWindow(), metrics, metrics.rowWidth);
    }

    if(auto* optiongroup = getCtrl<ctrlOptionGroup>(ID_grpAddonGroup))
    {
        const std::array<unsigned, 5> categoryIds = {
          static_cast<unsigned>(AddonGroup::All), static_cast<unsigned>(AddonGroup::Military),
          static_cast<unsigned>(AddonGroup::Economy), static_cast<unsigned>(AddonGroup::GamePlay),
          static_cast<unsigned>(AddonGroup::Other)};
        for(unsigned i = 0; i < categoryIds.size(); ++i)
        {
            if(ctrlButton* button = optiongroup->getButton(categoryIds[i]))
            {
                button->resize(Extent(metrics.categoryWidth, metrics.controlHeight));
                button->setPos(metrics.categoryPos[i]);
            }
        }
    }

    for(unsigned i = 0; i < footerIds.size(); ++i)
    {
        if(auto* button = getCtrl<ctrlButton>(footerIds[i]))
        {
            button->resize(Extent(metrics.footerWidth, metrics.controlHeight));
            button->setPos(metrics.footerPos[i]);
        }
    }

    if(auto* heading = getCtrl<Window>(ID_txtAddFeatures))
        heading->setVisible(!touch::isTouchDevice());
}

void iwAddons::close()
{
    // Close an open save/load preset window: the load window holds a callback into this window,
    // so it must not outlive it
    WINDOWMANAGER.close(CGI_ADDON_PRESETS);
    IngameWindow::close();
}

void iwAddons::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        default: break;

        case ID_btApply:
        {
            if(policy_ != AddonChangeAllowed::None)
            {
                for(const auto& gui : addonGuis_)
                    ggs.setSelection(gui->getAddon().getId(), gui->getStatus());

                switch(policy_)
                {
                    default: break;
                    case AddonChangeAllowed::AllAndSaveToConfig: ggs.saveSettings(); break;
                    case AddonChangeAllowed::All:
                    case AddonChangeAllowed::WhitelistOnly:
                        // send message via msgboxresult
                        getParent()->msgMsgBoxResult(getID(), MsgboxResult::Yes);
                        break;
                }
            }
            close();
        }
        break;

        case ID_btAbort: // Discard changes
            close();
            break;

        case ID_btSavePreset:
        {
            std::map<unsigned, unsigned> states;
            for(const auto& gui : addonGuis_)
                states[static_cast<unsigned>(gui->getAddon().getId())] = gui->getStatus();
            WINDOWMANAGER.show(std::make_unique<iwSaveAddonPreset>(std::move(states)));
        }
        break;

        case ID_btLoadPreset:
            WINDOWMANAGER.show(std::make_unique<iwLoadAddonPreset>(
              [this](const std::map<unsigned, unsigned>& states) { applyAddonStates(states); }));
            break;

        case ID_btS2Defaults: // Load S2 Defaults
            for(const auto& gui : addonGuis_)
            {
                const Addon& addon = gui->getAddon();
                if(!isReadOnly(addon.getId()))
                    gui->setStatus(addon.getDefaultStatus());
            }
            break;
    }
}

void iwAddons::msgGroupButtonClick(const unsigned group_id, const unsigned ctrl_id)
{
    // A finger can not hover over the info button, so a tap on it shows the tooltip with the description at once, next
    // to the button. Any other touch hides it, a second tap on the same button too.
    if(!touch::isTouchDevice() || ctrl_id != ID_btAddonInfo || group_id < ID_grpAddonsStart)
        return;
    const unsigned index = group_id - ID_grpAddonsStart;
    if(index >= addonGuis_.size())
        return;
    const auto* info = addonGuis_[index]->getWindow().getCtrl<ctrlButton>(ID_btAddonInfo);
    if(!info)
        return;
    const std::string& description = addonGuis_[index]->getAddon().getDescription();
    // The window manager identifies a tooltip by the ctrlBaseTooltip part of the control, which is another address
    // than the button
    if(touch::toggleTappedTooltip(static_cast<const ctrlBaseTooltip*>(info), info->getDrawRect(),
                                  static_cast<unsigned>(description.size()), VIDEODRIVER.getTickCount()))
        WINDOWMANAGER.setToolTip(info, description);
}

void iwAddons::updateView(const AddonGroup selection)
{
    if constexpr(touch::enabled)
    {
        if(!panel_)
            return;
        const touch::AddonsMetrics metrics = touch::getAddonsMetrics(policy_ != AddonChangeAllowed::None);
        int y = 0;
        unsigned numAddonsInCurCategory = 0;
        for(const auto& gui : addonGuis_)
        {
            const bool isVisible = bitset::any(gui->getAddon().getGroups(), selection);
            Window& row = gui->getWindow();
            row.setVisible(isVisible);
            if(isVisible)
            {
                row.setPos(DrawPoint(0, y));
                y += static_cast<int>(metrics.lineHeight);
                ++numAddonsInCurCategory;
            }
        }
        panel_->setContentHeight(numAddonsInCurCategory * metrics.lineHeight);
    } else
    {
        auto* scrollbar = getCtrl<ctrlScrollBar>(ID_scroll);
        const unsigned scrollPos = scrollbar->getScrollPos();
        const unsigned scrollPosEnd = scrollPos + scrollbar->getPageSize();
        const touch::AddonsMetrics metrics = touch::getAddonsMetrics(policy_ != AddonChangeAllowed::None);
        unsigned short y = metrics.listTop;
        unsigned short numAddonsInCurCategory = 0;
        for(const auto& gui : addonGuis_)
        {
            const bool isVisible = bitset::any(gui->getAddon().getGroups(), selection);
            Window& group = gui->getWindow();

            // Don't show addon's gui if addon is beyond selected group or is beyond current page scope
            if(isVisible && numAddonsInCurCategory >= scrollPos && numAddonsInCurCategory < scrollPosEnd)
            {
                group.setVisible(true);
                group.setPos({group.getPos().x, y});
                y += metrics.lineHeight;
            } else
                group.setVisible(false);
            if(isVisible)
                ++numAddonsInCurCategory;
        }
        scrollbar->setRange(numAddonsInCurCategory);
    }
}

void iwAddons::applyAddonStates(const std::map<unsigned, unsigned>& states)
{
    for(const auto& gui : addonGuis_)
    {
        const Addon& addon = gui->getAddon();
        if(!isReadOnly(addon.getId()))
        {
            const auto it = states.find(static_cast<unsigned>(addon.getId()));
            const unsigned rawStatus = (it != states.end()) ? it->second : addon.getDefaultStatus();
            const unsigned status = (rawStatus < addon.getNumOptions()) ? rawStatus : addon.getDefaultStatus();
            gui->setStatus(status);
        }
    }
}

bool iwAddons::isReadOnly(AddonId id) const
{
    return policy_ == AddonChangeAllowed::None
           || (policy_ == AddonChangeAllowed::WhitelistOnly && !helpers::contains(whitelistedAddons_, id));
}

void iwAddons::msgOptionGroupChange(const unsigned ctrl_id, const unsigned selection)
{
    switch(ctrl_id)
    {
        case ID_grpAddonGroup: // richtige Kategorie anzeigen
            updateView(static_cast<AddonGroup>(selection));
            if constexpr(touch::enabled)
            {
                if(panel_)
                    panel_->scrollToTop();
            } else
                getCtrl<ctrlScrollBar>(ID_scroll)->setScrollPos(0);
            break;
    }
}

/**
 *  get scrollbar notification
 */
void iwAddons::msgScrollChange(const unsigned /*ctrl_id*/, const unsigned short /*position*/)
{
    if constexpr(touch::enabled)
        return;
    auto* optiongroup = getCtrl<ctrlOptionGroup>(ID_grpAddonGroup);
    updateView(static_cast<AddonGroup>(optiongroup->getSelection()));
}

void iwAddons::msgScreenResize(const ScreenResizeEvent& sr)
{
    IngameWindow::msgScreenResize(sr);
    if constexpr(touch::enabled)
    {
        if(!panel_)
            return;
        layout();
        auto* optiongroup = getCtrl<ctrlOptionGroup>(ID_grpAddonGroup);
        updateView(static_cast<AddonGroup>(optiongroup->getSelection()));
    }
}

bool iwAddons::msgWheelUp(const MouseCoords& /*mc*/)
{
    if constexpr(touch::enabled)
        return false;
    getCtrl<ctrlScrollBar>(ID_scroll)->scroll(-2);
    return true;
}

bool iwAddons::msgWheelDown(const MouseCoords& /*mc*/)
{
    if constexpr(touch::enabled)
        return false;
    getCtrl<ctrlScrollBar>(ID_scroll)->scroll(+2);
    return true;
}
