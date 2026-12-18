// Copyright (C) 2005 - 2025 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CheatCommandTracker.h"
#include "Cheats.h"
#include "Desktop.h"
#include "GameInterface.h"
#include "IngameMinimap.h"
#include "Messenger.h"
#include "customborderbuilder.h"
#include "ingameWindows/iwAction.h"
#include "ingameWindows/iwChat.h"
#include "network/ClientInterface.h"
#include "notifications/Subscription.h"
#include "touch/Dock.h"
#include "touch/MapGestures.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/RoadBuildState.h"
#include "liblobby/LobbyInterface.h"
#include <boost/filesystem/path.hpp>
#include <array>
#include <optional>

class IngameWindow;
class glArchivItem_Bitmap;
class GlobalGameSettings;
struct MouseCoords;
class PostBox;
class PostMsg;
struct BuildingNote;
struct KeyEvent;
class NWFInfo;

class dskGameInterface :
    public Desktop,
    public ClientInterface,
    public GameInterface,
    public LobbyInterface,
    public IChatCmdListener
{
public:
    dskGameInterface(std::shared_ptr<Game> game, std::shared_ptr<const NWFInfo> nwfInfo, unsigned playerIdx,
                     bool initOGL = true);
    ~dskGameInterface() override;

    void resize(const Extent& newSize) override;
    void setActive(bool activate = true) override;

    void LC_Status_ConnectionLost() override;
    void LC_Status_Error(const std::string& error) override;

    RoadBuildMode getRoadMode() const { return road.mode; }

    void CI_PlayerLeft(unsigned playerId) override;
    void CI_GGSChanged(const GlobalGameSettings& ggs) override;
    void CI_Chat(unsigned playerId, ChatDestination cd, const std::string& msg) override;
    void CI_Async(const std::string& checksums_list) override;
    void CI_ReplayAsync(const std::string& msg) override;
    void CI_ReplayEndReached(const std::string& msg) override;
    void CI_GamePaused() override;
    void CI_GameResumed() override;
    void CI_Error(ClientError ce) override;
    void CI_PlayersSwapped(unsigned player1, unsigned player2) override;

    void newPostMessage(const PostMsg& msg, unsigned msgCt);
    void postMessageDeleted(unsigned msgCt);

    /// Wird aufgerufen, wann immer eine Flagge zerstört wurde, da so evtl der Wegbau abgebrochen werden muss
    void GI_FlagDestroyed(MapPoint pt) override;
    /// Wenn ein Spieler verloren hat
    void GI_PlayerDefeated(unsigned playerId) override;
    /// Es wurde etwas Minimap entscheidendes geändert --> Minimap updaten
    void GI_UpdateMinimap(MapPoint pt) override;
    /// Update minimap and colors for whole map
    void GI_UpdateMapVisibility() override;

    /// Bündnisvertrag wurde abgeschlossen oder abgebrochen --> Minimap updaten
    void GI_TreatyOfAllianceChanged(unsigned playerId) override;
    void GI_Winner(unsigned playerId) override;
    void GI_TeamWinner(unsigned playerMask) override;
    void GI_StartRoadBuilding(MapPoint startPt, bool waterRoad) override;
    void GI_CancelRoadBuilding() override;
    /// Baut die gewünschte bis jetzt noch visuelle Straße (schickt Anfrage an Server)
    void GI_BuildRoad() override;

    Cheats& GI_GetCheats() override { return cheats_; }

    // Sucht einen Weg von road_point_x/y zu cselx/y und baut ihn ( nur visuell )
    // Bei Wasserwegen kann die Reichweite nicht bis zum gewünschten
    // Punkt reichen. Dann werden die Zielkoordinaten geändert, daher
    // call-by-reference
    bool buildRoadPart(MapPoint& cSel);
    // Return the id (index + 1) of the point in the currently build road (1 = startPt)
    // If pt is not on the road, return 0
    unsigned getIdInCurBuildRoad(MapPoint pt);
    /// Baut Weg zurück von Ende bis zu start_id
    void demolishRoad(unsigned start_id);
    // Zeigt das Straäcnfenster an und entscheidet selbststäcdig, ob man eine Flagge an road_point_x/y bauen kann,
    // ansonsten gibt's nur nen Button zum Abbrechen
    void showRoadWindow(const Position& mousePos);
    /// Zeigt das Actionwindow an, bei Flaggen werden z.B. noch berücksichtigt, obs ne besondere Flagge ist usw
    void showActionWindow(const iwAction::Tabs& actionTabs, MapPoint cSel, const DrawPoint& mousePos,
                          bool enableMilitaryBuildings);

    const GameWorldView& getView() const { return gwv; }

    /// Figures and animations keep moving in the game
    int getIdleFramerate() const override { return 60; }
    bool keepsScreenOn() const override { return true; }
    bool runsInBackground() const override;
    /// Only while the game runs: a paused game can be left with one swipe
    bool defersSystemGestures() const override;
    void msgAppLifecycle(AppLifecycleEvent event) override;

    void onChatCommand(const std::string& cmd) override;

protected:
    /// Initializes player specific stuff after start or player swap
    void initPlayer();

    /// Lässt das Spiel laufen (zeichnen)
    void run();

    /// Continue the game from the savegame on a new local server without waiting in the game lobby
    void resumeFromSavegame(const boost::filesystem::path& savegame);

    /// Updatet das Post-Icon mit der Nachrichtenanzahl und der Taube
    void updatePostIcon(unsigned postmessagesCount, bool showPigeon);

    /// Executed during left click. Checks click pos for buildings/roads
    bool contextClick(const MouseCoords& mc);

    void msgButtonClick(unsigned ctrl_id) override;
    void msgPaintBefore() override;
    void msgPaintAfter() override;
    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    bool msgRightDown(const MouseCoords& mc) override;
    bool msgRightUp(const MouseCoords& mc) override;
    bool msgKeyDown(const KeyEvent& ke) override;

    bool msgWheelUp(const MouseCoords& mc) override;
    bool msgWheelDown(const MouseCoords& mc) override;
    void wheelZoom(float step);

    void msgWindowClosed(IngameWindow& wnd) override;

    void onBuildingNote(const BuildingNote& note);

    void stopScrolling();
    void startScrolling(const Position& mousePos);
    void toggleFoW();              // Switch Fog of War mode if possible
    void disableFoW(bool hideFOW); // Set Fog of War mode if possible
    void showPersistentWindowsAfterSwitch();

    PostBox& getPostBox();
    std::shared_ptr<const Game> game_;
    std::shared_ptr<const NWFInfo> nwfInfo_;
    GameWorldViewer worldViewer;
    GameWorldView gwv;

    CustomBorderBuilder cbb;

    std::array<glArchivItem_Bitmap*, 4> borders;

    /// Straßenbauzeug
    RoadBuildState road;

    // Aktuell geöffnetes Aktionsfenster
    iwAction* actionwindow;
    // Aktuell geöffnetes Straßenbaufenster
    IngameWindow* roadwindow;
    // Messenger für die Nachrichten
    Messenger messenger;
    /// Minimap-Instanz
    IngameMinimap minimap;

    // How long is finger on screen (contextclick or scrolling?)
    unsigned int touchDuration;
    bool isScrolling;
    Position startScrollPt;
    touch::MapGestures touchMap_{*this};
    touch::Dock dock_{*this};
    friend class touch::MapGestures;
    friend class touch::Dock;
    /// The game was paused because the app was deactivated and continues when it is active again
    bool pausedForBackground_ = false;
    /// Save of this game to continue from after the connection to our own server got lost
    std::optional<boost::filesystem::path> resumeSavegame_;
    Subscription evBld;

    Cheats cheats_;
    CheatCommandTracker cheatCommandTracker_;
};
