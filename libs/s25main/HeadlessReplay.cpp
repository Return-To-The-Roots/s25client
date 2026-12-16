// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "HeadlessReplay.h"
#include "EventManager.h"
#include "Game.h"
#include "GameSetup.h"
#include "PlayerInfo.h"
#include "Savegame.h"
#include "ai/random.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include <stdexcept>
#include <string>

HeadlessReplay::HeadlessReplay(const boost::filesystem::path& replayPath)
{
    if(!replay_.loadHeader(replayPath) || !replay_.loadGameData(mapInfo_))
    {
        const std::string reason =
          replay_.getLastErrorMsg().empty() ? std::string("Unknown error") : replay_.getLastErrorMsg();
        throw std::runtime_error("Could not load replay " + replayPath.string() + ": " + reason);
    }

    std::vector<PlayerInfo> players;
    players.reserve(replay_.getNumPlayers());
    for(unsigned i = 0; i < replay_.getNumPlayers(); ++i)
        players.emplace_back(replay_.getPlayer(i));

    startGF_ = mapInfo_.savegame ? mapInfo_.savegame->start_gf : 0;
    RANDOM.init(replay_.getSeed());
    AI::getRandomGenerator().seed(replay_.getSeed());

    game_ = std::make_unique<Game>(replay_.ggs, startGF_, players);
    setupGameWorld(*game_, mapInfo_, localGameState_, &replay_);

    // A script writing to stdout would corrupt whatever the caller prints
    if(game_->world_.hasLua())
        game_->world_.getLua().setSuppressStdout(true);

    game_->start(isFromSavegame());
    nextGF_ = replay_.readGF();
}

HeadlessReplay::~HeadlessReplay() = default;

const GameWorld& HeadlessReplay::getWorld() const
{
    return game_->world_;
}

GameWorld& HeadlessReplay::getWorld()
{
    return game_->world_;
}

unsigned HeadlessReplay::getCurrentGF() const
{
    return game_->em_->getCurrentGF();
}

bool HeadlessReplay::runGF()
{
    const unsigned curGF = getCurrentGF();
    if(desync_ || curGF > replay_.getLastGF())
        return false;
    if(nextGF_ && *nextGF_ < curGF)
    {
        throw std::runtime_error("Corrupt replay: next command is for GF " + std::to_string(*nextGF_)
                                 + " but the game is already at GF " + std::to_string(curGF));
    }

    desync_ = executeReplayCommands(replay_, nextGF_, *game_).desync;

    // Stop at a desync so the world and the RNG log still show the state that produced it
    if(desync_)
        return false;
    game_->runGF();
    return getCurrentGF() <= replay_.getLastGF();
}

bool HeadlessReplay::run(const std::function<void(const HeadlessReplay&)>& onGameFrame)
{
    bool hasMoreFrames;
    do
    {
        hasMoreFrames = runGF();
        if(onGameFrame)
            onGameFrame(*this);
    } while(hasMoreFrames);
    return !desync_;
}
