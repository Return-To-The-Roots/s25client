// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dskLobby.h"
#include "Loader.h"
#include "RTTR_Version.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlChat.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlTable.h"
#include "dskMultiPlayer.h"
#include "helpers/containerUtils.h"
#include "helpers/toString.h"
#include "ingameWindows/iwDirectIPConnect.h"
#include "ingameWindows/iwDirectIPCreate.h"
#include "ingameWindows/iwLobbyServerInfo.h"
#include "ingameWindows/iwMsgbox.h"
#include "network/GameClient.h"
#include "ogl/SoundEffectItem.h"
#include "liblobby/LobbyClient.h"
#include "s25util/Log.h"
#include "s25util/MyTime.h"
#include "s25util/colors.h"
#include <boost/lexical_cast.hpp>
#include <algorithm>
#include <set>

namespace {
enum
{
    ID_btBack = dskMenuBase::ID_FIRST_FREE,
    ID_btConnect,
    ID_btAddServer,
    ID_tblGames,
    ID_tblPlayers,
    ID_Chat,
    ID_edtChat,
    ID_tmrUpdateGames
};
}

dskLobby::dskLobby() : dskMenuBase(LOADER.getImageN("setup013", 0)), serverInfoWnd(nullptr), createServerWnd(nullptr)
{
    addTextButton(ID_btBack, DrawPoint(530, 530), Extent(250, 22), TextureColor::Red1, _("Back"), NormalFont);
    addTextButton(ID_btConnect, DrawPoint(530, 470), Extent(250, 22), TextureColor::Green2, _("Connect"), NormalFont);
    addTextButton(ID_btAddServer, DrawPoint(530, 440), Extent(250, 22), TextureColor::Green2, _("Add Server"),
                  NormalFont);

    using SRT = ctrlTable::SortType;
    addTable(ID_tblGames, DrawPoint(20, 20), Extent(500, 262), TextureColor::Grey, NormalFont,
             ctrlTable::Columns{{_("ID"), 0, SRT::Number},
                                {_("Server"), 300, SRT::String},
                                {_("Map"), 300, SRT::String},
                                {_("Player"), 200, SRT::String},
                                {_("Version"), 100, SRT::String},
                                {_("Ping"), 100, SRT::Number}});
    addTable(ID_tblPlayers, DrawPoint(530, 20), Extent(250, 410), TextureColor::Grey, NormalFont,
             ctrlTable::Columns{{_("Name"), 12, SRT::String}, {_("Version"), 10, SRT::String}});

    // Chatfenster
    addChatCtrl(ID_Chat, DrawPoint(20, 290), Extent(500, 238), TextureColor::Grey, NormalFont);
    // Chatfenster-Edit
    addEdit(ID_edtChat, DrawPoint(20, 530), Extent(500, 22), TextureColor::Grey, NormalFont);

    using namespace std::chrono_literals;
    addTimer(ID_tmrUpdateGames, 5s);

    // If we came from an active game, tell the server we quit
    if(LOBBYCLIENT.isIngame())
        LOBBYCLIENT.sendLeaveServer();

    updateServerList();
    updatePlayerList();

    LOBBYCLIENT.addListener(this);
    LOBBYCLIENT.sendServerListRequest();
    LOBBYCLIENT.sendPlayerListRequest();
}

dskLobby::~dskLobby()
{
    LOBBYCLIENT.removeListener(this);
}

void dskLobby::msgTimer(const unsigned /*ctrl_id*/)
{
    if(LOBBYCLIENT.isLoggedIn())
        LOBBYCLIENT.sendServerListRequest();
}

void dskLobby::msgPaintBefore()
{
    dskMenuBase::msgPaintBefore();
    getCtrl<ctrlEdit>(ID_edtChat)->setFocus();
}

void dskLobby::msgMsgBoxResult(const unsigned msgbox_id, const MsgboxResult /*mbr*/)
{
    // Verbindung verloren
    if(msgbox_id == 0)
        WINDOWMANAGER.switchTo(std::make_unique<dskMultiPlayer>());
}

void dskLobby::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_btBack:
        {
            LOBBYCLIENT.stop();
            WINDOWMANAGER.switchTo(std::make_unique<dskMultiPlayer>());
        }
        break;
        case ID_btConnect: connectToSelectedGame(); break;
        case ID_btAddServer:
        {
            if(SETTINGS.proxy.type != ProxyType::None)
                WINDOWMANAGER.show(std::make_unique<iwMsgbox>(
                  _("Sorry!"),
                  _("You can't create a game while a proxy server is active\nDisable the use of a proxy server first!"),
                  this, MsgboxButton::Ok, MsgboxIcon::ExclamationGreen, 1));
            else
            {
                createServerWnd = &WINDOWMANAGER.replaceWindow(std::make_unique<iwDirectIPCreate>(ServerType::Lobby));
            }
        }
        break;
    }
}

void dskLobby::msgEditEnter(const unsigned ctrl_id)
{
    if(ctrl_id == ID_edtChat)
    {
        auto* edit = getCtrl<ctrlEdit>(ID_edtChat);
        LOBBYCLIENT.sendChat(edit->getText());
        edit->setText("");
    }
}

void dskLobby::msgTableRightButton(const unsigned ctrl_id, const std::optional<unsigned>& selection)
{
    if(!selection)
        return;
    auto* table = getCtrl<ctrlTable>(ctrl_id);
    switch(ctrl_id)
    {
        case ID_tblGames: // Server list
        {
            const std::string& item = table->getItemText(*selection, 0);

            if(boost::lexical_cast<unsigned>(item.c_str()) != 0)
            {
                if(serverInfoWnd && serverInfoWnd->getServerId() == boost::lexical_cast<unsigned>(item))
                    return; // Already open -> Nothing to do

                serverInfoWnd = &WINDOWMANAGER.replaceWindow(
                  std::make_unique<iwLobbyServerInfo>(boost::lexical_cast<unsigned>(item)));
                serverInfoWnd->setTitle(table->getItemText(*selection, 1));
            }
        }
        break;
    }
}

void dskLobby::msgTableChooseItem(const unsigned ctrl_id, const unsigned /*selection*/)
{
    if(ctrl_id == ID_tblGames) // Server list
        connectToSelectedGame();
}

void dskLobby::updatePlayerList()
{
    if(LOBBYCLIENT.getPlayerList().empty())
        return;
    LC_PlayerList(LOBBYCLIENT.getPlayerList());
}

void dskLobby::updateServerList()
{
    if(LOBBYCLIENT.getServerList().empty())
        return;
    LC_ServerList(LOBBYCLIENT.getServerList());
}

void dskLobby::msgWindowClosed(IngameWindow& wnd)
{
    if(&wnd == serverInfoWnd)
        serverInfoWnd = nullptr;
    else if(&wnd == createServerWnd)
        createServerWnd = nullptr;
}

bool isServerVersionValid(const LobbyServerInfo& serverInfo)
{
    // The server version is/should be rttr::version::getReadableVersion()
    if(serverInfo.getVersion() == rttr::version::getReadableVersion())
        return true;
    // If we don't have an exact match we allow at least the same revision.
    // The short revision is the part after " - "
    const auto pos = serverInfo.getVersion().rfind(" - ");
    if(pos != std::string::npos)
        return serverInfo.getVersion().substr(pos + 3) == rttr::version::getShortRevision();
    else
    {
        LOG.writeToFile("Can't get server revision from version %1%") % serverInfo.getVersion();
        return false;
    }
}

bool dskLobby::connectToSelectedGame()
{
    const auto* table = getCtrl<ctrlTable>(ID_tblGames);
    const auto& selectedRow = table->getSelection();
    if(!selectedRow)
        return false;
    const auto selectedId = boost::lexical_cast<unsigned>(table->getItemText(*selectedRow, 0));
    const auto serverList = LOBBYCLIENT.getServerList();
    const auto itServer =
      helpers::findIf(serverList, [selectedId](const LobbyServerInfo& server) { return server.getId() == selectedId; });
    if(itServer == serverList.end())
    {
        WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Sorry!"), _("The selected game was not found anymore."), this,
                                                      MsgboxButton::Ok, MsgboxIcon::ExclamationRed, 1));
    } else
    {
        // Preliminary check of the server version. It will be checked thoroughly during the connection process
        if(isServerVersionValid(*itServer))
        {
            auto connect = std::make_unique<iwDirectIPConnect>(ServerType::Lobby);
            connect->connect(itServer->getHost(), itServer->getPort(), false, itServer->hasPassword());
            WINDOWMANAGER.replaceWindow(std::move(connect));
            return true;
        } else
        {
            WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Sorry!"), _("You can't join that game with your version!"),
                                                          this, MsgboxButton::Ok, MsgboxIcon::ExclamationRed, 1));
        }
    }
    return false;
}

/**
 *  Status: Verbindung verloren.
 */
void dskLobby::LC_Status_ConnectionLost()
{
    LC_Status_IncompleteMessage();
}

/**
 *  Status: fehlerhafte Anfrage / kaputte Daten.
 */
void dskLobby::LC_Status_IncompleteMessage()
{
    WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Error"), _("Lost connection to lobby!"), this, MsgboxButton::Ok,
                                                  MsgboxIcon::ExclamationRed, 0));
}

/**
 *  Status: Benutzerdefinierter Fehler
 */
void dskLobby::LC_Status_Error(const std::string& error)
{
    if(createServerWnd)
        createServerWnd->LC_Status_Error(error);
}

/**
 *  Chatnachricht erhalten
 */
void dskLobby::LC_Chat(const std::string& player, const std::string& text)
{
    unsigned playerColor = ctrlChat::calcUniqueColor(player);

    std::string time = s25util::Time::formatTime("(%H:%i:%s)");

    if(player == "LobbyBot")
    {
        std::string self = LOBBYCLIENT.getUser();

        if((text.length() > (self.length() + 3)) && text[0] == ' ')
        {
            if(text.substr(1, self.length()) == self)
            {
                if(text.substr(self.length() + 1, 2) == ": ")
                {
                    WINDOWMANAGER.show(std::make_unique<iwMsgbox>("LobbyBot", text.substr(self.length() + 3), this,
                                                                  MsgboxButton::Ok, MsgboxIcon::ExclamationGreen, 2));
                } else if(text.substr(self.length() + 1, 2) == ", ")
                {
                    getCtrl<ctrlChat>(ID_Chat)->addMessage(time, player, playerColor, text.substr(self.length() + 3),
                                                           COLOR_YELLOW);
                }
            }

            return;
        }
    }

    getCtrl<ctrlChat>(ID_Chat)->addMessage(time, player, playerColor, text, COLOR_YELLOW);
}

void dskLobby::LC_ServerList(const LobbyServerList& servers)
{
    auto* servertable = getCtrl<ctrlTable>(ID_tblGames);
    bool first = servertable->getNumRows() == 0;
    auto* scrollbar = servertable->getCtrl<ctrlScrollBar>(0);
    const unsigned short oldScrollPos = scrollbar->getScrollPos();
    const float oldScrollFraction = scrollbar->getScrollFraction();

    const unsigned selection = servertable->getSelection().value_or(0u);
    int sortColumn = servertable->getSortColumn();
    if(sortColumn == -1)
        sortColumn = 0;
    const auto direction = servertable->getSortDirection();
    servertable->deleteAllItems();

    std::set<unsigned> ids;
    for(const LobbyServerInfo& server : servers)
    {
        if(server.getName().empty())
            continue;

        if(helpers::contains(ids, server.getId()))
        {
            LOG.write("Duplicate ID in serverlist detected: %u\n") % server.getId();
            continue;
        }
        ids.insert(server.getId());
        std::string id = helpers::toString(server.getId());
        std::string name = (server.hasPassword() ? "(pwd) " : "") + server.getName();
        std::string ping = helpers::toString(server.getPing());
        std::string player =
          helpers::toString(server.getCurPlayers()) + "/" + helpers::toString(server.getMaxPlayers());
        servertable->addRow({id, name, server.getMap(), player, server.getVersion(), ping});
    }
    if(first)
        servertable->sortRows(0, TableSortDir::Ascending);
    else
        servertable->sortRows(sortColumn, direction);
    servertable->setSelection(selection);
    const unsigned pageSize = scrollbar->getPageSize();
    const unsigned maxScrollPos = servertable->getNumRows() > pageSize ? servertable->getNumRows() - pageSize : 0u;
    const auto newScrollPos = static_cast<unsigned short>(std::min<unsigned>(oldScrollPos, maxScrollPos));
    scrollbar->setScrollPos(newScrollPos);
    scrollbar->setScrollFraction(newScrollPos < maxScrollPos ? oldScrollFraction : 0.f);
}

void dskLobby::LC_PlayerList(const LobbyPlayerList& players)
{
    auto* playertable = getCtrl<ctrlTable>(ID_tblPlayers);
    bool first = playertable->getNumRows() == 0;
    auto* scrollbar = playertable->getCtrl<ctrlScrollBar>(0);
    const unsigned short oldScrollPos = scrollbar->getScrollPos();
    const float oldScrollFraction = scrollbar->getScrollFraction();

    if((playertable->getNumRows() > 0) && (playertable->getNumRows() < players.size()))
    {
        LOADER.getSoundN("sound", 114)->play(255, false);
    }

    const unsigned selection = playertable->getSelection().value_or(0u);
    int sortColumn = playertable->getSortColumn();
    if(sortColumn == -1)
        sortColumn = 0;
    const auto direction = playertable->getSortDirection();
    playertable->deleteAllItems();

    for(const LobbyPlayerInfo& player : players)
    {
        if(player.getId() != 0xFFFFFFFF)
        {
            std::string name = player.getName();
            if(player.isIngame)
                name += _(" (playing)");
            playertable->addRow({name, player.getVersion()});
        }
    }
    if(first)
        playertable->sortRows(0, TableSortDir::Ascending);
    else
        playertable->sortRows(sortColumn, direction);
    playertable->setSelection(selection);
    const unsigned pageSize = scrollbar->getPageSize();
    const unsigned maxScrollPos = playertable->getNumRows() > pageSize ? playertable->getNumRows() - pageSize : 0u;
    const auto newScrollPos = static_cast<unsigned short>(std::min<unsigned>(oldScrollPos, maxScrollPos));
    scrollbar->setScrollPos(newScrollPos);
    scrollbar->setScrollFraction(newScrollPos < maxScrollPos ? oldScrollFraction : 0.f);
}

void dskLobby::LC_ServerInfo(const LobbyServerInfo&)
{
    if(serverInfoWnd)
        serverInfoWnd->updateServerInfo();
}
