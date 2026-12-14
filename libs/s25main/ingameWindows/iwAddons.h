// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "addons/const_addons.h"
#include <map>
#include <memory>
#include <vector>

class AddonGui;
class GlobalGameSettings;
struct MouseCoords;
struct ScreenResizeEvent;
namespace touch {
class ScrollPanel;
}

enum class AddonChangeAllowed
{
    All,
    WhitelistOnly,
    None,
    AllAndSaveToConfig
};

class iwAddons : public IngameWindow
{
public:
    iwAddons(GlobalGameSettings& ggs, Window* parent = nullptr,
             AddonChangeAllowed policy = AddonChangeAllowed::AllAndSaveToConfig,
             std::vector<AddonId> whitelistedAddons = {});
    ~iwAddons() override;

    void close() override;

protected:
    void msgButtonClick(unsigned ctrl_id) override;
    void msgGroupButtonClick(unsigned group_id, unsigned ctrl_id) override;
    void msgOptionGroupChange(unsigned ctrl_id, unsigned selection) override;
    void msgScrollChange(unsigned ctrl_id, unsigned short position) override;
    bool msgWheelUp(const MouseCoords& mc) override;
    bool msgWheelDown(const MouseCoords& mc) override;
    void msgScreenResize(const ScreenResizeEvent& sr) override;

private:
    /// The list of addons on touch devices: pixel precise scrolling with momentum
    touch::ScrollPanel* panel_ = nullptr;
    /// settings we edit in this window
    GlobalGameSettings& ggs;
    AddonChangeAllowed policy_;
    std::vector<AddonId> whitelistedAddons_;
    std::vector<std::unique_ptr<AddonGui>> addonGuis_;

    /// Place the window and its controls for the current screen size
    void layout();
    /// Aktualisiert die Addons, die angezeigt werden sollen
    void updateView(AddonGroup selection);
    bool isReadOnly(AddonId) const;
    void applyAddonStates(const std::map<unsigned, unsigned>& states);
};
