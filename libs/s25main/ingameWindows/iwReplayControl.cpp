// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwReplayControl.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "ReplayEvent.h"
#include "ReplayStatisticSample.h"
#include "ReplayTimeline.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/Range.h"
#include "helpers/format.hpp"
#include "ingameWindows/iwMsgbox.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/GameConsts.h"
#include "gameData/const_gui_ids.h"
#include "s25util/colors.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>

using namespace std::chrono_literals;

namespace {
enum
{
    ID_btPlayPause,
    ID_txtView,
    ID_cbView,
    ID_chkFoW,
    ID_txtTime,
    ID_btStatistics,
    ID_txtInfo,
    ID_grpStatType,
    ID_txtStatHeader,
    ID_mbFastForward,
    ID_btSpeedStart, // One per speed, must be last
};

struct SpeedOption
{
    std::chrono::milliseconds gfLength;
    const char* label;
};
constexpr std::array<SpeedOption, 7> speedOptions = {
  {{100ms, "x0.5"}, {50ms, "x1"}, {25ms, "x2"}, {12ms, "x4"}, {6ms, "x8"}, {3ms, "x16"}, {1ms, "x50"}}};
static_assert(speedOptions[1].gfLength == REFERENCE_SPEED);

struct StatTypeOption
{
    StatisticType type;
    unsigned imgIdx;
    const char* name;
};
// Same order and images as the statistics window
const std::array<StatTypeOption, 8> statTypeOptions = {
  {{StatisticType::Country, 167, gettext_noop("Size of country")},
   {StatisticType::Buildings, 168, gettext_noop("Buildings")},
   {StatisticType::Inhabitants, 169, gettext_noop("Inhabitants")},
   {StatisticType::Merchandise, 170, gettext_noop("Merchandise")},
   {StatisticType::Military, 171, gettext_noop("Military strength")},
   {StatisticType::Gold, 172, gettext_noop("Gold")},
   {StatisticType::Productivity, 173, gettext_noop("Productivity")},
   {StatisticType::Vanquished, 217, gettext_noop("Vanquished enemies")}}};

/// Window width: The screen width minus a margin, within the given bounds
constexpr int screenMargin = 40;
constexpr int minWidth = 760;
constexpr int maxWidth = 1000;
/// Only used until the real height is known
constexpr int initialHeight = 120;
constexpr int padding = 8;
constexpr int smallGap = 2;
/// Space between the "View:" label and its combobox
constexpr int labelGap = 4;
constexpr unsigned short viewListHeight = 200;
constexpr int rowHeight = 22;
constexpr Extent playBtSize(32, rowHeight);
constexpr Extent speedBtSize(38, rowHeight);
constexpr Extent viewCbSize(150, rowHeight);
constexpr Extent fowChkSize(160, rowHeight);
constexpr Extent statBtSize(110, rowHeight);
constexpr Extent statTypeBtSize(26, 30);
constexpr int timeTextWidth = 130;
/// Height of the timeline bar and the space above and below it for the event markers
constexpr int timelineBarHeight = 12;
constexpr int markerSize = 8;
constexpr int markerSpace = markerSize + 3;
constexpr int diagramHeight = 110;
constexpr int legendWidth = timeTextWidth;
/// Distance in pixels from which a marker counts as hovered
constexpr int markerHoverDist = markerSize / 2 + 1;
/// Width of the 3D border of the timeline bar
constexpr int barBorder = 2;
constexpr int tickHeight = 4;
/// Use the smallest tick interval at which ticks are at least that many pixels apart
constexpr int minTickDistance = 40;
/// How far the current position and the fast forward target extend above and below the timeline bar
constexpr int cursorOverhang = 3;
constexpr unsigned cursorWidth = 2;
constexpr unsigned statLineWidth = 2;
constexpr int legendBoxSize = 8;
/// Offset of the player name from the color box in the legend
constexpr int legendTextOffset = legendBoxSize + 4;
constexpr unsigned short minLegendNameWidth = 10;

const unsigned labelColor = makeColor(255, 136, 96, 52);
const unsigned axisColor = makeColor(255, 88, 44, 16);
const unsigned playedColor = makeColor(255, 168, 128, 48);
const unsigned markerBorderColor = makeColor(255, 16, 8, 0);
const unsigned cursorColor = COLOR_YELLOW;
const unsigned hoverColor = makeColor(160, 255, 255, 255);
const unsigned skipTargetColor = COLOR_ORANGE;

int computeWidth()
{
    const int screenWidth = static_cast<int>(VIDEODRIVER.getRenderSize().x);
    return std::clamp(screenWidth - screenMargin, minWidth, maxWidth);
}
} // namespace

namespace {
bool hasSavedPosition()
{
    const auto& settings = SETTINGS.windows.persistentSettings;
    const auto itSettings = settings.find(CGI_REPLAYCONTROL);
    return itSettings != settings.end() && itSettings->second.lastPos.isValid();
}
} // namespace

iwReplayControl::iwReplayControl(GameWorldView& gwv, FoWSetter setFoWHidden)
    // Check before constructing: Placing the window saves its position
    : iwReplayControl(gwv, std::move(setFoWHidden), hasSavedPosition())
{}

iwReplayControl::iwReplayControl(GameWorldView& gwv, FoWSetter setFoWHidden, const bool hasSavedPos)
    : IngameWindow(CGI_REPLAYCONTROL, IngameWindow::posLastOrCenter, Extent(computeWidth(), initialHeight), _("Replay"),
                   LOADER.getImageN("resource", 41)),
      gwv_(gwv), setFoWHidden_(std::move(setFoWHidden)), statType_(StatisticType::Country), showStatistics_(false)
{
    const int width = getSize().x;
    const int left = contentOffset.x + padding;
    const int right = width - contentOffsetEnd.x - padding;

    // Row 1: Play/pause, speeds_, view and FoW
    DrawPoint curPos(left, contentOffset.y + padding);
    addTextButton(ID_btPlayPause, curPos, playBtSize, TextureColor::Green2, ">", NormalFont, _("Play"));
    curPos.x += playBtSize.x + padding;
    for(const auto i : helpers::range(speedOptions.size()))
    {
        addTextButton(ID_btSpeedStart + i, curPos, speedBtSize, TextureColor::Grey, speedOptions[i].label, NormalFont,
                      _("Replay speed"));
        speeds_.push_back(speedOptions[i].gfLength);
        curPos.x += speedBtSize.x + smallGap;
    }

    curPos.x = right - fowChkSize.x;
    addCheckBox(ID_chkFoW, curPos, fowChkSize, TextureColor::Grey, _("Fog of war"), NormalFont);
    curPos.x -= viewCbSize.x + padding;
    auto* cbView = addComboBox(ID_cbView, curPos, viewCbSize, TextureColor::Grey, NormalFont, viewListHeight);
    const GameWorldBase& world = gwv_.getWorld();
    for(const auto playerId : helpers::range(world.getNumPlayers()))
    {
        const GamePlayer& player = world.getPlayer(playerId);
        if(!player.isUsed())
            continue;
        cbView->addItem(player.name);
        viewPlayers_.push_back(playerId);
    }
    addText(ID_txtView, curPos + DrawPoint(-labelGap, rowHeight / 2), _("View:"), COLOR_YELLOW,
            FontStyle::RIGHT | FontStyle::VCENTER, NormalFont);

    // Row 2: Time, timeline and statistics toggle
    curPos = DrawPoint(left, contentOffset.y + padding + rowHeight + padding + markerSpace);
    txtTime_ = addText(ID_txtTime, curPos + DrawPoint(0, timelineBarHeight / 2), "", COLOR_YELLOW,
                       FontStyle::LEFT | FontStyle::VCENTER, NormalFont);
    addTextButton(ID_btStatistics, DrawPoint(right - statBtSize.x, curPos.y + (timelineBarHeight - rowHeight) / 2),
                  statBtSize, TextureColor::Grey, _("Statistics"), NormalFont,
                  _("Show the statistics of the replay so far"));

    // Row 3: Info line
    curPos.y += timelineBarHeight + markerSpace + smallGap;
    txtInfo_ = addText(ID_txtInfo, curPos, "", labelColor, FontStyle::LEFT | FontStyle::NO_OUTLINE, NormalFont);
    txtInfo_->setMaxWidth(static_cast<unsigned short>(right - left));
    curPos.y += NormalFont->getHeight() + padding;
    collapsedSize_ = Extent(getIwSize().x, curPos.y - contentOffset.y);

    // Expanded part: Statistic type selection and diagram
    const int timelineLeft = getTimelineRect().getOrigin().x - getDrawPos().x;
    curPos.x = timelineLeft;
    ctrlOptionGroup* grpStatType = addOptionGroup(ID_grpStatType, GroupSelectType::Illuminate);
    for(const auto i : helpers::range(statTypeOptions.size()))
    {
        grpStatType->addImageButton(i, curPos, statTypeBtSize, TextureColor::Grey,
                                    LOADER.getImageN("io", statTypeOptions[i].imgIdx), _(statTypeOptions[i].name));
        curPos.x += statTypeBtSize.x + 1; // Directly next to each other like in the statistics window
    }
    grpStatType->setSelection(0);
    txtStatHeader_ =
      addText(ID_txtStatHeader, curPos + DrawPoint(padding, statTypeBtSize.y / 2), _(statTypeOptions[0].name),
              COLOR_YELLOW, FontStyle::LEFT | FontStyle::VCENTER, NormalFont);
    curPos.y += statTypeBtSize.y + padding + diagramHeight + NormalFont->getHeight() + padding;
    expandedSize_ = Extent(getIwSize().x, curPos.y - contentOffset.y);

    setStatisticsShown(false);

    // Default position: Bottom center above the button bar, if it was not moved before
    if(!hasSavedPos)
    {
        const Extent screenSize = VIDEODRIVER.getRenderSize();
        const int barHeight = LOADER.getImageN("resource", 29)->getHeight();
        setPos(DrawPoint((static_cast<int>(screenSize.x) - width) / 2,
                         static_cast<int>(screenSize.y) - barHeight - static_cast<int>(getSize().y)));
    }

    updateControls();
}

iwReplayControl::~iwReplayControl() = default;

void iwReplayControl::setStatisticsShown(bool show)
{
    showStatistics_ = show;
    getCtrl<ctrlOptionGroup>(ID_grpStatType)->setVisible(show);
    txtStatHeader_->setVisible(show);
    getCtrl<ctrlButton>(ID_btStatistics)->setIlluminated(show);
    // Keep the bottom edge in place so the window grows upwards
    const int oldBottom = getPos().y + getSize().y;
    setIwSize(show ? expandedSize_ : collapsedSize_);
    setPos(DrawPoint(getPos().x, oldBottom - static_cast<int>(getSize().y)));
}

unsigned iwReplayControl::getFirstGF() const
{
    const ReplayTimeline* timeline = GAMECLIENT.getReplayTimeline();
    return timeline ? timeline->getStartGF().value_or(GAMECLIENT.getGFNumber()) : GAMECLIENT.getGFNumber();
}

unsigned iwReplayControl::getEndGF() const
{
    return std::max(GAMECLIENT.getLastReplayGF(), getFirstGF() + 1u);
}

Rect iwReplayControl::getTimelineRect() const
{
    const int left = contentOffset.x + padding + timeTextWidth;
    const int right = getSize().x - contentOffsetEnd.x - padding - statBtSize.x - padding;
    const int top = contentOffset.y + padding + rowHeight + padding + markerSpace;
    return Rect(getDrawPos() + DrawPoint(left, top), Extent(right - left, timelineBarHeight));
}

Rect iwReplayControl::getDiagramRect() const
{
    const Rect timeline = getTimelineRect();
    const int top = getDrawPos().y + contentOffset.y + collapsedSize_.y + statTypeBtSize.y + padding;
    return Rect(DrawPoint(timeline.getOrigin().x, top), Extent(timeline.getSize().x, diagramHeight));
}

int iwReplayControl::gfToX(unsigned gf) const
{
    const Rect rect = getTimelineRect();
    const unsigned firstGF = getFirstGF();
    gf = std::clamp(gf, firstGF, getEndGF());
    const auto offset = static_cast<uint64_t>(gf - firstGF) * (rect.getSize().x - 1) / (getEndGF() - firstGF);
    return rect.left + static_cast<int>(offset);
}

unsigned iwReplayControl::xToGF(int x) const
{
    const Rect rect = getTimelineRect();
    const int offset = std::clamp(x - rect.left, 0, static_cast<int>(rect.getSize().x) - 1);
    const unsigned firstGF = getFirstGF();
    return firstGF
           + static_cast<unsigned>(static_cast<uint64_t>(offset) * (getEndGF() - firstGF)
                                   / std::max(1, static_cast<int>(rect.getSize().x) - 1));
}

const ReplayEvent* iwReplayControl::getEventAt(const Position& pos) const
{
    const ReplayTimeline* timeline = GAMECLIENT.getReplayTimeline();
    if(!timeline)
        return nullptr;
    const ReplayEvent* best = nullptr;
    int bestDist = std::numeric_limits<int>::max();
    for(const ReplayEvent& event : timeline->getEvents())
    {
        const Position center = getMarkerRect(event).getOrigin() + Position(markerSize / 2, markerSize / 2);
        const int dx = std::abs(pos.x - center.x);
        if(dx > markerHoverDist || std::abs(pos.y - center.y) > markerHoverDist)
            continue;
        if(dx < bestDist)
        {
            bestDist = dx;
            best = &event;
        }
    }
    return best;
}

Rect iwReplayControl::getMarkerRect(const ReplayEvent& event) const
{
    const Rect timeline = getTimelineRect();
    const int left = gfToX(event.gf) - markerSize / 2;
    // Attacks above the bar, defeats below it
    const int top = (event.type == ReplayEvent::Type::FirstAttack) ? timeline.top - markerSpace :
                                                                     timeline.bottom + markerSpace - markerSize;
    return Rect(left, top, markerSize, markerSize);
}

std::string iwReplayControl::describeEvent(const ReplayEvent& event) const
{
    const GameWorldBase& world = gwv_.getWorld();
    const std::string time = GAMECLIENT.formatGFTime(event.gf);
    switch(event.type)
    {
        case ReplayEvent::Type::FirstAttack:
            return helpers::format(_("%1%: First attack of %2% on %3%"), time, world.getPlayer(event.player).name,
                                   world.getPlayer(event.otherPlayer).name);
        case ReplayEvent::Type::Defeat:
            return helpers::format(_("%1%: %2% was defeated"), time, world.getPlayer(event.player).name);
    }
    return time;
}

void iwReplayControl::jumpTo(unsigned gf)
{
    const unsigned curGF = GAMECLIENT.getGFNumber();
    if(gf <= curGF)
        return;
    const bool wasPaused = GAMECLIENT.isPaused();
    skipTargetGF_ = gf;
    // Keep showing this window, so the progress is visible on the timeline
    GAMECLIENT.skipGF(gf, gwv_, [this]() {
        msgPaintBefore();
        draw();
    });
    skipTargetGF_.reset();
    // Skipping pauses the game, continue if it was running before
    if(!wasPaused && GAMECLIENT.getGFNumber() < GAMECLIENT.getLastReplayGF())
        GAMECLIENT.setPause(false);
}

void iwReplayControl::askFastForward(const unsigned gf)
{
    if(gf <= GAMECLIENT.getGFNumber())
        return;
    pendingSkipGF_ = gf;
    WINDOWMANAGER.show(std::make_unique<iwMsgbox>(
      _("Fast forward"),
      helpers::format(_("Fast forward from %1% to %2%? All game frames up to there have to be simulated, this can "
                        "take a while."),
                      GAMECLIENT.formatGFTime(GAMECLIENT.getGFNumber()), GAMECLIENT.formatGFTime(gf)),
      this, MsgboxButton::YesNo, MsgboxIcon::QuestionGreen, ID_mbFastForward));
}

void iwReplayControl::msgMsgBoxResult(const unsigned msgboxId, const MsgboxResult mbr)
{
    if(msgboxId != ID_mbFastForward)
        return;
    const auto targetGF = pendingSkipGF_;
    pendingSkipGF_.reset();
    if(mbr == MsgboxResult::Yes && targetGF)
        jumpTo(*targetGF);
}

void iwReplayControl::msgButtonClick(const unsigned ctrlId)
{
    if(ctrlId == ID_btPlayPause)
        GAMECLIENT.togglePause();
    else if(ctrlId == ID_btStatistics)
        setStatisticsShown(!showStatistics_);
    else if(ctrlId >= ID_btSpeedStart && ctrlId < ID_btSpeedStart + speeds_.size())
        GAMECLIENT.setNewSpeed(speeds_[ctrlId - ID_btSpeedStart]);
    updateControls();
}

void iwReplayControl::msgComboSelectItem(const unsigned ctrlId, const unsigned selection)
{
    if(ctrlId != ID_cbView || selection >= viewPlayers_.size())
        return;
    const unsigned curPlayer = gwv_.getViewer().getPlayerId();
    if(viewPlayers_[selection] != curPlayer)
        GAMECLIENT.changePlayerIngame(curPlayer, viewPlayers_[selection]);
}

void iwReplayControl::msgCheckboxChange(const unsigned ctrlId, const bool checked)
{
    if(ctrlId == ID_chkFoW)
        setFoWHidden_(!checked);
}

void iwReplayControl::msgOptionGroupChange(const unsigned ctrlId, const unsigned selection)
{
    if(ctrlId != ID_grpStatType || selection >= statTypeOptions.size())
        return;
    statType_ = statTypeOptions[selection].type;
    txtStatHeader_->setText(_(statTypeOptions[selection].name));
}

bool iwReplayControl::msgLeftDown(const MouseCoords& mc)
{
    if(!isMinimized())
    {
        if(isPointInRect(mc.pos, getTimelineClickRect())
           || (showStatistics_ && isPointInRect(mc.pos, getDiagramRect())))
        {
            const ReplayEvent* event = getEventAt(mc.pos);
            if(event && event->pos.isValid())
                gwv_.moveToMapPt(event->pos);
            else if(!event)
                askFastForward(xToGF(mc.pos.x));
            return true;
        }
    }
    return IngameWindow::msgLeftDown(mc);
}

Rect iwReplayControl::getTimelineClickRect() const
{
    Rect rect = getTimelineRect();
    // Include the markers
    rect.top -= markerSpace;
    rect.bottom += markerSpace;
    return rect;
}

void iwReplayControl::updateHoverPos()
{
    hoverPos_.reset();
    if(isMinimized())
        return;
    const Position mousePos = VIDEODRIVER.getMousePos();
    if(isPointInRect(mousePos, getTimelineClickRect())
       || (showStatistics_ && isPointInRect(mousePos, getDiagramRect())))
        hoverPos_ = mousePos;
}

void iwReplayControl::updateControls()
{
    const bool paused = GAMECLIENT.isPaused();
    auto* btPlay = getCtrl<ctrlTextButton>(ID_btPlayPause);
    btPlay->setText(paused ? ">" : "||");
    btPlay->setTooltip(paused ? _("Play") : _("Pause"));

    const auto gfLength = GAMECLIENT.getGFLengthReq();
    for(const auto i : helpers::range(speeds_.size()))
        getCtrl<ctrlButton>(ID_btSpeedStart + i)->setIlluminated(speeds_[i] == gfLength);

    getCtrl<ctrlCheck>(ID_chkFoW)->setChecked(!GAMECLIENT.isReplayFOWDisabled());

    const unsigned viewedPlayer = gwv_.getViewer().getPlayerId();
    auto* cbView = getCtrl<ctrlComboBox>(ID_cbView);
    const auto it = std::find(viewPlayers_.begin(), viewPlayers_.end(), viewedPlayer);
    if(it != viewPlayers_.end())
    {
        const auto idx = static_cast<unsigned>(it - viewPlayers_.begin());
        if(cbView->getSelection() != idx)
            cbView->setSelection(idx);
    }

    const unsigned curGF = GAMECLIENT.getGFNumber();
    txtTime_->setText(GAMECLIENT.formatGFTime(curGF) + " / " + GAMECLIENT.formatGFTime(getEndGF()));

    // Info line: What is below the mouse or a summary
    std::string info;
    if(hoverPos_)
    {
        const ReplayEvent* event = getEventAt(*hoverPos_);
        const unsigned hoverGF = event ? event->gf : xToGF(hoverPos_->x);
        if(event)
            info = describeEvent(*event) + " - " + _("Click to show the place");
        else if(hoverGF <= curGF)
            info = GAMECLIENT.formatGFTime(hoverGF) + " - " + _("Jumping back is not possible");
        else
            info = GAMECLIENT.formatGFTime(hoverGF) + " - " + _("Click to fast forward to there");
    } else if(skipTargetGF_)
        info = helpers::format(_("Fast forwarding to %1%..."), GAMECLIENT.formatGFTime(*skipTargetGF_));
    else
        info = _("Click on the timeline to fast forward. Events are marked once they happened.");
    txtInfo_->setText(info);
}

void iwReplayControl::msgPaintBefore()
{
    IngameWindow::msgPaintBefore();
    // Before the controls are drawn, so they show the current state
    updateHoverPos();
    updateControls();
}

void iwReplayControl::drawContent()
{
    drawTimeline();
    if(showStatistics_)
        drawStatistics();
}

void iwReplayControl::drawTimeline()
{
    const Rect rect = getTimelineRect();
    const unsigned curGF = GAMECLIENT.getGFNumber();
    const GameWorldBase& world = gwv_.getWorld();

    draw3D(rect, TextureColor::Grey, false);
    const int curX = gfToX(curGF);
    if(curX > rect.left + barBorder)
    {
        drawRectangle(Rect(rect.left + barBorder, rect.top + barBorder, curX - rect.left - barBorder,
                           rect.getSize().y - 2 * barBorder),
                      playedColor);
    }

    // Ticks at full minutes/hours, using the smallest interval that keeps them apart far enough
    const unsigned firstGF = getFirstGF();
    const unsigned endGF = getEndGF();
    const unsigned totalGFs = endGF - firstGF;
    for(const auto interval : {1min, 5min, 10min, 15min, 30min, 60min, 120min, 240min})
    {
        const auto intervalGFs = static_cast<unsigned>(durationToGfs(interval));
        if(static_cast<uint64_t>(intervalGFs) * rect.getSize().x < static_cast<uint64_t>(minTickDistance) * totalGFs)
            continue;
        for(unsigned gf = (firstGF / intervalGFs + 1) * intervalGFs; gf < endGF; gf += intervalGFs)
        {
            const int x = gfToX(gf);
            drawLine(DrawPoint(x, rect.bottom - tickHeight), DrawPoint(x, rect.bottom), 1, axisColor);
        }
        break;
    }

    if(skipTargetGF_)
        drawCursor(rect, gfToX(*skipTargetGF_), skipTargetColor);

    if(const ReplayTimeline* timeline = GAMECLIENT.getReplayTimeline())
    {
        for(const ReplayEvent& event : timeline->getEvents())
        {
            const Rect box = getMarkerRect(event);
            const int x = gfToX(event.gf);
            drawRectangle(Rect(box.left - 1, box.top - 1, markerSize + 2, markerSize + 2), markerBorderColor);
            if(event.type == ReplayEvent::Type::FirstAttack)
            {
                // Split in the colors of attacker (left) and attacked player (right)
                drawRectangle(Rect(box.getOrigin(), Extent(markerSize / 2, markerSize)),
                              world.getPlayer(event.player).color);
                drawRectangle(Rect(box.left + markerSize / 2, box.top, markerSize / 2, markerSize),
                              world.getPlayer(event.otherPlayer).color);
                drawLine(DrawPoint(x, box.bottom), DrawPoint(x, rect.top + barBorder), 1, markerBorderColor);
            } else
            {
                // Crossed out in the color of the defeated player
                drawRectangle(box, world.getPlayer(event.player).color);
                drawLine(box.getOrigin(), DrawPoint(box.right, box.bottom), 1, markerBorderColor);
                drawLine(DrawPoint(box.left, box.bottom), DrawPoint(box.right, box.top), 1, markerBorderColor);
                drawLine(DrawPoint(x, rect.bottom - barBorder), DrawPoint(x, box.top), 1, markerBorderColor);
            }
        }
    }

    drawCursor(rect, curX, cursorColor);
    if(hoverPos_)
    {
        const int x = std::clamp(hoverPos_->x, rect.left, rect.right - 1);
        drawLine(DrawPoint(x, rect.top), DrawPoint(x, rect.bottom), 1, hoverColor);
    }
}

void iwReplayControl::drawCursor(const Rect& timeline, const int x, const unsigned color)
{
    drawLine(DrawPoint(x, timeline.top - cursorOverhang), DrawPoint(x, timeline.bottom + cursorOverhang), cursorWidth,
             color);
}

void iwReplayControl::drawStatistics()
{
    const ReplayTimeline* timeline = GAMECLIENT.getReplayTimeline();
    if(!timeline || timeline->getStatistics().empty())
        return;
    const Rect rect = getDiagramRect();
    const GameWorldBase& world = gwv_.getWorld();
    const unsigned curGF = GAMECLIENT.getGFNumber();
    const auto& samples = timeline->getStatistics();

    // Value range of everything recorded so far
    unsigned maxVal = 1;
    unsigned minVal = SETTINGS.ingame.scaleStatistics ? std::numeric_limits<unsigned>::max() : 0u;
    for(const ReplayStatisticSample& sample : samples)
    {
        for(const unsigned playerId : viewPlayers_)
        {
            const unsigned value = sample.values[playerId][statType_];
            maxVal = std::max(maxVal, value);
            minVal = std::min(minVal, value);
        }
    }
    if(minVal >= maxVal)
        minVal = maxVal - 1;

    // Axes
    const int axisY = rect.bottom + 1;
    drawLine(DrawPoint(rect.left, axisY), DrawPoint(rect.right, axisY), 1, axisColor);
    drawLine(DrawPoint(rect.right, rect.top), DrawPoint(rect.right, axisY), 1, axisColor);
    NormalFont->draw(DrawPoint(rect.right - smallGap, rect.top), std::to_string(maxVal),
                     FontStyle::RIGHT | FontStyle::TOP | FontStyle::NO_OUTLINE, labelColor);
    if(minVal > 0)
    {
        NormalFont->draw(DrawPoint(rect.right - smallGap, rect.bottom - 1), std::to_string(minVal),
                         FontStyle::RIGHT | FontStyle::BOTTOM | FontStyle::NO_OUTLINE, labelColor);
    }
    NormalFont->draw(DrawPoint(rect.left, axisY + smallGap), GAMECLIENT.formatGFTime(getFirstGF()),
                     FontStyle::LEFT | FontStyle::TOP | FontStyle::NO_OUTLINE, labelColor);
    NormalFont->draw(DrawPoint(rect.right, axisY + smallGap), GAMECLIENT.formatGFTime(getEndGF()),
                     FontStyle::RIGHT | FontStyle::TOP | FontStyle::NO_OUTLINE, labelColor);

    const auto toY = [&](unsigned value) {
        const auto offset = static_cast<uint64_t>(value - minVal) * rect.getSize().y / (maxVal - minVal);
        return rect.bottom - static_cast<int>(offset);
    };

    // One line per player
    for(const unsigned playerId : viewPlayers_)
    {
        const unsigned color = world.getPlayer(playerId).color;
        for(size_t i = 1; i < samples.size(); ++i)
        {
            const ReplayStatisticSample& prev = samples[i - 1];
            const ReplayStatisticSample& cur = samples[i];
            const DrawPoint from(gfToX(prev.gf), toY(prev.values[playerId][statType_]));
            const DrawPoint to(gfToX(cur.gf), toY(cur.values[playerId][statType_]));
            drawLine(from, to, statLineWidth, color);
        }
    }

    // Current position and mouse position
    const int curX = gfToX(curGF);
    drawLine(DrawPoint(curX, rect.top), DrawPoint(curX, axisY), cursorWidth, cursorColor);
    unsigned legendGF = curGF;
    if(hoverPos_)
    {
        const int x = std::clamp(hoverPos_->x, rect.left, rect.right - 1);
        drawLine(DrawPoint(x, rect.top), DrawPoint(x, rect.bottom), 1, hoverColor);
        legendGF = std::min(xToGF(x), curGF);
    }

    // Legend left of the diagram with the values at the current (or hovered) position
    const ReplayStatisticSample* legendSample = timeline->getStatisticAt(legendGF);
    DrawPoint legendPos(getDrawPos().x + contentOffset.x + padding, rect.top);
    NormalFont->draw(legendPos, GAMECLIENT.formatGFTime(legendSample ? legendSample->gf : legendGF), FontStyle::LEFT,
                     COLOR_YELLOW);
    legendPos.y += NormalFont->getHeight() + smallGap;
    const int legendLineHeight = std::max<int>(NormalFont->getHeight(), (rect.getSize().y - NormalFont->getHeight())
                                                                          / std::max<int>(1, viewPlayers_.size()));
    for(const unsigned playerId : viewPlayers_)
    {
        const GamePlayer& player = world.getPlayer(playerId);
        drawRectangle(Rect(legendPos + DrawPoint(0, smallGap), Extent(legendBoxSize, legendBoxSize)), player.color);
        const std::string value = legendSample ? std::to_string(legendSample->values[playerId][statType_]) : "-";
        const unsigned valueWidth = NormalFont->getWidth(value);
        const int nameWidth = legendWidth - padding - legendTextOffset - static_cast<int>(valueWidth) - labelGap;
        NormalFont->draw(legendPos + DrawPoint(legendTextOffset, 0), player.name, FontStyle::LEFT,
                         player.isDefeated() ? COLOR_GREY : COLOR_YELLOW,
                         std::max(static_cast<unsigned short>(std::max(nameWidth, 0)), minLegendNameWidth));
        NormalFont->draw(legendPos + DrawPoint(legendWidth - padding, 0), value, FontStyle::RIGHT, COLOR_YELLOW);
        legendPos.y += legendLineHeight;
    }
}
