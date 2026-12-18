// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "touch/ControlState.h"
#include <functional>
#include <vector>

class Window;

namespace touch {

/// Move the control `id` of `owner` into `host` (e.g. the content of a ScrollPanel). Its position is then relative to
/// `host`, but it stays on the screen where it was. The control keeps `owner` as its parent: it still sends all of its
/// messages (clicks, changes) to `owner`, and `owner` still finds it with GetCtrl, GetCtrls and DeleteCtrl.
/// Returns the control or nullptr if owner has no such control. `host` must not have a control with that id.
Window* adopt(Window& owner, unsigned id, Window& host);
/// Take over every control with an id for which `filter` is true as soon as owner adds it (and now, for the existing
/// ones). The panel that holds `host` is never taken over itself.
void setAutoAdopt(Window& owner, Window& host, std::function<bool(unsigned)> filter);

} // namespace touch
