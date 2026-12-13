// Copyright (C) 2005 - 2024 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GameCommands.h"
#include "GameEvent.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "PointOutput.h"
#include "Replay.h"
#include "RttrForeachPt.h"
#include "Savegame.h"
#include "SerializedGameData.h"
#include "Ware.h"
#include "addons/Addon.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "buildings/noBuildingSite.h"
#include "gameData/BroodBuildingPlacement.h"
#include "factories/BuildingFactory.h"
#include "factories/GameCommandFactory.h"
#include "figures/nofHunter.h"
#include "helpers/OptionalIO.h"
#include "helpers/format.hpp"
#include "helpers/serializeEnums.h"
#include "network/GameMessage_Chat.h"
#include "network/PlayerGameCommands.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/MockLocalGameState.h"
#include "worldFixtures/WorldFixture.h"
#include "world/MapLoader.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noFire.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameTypes/MapInfo.h"
#include "gameTypes/MineResourceBehavior.h"
#include "s25util/tmpFile.h"
#include <rttr/test/random.hpp>
#include <rttr/test/testHelpers.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

// LCOV_EXCL_START
BOOST_TEST_DONT_PRINT_LOG_VALUE(Resource)
BOOST_TEST_DONT_PRINT_LOG_VALUE(AddonId)
BOOST_TEST_DONT_PRINT_LOG_VALUE(MineResourceBehavior)
BOOST_TEST_DONT_PRINT_LOG_VALUE(nofBuildingWorker::State)
// LCOV_EXCL_STOP

namespace {
using EmptyWorldFixture1P = WorldFixture<CreateEmptyWorld, 1>;
struct RandWorldFixture : public WorldFixture<CreateEmptyWorld, 4>
{
    RandWorldFixture()
    {
        RTTR_FOREACH_PT(MapPoint, world.GetSize())
        {
            MapNode& worldNode = world.GetNodeWriteable(pt);
            worldNode.altitude = rttr::test::randomValue(10, 20);
            worldNode.shadow = rttr::test::randomValue(0, 20);
            worldNode.resources = Resource(rttr::test::randomValue<uint8_t>());
            worldNode.reserved = rttr::test::randomValue(0, 1) == 0;
            worldNode.seaId = SeaId(rttr::test::randomValue(0, 20));
            worldNode.harborId = HarborId(rttr::test::randomValue(0, 20));
        }
        world.InitAfterLoad();
        world.GetPlayer(0).name = "Human";
        world.GetPlayer(1).ps = PlayerState::AI; //-V807
        world.GetPlayer(1).aiInfo = AI::Info(AI::Type::Default, AI::Level::Medium);
        world.GetPlayer(1).name = "PlAI";
        world.GetPlayer(2).ps = PlayerState::Locked;
        world.GetPlayer(3).ps = PlayerState::AI; //-V807
        world.GetPlayer(3).aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
        world.GetPlayer(3).name = "PlAI2";

        ggs.speed = GameSpeed::VeryFast;
    }
};

struct GetTestCommands : public GameCommandFactory
{
    PlayerGameCommands result;

    GetTestCommands& create(const Game& game)
    {
        result.checksum = AsyncChecksum::create(game);
        SetFlag(MapPoint(4, 5));
        SetCoinsAllowed(MapPoint(42, 24), false);
        return *this;
    }

protected:
    bool AddGC(gc::GameCommandPtr gc) override
    {
        result.gcs.push_back(gc);
        return true;
    }
};

void AddReplayCmds(Replay& replay, const PlayerGameCommands& cmds)
{
    replay.UpdateLastGF(1);
    replay.AddChatCommand(1, 2, ChatDestination::Enemies, "Hello");
    replay.AddChatCommand(1, 3, ChatDestination::All, "Hello2");
    replay.AddChatCommand(2, 2, ChatDestination::Allies, "Hello3");

    replay.AddGameCommand(2, 0, cmds);
    replay.AddChatCommand(2, 2, ChatDestination::Enemies, "Hello4");
    replay.UpdateLastGF(5);
}

void CheckReplayCmds(Replay& loadReplay, const PlayerGameCommands& recordedCmds)
{
    BOOST_TEST_REQUIRE(loadReplay.IsReplaying());

    auto gf = loadReplay.ReadGF();
    BOOST_TEST(gf == 1u);
    {
        const auto cmd = get<Replay::ChatCommand>(loadReplay.ReadCommand());
        BOOST_TEST(cmd.player == 2);
        BOOST_TEST(cmd.dest == ChatDestination::Enemies);
        BOOST_TEST(cmd.msg == "Hello");
    }

    gf = loadReplay.ReadGF();
    BOOST_TEST(gf == 1u);
    {
        const auto cmd = get<Replay::ChatCommand>(loadReplay.ReadCommand());
        BOOST_TEST(cmd.player == 3);
        BOOST_TEST(cmd.dest == ChatDestination::All);
        BOOST_TEST(cmd.msg == "Hello2");
    }

    gf = loadReplay.ReadGF();
    BOOST_TEST(gf == 2u);
    {
        const auto cmd = get<Replay::ChatCommand>(loadReplay.ReadCommand());
        BOOST_TEST(cmd.player == 2);
        BOOST_TEST(cmd.dest == ChatDestination::Allies);
        BOOST_TEST(cmd.msg == "Hello3");
    }

    gf = loadReplay.ReadGF();
    BOOST_TEST(gf == 2u);
    {
        const auto cmd = get<Replay::GameCommand>(loadReplay.ReadCommand());
        BOOST_TEST(cmd.player == 0);
        BOOST_TEST(cmd.cmds.checksum == recordedCmds.checksum);
        BOOST_TEST(cmd.cmds.gcs.size() == recordedCmds.gcs.size());
        BOOST_TEST(dynamic_cast<gc::SetFlag*>(cmd.cmds.gcs[0].get()));
        BOOST_TEST(dynamic_cast<gc::SetCoinsAllowed*>(cmd.cmds.gcs[1].get()));
    }

    gf = loadReplay.ReadGF();
    BOOST_TEST(gf == 2u);
    {
        const auto cmd = get<Replay::ChatCommand>(loadReplay.ReadCommand());
        BOOST_TEST(cmd.player == 2);
        BOOST_TEST(cmd.dest == ChatDestination::Enemies);
        BOOST_TEST(cmd.msg == "Hello4");
    }

    gf = loadReplay.ReadGF();
    BOOST_TEST(!gf);
}

void PushSerializedGGSHeader(Serializer& ser)
{
    helpers::pushEnum<uint8_t>(ser, GameSpeed::Normal);
    helpers::pushEnum<uint8_t>(ser, GameObjective::None);
    helpers::pushEnum<uint8_t>(ser, StartWares::Normal);
    ser.PushBool(false);
    helpers::pushEnum<uint8_t>(ser, Exploration::FogOfWar);
    ser.PushBool(true);
    ser.PushBool(false);
}
} // namespace

BOOST_AUTO_TEST_SUITE(Serialization)

BOOST_AUTO_TEST_CASE(SerializeGGS)
{
    GlobalGameSettings ggs;
    ggs.speed = rttr::test::randomEnum<GameSpeed>();
    ggs.objective = rttr::test::randomEnum<GameObjective>();
    ggs.startWares = rttr::test::randomEnum<StartWares>();
    ggs.lockedTeams = rttr::test::randomBool();
    ggs.exploration = rttr::test::randomEnum<Exploration>();
    ggs.teamView = rttr::test::randomBool();
    ggs.randomStartPosition = rttr::test::randomBool();
    for(unsigned i = 0; i < ggs.getNumAddons(); i++)
    {
        const auto* addon = ggs.getAddon(i);
        BOOST_TEST_REQUIRE(addon);
        ggs.setSelection(addon->getId(), rttr::test::randomValue(0u, addon->getNumOptions() - 1));
    }
    ::Serializer ser;
    ggs.Serialize(ser);
    ::Serializer loader(ser.GetData(), ser.GetLength());
    GlobalGameSettings ggsLoaded;
    ggsLoaded.Deserialize(loader);
    BOOST_TEST(ggs.speed == ggsLoaded.speed);
    BOOST_TEST(ggs.objective == ggsLoaded.objective);
    BOOST_TEST(ggs.startWares == ggsLoaded.startWares);
    BOOST_TEST(ggs.lockedTeams == ggsLoaded.lockedTeams);
    BOOST_TEST(ggs.exploration == ggsLoaded.exploration);
    BOOST_TEST(ggs.teamView == ggsLoaded.teamView);
    BOOST_TEST(ggs.randomStartPosition == ggsLoaded.randomStartPosition);
    for(unsigned i = 0; i < ggs.getNumAddons(); i++)
    {
        const auto* addon = ggs.getAddon(i);
        const auto* addonLoaded = ggsLoaded.getAddon(i);
        BOOST_TEST_REQUIRE(addonLoaded);
        BOOST_TEST_REQUIRE(addon->getId() == addonLoaded->getId());
        BOOST_TEST(ggs.getSelection(addon->getId()) == ggsLoaded.getSelection(addon->getId()));
    }
}

BOOST_AUTO_TEST_CASE(LegacyInexhaustibleMinesDeserializeMigratesToPerMineBehaviors)
{
    Serializer ser;
    PushSerializedGGSHeader(ser);
    ser.PushUnsignedInt(1);
    ser.PushUnsignedInt(static_cast<unsigned>(AddonId::INEXHAUSTIBLE_MINES));
    ser.PushUnsignedInt(1);

    Serializer loader(ser.GetData(), ser.GetLength());
    GlobalGameSettings ggsLoaded;
    ggsLoaded.Deserialize(loader);

    for(const BuildingType mineType :
        {BuildingType::GraniteMine, BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GoldMine})
        BOOST_TEST(GetMineResourceBehavior(ggsLoaded, mineType) == MineResourceBehavior::Inexhaustible);
    BOOST_TEST(ggsLoaded.getSelection(AddonId::INEXHAUSTIBLE_MINES) == 0u);
}

BOOST_AUTO_TEST_CASE(LegacyInexhaustibleMinesDeserializeAlsoMigratesLegacyGraniteAddonValue)
{
    // Old data always contains an explicit value for GRANITEMINE_RESOURCE_BEHAVIOR, because that
    // id reuses the slot of the former INEXHAUSTIBLE_GRANITEMINES addon which was always serialized. Before this
    // refactor the separate INEXHAUSTIBLE_MINES setting turned granite mines inexhaustible on its own, so migration
    // must not let a disabled granite value suppress that: granite still becomes Inexhaustible here.
    Serializer ser;
    PushSerializedGGSHeader(ser);
    ser.PushUnsignedInt(2);
    ser.PushUnsignedInt(static_cast<unsigned>(AddonId::INEXHAUSTIBLE_MINES));
    ser.PushUnsignedInt(1);
    ser.PushUnsignedInt(static_cast<unsigned>(AddonId::GRANITEMINE_RESOURCE_BEHAVIOR));
    ser.PushUnsignedInt(0);

    Serializer loader(ser.GetData(), ser.GetLength());
    GlobalGameSettings ggsLoaded;
    ggsLoaded.Deserialize(loader);

    for(const BuildingType mineType :
        {BuildingType::GraniteMine, BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GoldMine})
        BOOST_TEST(GetMineResourceBehavior(ggsLoaded, mineType) == MineResourceBehavior::Inexhaustible);
}

BOOST_AUTO_TEST_CASE(LegacyInexhaustibleMinesDeserializeDoesNotOverridePerMineBehavior)
{
    Serializer ser;
    PushSerializedGGSHeader(ser);
    ser.PushUnsignedInt(2);
    ser.PushUnsignedInt(static_cast<unsigned>(AddonId::INEXHAUSTIBLE_MINES));
    ser.PushUnsignedInt(1);
    ser.PushUnsignedInt(static_cast<unsigned>(AddonId::COALMINE_RESOURCE_BEHAVIOR));
    ser.PushUnsignedInt(static_cast<unsigned>(MineResourceBehavior::S4LikeExhaustion));

    Serializer loader(ser.GetData(), ser.GetLength());
    GlobalGameSettings ggsLoaded;
    ggsLoaded.Deserialize(loader);

    BOOST_TEST(GetMineResourceBehavior(ggsLoaded, BuildingType::CoalMine) == MineResourceBehavior::S4LikeExhaustion);
    BOOST_TEST(GetMineResourceBehavior(ggsLoaded, BuildingType::GraniteMine) == MineResourceBehavior::Inexhaustible);
    BOOST_TEST(GetMineResourceBehavior(ggsLoaded, BuildingType::IronMine) == MineResourceBehavior::Inexhaustible);
    BOOST_TEST(GetMineResourceBehavior(ggsLoaded, BuildingType::GoldMine) == MineResourceBehavior::Inexhaustible);
}

BOOST_FIXTURE_TEST_CASE(BaseSaveLoad, RandWorldFixture)
{
    MockLocalGameState lgsGame;
    const std::string luaScript = helpers::format(
      "-- Hello World\n function getRequiredLuaVersion()\n return %1%\n end", LuaInterfaceGameBase::GetVersion());
    {
        MapLoader loader(world);
        TmpFile validLuaFile(".lua");
        validLuaFile.getStream() << luaScript;
        validLuaFile.close();

        BOOST_TEST_REQUIRE(loader.LoadLuaScript(*game, lgsGame, validLuaFile.filePath));
        BOOST_TEST(world.HasLua());
    }

    const MapPoint hqPos = world.GetPlayer(0).GetHQPos();
    auto& hq = ensureNonNull(world.GetSpecObj<nobBaseWarehouse>(hqPos));
    auto& hqFlag = ensureNonNull(hq.GetFlag());
    const MapPoint usualBldPos = world.MakeMapPoint(hqPos + Position(3, 0));
    auto* usualBld = static_cast<nobUsual*>(
      BuildingFactory::CreateBuilding(world, BuildingType::Bakery, usualBldPos, 0, Nation::Vikings));
    world.RecalcBQAroundPointBig(usualBldPos);
    world.BuildRoad(0, false, hqFlag.GetPos(), std::vector<Direction>(3, Direction::East));
    usualBld->is_working = true;

    // Add 3 fires with first between the others to have a mixed event order in the same GF
    for(const auto& offset : {Position(8, 0), Position(7, 0), Position(9, 0)})
    {
        const auto pt = world.MakeMapPoint(hqPos + offset);
        BOOST_TEST_REQUIRE(!world.GetNode(pt).obj);
        world.SetNO(pt, new noFire(pt, false));
        world.RecalcBQAroundPoint(pt);
    }

    for(unsigned i = 0; i < 100; i++)
        em.ExecuteNextGF();

    // Do this after running GFs to keep the state
    // Add ware to flag
    auto ware = std::make_unique<Ware>(GoodType::Flour, usualBld, &hqFlag);
    ware->WaitAtFlag(hqFlag);
    ware->RecalcRoute();
    hqFlag.AddWare(std::move(ware));
    // Add a ware waiting in a warehouse. See https://github.com/Return-To-The-Roots/s25client/issues/1293
    ware = std::make_unique<Ware>(GoodType::Flour, usualBld, &hq);
    hq.AddWaitingWare(std::move(ware));

    Savegame save;

    for(const auto& player : world.getPlayers())
        save.AddPlayer(player);

    save.ggs = ggs;
    save.start_gf = em.GetCurrentGF();
    save.sgd.MakeSnapshot(*game);

    TmpFile tmpFile;
    BOOST_TEST_REQUIRE(tmpFile.isValid());
    tmpFile.close();

    s25util::time64_t saveTime = s25util::Time::CurrentTime();
    BOOST_TEST_REQUIRE(save.Save(tmpFile.filePath, "MapTitle"));
    BOOST_TEST(save.GetSaveTime() - saveTime <= 20); // 20s difference max
    const unsigned origObjNum = GameObject::GetNumObjs();
    const unsigned origObjIdNum = GameObject::GetObjIDCounter();

    for(const auto what : {SaveGameDataToLoad::Header, SaveGameDataToLoad::HeaderAndSettings, SaveGameDataToLoad::All})
    {
        Savegame loadSave;
        BOOST_TEST_REQUIRE(loadSave.Load(tmpFile.filePath, what));
        BOOST_TEST(loadSave.GetSaveTime() == save.GetSaveTime());
        BOOST_TEST(loadSave.GetMapName() == "MapTitle");
        BOOST_TEST(loadSave.GetPlayerNames().size() == 3u);
        BOOST_TEST(loadSave.GetPlayerNames()[0] == "Human");
        BOOST_TEST(loadSave.GetPlayerNames()[1] == "PlAI");
        BOOST_TEST(loadSave.GetPlayerNames()[2] == "PlAI2");
        BOOST_TEST(loadSave.start_gf == em.GetCurrentGF());
        // Players are loaded with the settings
        if(what == SaveGameDataToLoad::Header)
        {
            BOOST_TEST(loadSave.GetNumPlayers() == 0u);
        } else
        {
            BOOST_TEST_REQUIRE(loadSave.GetNumPlayers() == 4u);
            for(unsigned j = 0; j < 4; j++)
            {
                const BasePlayerInfo& loadPlayer = loadSave.GetPlayer(j);
                const BasePlayerInfo& worldPlayer = world.GetPlayer(j);
                BOOST_TEST(loadPlayer.ps == worldPlayer.ps);
                if(!loadPlayer.isUsed())
                    continue;
                BOOST_TEST(loadPlayer.name == worldPlayer.name);
                if(!loadPlayer.isHuman())
                {
                    BOOST_TEST(loadPlayer.aiInfo.type == worldPlayer.aiInfo.type);
                    BOOST_TEST(loadPlayer.aiInfo.level == worldPlayer.aiInfo.level);
                }
            }
            BOOST_TEST(loadSave.ggs.speed == ggs.speed);
        }
        if(what != SaveGameDataToLoad::All)
            BOOST_TEST(loadSave.sgd.GetLength() == 0u);
        else
        {
            std::vector<PlayerInfo> players;
            for(unsigned j = 0; j < 4; j++)
                players.push_back(PlayerInfo(loadSave.GetPlayer(j)));
            Game game(save.ggs, loadSave.start_gf, players);
            MockLocalGameState localGameState;
            save.sgd.ReadSnapshot(game, localGameState);
            game.world_.InitAfterLoad();
            const World& newWorld = game.world_;
            auto& newEm = static_cast<TestEventManager&>(game.world_.GetEvMgr());

            BOOST_TEST(newWorld.GetSize() == world.GetSize());
            BOOST_TEST(newEm.GetCurrentGF() == em.GetCurrentGF());
            BOOST_TEST(GameObject::GetNumObjs() == origObjNum);
            BOOST_TEST(GameObject::GetObjIDCounter() == origObjIdNum);
            std::vector<const GameEvent*> worldEvs = em.GetEvents();
            std::vector<const GameEvent*> loadEvs = newEm.GetEvents();
            BOOST_TEST(worldEvs.size() == loadEvs.size());
            for(unsigned j = 0; j < worldEvs.size(); ++j)
            {
                BOOST_TEST(worldEvs[j]->GetInstanceId() == loadEvs[j]->GetInstanceId());
                BOOST_TEST(worldEvs[j]->startGF == loadEvs[j]->startGF);
                BOOST_TEST(worldEvs[j]->length == loadEvs[j]->length);
                BOOST_TEST(worldEvs[j]->id == loadEvs[j]->id);
            }
            RTTR_FOREACH_PT(MapPoint, world.GetSize())
                BOOST_TEST_CONTEXT("Point " << pt)
                {
                    const MapNode& worldNode = world.GetNode(pt);
                    const MapNode& loadNode = newWorld.GetNode(pt);
                    BOOST_TEST(loadNode.roads == worldNode.roads, boost::test_tools::per_element());
                    BOOST_TEST(loadNode.altitude == worldNode.altitude);
                    BOOST_TEST(loadNode.shadow == worldNode.shadow);
                    BOOST_TEST(loadNode.t1 == worldNode.t1);
                    BOOST_TEST(loadNode.t2 == worldNode.t2);
                    BOOST_TEST(loadNode.resources == worldNode.resources);
                    BOOST_TEST(loadNode.reserved == worldNode.reserved);
                    BOOST_TEST(loadNode.owner == worldNode.owner);
                    BOOST_TEST(loadNode.bq == worldNode.bq);
                    BOOST_TEST(loadNode.seaId == worldNode.seaId);
                    BOOST_TEST(loadNode.harborId == worldNode.harborId);
                    BOOST_TEST((loadNode.obj != nullptr) == (worldNode.obj != nullptr));
                }
            const auto* newUsual = newWorld.GetSpecObj<nobUsual>(usualBldPos);
            BOOST_TEST_REQUIRE(newUsual);
            BOOST_TEST(newUsual->is_working == usualBld->is_working);
            BOOST_TEST(newUsual->HasWorker() == usualBld->HasWorker());
            BOOST_TEST(newUsual->GetProductivity() == usualBld->GetProductivity());

            auto* hqLoaded = world.GetSpecObj<nobBaseWarehouse>(hqPos);
            BOOST_TEST_REQUIRE(hqLoaded);
            auto* hqFlagLoaded = hqLoaded->GetFlag();
            BOOST_TEST_REQUIRE(hqFlagLoaded);
            BOOST_TEST(hqFlagLoaded->GetNumWares() == 1u);

            BOOST_TEST_REQUIRE(world.HasLua());
            BOOST_TEST(world.GetLua().getScript() == luaScript);

            SerializedGameData loadedSgd;
            loadedSgd.MakeSnapshot(game);
            BOOST_REQUIRE_EQUAL_COLLECTIONS(loadedSgd.GetData(), loadedSgd.GetData() + loadedSgd.GetLength(),
                                            save.sgd.GetData(), save.sgd.GetData() + save.sgd.GetLength());
        }
    }
}

struct ReplayMapFixture
{
    MapInfo map;
    std::vector<PlayerInfo> players;

    ReplayMapFixture() : players(4)
    {
        map.type = MapType::OldMap;
        map.title = "MapTitle";
        map.filepath = "Map.swd";
        map.luaFilepath = "Map.lua";
        map.mapData.data = std::vector<char>(rttr::test::randomValue(30, 60), rttr::test::randomValue<int8_t>());
        map.mapData.uncompressedLength = rttr::test::randomValue(20, 50);
        map.luaData.data = std::vector<char>(rttr::test::randomValue(30, 60), rttr::test::randomValue<int8_t>());
        map.luaData.uncompressedLength = rttr::test::randomValue(20, 50);

        players[0].ps = PlayerState::Occupied;
        players[0].name = "Human";
        players[1].ps = PlayerState::AI;
        players[1].aiInfo = AI::Info(rttr::test::randomEnum<AI::Type>(), rttr::test::randomEnum<AI::Level>());
        players[1].name = "PlAI";
        players[2].ps = PlayerState::Locked;
        players[3].ps = PlayerState::AI;
        players[3].aiInfo = AI::Info(rttr::test::randomEnum<AI::Type>(), rttr::test::randomEnum<AI::Level>());
        players[3].name = "PlAI2";
    }
};

BOOST_FIXTURE_TEST_CASE(EmptyReplayRecordingIsRemoved, ReplayMapFixture)
{
    Replay replay;
    for(const BasePlayerInfo& player : players)
        replay.AddPlayer(player);
    replay.ggs.speed = GameSpeed::VeryFast;

    TmpFile tmpFile(".rpl");
    BOOST_TEST_REQUIRE(tmpFile.isValid());
    tmpFile.close();
    bfs::remove(tmpFile.filePath);

    BOOST_TEST_REQUIRE(replay.StartRecording(tmpFile.filePath, map, 42));
    BOOST_TEST_REQUIRE(replay.IsRecording());
    BOOST_TEST(replay.GetLastGF() == 0u);

    BOOST_TEST_REQUIRE(replay.StopRecording());
    BOOST_TEST_REQUIRE(!replay.IsRecording());
    BOOST_TEST(!bfs::exists(tmpFile.filePath));
}
BOOST_FIXTURE_TEST_CASE(ReplayWithMap, ReplayMapFixture)
{
    Replay replay;
    BOOST_TEST_REQUIRE(!replay.IsRecording());
    BOOST_TEST_REQUIRE(!replay.IsReplaying());
    for(const BasePlayerInfo& player : players)
        replay.AddPlayer(player);
    replay.ggs.speed = GameSpeed::VeryFast;

    TmpFile tmpFile;
    BOOST_TEST_REQUIRE(tmpFile.isValid());
    tmpFile.close();
    // No overwrite
    BOOST_TEST_REQUIRE(!replay.StartRecording(tmpFile.filePath, map, 815));
    BOOST_TEST_REQUIRE(!replay.IsRecording());
    BOOST_TEST(!replay.IsReplaying());

    bfs::remove(tmpFile.filePath);
    s25util::time64_t saveTime = s25util::Time::CurrentTime();
    BOOST_TEST_REQUIRE(replay.StartRecording(tmpFile.filePath, map, 42));
    BOOST_TEST(replay.GetSaveTime() - saveTime <= 20); // 20s difference max
    BOOST_TEST_REQUIRE(replay.IsRecording());
    BOOST_TEST(!replay.IsReplaying());

    GlobalGameSettings ggs = replay.ggs;
    Game game(ggs, 0u, players);
    PlayerGameCommands cmds = GetTestCommands().create(game).result;
    AddReplayCmds(replay, cmds);
    BOOST_TEST(replay.GetLastGF() == 5u);
    BOOST_TEST_REQUIRE(replay.StopRecording());
    BOOST_TEST_REQUIRE(!replay.IsRecording());
    BOOST_TEST(!replay.IsReplaying());

    for(const bool loadSettings : {false, true})
    {
        Replay loadReplay;
        BOOST_TEST_REQUIRE(loadReplay.LoadHeader(tmpFile.filePath));
        BOOST_TEST(loadReplay.GetSaveTime() == replay.GetSaveTime());
        BOOST_TEST(loadReplay.GetMapName() == "MapTitle");
        BOOST_TEST_REQUIRE(loadReplay.GetPlayerNames().size() == 3u);
        BOOST_TEST(loadReplay.GetPlayerNames()[0] == "Human");
        BOOST_TEST(loadReplay.GetPlayerNames()[1] == "PlAI");
        BOOST_TEST(loadReplay.GetPlayerNames()[2] == "PlAI2");
        BOOST_TEST(loadReplay.GetLastGF() == 5u);
        if(!loadSettings)
        {
            // Not loaded
            BOOST_TEST(loadReplay.GetNumPlayers() == 0u);
            continue;
        }
        MapInfo newMap;
        BOOST_TEST_REQUIRE(loadReplay.LoadGameData(newMap));
        BOOST_TEST_REQUIRE(loadReplay.GetNumPlayers() == 4u);
        for(unsigned j = 0; j < 4; j++)
        {
            const BasePlayerInfo& loadPlayer = loadReplay.GetPlayer(j);
            const BasePlayerInfo& worldPlayer = players[j];
            BOOST_TEST(loadPlayer.ps == worldPlayer.ps);
            if(!loadPlayer.isUsed())
                continue;
            BOOST_TEST(loadPlayer.name == worldPlayer.name);
            if(!loadPlayer.isHuman())
            {
                BOOST_TEST(loadPlayer.aiInfo.type == worldPlayer.aiInfo.type);
                BOOST_TEST(loadPlayer.aiInfo.level == worldPlayer.aiInfo.level);
            }
        }
        BOOST_TEST(loadReplay.ggs.speed == replay.ggs.speed);
        BOOST_TEST(loadReplay.getSeed() == replay.getSeed());
        BOOST_TEST(newMap.type == map.type);
        BOOST_TEST(newMap.title == map.title);
        BOOST_TEST(newMap.filepath == map.filepath);
        BOOST_TEST(newMap.mapData.data == map.mapData.data, boost::test_tools::per_element());
        BOOST_TEST(newMap.luaData.data == map.luaData.data, boost::test_tools::per_element());

        CheckReplayCmds(loadReplay, cmds);
    }
}

BOOST_FIXTURE_TEST_CASE(BrokenReplayWithMap, ReplayMapFixture)
{
    GlobalGameSettings ggs;
    ggs.speed = GameSpeed::VeryFast;
    Game game(ggs, 0u, players);
    const PlayerGameCommands cmds = GetTestCommands().create(game).result;
    TmpFile tmpFile;
    BOOST_TEST_REQUIRE(tmpFile.isValid());
    tmpFile.close();
    bfs::remove(tmpFile.filePath);

    const auto randomInit = rttr::test::randomValue<unsigned>();
    s25util::time64_t saveTime;
    {
        Replay replay;
        for(const BasePlayerInfo& player : players)
            replay.AddPlayer(player);
        replay.ggs.speed = GameSpeed::VeryFast;

        BOOST_TEST_REQUIRE(replay.StartRecording(tmpFile.filePath, map, randomInit));
        saveTime = replay.GetSaveTime();
        BOOST_TEST_REQUIRE(replay.IsRecording());
        AddReplayCmds(replay, cmds);
        BOOST_TEST(replay.GetLastGF() == 5u);
        // Assume an exception/crash here so Replay is simply destroyed without Close or StopRecording
    }

    Replay loadReplay;
    BOOST_TEST_REQUIRE(loadReplay.LoadHeader(tmpFile.filePath));
    BOOST_TEST(loadReplay.GetSaveTime() == saveTime);
    BOOST_TEST(loadReplay.GetMapName() == map.title);
    BOOST_TEST(loadReplay.GetPlayerNames().size() == 3u);
    BOOST_TEST(loadReplay.GetPlayerNames()[0] == "Human");
    BOOST_TEST(loadReplay.GetPlayerNames()[1] == "PlAI");
    BOOST_TEST(loadReplay.GetPlayerNames()[2] == "PlAI2");
    BOOST_TEST(loadReplay.GetLastGF() == 5u);
    MapInfo newMap;
    BOOST_TEST_REQUIRE(loadReplay.LoadGameData(newMap));
    BOOST_TEST_REQUIRE(loadReplay.GetNumPlayers() == 4u);
    for(unsigned j = 0; j < 4; j++)
    {
        const BasePlayerInfo& loadPlayer = loadReplay.GetPlayer(j);
        const BasePlayerInfo& worldPlayer = players[j];
        BOOST_TEST_REQUIRE(loadPlayer.ps == worldPlayer.ps);
        if(loadPlayer.isUsed())
            BOOST_TEST_REQUIRE(loadPlayer.name == worldPlayer.name);
    }
    BOOST_TEST(loadReplay.ggs.speed == ggs.speed);
    BOOST_TEST(loadReplay.getSeed() == randomInit);
    BOOST_TEST(newMap.type == map.type);
    BOOST_TEST(newMap.title == map.title);
    BOOST_TEST(newMap.filepath == map.filepath);
    BOOST_TEST(newMap.mapData.data == map.mapData.data, boost::test_tools::per_element());
    BOOST_TEST(newMap.luaData.data == map.luaData.data, boost::test_tools::per_element());

    CheckReplayCmds(loadReplay, cmds);
}

BOOST_FIXTURE_TEST_CASE(ReplayWithSavegame, RandWorldFixture)
{
    MapInfo map;
    map.type = MapType::Savegame;
    map.title = "MapTitle";
    map.filepath = "Map.swd";
    map.luaFilepath = "Map.lua";
    map.savegame = std::make_unique<Savegame>();
    for(const auto& player : world.getPlayers())
        map.savegame->AddPlayer(player);
    // We can change players
    std::vector<BasePlayerInfo> players(4);
    players[0].ps = PlayerState::AI;
    players[0].aiInfo = AI::Info(AI::Type::Default, AI::Level::Medium);
    players[0].name = "PlAI";
    players[1].ps = PlayerState::Occupied;
    players[1].name = "Human";
    players[2].ps = PlayerState::Locked;
    players[3].ps = PlayerState::AI;
    players[3].aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
    players[3].name = "PlAI2";

    map.savegame->ggs = ggs;
    map.savegame->start_gf = em.GetCurrentGF();
    map.savegame->sgd.MakeSnapshot(*game);

    Replay replay;
    BOOST_TEST_REQUIRE(!replay.IsRecording());
    BOOST_TEST_REQUIRE(!replay.IsReplaying());
    for(const BasePlayerInfo& player : players)
        replay.AddPlayer(player);
    replay.ggs.speed = GameSpeed::VeryFast;

    TmpFile tmpFile;
    BOOST_TEST_REQUIRE(tmpFile.isValid());
    tmpFile.close();
    bfs::remove(tmpFile.filePath);
    s25util::time64_t saveTime = s25util::Time::CurrentTime();
    BOOST_TEST_REQUIRE(replay.StartRecording(tmpFile.filePath, map, 815));
    BOOST_TEST_REQUIRE(replay.GetSaveTime() - saveTime <= 20); // 20s difference max
    BOOST_TEST_REQUIRE(replay.IsRecording());
    BOOST_TEST(!replay.IsReplaying());

    PlayerGameCommands cmds = GetTestCommands().create(*game).result;
    AddReplayCmds(replay, cmds);
    BOOST_TEST(replay.GetLastGF() == 5u);
    BOOST_TEST_REQUIRE(replay.StopRecording());
    BOOST_TEST(!replay.IsRecording());
    BOOST_TEST_REQUIRE(!replay.IsReplaying());

    for(const bool loadSettings : {false, true})
    {
        Replay loadReplay;
        BOOST_TEST_REQUIRE(loadReplay.LoadHeader(tmpFile.filePath));
        BOOST_TEST(loadReplay.GetSaveTime() == replay.GetSaveTime());
        BOOST_TEST(loadReplay.GetMapName() == "MapTitle");
        BOOST_TEST_REQUIRE(loadReplay.GetPlayerNames().size() == 3u);
        BOOST_TEST(loadReplay.GetPlayerNames()[0] == "PlAI");
        BOOST_TEST(loadReplay.GetPlayerNames()[1] == "Human");
        BOOST_TEST(loadReplay.GetPlayerNames()[2] == "PlAI2");
        BOOST_TEST(loadReplay.GetLastGF() == 5u);
        if(!loadSettings)
        {
            // Not loaded
            BOOST_TEST(loadReplay.GetNumPlayers() == 0u);
            continue;
        }
        MapInfo newMap;
        BOOST_TEST_REQUIRE(loadReplay.LoadGameData(newMap));
        BOOST_TEST_REQUIRE(loadReplay.GetNumPlayers() == 4u);
        for(unsigned j = 0; j < 4; j++)
        {
            const BasePlayerInfo& loadPlayer = loadReplay.GetPlayer(j);
            const BasePlayerInfo& worldPlayer = players[j];
            BOOST_TEST_REQUIRE(loadPlayer.ps == worldPlayer.ps);
            if(!loadPlayer.isUsed())
                continue;
            BOOST_TEST_REQUIRE(loadPlayer.name == worldPlayer.name);
            if(!loadPlayer.isHuman())
            {
                BOOST_TEST_REQUIRE(loadPlayer.aiInfo.type == worldPlayer.aiInfo.type);
                BOOST_TEST_REQUIRE(loadPlayer.aiInfo.level == worldPlayer.aiInfo.level);
            }
        }
        BOOST_TEST(loadReplay.ggs.speed == replay.ggs.speed);
        BOOST_TEST(loadReplay.getSeed() == replay.getSeed());
        BOOST_TEST(newMap.type == map.type);
        BOOST_TEST(newMap.title == map.title);
        BOOST_TEST(newMap.filepath == map.filepath);

        BOOST_REQUIRE_EQUAL_COLLECTIONS(newMap.savegame->sgd.GetData(),                                    //-V807
                                        newMap.savegame->sgd.GetData() + newMap.savegame->sgd.GetLength(), //-V807
                                        map.savegame->sgd.GetData(),
                                        map.savegame->sgd.GetData() + map.savegame->sgd.GetLength());

        CheckReplayCmds(loadReplay, cmds);
    }
}

BOOST_FIXTURE_TEST_CASE(SerializeHunter, EmptyWorldFixture1P)
{
    SerializedGameData sgd;
    const auto hunterPos1 = world.MakeMapPoint(world.GetPlayer(0).GetHQPos() + rttr::test::randomPoint<Position>(2, 4));
    const auto hunterPos2 = world.MakeMapPoint(hunterPos1 + Position(2, 0));
    {
        auto* hunterBld1 = static_cast<nobUsual*>(BuildingFactory::CreateBuilding(
          world, BuildingType::Hunter, hunterPos1, 0, PLAYABLE_NATIONS[rttr::test::randomValue(0u, 5u)]));
        auto* hunterBld2 = static_cast<nobUsual*>(BuildingFactory::CreateBuilding(
          world, BuildingType::Hunter, hunterPos2, 0, PLAYABLE_NATIONS[rttr::test::randomValue(0u, 5u)]));
        world.AddFigure(hunterPos1,
                        std::make_unique<nofHunter>(hunterPos1, rttr::test::randomValue(0u, 10u), hunterBld1));
        auto& hunter2 = world.AddFigure(
          hunterPos2, std::make_unique<nofHunter>(hunterPos2, rttr::test::randomValue(0u, 10u), hunterBld2));
        world.AddFigure(hunterPos2, std::make_unique<noAnimal>(Species::Deer, hunterPos2));
        hunter2.TryStartHunting();
        sgd.MakeSnapshot(*game);
    }
    MockLocalGameState lgs;
    em.Clear();
    world.Unload();
    sgd.ReadSnapshot(*game, lgs);
    BOOST_TEST_REQUIRE(world.GetFigures(hunterPos1).size() == 1u);
    BOOST_TEST_REQUIRE(world.GetFigures(hunterPos2).size() == 2u);
    const auto* deserializedHunter1 = dynamic_cast<const nofHunter*>(&world.GetFigures(hunterPos1).front());
    const auto* deserializedHunter2 = dynamic_cast<const nofHunter*>(&world.GetFigures(hunterPos2).front());
    BOOST_TEST_REQUIRE(deserializedHunter1);
    BOOST_TEST_REQUIRE(deserializedHunter2);
    BOOST_TEST(deserializedHunter1->GetState() != deserializedHunter2->GetState());

    // Serialize again and compare data
    SerializedGameData sgd2;
    sgd2.MakeSnapshot(*game);
    BOOST_CHECK_EQUAL_COLLECTIONS(sgd.GetData(), sgd.GetData() + sgd.GetLength(), sgd2.GetData(),
                                  sgd2.GetData() + sgd2.GetLength());
}

BOOST_AUTO_TEST_CASE(SerializeGameMessageChat)
{
    const GameMessage_Chat msg(rttr::test::randomValue(0u, 10u), rttr::test::randomEnum<ChatDestination>(), "Hello");
    Serializer ser;
    msg.Serialize(ser);
    std::unique_ptr<Message> newMsg(GameMessage::create_game(msg.getId()));
    BOOST_TEST_REQUIRE(!!newMsg);
    newMsg->Deserialize(ser);
    const auto* newMsgChat = dynamic_cast<GameMessage_Chat*>(newMsg.get());
    BOOST_TEST_REQUIRE(newMsgChat);
    BOOST_TEST(newMsgChat->player == msg.player);
    BOOST_TEST(newMsgChat->destination == msg.destination);
    BOOST_TEST(newMsgChat->text == msg.text);
}


using BroodPlacementFixture = WorldFixture<CreateEmptyWorld, 1, 32, 24>;
BOOST_FIXTURE_TEST_CASE(BroodPlacementPresentationPreservesOldSaveState, BroodPlacementFixture)
{
    world.GetPlayer(0).nation = Nation::BroodSwarm;
    const std::array<MapPoint, 2> positions = {MapPoint(3, 4), MapPoint(world.GetWidth()-1, world.GetHeight()-1)};
    const std::array<BuildingType, 2> types = {BuildingType::Brewery, BuildingType::Shipyard};
    for(unsigned i = 0; i < positions.size(); ++i)
    {
        // Keep heights above zero for the downhill uint8_t test case.
        world.ChangeAltitude(positions[i], 10);
        world.ChangeAltitude(world.GetNeighbour(positions[i], Direction::SouthEast), 10);
        auto* building = BuildingFactory::CreateBuilding(world, types[i], positions[i], 0, Nation::BroodSwarm);
        // New, as-yet uncomputed cache and the old zero cache must both display the corrected entry.
        SerializedGameData uncomputedBefore;
        uncomputedBefore.MakeSnapshot(*game);
        BOOST_TEST(building->GetDoorPoint() == Position(9, 9));
        SerializedGameData uncomputedAfter;
        uncomputedAfter.MakeSnapshot(*game);
        BOOST_CHECK_EQUAL_COLLECTIONS(uncomputedBefore.GetData(), uncomputedBefore.GetData()+uncomputedBefore.GetLength(),
                                     uncomputedAfter.GetData(), uncomputedAfter.GetData()+uncomputedAfter.GetLength());
        BOOST_TEST(building->GetDoorPointX() == 0);
        BOOST_TEST(building->GetDoorPointY() == 0);
        const auto flag = building->GetFlagPos();
        const auto altitude = world.GetNode(flag).altitude;
        for(const int delta : {-1, 0, 1})
        {
            world.ChangeAltitude(flag, altitude + delta);
            const int dy = 28 - delta * 5;
            BOOST_TEST(building->GetDoorPoint() == Position(9 * 28 / dy, 9));
            BOOST_TEST(building->GetDoorPointX() == 0);
            BOOST_TEST(building->GetDoorPointY() == 0);
        }
        world.ChangeAltitude(flag, altitude);
    }
    const MapPoint sitePos(7,4);
    auto* site = new noBuildingSite(BuildingType::Brewery, sitePos, 0);
    world.SetNO(sitePos, site);
    BOOST_TEST(site->GetDoorPoint() == Position(9,9));
    BOOST_TEST(site->GetDoorPointX() == 0);
    const MapPoint sawmillPos(11,4);
    auto* sawmill = BuildingFactory::CreateBuilding(world, BuildingType::Sawmill, sawmillPos, 0, Nation::BroodSwarm);
    BOOST_TEST(sawmill->GetDoorPoint() == Position(0,0));
    world.GetPlayer(0).nation = Nation::Romans;
    auto* roman = BuildingFactory::CreateBuilding(world, BuildingType::Brewery, MapPoint(15,4), 0, Nation::Romans);
    BOOST_TEST(roman->GetDoorPoint() == Position(16,16));
    world.GetPlayer(0).nation = Nation::BroodSwarm;

    SerializedGameData before;
    before.MakeSnapshot(*game);
    for(const auto pt : positions)
        BOOST_TEST(world.GetSpecObj<noBaseBuilding>(pt)->GetDoorPoint() == Position(9,9));
    SerializedGameData after;
    after.MakeSnapshot(*game);
    BOOST_CHECK_EQUAL_COLLECTIONS(before.GetData(), before.GetData()+before.GetLength(),
                                 after.GetData(), after.GetData()+after.GetLength());
    // Load a world containing exactly the old serialized zero entrance caches.
    MockLocalGameState lgs;
    em.Clear(); world.Unload(); before.ReadSnapshot(*game,lgs);
    for(const auto pt : positions)
    {
        auto* loaded = world.GetSpecObj<noBaseBuilding>(pt);
        BOOST_TEST(loaded->GetDoorPointX() == 0);
        BOOST_TEST(loaded->GetDoorPointY() == 0);
        BOOST_TEST(loaded->GetDoorPoint() == Position(9,9));
    }
    BOOST_TEST(world.GetSpecObj<noBaseBuilding>(sitePos)->GetDoorPoint() == Position(9,9));
    SerializedGameData reloaded;
    reloaded.MakeSnapshot(*game);
    BOOST_CHECK_EQUAL_COLLECTIONS(before.GetData(), before.GetData()+before.GetLength(),
                                 reloaded.GetData(), reloaded.GetData()+reloaded.GetLength());
}


using BroodAllPlacementFixture = WorldFixture<CreateEmptyWorld, 1, 64, 48>;
BOOST_FIXTURE_TEST_CASE(BroodAllBuildingVisualEntrancesPreserveSave, BroodAllPlacementFixture)
{
    world.GetPlayer(0).nation = Nation::BroodSwarm;
    const std::array<BuildingType, 16> types = {BuildingType::Barracks, BuildingType::Skinner,
      BuildingType::Winery, BuildingType::Tannery, BuildingType::CoalMine, BuildingType::LeatherWorks,
      BuildingType::Fishery, BuildingType::Slaughterhouse, BuildingType::Hunter, BuildingType::Armory,
      BuildingType::Metalworks, BuildingType::Ironsmelter, BuildingType::Storehouse,
      BuildingType::PigFarm, BuildingType::DonkeyBreeder, BuildingType::Well};
    const std::array<Position, 16> entries = {Position(5,5),Position(5,5),Position(3,3),Position(4,4),
      Position(6,6),Position(3,3),Position(1,1),Position(6,6),Position(2,2),Position(4,4),
      Position(2,2),Position(1,1),Position(5,5),Position(-10,-10),Position(-2,-6),Position(7,-4)};
    for(unsigned i=0;i<types.size();++i)
    {
        const MapPoint pt(3+4*(i%7),4+6*(i/7));
        auto* b=BuildingFactory::CreateBuilding(world, types[i], pt,0,Nation::BroodSwarm);
        BOOST_TEST(b->GetDoorPointX()==0);
        BOOST_TEST(b->GetDoorPointY()==0);
    }
    SerializedGameData before; before.MakeSnapshot(*game);
    for(unsigned i=0;i<types.size();++i)
        BOOST_TEST(world.GetSpecObj<noBaseBuilding>(MapPoint(3+4*(i%7),4+6*(i/7)))->GetDoorPoint()==entries[i]);
    SerializedGameData after;after.MakeSnapshot(*game);
    BOOST_CHECK_EQUAL_COLLECTIONS(before.GetData(), before.GetData()+before.GetLength(),after.GetData(),after.GetData()+after.GetLength());
    MockLocalGameState lgs;em.Clear();world.Unload();before.ReadSnapshot(*game,lgs);
    for(unsigned i=0;i<types.size();++i)
        BOOST_TEST(world.GetSpecObj<noBaseBuilding>(MapPoint(3+4*(i%7),4+6*(i/7)))->GetDoorPoint()==entries[i]);
    const MapPoint sitePos(40,4);auto* site=new noBuildingSite(BuildingType::Well,sitePos,0);world.SetNO(sitePos,site);
    BOOST_TEST(site->GetDoorPoint()==Position(3,-4));
}

BOOST_AUTO_TEST_CASE(BroodPigGateRouteClearsFeedingTrough)
{
    for(const int flagY : {18,23,28,33,38})
    {
        const DrawPoint flag(28,flagY);
        BOOST_TEST(BroodPigAccessPoint(flag,0)==DrawPoint(-10,-10));
        BOOST_TEST(BroodPigAccessPoint(flag,30)==DrawPoint(-5,5));
        BOOST_TEST(BroodPigAccessPoint(flag,100)==flag);
        DrawPoint previous(-10,-10);
        for(unsigned phase=0;phase<=100;++phase)
        {
            const auto pt=BroodPigAccessPoint(flag,phase);
            // The route passes through the left gate and stays in front of the right trough.
            BOOST_TEST(!(pt.x>=0 && pt.x<=13 && pt.y>=-4 && pt.y<=3));
            BOOST_TEST(std::abs(pt.x-previous.x)<=1);
            BOOST_TEST(std::abs(pt.y-previous.y)<=1);
            previous=pt;
        }
    }
    BOOST_TEST(BroodBuildingOffset(Nation::Romans,BuildingType::Barracks)==DrawPoint(0,0));
    BOOST_TEST(BroodBuildingOffset(Nation::BroodSwarm,BuildingType::Sawmill)==DrawPoint(0,0));
}

BOOST_AUTO_TEST_SUITE_END()
