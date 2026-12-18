// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/GraphicsToken.h"
#include <map>
#include <utility>

namespace touch {

/// Keeps things derived from the loaded graphics. What was made for another token (other files loaded, other world
/// type) is made again when it is asked for, so it never shows the graphics of a game played before
template<typename Key, typename Value>
class TokenCache
{
public:
    /// The value for the key and token. make() creates it if there is none or it is from another token
    template<typename Factory>
    Value& get(const Key& key, const GraphicsToken& token, Factory&& make)
    {
        auto it = entries_.find(key);
        if(it == entries_.end())
            it = entries_.emplace(key, Entry{token, make()}).first;
        else if(it->second.token != token)
            it->second = Entry{token, make()};
        return it->second.value;
    }

private:
    struct Entry
    {
        GraphicsToken token;
        Value value;
    };
    std::map<Key, Entry> entries_;
};

} // namespace touch
