// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/Adopt.h"
#include "Window.h"
#include "touch/WindowAccess.h"
#include <memory>
#include <utility>

namespace touch {

Window* adopt(Window& owner, const unsigned id, Window& host)
{
    auto& from = WindowAccess::children(owner);
    auto it = from.find(id);
    if(it == from.end())
        return nullptr;
    auto& to = WindowAccess::children(host);
    RTTR_Assert(to.find(id) == to.end());

    // Remember where it is on the screen so it does not jump
    const DrawPoint screenPos = it->second->getDrawPos();
    std::unique_ptr<Window> ctrl = std::move(it->second);
    from.erase(it);
    Window* const ptr = ctrl.get();

    WindowAccess::state(*ptr).layoutParent = &host;
    to.emplace(id, std::move(ctrl));
    WindowAccess::state(owner).adoptedHosts[id] = &host;

    ptr->setPos(screenPos - host.getDrawPos());
    // The owner activated it as its own control; the host decides now
    ptr->setActive(host.isActive());
    return ptr;
}

void setAutoAdopt(Window& owner, Window& host, std::function<bool(unsigned)> filter)
{
    ControlState& state = WindowAccess::state(owner);
    state.autoAdopt = std::move(filter);
    state.autoAdoptHost = &host;
    if(!state.autoAdopt)
        return;

    // The panel that holds the host (and the host) must stay where they are
    std::vector<unsigned> ids;
    for(const auto& [id, ctrl] : WindowAccess::children(owner))
    {
        bool holdsHost = false;
        for(const Window* cur = &host; cur; cur = cur->getParent())
            holdsHost = holdsHost || cur == ctrl.get();
        if(!holdsHost && state.autoAdopt(id))
            ids.push_back(id);
    }
    for(const unsigned id : ids)
        adopt(owner, id, host);
}

const Window* findAdoptedCtrl(const Window& owner, const unsigned id)
{
    const auto& hosts = WindowAccess::state(owner).adoptedHosts;
    const auto it = hosts.find(id);
    if(it == hosts.end())
        return nullptr;
    const auto& children = WindowAccess::children(*it->second);
    const auto child = children.find(id);
    return child == children.end() ? nullptr : child->second.get();
}

std::vector<Window*> adoptedCtrls(const Window& owner)
{
    std::vector<Window*> result;
    for(const auto& [id, host] : WindowAccess::state(owner).adoptedHosts)
    {
        auto& children = WindowAccess::children(*host);
        const auto child = children.find(id);
        if(child != children.end())
            result.push_back(child->second.get());
    }
    return result;
}

void deleteAdoptedCtrl(Window& owner, const unsigned id)
{
    auto& hosts = WindowAccess::state(owner).adoptedHosts;
    const auto it = hosts.find(id);
    if(it == hosts.end())
        return;
    WindowAccess::children(*it->second).erase(id);
    hosts.erase(it);
}

} // namespace touch
