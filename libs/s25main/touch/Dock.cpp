// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/Dock.h"
#include "CollisionDetection.h"
#include "Game.h"
#include "Loader.h"
#include "WindowManager.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskGameInterface.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/iwChat.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "touch/ZoomedImageButton.h"
#include <algorithm>
#include <cmath>
#include <mygettext/mygettext.h>

namespace touch {

namespace {
    enum
    {
        // Behind the IDs of dskGameInterface
        ID_btChat = 101
    };
    /// Size of the buttons, their offset to the bar graphic and the offset of the number of messages to the post button
    /// (as in dskGameInterface)
    constexpr Extent btSizeDesign(37, 32);
    constexpr DrawPoint btOffsetDesign(44, 4);
    constexpr DrawPoint numMsgOffsetDesign(18, 24);
    /// The lower bar and its buttons are drawn larger for fingers
    constexpr float largeBarZoom = 1.5f;
    /// Size of the bar graphic of the original game (resource 29), it has room for 4 buttons
    constexpr Extent barDesignSize(236, 40);
    /// Horizontal part of the lower bar graphic (without the stone ends), that is repeated for more buttons
    constexpr int barTileStart = 60, barTileEnd = 176;
    /// The zoom gets smaller in steps of 1 / zoomStepsPerUnit when the bar does not fit the width
    constexpr int zoomStepsPerUnit = 16;
    /// Smallest zoom of the last resort (so the bar is still seen on a tiny screen)
    constexpr int minZoomSteps = 4;
    /// Height of the buttons that a finger can still hit (the buttons are not made smaller than this by the width as
    /// long as cutting off parts of the stone ends helps)
    constexpr int minFingerHeight = 40;
} // namespace

DockLayout computeDockLayout(const Rect& safe, const Extent& screen, unsigned numButtons)
{
    const int safeWidth = static_cast<int>(safe.getSize().x);
    const int stoneLeft = btOffsetDesign.x;
    const int stoneRight = static_cast<int>(barDesignSize.x) - btOffsetDesign.x - 4 * static_cast<int>(btSizeDesign.x);

    DockLayout result;
    int barWidth = 0;
    // Largest zoom first: the bar only gets smaller as far as it needs to
    for(int steps = static_cast<int>(std::lround(largeBarZoom * zoomStepsPerUnit)); steps >= minZoomSteps; --steps)
    {
        const float zoom = static_cast<float>(steps) / zoomStepsPerUnit;
        const auto scale = [zoom](int value) {
            return static_cast<int>(std::lround(static_cast<float>(value) * zoom));
        };
        result.zoom = zoom;
        result.buttonSize = Extent(scale(btSizeDesign.x), scale(btSizeDesign.y));
        const int buttonsWidth = static_cast<int>(result.buttonSize.x * numButtons);
        barWidth = scale(stoneLeft) + buttonsWidth + scale(stoneRight);
        // At the smallest size that a finger can hit, half of each stone end may be cut off by the screen instead of
        // making the buttons smaller
        const int cutOff = static_cast<int>(result.buttonSize.y) <= minFingerHeight ? (barWidth - buttonsWidth) / 2 : 0;
        if(barWidth - cutOff <= safeWidth)
            break;
    }
    const auto scale = [&result](int value) {
        return static_cast<int>(std::lround(static_cast<float>(value) * result.zoom));
    };
    const int barHeight = scale(barDesignSize.y);
    // The bar sits at the very bottom of the screen and ignores the lower safe area (home indicator): lifting it would
    // waste playing space. Only the left and right safe area are respected.
    const int barBottom = static_cast<int>(screen.y);
    const DrawPoint barPos(safe.left + (safeWidth - barWidth) / 2, barBottom - barHeight);
    result.bar = Rect(barPos, Extent(static_cast<unsigned>(barWidth), static_cast<unsigned>(barHeight)));
    result.buttons = Rect(barPos + DrawPoint(scale(stoneLeft), scale(btOffsetDesign.y)),
                          Extent(result.buttonSize.x * numButtons, result.buttonSize.y));
    return result;
}

int Dock::scale(int value) const
{
    return static_cast<int>(std::lround(value * zoom_));
}

Extent Dock::buttonSize() const
{
    return Extent(scale(btSizeDesign.x), scale(btSizeDesign.y));
}

std::array<unsigned, 5> Dock::getAllButtonIds() const
{
    return {buttonIds_[0], buttonIds_[1], buttonIds_[2], buttonIds_[3], ID_btChat};
}

void Dock::init(const std::array<unsigned, 4>& buttonIds, unsigned numMsgTextId)
{
    if(!isTouchDevice())
        return;
    active_ = true;
    buttonIds_ = buttonIds;
    numMsgTextId_ = numMsgTextId;
    zoom_ = largeBarZoom;
    const Extent btSize = buttonSize();

    // Replace the buttons of upstream by those drawing their image larger
    for(const unsigned id : buttonIds_)
    {
        const auto* oldButton = gi_.getCtrl<ctrlImageButton>(id);
        // Drawing does not change the image, ctrlBaseImage only offers const access to it
        auto button = std::make_unique<ZoomedImageButton>(
          &gi_, id, oldButton->getPos(), btSize, oldButton->getTexture(), const_cast<ITexture*>(oldButton->getImage()),
          oldButton->getTooltip(), zoom_);
        button->setBorder(false);
        gi_.deleteCtrl(id);
        gi_.addCtrl(std::move(button));
    }

    // Shortcut, as there is no keyboard: chat (multiplayer). Game speed and pause are in the main selection, house
    // names and productivity in the action window, and a 3-finger swipe left jumps to the last position
    gi_
      .addTextButton(ID_btChat, DrawPoint(0, 0), btSize, TextureColor::Green1, _("Chat"), NormalFont, _("Chat Window"))
      ->setBorder(false);
    // Chat only with other players
    auto* chat = gi_.getCtrl<ctrlButton>(ID_btChat);
    chat->setVisible(!GAMECLIENT.isReplayModeOn() && !gi_.game_->world_.isSinglePlayer());

    place();
}

unsigned Dock::countVisibleButtons() const
{
    const auto ids = getAllButtonIds();
    return static_cast<unsigned>(std::count_if(ids.begin(), ids.end(), [this](unsigned id) {
        const auto* button = gi_.getCtrl<ctrlButton>(id);
        return button && button->isVisible();
    }));
}

DockLayout Dock::getLayout() const
{
    // Get real renderer size as the window size may get capped but the bar should stay at the bottom
    return computeDockLayout(getSafeArea(), VIDEODRIVER.getRenderSize(), countVisibleButtons());
}

Rect Dock::getButtonsRect() const
{
    return getLayout().buttons;
}

void Dock::place()
{
    if(!isActive())
        return;
    placed_ = getLayout();
    zoom_ = placed_.zoom;
    DrawPoint pos = placed_.buttons.getOrigin();
    const Extent btSize = placed_.buttonSize;
    for(const unsigned id : getAllButtonIds())
    {
        auto* button = gi_.getCtrl<ctrlButton>(id);
        if(!button || !button->isVisible())
            continue;
        // The bar gets smaller when the buttons do not fit the width
        if(auto* zoomedButton = dynamic_cast<ZoomedImageButton*>(button))
            zoomedButton->setZoom(zoom_);
        button->resize(btSize);
        button->setPos(pos);
        // The last of the original buttons shows the number of messages
        if(id == buttonIds_.back())
            gi_.getCtrl<ctrlText>(numMsgTextId_)
              ->setPos(pos + DrawPoint(scale(numMsgOffsetDesign.x), scale(numMsgOffsetDesign.y)));
        pos.x += btSize.x;
    }
}

bool Dock::draw()
{
    if(!isActive())
        return false;
    glArchivItem_Bitmap& imgButtonBar = *LOADER.getImageN("resource", 29);
    // Safe area or visible buttons changed (e.g. rotation): place the buttons again before drawing them
    const DockLayout layout = getLayout();
    if(layout.bar != placed_.bar || layout.buttons != placed_.buttons || layout.zoom != placed_.zoom)
        place();
    const DrawPoint barPos = placed_.bar.getOrigin();
    const int srcHeight = imgButtonBar.getHeight();
    const int dstHeight = static_cast<int>(placed_.bar.getSize().y);
    // Draws the part [srcLeft, srcLeft + srcWidth) of the graphic at x, enlarged like the buttons
    const auto drawPart = [&](int x, int srcLeft, int srcWidth, int dstWidth) {
        imgButtonBar.draw(Rect(DrawPoint(x, barPos.y), Extent(dstWidth, dstHeight)),
                          Rect(DrawPoint(srcLeft, 0), Extent(srcWidth, srcHeight)));
    };
    int x = barPos.x;
    // Left end with the start of the middle part
    drawPart(x, 0, barTileStart, scale(barTileStart));
    x += scale(barTileStart);
    // Repeat the middle part until the right end
    const int rightEndWidth = imgButtonBar.getWidth() - barTileEnd;
    const int middleEnd = placed_.bar.right - scale(rightEndWidth);
    const int tileWidth = scale(barTileEnd - barTileStart);
    while(x < middleEnd)
    {
        // The last piece is cut off
        const int dstWidth = std::min(tileWidth, middleEnd - x);
        const int srcWidth = std::max(1, static_cast<int>(std::lround(dstWidth / zoom_)));
        drawPart(x, barTileStart, srcWidth, dstWidth);
        x += dstWidth;
    }
    drawPart(x, barTileEnd, rightEndWidth, scale(rightEndWidth));
    return true;
}

Rect Dock::barRect(const Rect& original) const
{
    return isActive() ? getButtonsRect() : original;
}

bool Dock::isInBar(const Position& pos) const
{
    return isActive() && isPointInRect(pos, getLayout().bar);
}

bool Dock::onClick(unsigned ctrlId)
{
    switch(ctrlId)
    {
        case ID_btChat: WINDOWMANAGER.toggleWindow(std::make_unique<iwChat>(&gi_)); return true;
    }
    return false;
}

} // namespace touch
