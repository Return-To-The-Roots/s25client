// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "controls/ctrlEdit.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include <algorithm>

namespace touch {

Rect areaAboveKeyboard(const ctrlEdit& edit)
{
    const Rect fieldRect = edit.getDrawRect();
    // The system moves the view so the bottom of this area is above the keyboard. For fields in a window show the
    // whole window (e.g. its buttons), but never push the field itself out of the top of the screen
    IngameWindow* wnd = nullptr;
    for(Window* parent = edit.getParent(); parent; parent = parent->getParent())
    {
        if(auto* iw = dynamic_cast<IngameWindow*>(parent))
            wnd = iw;
    }
    if(!wnd)
        return fieldRect;
    const Extent screen = VIDEODRIVER.getRenderSize();
    Rect wndRect = wnd->getDrawRect();
    // The keyboard is shown and its height is known: lift floating windows if the active text field sits behind it,
    // and report the area above the keyboard so SDL does not shift the whole view redundantly
    const unsigned keyboard = getKeyboardHeight();
    if(keyboard > 0 && keyboard < screen.y)
    {
        const int keyboardTop = static_cast<int>(screen.y - keyboard);
        constexpr int keyboardGap = 8;
        if(!isFullScreenWindow(*wnd) && fieldRect.bottom > keyboardTop - keyboardGap)
        {
            const Rect safe = getSafeArea();
            const int maxUp = std::max(0, wndRect.top - safe.top);
            const int shift = std::min(fieldRect.bottom - (keyboardTop - keyboardGap), maxUp);
            if(shift > 0)
            {
                wnd->setPos(DrawPoint(wnd->getPos().x, wnd->getPos().y - shift), false);
                wndRect = wnd->getDrawRect();
            }
        }
        const Rect currentField = edit.getDrawRect();
        if(currentField.bottom <= keyboardTop)
        {
            const int bottom = std::min(wndRect.getEndPt().y, keyboardTop);
            return Rect(wndRect.getOrigin(),
                        Extent(wndRect.getSize().x, static_cast<unsigned>(std::max(1, bottom - wndRect.top))));
        }
    }
    // Height above the keyboard: the real one, else estimated: the keyboard needs about half the height in landscape,
    // about a third in portrait. Too large an estimate only shows less of the window, never hides the field
    const float keyboardRatio = screen.x > screen.y ? 0.52f : 0.36f;
    const int freeHeight = keyboard > 0 && keyboard < screen.y ? static_cast<int>(screen.y - keyboard) :
                                                                 static_cast<int>(screen.y * (1.f - keyboardRatio));
    const int bottom = std::min<int>(wndRect.getEndPt().y, fieldRect.top + freeHeight);
    return Rect(wndRect.getOrigin(),
                Extent(wndRect.getSize().x, static_cast<unsigned>(std::max(1, bottom - wndRect.top))));
}

} // namespace touch
