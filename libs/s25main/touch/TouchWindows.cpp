// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CollisionDetection.h"
#include "Loader.h"
#include "PlatformFeatures.h"
#include "Settings.h"
#include "controls/ctrlEdit.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/reverse.h"
#include "ingameWindows/IngameWindow.h"
#include "ingameWindows/iwChat.h"
#include "touch/TouchUi.h"
#include "touch/WindowAccess.h"
#include <cmath>
#include <mygettext/mygettext.h>

namespace touch {
namespace {
    /// Additional space around the close and pin buttons that also hits them on touch screens.
    /// Only outside the window and into the title bar, not into the content.
    constexpr int buttonMargin = 12;
    /// Space in points above a window that was moved to the top of the screen: the system swipes from the top edge
    /// are not at its title bar anymore
    constexpr float topMarginPt = 28.f;
} // namespace

Rect extendHitBounds(const Rect& bounds, const bool isTitle)
{
    if(!VIDEODRIVER.isTouch())
        return bounds;
    Rect result = bounds;
    // The title bar (for moving the window) is extended upwards
    result.top -= buttonMargin;
    if(isTitle)
        return result;
    // The buttons also outwards (left or right) and into the title bar, but not into the content
    result.left -= buttonMargin;
    result.right += buttonMargin;
    return result;
}

IngameWindow* findWindowByButtonArea(const std::list<std::unique_ptr<IngameWindow>>& windows, const Position& pos)
{
    // On touch screens the close and pin buttons are larger than drawn, also outside of the window
    for(const auto& window : helpers::reverse(windows))
    {
        if(window->isInButtonTouchArea(pos))
            return window.get();
    }
    return nullptr;
}

void onTitlePressed(IngameWindow& wnd)
{
    ControlState& state = WindowAccess::state(wnd);
    state.titlePressX = wnd.getPos().x;
    state.titlePressY = wnd.getPos().y;
}

void onTitleReleased(IngameWindow& wnd)
{
    if(!isTouchInput())
        return;
    const ControlState& state = WindowAccess::state(wnd);
    // Moved: no tap
    if(wnd.getPos() != DrawPoint(state.titlePressX, state.titlePressY))
        return;
    const int margin =
      static_cast<int>(std::lround(VIDEODRIVER.getGuiScale().screenToView(topMarginPt * VIDEODRIVER.getDpiScale())));
    if(wnd.getPos().y < margin)
        wnd.setPos(DrawPoint(wnd.getPos().x, margin));
}

bool moveWindowUnderFinger(IngameWindow& wnd, const DrawPoint& pos)
{
    if(!VIDEODRIVER.isTouch() && platform::canWarpMouseCursor)
        return false;
    // The window is built with the sizes of the classic window and is converted later: the button is somewhere else
    // then. Move the window when that is done
    if(isSkinPending(wnd))
    {
        ControlState& state = WindowAccess::state(wnd);
        state.hasPendingCursor = true;
        state.pendingCursorX = pos.x - wnd.getDrawPos().x;
        state.pendingCursorY = pos.y - wnd.getDrawPos().y;
        return true;
    }
    // Touch equivalent of the smart cursor: Move the window so the default button is under the finger
    if(SETTINGS.global.smartCursor)
        wnd.setPos(wnd.getPos() + VIDEODRIVER.getMousePos() - pos);
    return true;
}

void onChatCreated(iwChat& chat, ctrlEdit& edit)
{
    // Button to send, in addition to the enter key (which is not at hand with an on-screen keyboard)
    edit.resize(Extent(190, 22));
    chat.addTextButton(iwChat::ID_btSend, DrawPoint(220, 30), Extent(60, 22), TextureColor::Green1, _("Send"),
                       NormalFont);
}

void onChatPaint(ctrlEdit& edit)
{
    // Ready to type right away. A keyboard hidden by the user stays hidden until the field is tapped
    edit.showScreenKeyboard();
}

} // namespace touch
