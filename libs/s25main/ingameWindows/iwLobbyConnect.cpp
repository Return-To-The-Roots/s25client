// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwLobbyConnect.h"
#include "Loader.h"
#include "RTTR_Version.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "desktops/dskLobby.h"
#include "drivers/VideoDriverWrapper.h"
#include "iwMsgbox.h"
#include "ogl/FontStyle.h"
#include "touch/PageConnect.h"
#include "touch/TouchLobbyAutoFill.h"
#include "touch/TouchUi.h"
#include "gameData/const_gui_ids.h"
#include "liblobby/LobbyClient.h"
#include "s25util/StringConversion.h"
#include "s25util/md5.hpp"
#include <algorithm>

namespace {
enum
{
    ID_txtUser,
    ID_edtUser,
    ID_txtPw,
    ID_edtPw,
    ID_txtSavePw,
    ID_optSavePw,
    ID_txtProtocol,
    ID_optProtocol,
    ID_btConnect,
    ID_btRegister,
    ID_txtStatus
};
constexpr auto md5HashLen = 32;
bool isStoredPasswordHash(const std::string& pw)
{
    return pw.size() == md5HashLen + 4 && pw.substr(0, 4) == "md5:";
}
bool isStoredPasswordHash(const std::string& storedPw, const std::string& pwToCheck)
{
    return isStoredPasswordHash(storedPw) && pwToCheck.size() == md5HashLen && storedPw.substr(4) == pwToCheck;
}
} // namespace

iwLobbyConnect::iwLobbyConnect()
    : IngameWindow(CGI_LOBBYCONNECT, IngameWindow::posLastOrCenter, Extent(500, 260), _("Connecting to Lobby"),
                   LOADER.getImageN("resource", 41))
{
    DrawPoint curLblPos(20, 40);
    constexpr Extent edtSize(220, 22);
    constexpr auto ctrlStartPos = 260;
    constexpr Extent btSize(edtSize.x / 2 - 5, edtSize.y);
    constexpr auto secCtrlStartPos = ctrlStartPos + btSize.x + 10;

    addText(ID_txtUser, curLblPos, _("Username:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlEdit* user =
      addEdit(ID_edtUser, DrawPoint(ctrlStartPos, curLblPos.y), edtSize, TextureColor::Green2, NormalFont, 30);
    user->setText(SETTINGS.lobby.name); //-V807
    curLblPos.y += 30;

    addText(ID_txtPw, curLblPos, _("Password:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlEdit* pass =
      addEdit(ID_edtPw, DrawPoint(ctrlStartPos, curLblPos.y), edtSize, TextureColor::Green2, NormalFont, 0, true);
    pass->setText(isStoredPasswordHash(SETTINGS.lobby.password) ? SETTINGS.lobby.password.substr(4) :
                                                                  SETTINGS.lobby.password);
    if(touch::isTouchDevice())
    {
        const bool nativeAutoFill = touch::hasNativeLobbyAutoFill();
        user->setExternalKeyboardManaged(nativeAutoFill);
        pass->setExternalKeyboardManaged(nativeAutoFill);
        if(user->getText().empty())
        {
            user->setFocus(true);
            pass->setFocus(false);
            user->showScreenKeyboard();
            lastSyncedFocus_ = touch::LobbyAutoFillFocus::User;
            ++focusSerial_;
        } else if(pass->getText().empty())
        {
            user->setFocus(false);
            pass->setFocus(true);
            pass->showScreenKeyboard();
            lastSyncedFocus_ = touch::LobbyAutoFillFocus::Password;
            ++focusSerial_;
        } else
        {
            user->setFocus(false);
            pass->setFocus(false);
            lastSyncedFocus_ = touch::LobbyAutoFillFocus::None;
        }
    } else
    {
        user->setFocus();
    }
    curLblPos.y += 30;

    addText(ID_txtSavePw, curLblPos, _("Save Password?"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlOptionGroup* savepassword = addOptionGroup(ID_optSavePw, GroupSelectType::Check);
    savepassword->addTextButton(0, DrawPoint(ctrlStartPos, curLblPos.y), btSize, TextureColor::Green2, _("No"),
                                NormalFont);
    savepassword->addTextButton(1, DrawPoint(secCtrlStartPos, curLblPos.y), btSize, TextureColor::Green2, _("Yes"),
                                NormalFont);
    savepassword->setSelection((SETTINGS.lobby.savePassword ? 1 : 0));
    curLblPos.y += 30;

    addText(ID_txtProtocol, curLblPos, _("Use IPv6:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    ctrlOptionGroup* ipv6 = addOptionGroup(ID_optProtocol, GroupSelectType::Check);
    ipv6->addTextButton(0, DrawPoint(ctrlStartPos, curLblPos.y), btSize, TextureColor::Green2, _("IPv4"), NormalFont);
    ipv6->addTextButton(1, DrawPoint(secCtrlStartPos, curLblPos.y), btSize, TextureColor::Green2, _("IPv6"),
                        NormalFont);
    ipv6->setSelection((SETTINGS.server.ipv6 ? 1 : 0));

    auto curYPos = curLblPos.y + 35;
    addText(ID_txtStatus, DrawPoint(getSize().x / 2, curYPos), "", COLOR_RED, FontStyle::CENTER, NormalFont);

    curYPos += 25;
    addTextButton(ID_btConnect, DrawPoint(curLblPos.x, curYPos), edtSize, TextureColor::Red1, _("Connect"), NormalFont);
    addTextButton(ID_btRegister, DrawPoint(ctrlStartPos, curYPos), edtSize, TextureColor::Green2, _("Register"),
                  NormalFont);

    LOBBYCLIENT.setProgramVersion(rttr::version::getReadableVersion());
    LOBBYCLIENT.addListener(this);

    // Touch devices: window or full screen page with fields and buttons for fingers
    const touch::ConnectSpec spec{{{touch::lobbyUserTextId, touch::lobbyUserEditId, false},
                                   {touch::lobbyPasswordTextId, touch::lobbyPasswordEditId, false},
                                   {touch::lobbySavePasswordTextId, touch::lobbySavePasswordGroupId, true},
                                   {touch::lobbyProtocolTextId, touch::lobbyProtocolGroupId, true}},
                                  touch::lobbyStatusTextId,
                                  touch::lobbyConnectButtonId,
                                  touch::lobbyRegisterButtonId,
                                  touch::connectBackId};
    touch::setupConnectWindow(*this, spec, /*addBack=*/true);
}

iwLobbyConnect::~iwLobbyConnect()
{
    touch::clearLobbyAutoFill(this);
    try
    {
        LOBBYCLIENT.removeListener(this);
        if(!LOBBYCLIENT.isLoggedIn())
            LOBBYCLIENT.stop();
    } catch(...)
    {
        // Ignored
    }
}

void iwLobbyConnect::drawContent()
{
    IngameWindow::drawContent();
    if(!touch::hasNativeLobbyAutoFill())
        return;

    auto* user = getCtrl<ctrlEdit>(ID_edtUser);
    auto* pass = getCtrl<ctrlEdit>(ID_edtPw);
    if(!user || !pass)
        return;

    const touch::LobbyAutoFillFocus curFocus =
      user->hasFocus() ? touch::LobbyAutoFillFocus::User :
                         (pass->hasFocus() ? touch::LobbyAutoFillFocus::Password : touch::LobbyAutoFillFocus::None);
    if(curFocus != lastSyncedFocus_)
    {
        lastSyncedFocus_ = curFocus;
        ++focusSerial_;
    }

    const Rect clipRect = getDrawRect();
    auto clampToIw = [&clipRect](const Rect& r) -> touch::LobbyAutoFillRect {
        const int left = std::max(r.left, clipRect.left);
        const int top = std::max(r.top, clipRect.top);
        const int right = std::min(r.right, clipRect.right);
        const int bottom = std::min(r.bottom, clipRect.bottom);
        return (right > left && bottom > top) ? touch::LobbyAutoFillRect{left, top, right, bottom} :
                                                touch::LobbyAutoFillRect{};
    };

    const Extent renderSz = VIDEODRIVER.getRenderSize();
    touch::LobbyAutoFillState state;
    state.owner = this;
    state.visible = isActive() && !isMinimized() && WINDOWMANAGER.getTopMostWindow() == this;
    state.userRect = clampToIw(user->getDrawRect());
    state.passRect = clampToIw(pass->getDrawRect());
    state.renderSize = {renderSz.x, renderSz.y};
    state.userText = user->getText();
    state.passText = pass->getText();
    state.focus = curFocus;
    state.focusSerial = focusSerial_;
    state.onUserChanged = [this](const std::string& text) {
        if(auto* edt = this->getCtrl<ctrlEdit>(ID_edtUser))
        {
            edt->setText(text);
            msgEditChange(ID_edtUser);
        }
    };
    state.onPassChanged = [this](const std::string& text) {
        if(auto* edt = this->getCtrl<ctrlEdit>(ID_edtPw))
        {
            edt->setText(text);
            msgEditChange(ID_edtPw);
        }
    };
    state.onFocusChanged = [this](const touch::LobbyAutoFillFocus focus) {
        auto* u = this->getCtrl<ctrlEdit>(ID_edtUser);
        auto* p = this->getCtrl<ctrlEdit>(ID_edtPw);
        if(!u || !p)
            return;
        lastSyncedFocus_ = focus;
        u->setFocus(focus == touch::LobbyAutoFillFocus::User);
        p->setFocus(focus == touch::LobbyAutoFillFocus::Password);
    };
    state.onReturnPressed = [this](const touch::LobbyAutoFillFocus focus) {
        if(focus == touch::LobbyAutoFillFocus::User)
            msgEditEnter(ID_edtUser);
        else if(focus == touch::LobbyAutoFillFocus::Password)
            msgEditEnter(ID_edtPw);
    };
    touch::updateLobbyAutoFill(state);
}

/// Get entered data and save to settings
void iwLobbyConnect::readFromEditAndSaveLobbyData(std::string& user, std::string& pass)
{
    user = getCtrl<ctrlEdit>(ID_edtUser)->getText();
    const std::string rawPass = getCtrl<ctrlEdit>(ID_edtPw)->getText();
    pass = rawPass;

    // Potential false positive: User uses new password which is equal to the hash of the old one.
    // HIGHLY unlikely, so ignore
    if(!isStoredPasswordHash(SETTINGS.lobby.password, pass))
        pass = s25util::md5(pass).toString();

    // Save name and password if requested (do not persist hash of an empty field)
    SETTINGS.lobby.name = user; //-V807
    if(SETTINGS.lobby.savePassword && (!touch::isTouchDevice() || !rawPass.empty()))
        SETTINGS.lobby.password = "md5:" + pass;
    else
        SETTINGS.lobby.password.clear();
    SETTINGS.save();
}

void iwLobbyConnect::msgEditChange(const unsigned ctrl_id)
{
    if(ctrl_id == ID_edtUser)
        SETTINGS.lobby.name = getCtrl<ctrlEdit>(ID_edtUser)->getText();
    // Reset status text
    setText("", COLOR_RED, true);
}

void iwLobbyConnect::msgEditEnter(const unsigned ctrl_id)
{
    auto* user = getCtrl<ctrlEdit>(ID_edtUser);
    auto* pass = getCtrl<ctrlEdit>(ID_edtPw);
    switch(ctrl_id)
    {
        case ID_edtUser:
            user->setFocus(false);
            pass->setFocus(true);
            if(touch::isTouchDevice())
                pass->showScreenKeyboard();
            lastSyncedFocus_ = touch::LobbyAutoFillFocus::Password;
            ++focusSerial_;
            break;
        case ID_edtPw: msgButtonClick(ID_btConnect); break;
    }
}

void iwLobbyConnect::msgButtonClick(const unsigned ctrl_id)
{
    if(touch::handleConnectButton(*this, ctrl_id))
        return;
    switch(ctrl_id)
    {
        case ID_btConnect:
        {
            getCtrl<ctrlEdit>(ID_edtUser)->setFocus(false);
            getCtrl<ctrlEdit>(ID_edtPw)->setFocus(false);
            lastSyncedFocus_ = touch::LobbyAutoFillFocus::None;
            ++focusSerial_;

            // Update text and disable button
            setText(_("Connecting with Host..."), COLOR_RED, false);

            std::string user, pass;
            readFromEditAndSaveLobbyData(user, pass);

            if(!LOBBYCLIENT.login(LOADER.getTextN("client", 0),
                                  s25util::fromStringClassic<unsigned>(LOADER.getTextN("client", 1)), user, pass,
                                  SETTINGS.server.ipv6))
            {
                setText(_("Connection failed!"), COLOR_RED, true);
                break;
            }
        }
        break;
        case ID_btRegister:
            WINDOWMANAGER.show(std::make_unique<iwMsgbox>(
              _("Error"),
              _("To register, you have to create a valid board account at http://forum.siedler25.org at the moment.\n"),
              this, MsgboxButton::Ok, MsgboxIcon::ExclamationRed, 0));
            break;
    }
}

void iwLobbyConnect::msgOptionGroupChange(const unsigned ctrl_id, const unsigned selection)
{
    switch(ctrl_id)
    {
        case ID_optSavePw:
        {
            SETTINGS.lobby.savePassword = (selection == 1);
            if(SETTINGS.lobby.savePassword)
            {
                std::string user, pass;
                readFromEditAndSaveLobbyData(user, pass);
            } else
            {
                SETTINGS.lobby.name = getCtrl<ctrlEdit>(ID_edtUser)->getText();
                SETTINGS.save();
            }
            break;
        }
        case ID_optProtocol: // IPv6 yes/no
            SETTINGS.server.ipv6 = (selection == 1);
            SETTINGS.save();
            break;
    }
}

bool iwLobbyConnect::msgKeyDown(const KeyEvent& ev)
{
    if(ev.kt != KeyType::Tab)
        return false;
    auto* user = getCtrl<ctrlEdit>(ID_edtUser);
    auto* pass = getCtrl<ctrlEdit>(ID_edtPw);
    if(user->hasFocus())
    {
        user->setFocus(false);
        pass->setFocus();
        if(touch::isTouchDevice())
            pass->showScreenKeyboard();
        lastSyncedFocus_ = touch::LobbyAutoFillFocus::Password;
        ++focusSerial_;
    } else if(pass->hasFocus())
    {
        pass->setFocus(false);
        user->setFocus();
        if(touch::isTouchDevice())
            user->showScreenKeyboard();
        lastSyncedFocus_ = touch::LobbyAutoFillFocus::User;
        ++focusSerial_;
    } else
        return false;
    return true;
}

/// Set status text with given color and enables/disables buttons
void iwLobbyConnect::setText(const std::string& text, unsigned color, bool button)
{
    auto* t = getCtrl<ctrlText>(ID_txtStatus);
    t->setTextColor(color);
    t->setText(text);

    getCtrl<ctrlButton>(ID_btConnect)->setEnabled(button);
    getCtrl<ctrlButton>(ID_btRegister)->setEnabled(button);
}

void iwLobbyConnect::LC_LoggedIn(const std::string& /*email*/)
{
    getCtrl<ctrlButton>(ID_btRegister)->setEnabled(false);

    WINDOWMANAGER.switchTo(std::make_unique<dskLobby>());
}

void iwLobbyConnect::LC_Status_Waiting()
{
    setText(_("Waiting for Reply..."), COLOR_YELLOW, false);
}

/// User defined error (e.g. connection reset)
void iwLobbyConnect::LC_Status_Error(const std::string& error)
{
    setText(error, COLOR_RED, true);
}
