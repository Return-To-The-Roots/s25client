// Copyright (C) 2005 - 2025 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DynamicFramerate.h"
#include "GameInterfaceFixture.h"
#include "GameLobby.h"
#include "GameManager.h"
#include "GamePlayer.h"
#include "PointOutput.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "WindowManager.h"
#include "buildings/nobBaseWarehouse.h"
#include "controls/ctrlButton.h"
#include "desktops/Desktop.h"
#include "desktops/dskGameInterface.h"
#include "driver/AppLifecycleEvent.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/AudioDriverWrapper.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "network/CreateServerInfo.h"
#include "network/GameClient.h"
#include "network/GameMessages.h"
#include "network/GameServer.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "gameTypes/MapDescription.h"
#include "gameData/GuiConsts.h"
#include "rttr/test/ConfigOverride.hpp"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include "rttr/test/random.hpp"
#include "s25util/Log.h"
#include "s25util/Socket.h"
#include <boost/filesystem.hpp>
#include <boost/test/unit_test.hpp>

#include <chrono>
#include <thread>

// Test stuff related to building/building quality
BOOST_AUTO_TEST_SUITE(GameInterfaceDesktop)

BOOST_FIXTURE_TEST_CASE(Scrolling, GameInterfaceFixture)
{
    const int acceleration = 2;
    SETTINGS.interface.mapScrollMode = MapScrollMode::ScrollOpposite;

    Position startPos(10, 15);
    MouseCoords mouse(startPos);
    mouse.rdown = true;

    // Regular scrolling: Right down, 2 moves, right up
    {
        WINDOWMANAGER.msgRightDown(mouse);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        DrawPoint pos = view->getOffset();
        mouse.pos = startPos + Position(4, 3);
        WINDOWMANAGER.msgMouseMove(mouse);
        pos += acceleration * Position(4, 3);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        BOOST_TEST_REQUIRE(view->getOffset() == pos);
        mouse.pos = startPos + Position(-6, 7);
        WINDOWMANAGER.msgMouseMove(mouse);
        pos += acceleration * Position(-6, 7);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        BOOST_TEST_REQUIRE(view->getOffset() == pos);
        mouse.rdown = false;
        WINDOWMANAGER.msgRightUp(mouse);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Hand);
        BOOST_TEST_REQUIRE(view->getOffset() == pos);
        checkNotScrolling(*view);
    }

    {
        SETTINGS.interface.mapScrollMode = MapScrollMode::ScrollSame;
        WINDOWMANAGER.msgRightDown(mouse);
        startPos = mouse.pos;
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        const DrawPoint pos = view->getOffset();
        mouse.pos = startPos + Position(4, 3);
        WINDOWMANAGER.msgMouseMove(mouse);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        BOOST_TEST_REQUIRE(view->getOffset() == pos - acceleration * Position(4, 3));
        mouse.rdown = false;
        WINDOWMANAGER.msgRightUp(mouse);
        SETTINGS.interface.mapScrollMode = MapScrollMode::ScrollOpposite;
    }

    {
        SETTINGS.interface.mapScrollMode = MapScrollMode::GrabAndDrag;
        WINDOWMANAGER.msgRightDown(mouse);
        startPos = mouse.pos;
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        const DrawPoint pos = view->getOffset();
        mouse.pos = startPos + Position(4, 3);
        WINDOWMANAGER.msgMouseMove(mouse);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        BOOST_TEST_REQUIRE(view->getOffset() == pos - Position(4, 3));
        mouse.rdown = false;
        WINDOWMANAGER.msgRightUp(mouse);
        SETTINGS.interface.mapScrollMode = MapScrollMode::ScrollOpposite;
    }

    // Opening a window does not cancel scrolling
    {
        mouse.rdown = true;
        WINDOWMANAGER.msgRightDown(mouse);
        startPos = mouse.pos;
        DrawPoint pos = view->getOffset();
        KeyEvent key;
        key.kt = KeyType::Char;
        key.c = 'm';
        key.ctrl = key.alt = key.shift = false;
        WINDOWMANAGER.msgKeyDown(key);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getTopMostWindow());
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        mouse.pos = startPos + Position(-6, 7);
        WINDOWMANAGER.msgMouseMove(mouse);
        pos += acceleration * Position(-6, 7);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        BOOST_TEST_REQUIRE(view->getOffset() == pos);
        // Closing it doesn't either
        WINDOWMANAGER.msgKeyDown(key);
        WINDOWMANAGER.draw();
        BOOST_TEST_REQUIRE(gameDesktop->isActive());
        BOOST_TEST_REQUIRE(!WINDOWMANAGER.getTopMostWindow());
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        mouse.pos = startPos + Position(-6, 7);
        WINDOWMANAGER.msgMouseMove(mouse);
        pos += acceleration * Position(-6, 7);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
        BOOST_TEST_REQUIRE(view->getOffset() == pos);
        // Left click does cancel it
        mouse.ldown = true;
        WINDOWMANAGER.msgLeftDown(mouse);
        mouse.ldown = false;
        WINDOWMANAGER.msgLeftUp(mouse);
        BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Hand);
        BOOST_TEST_REQUIRE(view->getOffset() == pos);
        checkNotScrolling(*view);
    }
}

BOOST_FIXTURE_TEST_CASE(ScrollingWhileRoadBuilding, GameInterfaceFixture)
{
    const int acceleration = 2;
    MapPoint hqPos = worldFixture.world.getPlayer(0).getFirstWH()->getFlagPos(); //-V522
    gameDesktop->GI_StartRoadBuilding(hqPos, false);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::remove);
    Position startPos(10, 15);
    MouseCoords mouse(startPos);
    mouse.rdown = true;
    // Regular scrolling
    WINDOWMANAGER.msgRightDown(mouse);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
    DrawPoint pos = view->getOffset();
    mouse.pos = startPos + Position(4, 3);
    WINDOWMANAGER.msgMouseMove(mouse);
    pos += acceleration * Position(4, 3);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
    BOOST_TEST_REQUIRE(view->getOffset() == pos);
    mouse.rdown = false;
    WINDOWMANAGER.msgRightUp(mouse);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::remove);
    BOOST_TEST_REQUIRE(view->getOffset() == pos);
    checkNotScrolling(*view, Cursor::remove);

    // left click also stops scrolling
    mouse.rdown = true;
    WINDOWMANAGER.msgRightDown(mouse);
    startPos = mouse.pos;
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
    mouse.pos = startPos + Position(-6, 7);
    WINDOWMANAGER.msgMouseMove(mouse);
    pos += acceleration * Position(-6, 7);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
    BOOST_TEST_REQUIRE(view->getOffset() == pos);
    mouse.ldown = true;
    WINDOWMANAGER.msgLeftDown(mouse);
    mouse.ldown = false;
    WINDOWMANAGER.msgLeftUp(mouse);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::remove);
    BOOST_TEST_REQUIRE(view->getOffset() == pos);
    checkNotScrolling(*view, Cursor::remove);
}

BOOST_FIXTURE_TEST_CASE(ScrollingWithCtrl, GameInterfaceFixture)
{
    const int acceleration = 2;
    Position startPos(10, 15);
    MouseCoords mouse(startPos);
    mouse.ldown = true;
    uiHelper::getVideoDriver()->modKeyState_.ctrl = true;
    WINDOWMANAGER.msgLeftDown(mouse);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
    DrawPoint pos = view->getOffset();
    mouse.pos = startPos + Position(4, 3);
    WINDOWMANAGER.msgMouseMove(mouse);
    pos += acceleration * Position(4, 3);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Scroll);
    BOOST_TEST_REQUIRE(view->getOffset() == pos);
    mouse.ldown = false;
    WINDOWMANAGER.msgLeftUp(mouse);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == Cursor::Hand);
    BOOST_TEST_REQUIRE(view->getOffset() == pos);
    checkNotScrolling(*view);
    uiHelper::getVideoDriver()->modKeyState_.ctrl = false;
}

BOOST_FIXTURE_TEST_CASE(IwActionClose, GameInterfaceFixture)
{
    gameDesktop->showActionWindow(iwAction::Tabs{}, MapPoint(0, 1), DrawPoint(42, 37), false);
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getTopMostWindow());
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getTopMostWindow() == gameDesktop->actionwindow);
    WINDOWMANAGER.getTopMostWindow()->close();
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getTopMostWindow() == nullptr);
    BOOST_TEST_REQUIRE(gameDesktop->actionwindow == nullptr);
}

BOOST_FIXTURE_TEST_CASE(Zooming, GameInterfaceFixture)
{
    const KeyEvent zoomInEv('z');
    const KeyEvent zoomOutEv('Z');
    KeyEvent zoomDefaultEv('z');
    zoomDefaultEv.ctrl = true;

    BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS[ZOOM_DEFAULT_INDEX]);
    for(size_t i = ZOOM_DEFAULT_INDEX + 1; i < ZOOM_FACTORS.size(); i++)
    {
        gameDesktop->msgKeyDown(zoomInEv);
        BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS[i]);
    }
    // Wrap around
    gameDesktop->msgKeyDown(zoomInEv);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS[0]);
    gameDesktop->msgKeyDown(zoomInEv);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS[1]);

    gameDesktop->msgKeyDown(zoomOutEv);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS[0]);
    gameDesktop->msgKeyDown(zoomOutEv);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS.back());

    gameDesktop->msgKeyDown(zoomDefaultEv);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS[ZOOM_DEFAULT_INDEX]);

    gameDesktop->msgWheelDown({});
    auto curZoom = view->getCurrentTargetZoomFactor();
    BOOST_TEST(curZoom < ZOOM_FACTORS[ZOOM_DEFAULT_INDEX]);
    BOOST_TEST(curZoom > ZOOM_FACTORS[ZOOM_DEFAULT_INDEX - 1]);
    // Go to prev index
    gameDesktop->msgKeyDown(zoomOutEv);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS[ZOOM_DEFAULT_INDEX - 1]);

    gameDesktop->msgKeyDown(zoomDefaultEv);
    gameDesktop->msgWheelUp({});
    curZoom = view->getCurrentTargetZoomFactor();
    BOOST_TEST(curZoom > ZOOM_FACTORS[ZOOM_DEFAULT_INDEX]);
    BOOST_TEST(curZoom < ZOOM_FACTORS[ZOOM_DEFAULT_INDEX + 1]);
    // Go to next index
    gameDesktop->msgKeyDown(zoomInEv);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS[ZOOM_DEFAULT_INDEX + 1]);

    gameDesktop->msgWheelDown({});
    curZoom = view->getCurrentTargetZoomFactor();
    BOOST_TEST(curZoom > ZOOM_FACTORS[ZOOM_DEFAULT_INDEX]);
    BOOST_TEST(curZoom < ZOOM_FACTORS[ZOOM_DEFAULT_INDEX + 1]);
    // Go to prev index
    gameDesktop->msgKeyDown(zoomOutEv);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == ZOOM_FACTORS[ZOOM_DEFAULT_INDEX]);

    // Zoom in and out gets to 1.0 (default)
    static_assert(ZOOM_FACTORS[ZOOM_DEFAULT_INDEX] == 1.f);
    gameDesktop->msgWheelUp({});
    gameDesktop->msgWheelDown({});
    BOOST_TEST(view->getCurrentTargetZoomFactor() == 1.f);
    const auto numZoom = rttr::test::randomValue(2, 10);
    for(int i = 0; i < numZoom; i++)
        gameDesktop->msgWheelDown({});
    for(int i = 0; i < numZoom; i++)
        gameDesktop->msgWheelUp({});
    BOOST_TEST(view->getCurrentTargetZoomFactor() == 1.f);
}

// Without the touch UI fingers behave like on upstream
BOOST_FIXTURE_TEST_CASE(FingerScrollsLikeRightMouseButton, GameInterfaceFixture)
{
    if constexpr(touch::enabled)
        return;
    const int acceleration = 2;
    SETTINGS.interface.mapScrollMode = MapScrollMode::ScrollOpposite;
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    video->numTfinger_ = 1;

    const Position startPos(100, 100);
    MouseCoords mc(startPos);
    mc.ldown = true;
    mc.num_tfingers = 1;
    WINDOWMANAGER.msgLeftDown(mc);
    // No threshold: The first movement starts scrolling at that position
    mc.pos = startPos + Position(4, 3);
    WINDOWMANAGER.msgMouseMove(mc);
    BOOST_TEST(WINDOWMANAGER.getCursor() == Cursor::Scroll);
    DrawPoint pos = view->getOffset();
    mc.pos = startPos + Position(10, 1);
    WINDOWMANAGER.msgMouseMove(mc);
    pos += acceleration * Position(6, -2);
    BOOST_TEST(view->getOffset() == pos);
    mc.ldown = false;
    WINDOWMANAGER.msgLeftUp(mc);
    BOOST_TEST(WINDOWMANAGER.getCursor() == Cursor::Hand);
    // No fling
    video->tickCount_ += 20;
    gameDesktop->updateScrollMomentum();
    BOOST_TEST(view->getOffset() == pos);
    video->numTfinger_ = 0;
}

BOOST_FIXTURE_TEST_CASE(TwoFingerWheelZoomsLikeMouseWheel, GameInterfaceFixture)
{
    if constexpr(touch::enabled)
        return;
    KeyEvent zoomDefaultEv('z');
    zoomDefaultEv.ctrl = true;
    gameDesktop->msgWheelUp({});
    const float mouseZoom = view->getCurrentTargetZoomFactor();
    BOOST_TEST_REQUIRE(mouseZoom > ZOOM_FACTORS[ZOOM_DEFAULT_INDEX]);

    gameDesktop->msgKeyDown(zoomDefaultEv);
    MouseCoords pinch(Position(300, 200));
    pinch.num_tfingers = 2;
    gameDesktop->msgWheelUp(pinch);
    BOOST_TEST(view->getCurrentTargetZoomFactor() == mouseZoom);
}

BOOST_FIXTURE_TEST_CASE(ButtonsOfLowerBarAreNotTheMap, GameInterfaceFixture)
{
    if constexpr(touch::enabled)
        return;
    // 4 buttons side by side with the design size, centered at the bottom
    const auto* firstButton = gameDesktop->getCtrl<ctrlButton>(0);
    BOOST_TEST_REQUIRE(firstButton);
    BOOST_TEST(firstButton->getSize() == Extent(37, 32));
    DrawPoint pos = firstButton->getPos();
    for(unsigned id = 0; id < 4; id++)
    {
        const auto* button = gameDesktop->getCtrl<ctrlButton>(id);
        BOOST_TEST_REQUIRE(button);
        BOOST_TEST(button->getPos() == pos);
        MouseCoords mc(button->getDrawPos() + DrawPoint(10, 10));
        BOOST_TEST(!gameDesktop->msgLeftDown(mc));
        pos.x += 37;
    }
}

BOOST_FIXTURE_TEST_CASE(KeepScreenOnInGame, GameInterfaceFixture)
{
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    // Single player game: Display stays on, but the game does not need to run in the background
    BOOST_TEST(video->keepScreenOn_);
    BOOST_TEST(!video->keepRunningInBackground_);
    BOOST_TEST(gameDesktop->keepsScreenOn());
    BOOST_TEST(!gameDesktop->runsInBackground());

    // Menus may let the display sleep
    WINDOWMANAGER.switchTo(std::make_unique<Desktop>(nullptr));
    WINDOWMANAGER.draw();
    BOOST_TEST(!video->keepScreenOn_);
}

BOOST_FIXTURE_TEST_CASE(SystemGesturesDeferredOnlyInRunningGame, GameInterfaceFixture)
{
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    // A running game needs a second swipe to leave the app by the home indicator
    WINDOWMANAGER.draw();
    BOOST_TEST(gameDesktop->defersSystemGestures());
    BOOST_TEST(video->defersSystemGestures_);

    // Menus use the normal gesture
    WINDOWMANAGER.switchTo(std::make_unique<Desktop>(nullptr));
    WINDOWMANAGER.draw();
    BOOST_TEST(!video->defersSystemGestures_);
}

BOOST_FIXTURE_TEST_CASE(NoDrawingInBackground, GameInterfaceFixture)
{
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    const unsigned numSwaps = video->numSwaps_;
    WINDOWMANAGER.msgAppLifecycle(AppLifecycleEvent::Deactivated);
    BOOST_TEST(VIDEODRIVER.isRenderingSuspended());
    WINDOWMANAGER.msgAppLifecycle(AppLifecycleEvent::EnteredBackground);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->numSwaps_ == numSwaps);

    WINDOWMANAGER.msgAppLifecycle(AppLifecycleEvent::Activated);
    BOOST_TEST(!VIDEODRIVER.isRenderingSuspended());
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->numSwaps_ == numSwaps + 1u);
}

BOOST_FIXTURE_TEST_CASE(NoResumeWithoutSavegame, GameInterfaceFixture)
{
    // Without a running game there is nothing to save and hence nothing to continue from
    gameDesktop->CI_Error(ClientError::ConnectionLost);
    WINDOWMANAGER.draw();
    WINDOWMANAGER.draw();
    BOOST_TEST(WINDOWMANAGER.getCurrentDesktop() == gameDesktop);
}

BOOST_FIXTURE_TEST_CASE(IdleFramerateStaysAtSixtyInGame, GameInterfaceFixture)
{
    MockupVideoDriver* video = uiHelper::getVideoDriver();
    video->maxDisplayFramerate_ = 120;
    {
        rttr::test::LogAccessor logAcc;
        VIDEODRIVER.destroyScreen();
        VIDEODRIVER.createScreen(VideoMode(800, 600), DisplayMode::Windowed);
        logAcc.clearLog();
    }
    // Re-apply desktop settings to the recreated screen
    WINDOWMANAGER.switchTo(std::make_unique<dskGameInterfaceMock>(worldFixture.game));
    WINDOWMANAGER.draw();

    VIDEODRIVER.requestHighFramerate();
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 120);

    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 60);

    // Tapping/key presses without scrolling keep the 60 Hz idle rate, while active map scrolling requests 120 Hz
    MouseCoords mc(DrawPoint(100, 100));
    mc.ldown = true;
    WINDOWMANAGER.msgLeftDown(mc);
    mc.pos = DrawPoint(101, 100);
    WINDOWMANAGER.msgMouseMove(mc);
    mc.ldown = false;
    WINDOWMANAGER.msgLeftUp(mc);
    WINDOWMANAGER.msgKeyDown(KeyEvent(U'b'));
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 60);

    MouseCoords scrollMc(DrawPoint(500, 400));
    scrollMc.rdown = true;
    WINDOWMANAGER.msgRightDown(scrollMc);
    scrollMc.pos = DrawPoint(540, 420);
    WINDOWMANAGER.msgMouseMove(scrollMc);
    scrollMc.rdown = false;
    WINDOWMANAGER.msgRightUp(scrollMc);
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 120);

    std::this_thread::sleep_for(DynamicFramerate::holdTime + std::chrono::milliseconds(50));
    // Menus may drop to 30 FPS when idle, whereas the running game keeps 60 FPS
    WINDOWMANAGER.switchTo(std::make_unique<Desktop>(nullptr));
    WINDOWMANAGER.draw();
    VIDEODRIVER.swapBuffers();
    BOOST_TEST(video->displayFramerate_ == 30);

    video->maxDisplayFramerate_ = 0;
    video->displayFramerate_ = 0;
    {
        rttr::test::LogAccessor logAcc;
        VIDEODRIVER.destroyScreen();
        VIDEODRIVER.createScreen(VideoMode(800, 600), DisplayMode::Windowed);
        logAcc.clearLog();
    }
}

BOOST_FIXTURE_TEST_CASE(DynamicFramerateCatchesUpMultipleGameFramesPerSlowRenderTick, uiHelper::Fixture)
{
    using namespace std::chrono_literals;

    struct CleanupGuard
    {
        MockupVideoDriver* video;
        CleanupGuard(MockupVideoDriver* v) : video(v) { Socket::initialize(); }
        ~CleanupGuard()
        {
            GAMECLIENT.stop();
            GAMESERVER.stop();
            setGlobalGameManager(nullptr);
            video->maxDisplayFramerate_ = 0;
            video->displayFramerate_ = 0;
            rttr::test::LogAccessor logAcc;
            VIDEODRIVER.destroyScreen();
            VIDEODRIVER.createScreen(VideoMode(800, 600), DisplayMode::Windowed);
            logAcc.clearLog();
            Socket::shutdown();
        }
    };

    const boost::filesystem::path testMapPath = RTTRCONFIG.expandPath(s25::folders::mapsOther) / "Bergruft.swd";
    rttr::test::TmpFolder tmpUserData;
    rttr::test::ConfigOverride userDataOverride("USERDATA", tmpUserData);
    boost::filesystem::create_directories(RTTRCONFIG.expandPath(s25::folders::mapsPlayed));
    boost::filesystem::create_directories(RTTRCONFIG.expandPath(s25::folders::replays));
    boost::filesystem::create_directories(RTTRCONFIG.expandPath(s25::folders::save));

    MockupVideoDriver* video = uiHelper::getVideoDriver();
    CleanupGuard cleanup(video);
    video->maxDisplayFramerate_ = 120;
    {
        rttr::test::LogAccessor logAcc;
        VIDEODRIVER.destroyScreen();
        VIDEODRIVER.createScreen(VideoMode(800, 600), DisplayMode::Windowed);
        logAcc.clearLog();
    }

    GameManager gameManager(LOG, SETTINGS, VIDEODRIVER, AUDIODRIVER, WINDOWMANAGER);
    setGlobalGameManager(&gameManager);

    uint16_t freePort = 0;
    for(int attempt = 0; attempt < 20; ++attempt)
    {
        const auto candidate = static_cast<uint16_t>(rttr::test::randomValue(20000, 49000));
        Socket probe;
        if(probe.listen(candidate, false, false))
        {
            freePort = candidate;
            probe.close();
            break;
        }
    }
    BOOST_TEST_REQUIRE(freePort > 0);

    BOOST_TEST_REQUIRE(
      GAMECLIENT.hostGame(CreateServerInfo(ServerType::Local, freePort, "TestSpeed"), {testMapPath, MapType::OldMap}));

    for(int i = 0; i < 100 && GAMECLIENT.getState() != ClientState::Config; ++i)
    {
        GAMECLIENT.run();
        GAMESERVER.run();
        std::this_thread::sleep_for(1ms);
    }
    BOOST_TEST_REQUIRE((GAMECLIENT.getState() == ClientState::Config));

    for(unsigned p = 1; p < GAMECLIENT.getGameLobby()->getNumPlayers(); ++p)
        GAMECLIENT.getMainPlayer().sendMsgAsync(new GameMessage_Player_State(p, PlayerState::Locked, AI::Info()));
    GAMECLIENT.commandSetReady(true);
    for(int i = 0; i < 10; ++i)
    {
        GAMECLIENT.run();
        GAMESERVER.run();
        std::this_thread::sleep_for(1ms);
    }
    GAMECLIENT.getMainPlayer().sendMsgAsync(new GameMessage_Countdown(0));
    for(int i = 0; i < 100 && GAMECLIENT.getState() != ClientState::Loading; ++i)
    {
        GAMECLIENT.run();
        GAMESERVER.run();
        std::this_thread::sleep_for(1ms);
    }
    BOOST_TEST_REQUIRE((GAMECLIENT.getState() == ClientState::Loading));

    GAMECLIENT.gameLoaded();
    for(int i = 0; i < 100 && GAMECLIENT.getState() != ClientState::Game; ++i)
    {
        GAMECLIENT.run();
        GAMESERVER.run();
        std::this_thread::sleep_for(1ms);
    }
    BOOST_TEST_REQUIRE((GAMECLIENT.getState() == ClientState::Game));
    GAMECLIENT.onGameStart();

    // Accelerate simulation to 16 ms/GF (NWF = 3): 2 due GFs (~45 ms) stay well below maxLackFrames
    // (5 * 16 ms = 80 ms) even with CI scheduler jitter, and fit within a single NWF without blocking on network
    GAMECLIENT.setNewSpeed(16ms);
    for(int i = 0; i < 100 && GAMECLIENT.getGFLength() != 16ms; ++i)
    {
        GAMECLIENT.run();
        GAMESERVER.run();
        std::this_thread::sleep_for(5ms);
    }
    BOOST_TEST_REQUIRE(GAMECLIENT.getGFLength().count() == 16);

    // Wait until a fresh NWF gives at least 2 GFs of headroom so the catch-up doesn't stop at an NWF boundary
    for(int i = 0; i < 100 && GAMECLIENT.getNWFInfo()->getNextNWF() < GAMECLIENT.getGFNumber() + 2u; ++i)
    {
        GAMECLIENT.run();
        GAMESERVER.run();
        std::this_thread::sleep_for(2ms);
    }
    BOOST_TEST_REQUIRE(GAMECLIENT.getNWFInfo()->getNextNWF() >= GAMECLIENT.getGFNumber() + 2u);

    const unsigned startGF = GAMECLIENT.getGFNumber();
    // Simulate a slow render frame (~45 ms) and verify a single GameManager::Run() catches up >= 2 GFs
    std::this_thread::sleep_for(45ms);
    BOOST_TEST(gameManager.run());
    BOOST_TEST(GAMECLIENT.getGFNumber() >= startGF + 2u);
    BOOST_TEST((!GAMECLIENT.hasPendingGameFrame() || GAMECLIENT.getGFNumber() >= startGF + 5u));
}

BOOST_AUTO_TEST_SUITE_END()
