// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GameLobby.h"
#include "ILobbyClient.hpp"
#include "JoinPlayerInfo.h"
#include "RTTR_Version.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlOptionGroup.h"
#include "desktops/dskGameLobby.h"
#include "desktops/dskLobby.h"
#include "network/GameClient.h"
#include "network/GameMessages.h"
#include "uiHelper/uiHelpers.hpp"
#include "liblobby/LobbyServerInfo.h"
#include <rttr/test/LogAccessor.hpp>
#include <turtle/mock.hpp>
#include <boost/test/unit_test.hpp>

//-V:MOCK_METHOD:813
//-V:MOCK_EXPECT:807

BOOST_AUTO_TEST_SUITE(UI)

MOCK_BASE_CLASS(MockLobbyClient, ILobbyClient)
{
    MOCK_METHOD(isLoggedIn, 0);
    MOCK_METHOD(addListener, 1);
    MOCK_METHOD(removeListener, 1);
    MOCK_METHOD(sendServerJoinRequest, 0);
    MOCK_METHOD(sendChat, 1);
};

BOOST_FIXTURE_TEST_CASE(LobbyChat, uiHelper::Fixture)
{
    rttr::test::LogAccessor logAcc;

    GameLobby gameLobby(false, true, 2);
    JoinPlayerInfo& player = gameLobby.getPlayer(0);
    player.ps = PlayerState::Occupied;
    player.name = "TestName";
    player.isHost = true;

    auto client = std::make_unique<MockLobbyClient>();
    mock::sequence s, s2;
    MOCK_EXPECT(client->isLoggedIn).at_least(1).in(s2).returns(true);
    MOCK_EXPECT(client->addListener).exactly(1).in(s);
    MOCK_EXPECT(client->removeListener).exactly(1).in(s);
    MOCK_EXPECT(client->sendServerJoinRequest).exactly(1).in(s2);
    MOCK_EXPECT(client->sendChat).exactly(1);

    // TODO: How to trigger through dskGameLobby?
    client->sendChat("");

    auto* desktop = WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(
      ServerType::Lobby, std::shared_ptr<GameLobby>(&gameLobby, [](auto) {}), 0, std::move(client)));
    auto* ci = dynamic_cast<ClientInterface*>(desktop);
    auto* li = dynamic_cast<LobbyInterface*>(desktop);
    BOOST_TEST_REQUIRE((ci && li));
    std::vector<ctrlOptionGroup*> chatTab = desktop->getCtrls<ctrlOptionGroup>();
    BOOST_TEST_REQUIRE(chatTab.size() == 1u);
    std::vector<ctrlButton*> chatBts = chatTab.front()->getCtrls<ctrlButton>();
    BOOST_TEST_REQUIRE(chatBts.size() == 2u);

    WINDOWMANAGER.draw();

    // Send a chat message via lobby chat and game chat with either visible
    for(unsigned i = 0; i < 3; i++)
    {
        ci->CI_Chat(0, ChatDestination::All, "Test2");
        RTTR_REQUIRE_LOG_CONTAINS("<TestName>", false);
        li->LC_Chat("OtherPlayer", "Test");
        RTTR_REQUIRE_LOG_CONTAINS("<OtherPlayer>", false);
        desktop->msgOptionGroupChange(chatTab.front()->getID(), chatBts[i % 2]->getID());
    }
    // Free desktop etc to trigger mock verification
    WINDOWMANAGER.cleanUp();
}

BOOST_FIXTURE_TEST_CASE(LobbyAutoStart, uiHelper::Fixture)
{
    const auto countStartRequests = []() {
        unsigned count = 0;
        MessageQueue& queue = GAMECLIENT.getMainPlayer().sendQueue;
        while(!queue.empty())
        {
            if(dynamic_cast<GameMessage_Countdown*>(queue.pop().get()))
                ++count;
        }
        return count;
    };

    for(const bool autoStart : {false, true})
    {
        GameLobby gameLobby(false, true, 2);
        JoinPlayerInfo& player = gameLobby.getPlayer(0);
        player.ps = PlayerState::Occupied;
        player.isHost = true;

        WINDOWMANAGER.switchTo(std::make_unique<dskGameLobby>(
          ServerType::Local, std::shared_ptr<GameLobby>(&gameLobby, [](auto) {}), 0, nullptr, autoStart));
        WINDOWMANAGER.draw();
        BOOST_TEST(countStartRequests() == (autoStart ? 1u : 0u));
        // Only once
        WINDOWMANAGER.draw();
        BOOST_TEST(countStartRequests() == 0u);
        WINDOWMANAGER.switchTo(std::make_unique<Desktop>(nullptr));
        WINDOWMANAGER.draw();
    }
}

BOOST_AUTO_TEST_CASE(CheckServerVersionValidity)
{
    LobbyServerInfo info;
    // Empty is invalid
    info.setVersion("");
    BOOST_TEST(!isServerVersionValid(info));
    // Exact match
    info.setVersion(rttr::version::getReadableVersion());
    BOOST_TEST(isServerVersionValid(info));
    // Build with same revision but on 30.07.2012
    info.setVersion("v20120730 - " + rttr::version::getShortRevision());
    BOOST_TEST(isServerVersionValid(info));
    // Build with same revision on a tag
    info.setVersion("v0.8.9 - " + rttr::version::getShortRevision());
    BOOST_TEST(isServerVersionValid(info));
    // Wrong revision (purposely non-hex char to avoid accidental match)
    info.setVersion("v0.8.9 - a1b2z3d");
    BOOST_TEST(!isServerVersionValid(info));
    rttr::test::LogAccessor logAcc;
    // Invalid format (can't get revision)
    info.setVersion("v20120730 " + rttr::version::getShortRevision());
    BOOST_TEST(!isServerVersionValid(info));
    RTTR_REQUIRE_LOG_CONTAINS("Can't get server revision", true);
}

BOOST_AUTO_TEST_SUITE_END()
