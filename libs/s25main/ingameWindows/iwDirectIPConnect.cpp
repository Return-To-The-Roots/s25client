// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwDirectIPConnect.h"
#include "Loader.h"
#include "RttrLobbyClient.hpp"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "drivers/VideoDriverWrapper.h"
#include "iwConnecting.h"
#include "network/GameClient.h"
#include "ogl/FontStyle.h"
#include "touch/PageConnect.h"
#include "touch/TouchUi.h"
#include "gameData/const_gui_ids.h"
#include "liblobby/LobbyClient.h"
#include "s25util/StringConversion.h"
#include "s25util/colors.h"

namespace {
enum : unsigned
{
    ID_txtIp,
    ID_edtIp,
    ID_txtPort,
    ID_edtPort,
    ID_txtPw,
    ID_edtPw,
    ID_txtIpv6,
    ID_grpIpv6,
    ID_txtStatus,
    ID_btConnect,
    ID_btBack,
};
}

iwDirectIPConnect::iwDirectIPConnect(ServerType serverType)
    : IngameWindow(CGI_DIRECTIPCONNECT, IngameWindow::posLastOrCenter, Extent(300, 285), _("Join Game"),
                   LOADER.getImageN("resource", 41), true),
      serverType_(serverType)
{
    addText(ID_txtIp, DrawPoint(20, 30), _("IP Address of Host:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlEdit* host = addEdit(ID_edtIp, DrawPoint(20, 45), Extent(260, 22), TextureColor::Green2, NormalFont, 0, false,
                             (serverType != ServerType::Direct), true);

    addText(ID_txtPort, DrawPoint(20, 80), _("Server-Port:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlEdit* port = addEdit(ID_edtPort, DrawPoint(20, 95), Extent(260, 22), TextureColor::Green2, NormalFont, 0, false,
                             (serverType != ServerType::Direct), true);

    addText(ID_txtPw, DrawPoint(20, 130), _("Password (if needed):"), COLOR_YELLOW, FontStyle{}, NormalFont);
    addEdit(ID_edtPw, DrawPoint(20, 145), Extent(260, 22), TextureColor::Green2, NormalFont, 0, false, false, true);

    addText(ID_txtIpv6, DrawPoint(20, 185), _("Use IPv6:"), COLOR_YELLOW, FontStyle{}, NormalFont);

    ctrlOptionGroup* ipv6 = addOptionGroup(ID_grpIpv6, GroupSelectType::Check);
    ipv6->addTextButton(0, DrawPoint(120, 180), Extent(75, 22), TextureColor::Green2, _("IPv4"), NormalFont);
    ipv6->addTextButton(1, DrawPoint(205, 180), Extent(75, 22), TextureColor::Green2, _("IPv6"), NormalFont);
    ipv6->setSelection((SETTINGS.server.ipv6 ? 1 : 0));

    addText(ID_txtStatus, DrawPoint(150, 215), "", COLOR_RED, FontStyle::CENTER, NormalFont);
    addTextButton(ID_btConnect, DrawPoint(20, 240), Extent(125, 22), TextureColor::Green2, _("Connect"), NormalFont);
    addTextButton(ID_btBack, DrawPoint(155, 240), Extent(125, 22), TextureColor::Red1, _("Back"), NormalFont);

    host->setFocus();
    if(touch::isTouchDevice())
        host->showScreenKeyboard();
    host->setText(SETTINGS.server.lastIP);
    port->setText(SETTINGS.server.localPort);

    // Touch devices: window or full screen page with fields and buttons for fingers
    const touch::ConnectSpec spec{{{touch::directIpConnectIpTextId, touch::directIpConnectIpEditId, false},
                                   {touch::directIpConnectPortTextId, touch::directIpConnectPortEditId, false},
                                   {touch::directIpConnectPasswordTextId, touch::directIpConnectPasswordEditId, false},
                                   {touch::directIpConnectIpv6TextId, touch::directIpConnectIpv6GroupId, true}},
                                  touch::directIpConnectStatusId,
                                  touch::directIpConnectConnectId,
                                  0,
                                  touch::directIpConnectBackId,
                                  /*backAlwaysShown=*/true};
    touch::setupConnectWindow(*this, spec, /*addBack=*/false);
}

void iwDirectIPConnect::msgEditChange(const unsigned /*ctrl_id*/)
{
    // Reset status
    setStatus("", COLOR_RED);
}

void iwDirectIPConnect::msgEditEnter(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_edtIp:
        {
            auto* portEdt = getCtrl<ctrlEdit>(ID_edtPort);
            portEdt->setFocus(true);
            if(touch::isTouchDevice())
                portEdt->showScreenKeyboard();
        }
        break;
        case ID_edtPort:
        {
            auto* pwEdt = getCtrl<ctrlEdit>(ID_edtPw);
            pwEdt->setFocus(true);
            if(touch::isTouchDevice())
                pwEdt->showScreenKeyboard();
        }
        break;
        case ID_edtPw: getCtrl<ctrlEdit>(ID_btConnect)->setFocus(true); break;
    }
}

void iwDirectIPConnect::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_btConnect:
        {
            auto* edtHost = getCtrl<ctrlEdit>(ID_edtIp);
            auto* edtPort = getCtrl<ctrlEdit>(ID_edtPort);
            auto* edtPw = getCtrl<ctrlEdit>(ID_edtPw);
            std::optional<uint16_t> port = validate::checkPort(edtPort->getText());
            if(!port)
            {
                setStatus(_("Invalid port. The valid port-range is 1 to 65535!"), COLOR_RED);
                edtHost->setFocus(false);
                edtPort->setFocus(true);
                edtPw->setFocus(false);
                break;
            }

            // save settings
            SETTINGS.server.lastIP = edtHost->getText();

            if(!GAMECLIENT.connect(edtHost->getText(), edtPw->getText(), serverType_, *port, false,
                                   SETTINGS.server.ipv6))
            {
                setStatus(_("Connection failed!"), COLOR_RED);
            } else
            {
                setStatus(_("Connecting with Host..."), COLOR_YELLOW);
                getCtrl<ctrlButton>(ID_btConnect)->setEnabled(false);
                std::unique_ptr<ILobbyClient> lobbyClient;
                if(serverType_ == ServerType::Lobby)
                    lobbyClient = std::make_unique<RttrLobbyClient>(LOBBYCLIENT);
                iwConnecting& wnd =
                  WINDOWMANAGER.show(std::make_unique<iwConnecting>(serverType_, std::move(lobbyClient)));
                onErrorConnection_ = wnd.onError.connect([this](ClientError error) {
                    setStatus(clientErrorToStr(error), COLOR_RED);
                    this->getCtrl<ctrlButton>(ID_btConnect)->setEnabled();
                });
            }
        }
        break;
        case ID_btBack: close(); break;
    }
}

void iwDirectIPConnect::msgOptionGroupChange(const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_grpIpv6)
        SETTINGS.server.ipv6 = (selection == 1);
}

void iwDirectIPConnect::setStatus(const std::string& text, unsigned color)
{
    auto* txtStatus = getCtrl<ctrlText>(ID_txtStatus);
    txtStatus->setTextColor(color);
    txtStatus->setText(text);
}

void iwDirectIPConnect::connect(const std::string& hostOrIp, const unsigned short port, const bool isIPv6,
                                const bool hasPwd)
{
    getCtrl<ctrlEdit>(ID_edtIp)->setText(hostOrIp);
    getCtrl<ctrlEdit>(ID_edtPort)->setText(s25util::toStringClassic(port));
    getCtrl<ctrlOptionGroup>(ID_grpIpv6)->setSelection(isIPv6 ? 1 : 0, true);
    auto* btConnect = getCtrl<ctrlButton>(ID_btConnect);
    VIDEODRIVER.setMousePos(btConnect->getDrawPos() + DrawPoint(btConnect->getSize()) / 2);
    if(hasPwd)
    {
        auto* pwEdt = getCtrl<ctrlEdit>(ID_edtPw);
        pwEdt->setFocus(true);
        if(touch::isTouchDevice())
            pwEdt->showScreenKeyboard();
    } else
        msgButtonClick(ID_btConnect);
}
