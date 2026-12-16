// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ReplayTimeline.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "figures/noFigure.h"
#include "helpers/Range.h"
#include "mygettext/mygettext.h"
#include "postSystem/PostBox.h"
#include "postSystem/PostManager.h"
#include "postSystem/PostMsg.h"
#include "world/GameWorld.h"
#include "nodeObjs/noBase.h"
#include "gameData/GameConsts.h"
#include <algorithm>
#include <chrono>
#include <iterator>
#include <string>

namespace {
/// The game updates its statistics in this interval, so sampling more often gives nothing new
constexpr unsigned statisticInterval = static_cast<unsigned>(durationToGfs(std::chrono::seconds(30)));

ReplayStatisticSample takeSample(const GameWorld& world, unsigned gf)
{
    ReplayStatisticSample sample;
    sample.gf = gf;
    sample.values.resize(world.getNumPlayers());
    for(const auto playerId : helpers::range(world.getNumPlayers()))
    {
        const GamePlayer& player = world.getPlayer(playerId);
        if(!player.isUsed())
            continue;
        for(const auto type : helpers::enumRange<StatisticType>())
            sample.values[playerId][type] = player.getStatisticCurrentValue(type);
    }
    return sample;
}
} // namespace

void ReplayTimeline::addPostBoxes(GameWorld& world)
{
    PostManager& postMgr = world.getPostMgr();
    for(const auto playerId : helpers::range(world.getNumPlayers()))
    {
        if(world.getPlayer(playerId).isUsed() && !postMgr.getPostBox(playerId))
            postMgr.addPostBox(playerId);
    }
}

const ReplayStatisticSample* ReplayTimeline::getStatisticAt(unsigned gf) const
{
    const auto it = std::upper_bound(statistics_.begin(), statistics_.end(), gf,
                                     [](unsigned value, const ReplayStatisticSample& s) { return value < s.gf; });
    return it == statistics_.begin() ? nullptr : &*std::prev(it);
}

void ReplayTimeline::update(const GameWorld& world)
{
    const unsigned gf = world.getEvMgr().getCurrentGF();

    if(statistics_.empty() || (gf % statisticInterval == 0 && gf > statistics_.back().gf))
        statistics_.push_back(takeSample(world, gf));

    wasDefeated_.resize(world.getNumPlayers());
    for(const auto playerId : helpers::range(world.getNumPlayers()))
    {
        if(world.getPlayer(playerId).isDefeated() && !wasDefeated_[playerId])
        {
            wasDefeated_[playerId] = true;
            events_.push_back(ReplayEvent{ReplayEvent::Type::Defeat, gf, playerId, playerId, MapPoint::invalid()});
        }
    }

    checkAttacks(world, gf);
}

void ReplayTimeline::checkAttacks(const GameWorld& world, const unsigned gf)
{
    // Attackers reaching the flag of a building notify its owner. Use the same (translated) text to recognize it.
    const std::string attackMsg = _("We are under attack!");
    const PostManager& postMgr = world.getPostMgr();
    for(const auto defender : helpers::range(world.getNumPlayers()))
    {
        const PostBox* postBox = postMgr.getPostBox(defender);
        if(!postBox)
            continue;
        // Messages of this GF are the newest ones
        for(unsigned idx = postBox->getNumMsgs(); idx-- > 0;)
        {
            const PostMsg* msg = postBox->getMsg(idx);
            if(msg->getSendFrame() != gf)
                break;
            if(msg->getCategory() != PostCategory::Military || msg->getText() != attackMsg || !msg->getPos().isValid())
                continue;
            // The attacker is standing at the flag of the attacked building
            const MapPoint flagPos = world.getNeighbour(msg->getPos(), Direction::SouthEast);
            for(const noBase& figure : world.getFigures(flagPos))
            {
                if(figure.getGOT() != GO_Type::NofAttacker)
                    continue;
                const unsigned attacker = static_cast<const noFigure&>(figure).getPlayer();
                if(attacker != defender && attacks_.emplace(attacker, defender).second)
                {
                    events_.push_back(
                      ReplayEvent{ReplayEvent::Type::FirstAttack, gf, attacker, defender, msg->getPos()});
                }
            }
        }
    }
}
