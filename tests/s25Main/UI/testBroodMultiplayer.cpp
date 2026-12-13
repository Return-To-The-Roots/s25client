// SPDX-License-Identifier: GPL-2.0-or-later
// Opt-in, two independent OS processes using production TCP client/server and simulation.
#include "AsyncChecksum.h"
#include "Game.h"
#include "GameManager.h"
#include "WindowManager.h"
#include "drivers/VideoDriverWrapper.h"
#include "drivers/AudioDriverWrapper.h"
#include "s25util/Log.h"
#include "GamePlayer.h"
#include "GameLobby.h"
#include "GameLobbyController.h"
#include "JoinPlayerInfo.h"
#include "Loader.h"
#include "Settings.h"
#include "BuildingRegister.h"
#include "buildings/nobMilitary.h"
#include "network/ClientInterface.h"
#include "network/CreateServerInfo.h"
#include "network/GameClient.h"
#include "network/GameServer.h"
#include "addons/const_addons.h"
#include "rttr/test/ConfigOverride.hpp"
#include "uiHelper/uiHelpers.hpp"
#include "s25util/Socket.h"
#include <boost/test/unit_test.hpp>
#include <boost/filesystem.hpp>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <thread>

namespace {
struct MultiplayerObserver : ClientInterface {
    std::shared_ptr<Game> game;
    bool failed = false;
    void CI_GameLoading(std::shared_ptr<Game> value) override { game = std::move(value); }
    void CI_Error(ClientError error) override { failed = true; BOOST_ERROR("Client error " << static_cast<int>(error)); }
    void CI_Async(const std::string& values) override { failed = true; BOOST_ERROR("DESYNC " << values); }
};
}
BOOST_AUTO_TEST_CASE(BroodTwoProcessMultiplayer)
{
    const char* role = std::getenv("RTTR_MP_ROLE");
    if(!role) { BOOST_TEST_MESSAGE("Opt-in: run run_multiplayer_v18.py"); return; }
    const bool host = std::string(role) == "host";
    const boost::filesystem::path root(std::getenv("RTTR_BROOD_TEST_ROOT"));
    const boost::filesystem::path user(std::getenv("RTTR_MP_USER"));
    boost::filesystem::create_directories(user / "mapsPlayed");
    boost::filesystem::create_directories(user / "replays");
    rttr::test::ConfigOverride gamePath("GAME", root), rttrPath("RTTR", root / "RTTR"), userPath("USERDATA", user);
    uiHelper::initGUITests();
    LOADER.initResourceFolders();
    BOOST_REQUIRE(LOADER.LoadFilesAtStart());
    Socket::Initialize();
    GameManager manager(LOG, SETTINGS, VIDEODRIVER, AUDIODRIVER, WINDOWMANAGER);
    setGlobalGameManager(&manager);
    SETTINGS.interface.autosaveInterval = 0;
    SETTINGS.lobby.name = host ? "Brood test host" : "Brood test peer";
    auto& client = GAMECLIENT;
    MultiplayerObserver observer;
    client.SetInterface(&observer);
    struct Cleanup { ~Cleanup() { GAMECLIENT.SetInterface(nullptr); GAMECLIENT.Stop(); GAMESERVER.Stop(); setGlobalGameManager(nullptr); } } cleanup;
    const auto port = static_cast<uint16_t>(std::stoi(std::getenv("RTTR_MP_PORT")));
    if(host) {
        BOOST_REQUIRE(client.HostGame(CreateServerInfo(ServerType::Direct, port, "Brood regression"),
            MapDescription(std::getenv("RTTR_MP_MAP"), MapType::OldMap)));
    } else BOOST_REQUIRE(client.Connect("127.0.0.1", "", ServerType::Direct, port, false, false));
    std::ofstream out((user / "checkpoints.csv").string());
    out << "gf,rng,objects,objectIds,events,eventIds,military,coinCommands\n";
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::minutes(8);
    bool configured=false, countdown=false, started=false;
    unsigned lastGF=0, coinCommands=0;
    const unsigned limit = std::stoul(std::getenv("RTTR_MP_FRAMES"));
    while(std::chrono::steady_clock::now() < deadline && !observer.failed) {
        if(host) GAMESERVER.Run();
        client.Run();
        if(client.GetState() == ClientState::Config) {
            auto lobby = client.GetGameLobby();
            GameLobbyController ctrl(lobby, client.GetMainPlayer());
            if(!configured && (!host || (lobby->getNumPlayers()>1 && lobby->getPlayer(1).ps == PlayerState::Occupied))) {
                if(host) {
                    for(unsigned i=0;i<lobby->getNumPlayers();++i) {
                        ctrl.SetNation(i, i<2 ? Nation::BroodSwarm : PLAYABLE_NATIONS[(i-2)%5]);
                        ctrl.SetPortrait(i, i<2 ? 13+i : 0);
                        if(i>=2) ctrl.SetPlayerState(i,PlayerState::AI,AI::Info(AI::Type::Default,AI::Level::Hard));
                    }
                    auto ggs=lobby->getSettings();ggs.speed=GameSpeed::VeryFast;ggs.startWares=StartWares::ALot;
                    ggs.objective=GameObjective::None;ggs.randomStartPosition=false;
                    if(std::getenv("RTTR_MP_ADDONS")) for(auto addon:{AddonId::WINE,AddonId::LEATHER,AddonId::CHARBURNER,AddonId::CATAPULT_GRAPHICS}) ggs.setSelection(addon,1);
                    ctrl.ChangeGlobalGameSettings(ggs);
                }
                configured=true;
            }
            if(configured && lobby->getPlayer(client.GetPlayerId()).nation==Nation::BroodSwarm && !lobby->getPlayer(client.GetPlayerId()).isReady) client.Command_SetReady(true);
            if(host && configured && !countdown && lobby->getPlayer(0).isReady && lobby->getPlayer(1).isReady) { ctrl.StartCountdown(0);countdown=true; }
        }
        if(client.GetState()==ClientState::Loading) client.GameLoaded();
        if(client.GetState()==ClientState::Game) {
            if(!started) { client.OnGameStart();client.ToggleHumanAIPlayer(AI::Info(AI::Type::Default,AI::Level::Hard)); if(host) client.SetNewSpeed(std::chrono::milliseconds(1));started=true; }
            const unsigned gf=client.GetGFNumber();
            if(gf!=lastGF) {
                lastGF=gf;
                auto& buildings=observer.game->world_.GetPlayer(client.GetPlayerId()).GetBuildingRegister().GetMilitaryBuildings();
                if(gf%500==0) for(const auto* b:buildings) { client.SetCoinsAllowed(b->GetPos(),(gf/500)%2==0);++coinCommands; }
                if(gf%100==0) {const auto c=AsyncChecksum::create(*observer.game);out<<gf<<','<<c.randChecksum<<','<<c.objCt<<','<<c.objIdCt<<','<<c.eventCt<<','<<c.evInstanceCt<<','<<buildings.size()<<','<<coinCommands<<'\n';out.flush();}
                if(gf>=limit) {
                    std::ofstream((user / "reached-target").string()) << gf;
                    const auto peer = user.parent_path() / (host ? "peer" : "host") / "reached-target";
                    if(boost::filesystem::exists(peer)) break;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    BOOST_TEST(!observer.failed);
    BOOST_TEST(lastGF>=limit);
    BOOST_TEST(coinCommands>0u);
    if(observer.game && lastGF>=limit) BOOST_TEST(client.SaveToFile(user / "final.sav"));
    observer.game.reset();
}
