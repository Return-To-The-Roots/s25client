// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"

class IChatCmdListener
{
public:
    virtual void onChatCommand(const std::string& cmd) = 0;
};

class iwChat : public IngameWindow
{
public:
    /// Button to send the text (touch screens)
    static constexpr unsigned ID_btSend = 2;

    iwChat(Window* parent);

private:
    void msgPaintBefore() override;
    void msgButtonClick(unsigned ctrl_id) override;
    void msgOptionGroupChange(unsigned ctrl_id, unsigned selection) override;
    void msgEditEnter(unsigned ctrl_id) override;
    /// Send the entered text and close the window (which also hides the on-screen keyboard)
    void sendAndClose();
};
