// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "HeadlessReplay.h"
#include "PlayerInfo.h"
#include "Replay.h"
#include "ReplayTimeline.h"
#include "network/PlayerGameCommands.h"
#include "gameTypes/MapInfo.h"
#include "test/testConfig.h"
#include "s25util/tmpFile.h"
#include <boost/filesystem/operations.hpp>
#include <boost/test/unit_test.hpp>
#include <stdexcept>

BOOST_AUTO_TEST_SUITE(HeadlessReplaySuite)

BOOST_AUTO_TEST_CASE(ReplayWithCommandOutOfOrderIsRejected)
{
    MapInfo mapInfo;
    mapInfo.type = MapType::OldMap;
    mapInfo.filepath = rttr::test::rttrBaseDir / "tests" / "testData" / "maps" / "LuaFunctions.SWD";
    BOOST_TEST_REQUIRE(mapInfo.mapData.compressFromFile(mapInfo.filepath));
    PlayerInfo player;
    player.ps = PlayerState::AI;

    Replay replay;
    replay.addPlayer(player);
    TmpFile replayFile(".rpl");
    BOOST_TEST_REQUIRE(replayFile.isValid());
    replayFile.close();
    boost::filesystem::remove(replayFile.filePath); // Recording refuses to overwrite
    BOOST_TEST_REQUIRE(replay.startRecording(replayFile.filePath, mapInfo, 42));
    const PlayerGameCommands noCmds;
    replay.addGameCommand(10, 0, noCmds);
    replay.addGameCommand(5, 0, noCmds);
    replay.updateLastGF(20);
    BOOST_TEST_REQUIRE(replay.stopRecording());

    HeadlessReplay headlessReplay(replayFile.filePath);
    BOOST_CHECK_THROW(headlessReplay.run(), std::runtime_error);
    BOOST_TEST(headlessReplay.getCurrentGF() == 11u);
}

BOOST_AUTO_TEST_CASE(TimelineRecordsStatistics)
{
    MapInfo mapInfo;
    mapInfo.type = MapType::OldMap;
    mapInfo.filepath = rttr::test::rttrBaseDir / "tests" / "testData" / "maps" / "LuaFunctions.SWD";
    BOOST_TEST_REQUIRE(mapInfo.mapData.compressFromFile(mapInfo.filepath));
    PlayerInfo player;
    player.ps = PlayerState::AI;

    Replay replay;
    replay.addPlayer(player);
    replay.addPlayer(player);
    TmpFile replayFile(".rpl");
    BOOST_TEST_REQUIRE(replayFile.isValid());
    replayFile.close();
    boost::filesystem::remove(replayFile.filePath); // Recording refuses to overwrite
    BOOST_TEST_REQUIRE(replay.startRecording(replayFile.filePath, mapInfo, 42));
    const PlayerGameCommands noCmds;
    replay.addGameCommand(5, 0, noCmds);
    replay.addGameCommand(1300, 1, noCmds);
    replay.updateLastGF(2100);
    BOOST_TEST_REQUIRE(replay.stopRecording());

    HeadlessReplay headlessReplay(replayFile.filePath);
    ReplayTimeline::addPostBoxes(headlessReplay.getWorld());
    ReplayTimeline timeline;
    BOOST_TEST(!timeline.getStartGF());
    BOOST_TEST(headlessReplay.run([&](const HeadlessReplay& r) { timeline.update(r.getWorld()); }));

    BOOST_TEST(timeline.getEvents().empty());
    // First GF, every 30s (600 GFs)
    const auto& statistics = timeline.getStatistics();
    BOOST_TEST_REQUIRE(statistics.size() == 4u);
    BOOST_TEST((timeline.getStartGF() == 1u));
    BOOST_TEST(statistics[0].gf == 1u);
    BOOST_TEST(statistics[1].gf == 600u);
    BOOST_TEST(statistics[2].gf == 1200u);
    BOOST_TEST(statistics[3].gf == 1800u);
    for(const ReplayStatisticSample& sample : statistics)
    {
        BOOST_TEST_REQUIRE(sample.values.size() == 2u);
        BOOST_TEST(sample.values[0][StatisticType::Country] > 0u);
    }

    BOOST_TEST(timeline.getStatisticAt(0) == nullptr);
    BOOST_TEST(timeline.getStatisticAt(1) == &statistics[0]);
    BOOST_TEST(timeline.getStatisticAt(599) == &statistics[0]);
    BOOST_TEST(timeline.getStatisticAt(600) == &statistics[1]);
    BOOST_TEST(timeline.getStatisticAt(100000) == &statistics.back());
}

BOOST_AUTO_TEST_SUITE_END()
