// Copyright (C) 2005 - 2025 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwOptionsWindow.h"
#include "Loader.h"
#include "MusicPlayer.h"
#include "PlatformFeatures.h"
#include "RTTR_Version.h"
#include "Settings.h"
#include "SoundManager.h"
#include "WindowManager.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlProgress.h"
#include "drivers/AudioDriverWrapper.h"
#include "iwEndgame.h"
#include "iwMusicPlayer.h"
#include "iwSave.h"
#include "iwSettings.h"
#include "iwSurrender.h"
#include "iwTextfile.h"
#include "ogl/FontStyle.h"
#include "gameData/const_gui_ids.h"

namespace {
enum
{
    ID_imgSoldier,
    ID_txtRttr,
    ID_txtVersion,
    ID_txtCopyright,
    ID_btKeyboardLayout,
    ID_txtKeyboardLayout,
    ID_btReadme,
    ID_txtReadme,
    ID_btLoad,
    ID_txtLoad,
    ID_btSave,
    ID_txtSave,
    ID_btSoundEffects,
    ID_btMusic,
    ID_pgEffectVol,
    ID_pgMusicVol,
    ID_btMusicPlayer,
    ID_btAdvanced,
    ID_btSurrender,
    ID_btEndGame,
    ID_cpBirdSounds
};

/// The advanced settings (window mode, resolution, ...) only exist where there is something to choose
constexpr bool showAdvanced = platform::hasDisplayModes;

using Offset = DrawPoint;
constexpr auto imageButtonSize = Extent(35, 35);
constexpr auto optionSizeSmall = Extent(160, 22);
constexpr auto optionSizeBig = Extent(168, 24);
constexpr auto generalSpacing = 5;
constexpr auto windowSize = Extent(300, showAdvanced ? 525 : 525 - (optionSizeBig.y + generalSpacing));
constexpr auto optionOffset = Offset(65, 6);
constexpr auto textOffset = Offset(50, 24);
constexpr auto centerPosition = windowSize.x / 2;
constexpr auto textSpacing = 17;
constexpr auto leftMargin = 35;
} // namespace

iwOptionsWindow::iwOptionsWindow(SoundManager& soundManager)
    : IngameWindow(CGI_OPTIONSWINDOW, IngameWindow::posLastOrCenter, windowSize, _("Game menu"),
                   LOADER.getImageN("resource", 41)),
      soundManager(soundManager)
{
    DrawPoint curPos = DrawPoint(centerPosition, 10);

    // The soldier on top
    constexpr Offset soldierOffset(0, 26);
    addImage(ID_imgSoldier, curPos + soldierOffset, LOADER.getImageN("io", 30));
    curPos.y += textSpacing + soldierOffset.y;

    addText(ID_txtRttr, curPos, "Return To The Roots", COLOR_YELLOW, FontStyle::CENTER, NormalFont);
    curPos.y += textSpacing;

    addText(ID_txtVersion, curPos, rttr::version::getReadableVersion(), COLOR_YELLOW, FontStyle::CENTER, NormalFont);
    curPos.y += textSpacing;

    addFormattedText(ID_txtCopyright, curPos,
                     "\xC2\xA9"
                     "2005 - %s Settlers Freaks",
                     COLOR_YELLOW, FontStyle::CENTER, NormalFont)
      % rttr::version::getYear();
    curPos.y += textSpacing * 2;
    curPos.x = leftMargin;

    addImageButton(ID_btKeyboardLayout, curPos, imageButtonSize, TextureColor::Green2, LOADER.getImageN("io", 79));
    addText(ID_txtKeyboardLayout, curPos + textOffset, _("Keyboard layout"), COLOR_YELLOW, FontStyle::BOTTOM,
            NormalFont);
    curPos.y += imageButtonSize.y + generalSpacing;

    addImageButton(ID_btReadme, curPos, imageButtonSize, TextureColor::Green2, LOADER.getImageN("io", 79));
    addText(ID_txtReadme, curPos + textOffset, _("Load 'ReadMe' file"), COLOR_YELLOW, FontStyle::BOTTOM, NormalFont);
    curPos.y += imageButtonSize.y + generalSpacing;

    // TODO: Implement
    // addImageButton(ID_btLoad, curPos, imageButtonSize, TextureColor::Green2, LOADER.getImageN("io", 48));
    // addText(ID_txtLoad, curPos + textOffset, _("Load game!"), COLOR_YELLOW, FontStyle::BOTTOM, NormalFont);
    // curPos.y += imageButtonSize.y + generalSpacing;

    curPos.y += 3 + imageButtonSize.y / 2; // TODO: Delete this row, if the Load button is implemented
    addImageButton(ID_btSave, curPos, imageButtonSize, TextureColor::Green2, LOADER.getImageN("io", 47));
    addText(ID_txtSave, curPos + textOffset, _("Save game!"), COLOR_YELLOW, FontStyle::BOTTOM, NormalFont);
    curPos.y += 3 + imageButtonSize.y / 2; // TODO: Delete this row, if the Load button is implemented
    curPos.y += imageButtonSize.y + generalSpacing;

    // Sound on/off + volume
    addImageButton(ID_btSoundEffects, curPos, imageButtonSize, TextureColor::Green2,
                   LOADER.getImageN("io", 114 + !SETTINGS.sound.effectsEnabled)); //-V807
    addProgress(ID_pgEffectVol, curPos + optionOffset, optionSizeSmall, TextureColor::Green2, 139, 138, 100)
      ->setPosition((SETTINGS.sound.effectsVolume * 100) / 255);
    curPos.y += imageButtonSize.y;
    curPos.x += optionOffset.x;

    addCheckBox(ID_cpBirdSounds, curPos, optionSizeSmall, TextureColor::Green2, _("Bird sounds"), NormalFont, false)
      ->setChecked(SETTINGS.sound.birdsEnabled);
    curPos.y += optionSizeSmall.y + generalSpacing * 3;
    curPos.x = leftMargin;

    // Music on/off + volume
    addImageButton(ID_btMusic, curPos, imageButtonSize, TextureColor::Green2,
                   LOADER.getImageN("io", 116 + !SETTINGS.sound.musicEnabled));
    addProgress(ID_pgMusicVol, curPos + optionOffset, optionSizeSmall, TextureColor::Green2, 139, 138, 100)
      ->setPosition((SETTINGS.sound.musicVolume * 100) / 255);
    curPos.y += imageButtonSize.y;
    curPos.x += optionOffset.x;

    addTextButton(ID_btMusicPlayer, curPos, optionSizeSmall, TextureColor::Green2, _("Music player"), NormalFont);
    curPos.y += optionSizeSmall.y + generalSpacing * 3;
    curPos.x = leftMargin;

    // Buttons at the bottom
    curPos.x = centerPosition - optionSizeBig.x / 2;
    if(showAdvanced)
    {
        addTextButton(ID_btAdvanced, curPos, optionSizeBig, TextureColor::Green2, _("Advanced"), NormalFont);
        curPos.y += optionSizeBig.y + generalSpacing;
    }
    addTextButton(ID_btSurrender, curPos, optionSizeBig, TextureColor::Red1, _("Surrender"), NormalFont);
    curPos.y += optionSizeBig.y + generalSpacing;
    addTextButton(ID_btEndGame, curPos, optionSizeBig, TextureColor::Red1, _("End game"), NormalFont);
}

void iwOptionsWindow::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_btEndGame:
            WINDOWMANAGER.toggleWindow(std::make_unique<iwEndgame>());
            close();
            break;
        case ID_btKeyboardLayout:
            WINDOWMANAGER.toggleWindow(std::make_unique<iwTextfile>("keyboardlayout.txt", _("Keyboard layout")));
            break;
        case ID_btReadme: WINDOWMANAGER.toggleWindow(std::make_unique<iwTextfile>("readme.txt", _("Readme!"))); break;
        case ID_btSave: WINDOWMANAGER.toggleWindow(std::make_unique<iwSave>()); break;

        case ID_btSoundEffects:
            SETTINGS.sound.effectsEnabled = !SETTINGS.sound.effectsEnabled; //-V807
            getCtrl<ctrlImageButton>(ID_btSoundEffects)
              ->setImage(LOADER.getTextureN("io", 114 + !SETTINGS.sound.effectsEnabled));

            if(!SETTINGS.sound.effectsEnabled)
                soundManager.stopAll();
            break;

        case ID_btMusic:
            SETTINGS.sound.musicEnabled = !SETTINGS.sound.musicEnabled;
            getCtrl<ctrlImageButton>(ID_btMusic)
              ->setImage(LOADER.getTextureN("io", 116 + !SETTINGS.sound.musicEnabled));
            if(SETTINGS.sound.musicEnabled)
                MUSICPLAYER.play();
            else
                MUSICPLAYER.stop();
            break;
        case ID_btMusicPlayer: WINDOWMANAGER.toggleWindow(std::make_unique<iwMusicPlayer>()); break;
        case ID_btSurrender:
            WINDOWMANAGER.replaceWindow(std::make_unique<iwSurrender>());
            close();
            break;
        case ID_btAdvanced:
            WINDOWMANAGER.replaceWindow(std::make_unique<iwSettings>());
            close();
            break;
    }
}

void iwOptionsWindow::msgProgressChange(const unsigned ctrl_id, const unsigned short position)
{
    switch(ctrl_id)
    {
        case ID_pgEffectVol:
            SETTINGS.sound.effectsVolume = static_cast<uint8_t>((position * 255) / 100);
            AUDIODRIVER.setMasterEffectVolume(SETTINGS.sound.effectsVolume);
            break;
        case ID_pgMusicVol:
            SETTINGS.sound.musicVolume = static_cast<uint8_t>((position * 255) / 100);
            AUDIODRIVER.setMusicVolume(SETTINGS.sound.musicVolume);
            break;
    }
}

void iwOptionsWindow::msgCheckboxChange(const unsigned ctrl_id, const bool checked)
{
    RTTR_Assert(ctrl_id == ID_cpBirdSounds);
    SETTINGS.sound.birdsEnabled = checked;
}
