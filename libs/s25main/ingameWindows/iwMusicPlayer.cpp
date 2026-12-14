// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwMusicPlayer.h"
#include "ListDir.h"
#include "Loader.h"
#include "MusicPlayer.h"
#include "RTTR_Assert.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlList.h"
#include "controls/ctrlTextDeepening.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "helpers/Range.h"
#include "helpers/toString.h"
#include "iwMsgbox.h"
#include "touch/TouchUi.h"
#include "gameData/const_gui_ids.h"
#include "s25util/Log.h"
#include "s25util/StringConversion.h"
#include "s25util/colors.h"
#include <boost/filesystem.hpp>
#include <boost/lexical_cast.hpp>

namespace {
enum
{
    ID_lstSongs,
    ID_txtPlaylist,
    ID_cbPlaylist,
    ID_btAddPlaylist,
    ID_btRemovePlaylist,
    ID_btAddTrack,
    ID_btAddTrackDir,
    ID_btRemoveTrack,
    ID_btUp,
    ID_btDown,
    ID_txtRepeat,
    ID_btIncRepeat,
    ID_btDecRepeat,
    ID_btRandom,
    ID_btSave,

    ID_edtName,
    ID_btOk,
    ID_btAbort,

    ID_wndAddTrack,
    ID_wndAddPlaylist,
    ID_wndAddTrackDir
};

/// Positions and sizes of the controls of the music player in the (classic) coordinates of the window. On touch
/// devices the buttons are large enough for fingers: below the list in portrait, beside it in landscape.
struct MusicPlayerLayout
{
    Extent windowSize;
    DrawPoint listPos, playlistTextPos, playlistComboPos, addPlaylistPos, removePlaylistPos;
    Extent listSize, comboSize, playlistButtonSize;
    DrawPoint addTrackPos, addTrackDirPos, removeTrackPos, upPos, downPos, repeatTextPos, decRepeatPos, incRepeatPos,
      randomPos, savePos;
    Extent addTrackSize, addTrackDirSize, removeTrackSize, upSize, downSize, repeatTextSize, repeatButtonSize,
      randomSize, saveSize;
};

MusicPlayerLayout GetMusicPlayerLayout()
{
    MusicPlayerLayout l;
    const Extent screen = touch::isTouchDevice() ? VIDEODRIVER.getRenderSize() : Extent(0, 0);
    if(!touch::isTouchDevice())
    {
        const unsigned short buttonDistance = 10;
        l.windowSize = Extent(440, 330);
        l.listPos = DrawPoint(20, 30);
        l.listSize = Extent(330, 200);
        l.playlistTextPos = DrawPoint(20, 240);
        l.playlistComboPos = DrawPoint(20, 260);
        l.comboSize = Extent(330, 22);
        l.playlistButtonSize = Extent((330 - buttonDistance) / 2, 22);
        l.addPlaylistPos = DrawPoint(20, 288);
        l.removePlaylistPos = l.addPlaylistPos + DrawPoint(l.playlistButtonSize.x + buttonDistance, 0);
        l.addTrackPos = DrawPoint(360, 30);
        l.addTrackSize = Extent(30, 40);
        l.addTrackDirPos = DrawPoint(390, 30);
        l.addTrackDirSize = Extent(30, 40);
        l.removeTrackPos = DrawPoint(370, 80);
        l.removeTrackSize = Extent(40, 40);
        l.upPos = DrawPoint(370, 130);
        l.upSize = Extent(40, 15);
        l.downPos = DrawPoint(370, 145);
        l.downSize = Extent(40, 15);
        l.repeatTextPos = DrawPoint(370, 170);
        l.repeatTextSize = Extent(40, 20);
        l.decRepeatPos = DrawPoint(370, 190);
        l.incRepeatPos = DrawPoint(390, 190);
        l.repeatButtonSize = Extent(20, 20);
        l.randomPos = DrawPoint(370, 220);
        l.randomSize = Extent(40, 40);
        l.savePos = DrawPoint(370, 270);
        l.saveSize = Extent(40, 40);
        return l;
    }

    // Touch: every button is at least 44 units high, the units are enlarged with the window (at least 0.75 times)
    const unsigned height = 44;
    const unsigned gap = 6;
    // The title bar is part of the classic window area, so the controls start below it
    const int top = 30;
    const bool landscape = screen.x > screen.y;
    if(landscape)
    {
        // Left the list, the playlist and its buttons. Right the buttons for the tracks, three in a row.
        l.windowSize = Extent(530, top + 276);
        l.listPos = DrawPoint(10, top);
        l.listSize = Extent(300, 150);
        l.playlistTextPos = DrawPoint(10, top + 156);
        l.playlistComboPos = DrawPoint(10, top + 172);
        l.comboSize = Extent(300, height);
        l.playlistButtonSize = Extent((300 - gap) / 2, height);
        l.addPlaylistPos = DrawPoint(10, top + 172 + height + gap);
        l.removePlaylistPos = l.addPlaylistPos + DrawPoint(l.playlistButtonSize.x + gap, 0);
        const unsigned width = 62;
        const int x0 = 322;
        const auto col = [&](const int i) { return x0 + i * static_cast<int>(width + gap); };
        const auto row = [&](const int i) { return top + i * static_cast<int>(height + gap); };
        l.addTrackPos = DrawPoint(col(0), row(0));
        l.addTrackDirPos = DrawPoint(col(1), row(0));
        l.removeTrackPos = DrawPoint(col(2), row(0));
        l.upPos = DrawPoint(col(0), row(1));
        l.downPos = DrawPoint(col(1), row(1));
        l.randomPos = DrawPoint(col(2), row(1));
        l.decRepeatPos = DrawPoint(col(0), row(2));
        l.repeatTextPos = DrawPoint(col(1), row(2));
        l.incRepeatPos = DrawPoint(col(2), row(2));
        l.savePos = DrawPoint(col(0), row(3));
        l.addTrackSize = l.addTrackDirSize = l.removeTrackSize = l.upSize = l.downSize = l.randomSize =
          l.repeatTextSize = l.repeatButtonSize = Extent(width, height);
        l.saveSize = Extent(3 * width + 2 * gap, height);
        return l;
    }

    // Portrait: the list above, below it the playlist and rows of buttons
    l.windowSize = Extent(300, top + 420);
    l.listPos = DrawPoint(10, top);
    l.listSize = Extent(280, 190);
    l.playlistTextPos = DrawPoint(10, top + 196);
    l.playlistComboPos = DrawPoint(10, top + 212);
    l.comboSize = Extent(280, height);
    l.playlistButtonSize = Extent((280 - gap) / 2, height);
    l.addPlaylistPos = DrawPoint(10, top + 212 + height + gap);
    l.removePlaylistPos = l.addPlaylistPos + DrawPoint(l.playlistButtonSize.x + gap, 0);
    // Five equal buttons for the tracks, then the repeats and the playback order
    const unsigned width5 = (280 - 4 * gap) / 5;
    const auto col5 = [&](const int i) { return 10 + i * static_cast<int>(width5 + gap); };
    const int trackRowY = top + 212 + 2 * (height + gap) + 4;
    l.addTrackPos = DrawPoint(col5(0), trackRowY);
    l.addTrackDirPos = DrawPoint(col5(1), trackRowY);
    l.removeTrackPos = DrawPoint(col5(2), trackRowY);
    l.upPos = DrawPoint(col5(3), trackRowY);
    l.downPos = DrawPoint(col5(4), trackRowY);
    l.addTrackSize = l.addTrackDirSize = l.removeTrackSize = l.upSize = l.downSize = Extent(width5, height);
    const int repeatRowY = trackRowY + height + gap;
    l.decRepeatPos = DrawPoint(col5(0), repeatRowY);
    l.repeatTextPos = DrawPoint(col5(1), repeatRowY);
    l.repeatTextSize = Extent(width5, height);
    l.incRepeatPos = DrawPoint(col5(2), repeatRowY);
    l.repeatButtonSize = Extent(width5, height);
    l.randomPos = DrawPoint(col5(3), repeatRowY);
    l.randomSize = Extent(width5, height);
    l.savePos = DrawPoint(col5(4), repeatRowY);
    l.saveSize = Extent(width5, height);
    return l;
}
} // namespace

iwMusicPlayer::InputWindow::InputWindow(iwMusicPlayer& playerWnd, const unsigned win_id, const std::string& title)
    : IngameWindow(CGI_INPUTWINDOW, IngameWindow::posCenter, Extent(300, 100), title, LOADER.getImageN("resource", 41),
                   true),
      win_id(win_id), playerWnd_(playerWnd)
{
    auto* nameEdit =
      addEdit(ID_edtName, DrawPoint(20, 30), Extent(getSize().x - 40, 22), TextureColor::Green2, NormalFont);
    nameEdit->setFocus();
    if(touch::isTouchDevice())
        nameEdit->showScreenKeyboard();
    addTextButton(ID_btOk, DrawPoint(20, 60), Extent(100, 22), TextureColor::Green1, _("OK"), NormalFont);
    addTextButton(ID_btAbort, DrawPoint(130, 60), Extent(100, 22), TextureColor::Red1, _("Abort"), NormalFont);
}

void iwMusicPlayer::InputWindow::msgButtonClick(const unsigned ctrl_id)
{
    if(ctrl_id == ID_btOk)
        playerWnd_.msgInput(win_id, getCtrl<ctrlEdit>(ID_edtName)->getText());

    close();
}

void iwMusicPlayer::InputWindow::msgEditEnter(const unsigned /*ctrl_id*/)
{
    msgButtonClick(ID_btOk);
}

namespace {
/// Puts the controls of the music player to the places of the layout (classic coordinates of the window)
void applyMusicPlayerLayout(Window& wnd, const MusicPlayerLayout& l)
{
    const auto place = [&wnd](const unsigned id, const DrawPoint& pos, const Extent& size) {
        if(auto* ctrl = wnd.getCtrl<Window>(id))
        {
            ctrl->setPos(pos);
            ctrl->resize(size);
        }
    };
    place(ID_lstSongs, l.listPos, l.listSize);
    wnd.getCtrl<Window>(ID_txtPlaylist)->setPos(l.playlistTextPos);
    place(ID_cbPlaylist, l.playlistComboPos, l.comboSize);
    place(ID_btAddPlaylist, l.addPlaylistPos, l.playlistButtonSize);
    place(ID_btRemovePlaylist, l.removePlaylistPos, l.playlistButtonSize);
    place(ID_btAddTrack, l.addTrackPos, l.addTrackSize);
    place(ID_btAddTrackDir, l.addTrackDirPos, l.addTrackDirSize);
    place(ID_btRemoveTrack, l.removeTrackPos, l.removeTrackSize);
    place(ID_btUp, l.upPos, l.upSize);
    place(ID_btDown, l.downPos, l.downSize);
    place(ID_txtRepeat, l.repeatTextPos, l.repeatTextSize);
    place(ID_btDecRepeat, l.decRepeatPos, l.repeatButtonSize);
    place(ID_btIncRepeat, l.incRepeatPos, l.repeatButtonSize);
    place(ID_btRandom, l.randomPos, l.randomSize);
    place(ID_btSave, l.savePos, l.saveSize);
}
} // namespace

void iwMusicPlayer::msgScreenResize(const ScreenResizeEvent& sr)
{
    IngameWindow::msgScreenResize(sr);
    if(!touch::isTouchDevice())
        return;
    // The other orientation needs another arrangement: with the one for portrait the buttons would get tiny in
    // landscape, where the window has to be low. The skin is made again for the classic layout of the new one.
    const MusicPlayerLayout layout = GetMusicPlayerLayout();
    if(layout.windowSize == layoutSize_)
        return;
    layoutSize_ = layout.windowSize;
    touch::restartSkin(*this, layout.windowSize);
    if(!touch::isSkinPending(*this))
        return;
    applyMusicPlayerLayout(*this, layout);
    touch::applySkin(*this);
}

iwMusicPlayer::iwMusicPlayer()
    : IngameWindow(CGI_MUSICPLAYER, IngameWindow::posLastOrCenter, GetMusicPlayerLayout().windowSize, _("Music player"),
                   LOADER.getImageN("resource", 41)),
      changed(false), layoutSize_(GetMusicPlayerLayout().windowSize)
{
    const MusicPlayerLayout l = GetMusicPlayerLayout();
    // On touch devices one tap on a song plays it, there is no double click
    addList(ID_lstSongs, l.listPos, l.listSize, TextureColor::Green1, NormalFont)
      ->setChooseOnTap(touch::isTouchDevice());
    addText(ID_txtPlaylist, l.playlistTextPos, _("Playlist:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    addComboBox(ID_cbPlaylist, l.playlistComboPos, l.comboSize, TextureColor::Green1, NormalFont, 200);

    // Playlist buttons
    addTextButton(ID_btAddPlaylist, l.addPlaylistPos, l.playlistButtonSize, TextureColor::Green2, _("Add"), NormalFont);
    addTextButton(ID_btRemovePlaylist, l.removePlaylistPos, l.playlistButtonSize, TextureColor::Green2, _("Remove"),
                  NormalFont);

    // Track buttons
    addImageButton(ID_btAddTrack, l.addTrackPos, l.addTrackSize, TextureColor::Grey, LOADER.getImageN("io", 138),
                   _("Add track"));
    addImageButton(ID_btAddTrackDir, l.addTrackDirPos, l.addTrackDirSize, TextureColor::Grey,
                   LOADER.getImageN("io_new", 2), _("Add directory of tracks"));
    addImageButton(ID_btRemoveTrack, l.removeTrackPos, l.removeTrackSize, TextureColor::Red1,
                   LOADER.getImageN("io", 220), _("Remove track"));
    addImageButton(ID_btUp, l.upPos, l.upSize, TextureColor::Grey, LOADER.getImageN("io", 33), _("Upwards"));
    addImageButton(ID_btDown, l.downPos, l.downSize, TextureColor::Grey, LOADER.getImageN("io", 34), _("Downwards"));
    addTextDeepening(ID_txtRepeat, l.repeatTextPos, l.repeatTextSize, TextureColor::Grey, "1", NormalFont,
                     COLOR_YELLOW);
    addImageButton(ID_btDecRepeat, l.decRepeatPos, l.repeatButtonSize, TextureColor::Red1, LOADER.getImageN("io", 139),
                   _("Less repeats"));
    addImageButton(ID_btIncRepeat, l.incRepeatPos, l.repeatButtonSize, TextureColor::Grey, LOADER.getImageN("io", 138),
                   _("More repeats"));
    addImageButton(ID_btRandom, l.randomPos, l.randomSize, TextureColor::Grey, LOADER.getImageN("io", 107),
                   _("Playback in this order"));
    addImageButton(ID_btSave, l.savePos, l.saveSize, TextureColor::Grey, LOADER.getImageN("io", 37),
                   _("Save playlist"));

    // Fill values for current playlist
    updateFromPlaylist(MUSICPLAYER.getPlaylist());
    updatePlaylistCombo(SETTINGS.sound.playlist);
    auto* cbPlayList = getCtrl<ctrlComboBox>(ID_cbPlaylist);
    if(!cbPlayList->getSelection() && cbPlayList->getNumItems() > 0u)
    {
        cbPlayList->setSelection(0u);
        msgComboSelectItem(ID_cbPlaylist, 0u);
    }
}

static bool isReadonlyPlaylist(const std::string& name)
{
    // RTTR-Playlists shall not be changed/removed
    return name == boost::filesystem::path(s25::files::defaultPlaylist).stem();
}

void iwMusicPlayer::close()
{
    IngameWindow::close();

    if(saveCurrentPlaylist())
    {
        const auto& selection = getCtrl<ctrlComboBox>(ID_cbPlaylist)->getSelection();
        if(selection)
        {
            SETTINGS.sound.playlist =
              getFullPlaylistPath(getCtrl<ctrlComboBox>(ID_cbPlaylist)->getText(*selection)).string();
        }
    }

    // Update the player if anything has changed
    if(changed)
    {
        MUSICPLAYER.setPlaylist(makePlaylist());
        MUSICPLAYER.play();
        changed = false;
    }
}

void iwMusicPlayer::msgComboSelectItem(const unsigned ctrl_id, const unsigned selection)
{
    RTTR_Assert(ctrl_id == ID_cbPlaylist);
    Playlist pl;
    const std::string playlistName = getCtrl<ctrlComboBox>(ID_cbPlaylist)->getText(selection);
    if(pl.load(LOG, getFullPlaylistPath(playlistName)))
    {
        updateFromPlaylist(pl);
        changed = true;
    } else
    {
        WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Error"), _("The specified file couldn't be loaded!"), this,
                                                      MsgboxButton::Ok, MsgboxIcon::ExclamationRed));
    }
    updateSaveChangeButtonsState();
}

void iwMusicPlayer::msgListChooseItem(const unsigned /*ctrl_id*/, const unsigned selection)
{
    // (Re)create playlist with selected song as start song set in musicplayer
    Playlist pl = makePlaylist();
    pl.setStartSong(selection);
    MUSICPLAYER.setPlaylist(std::move(pl));
    MUSICPLAYER.play();

    // No changes anymore
    changed = false;
}

boost::filesystem::path iwMusicPlayer::getFullPlaylistPath(const std::string& name)
{
    const boost::filesystem::path folder =
      RTTRCONFIG.expandPath(isReadonlyPlaylist(name) ? s25::folders::music : s25::folders::playlists);
    return folder / (name + ".pll");
}

bool iwMusicPlayer::saveCurrentPlaylist()
{
    const auto playlistName = getCtrl<ctrlComboBox>(ID_cbPlaylist)->getSelectedText();
    if(!playlistName)
        return false;

    const Playlist pl = makePlaylist();

    const auto fullPlaylistPath = getFullPlaylistPath(*playlistName);

    if(isReadonlyPlaylist(*playlistName))
        return false;

    return pl.saveAs(fullPlaylistPath);
}

void iwMusicPlayer::updateFromPlaylist(const Playlist& playlist)
{
    auto* lstSongs = getCtrl<ctrlList>(ID_lstSongs);
    lstSongs->deleteAllItems();

    for(const auto& song : playlist.getSongs())
        lstSongs->addItem(song);

    const auto& currentSong = playlist.getCurrentSong();
    if(!currentSong.empty())
    {
        for(const auto i : helpers::range<unsigned>(lstSongs->getNumLines()))
        {
            if(currentSong == lstSongs->getItemText(i))
            {
                lstSongs->setSelection(i);
                break;
            }
        }
    }

    setRepeats(playlist.getNumRepeats());
    setRandomPlayback(playlist.isRandomized());
}

void iwMusicPlayer::updateSaveChangeButtonsState()
{
    const auto playlistName = getCtrl<ctrlComboBox>(ID_cbPlaylist)->getSelectedText();
    const bool isReadOnly = !playlistName || isReadonlyPlaylist(*playlistName);
    for(const auto id : {ID_btRemovePlaylist, ID_btSave})
        getCtrl<ctrlButton>(id)->setEnabled(!isReadOnly);
}

Playlist iwMusicPlayer::makePlaylist()
{
    const auto* lstSongs = getCtrl<ctrlList>(ID_lstSongs);
    std::vector<std::string> songs;
    for(const auto i : helpers::range<unsigned>(lstSongs->getNumLines()))
        songs.push_back(lstSongs->getItemText(i));

    return Playlist(std::move(songs), getRepeats(), getRandomPlayback());
}

void iwMusicPlayer::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_btAddPlaylist:
            WINDOWMANAGER.show(std::make_unique<InputWindow>(*this, ID_wndAddPlaylist, _("Specify the playlist name")));
            break;
        case ID_btRemovePlaylist:
        {
            const auto& playlistName = getCtrl<ctrlComboBox>(ID_cbPlaylist)->getSelectedText();
            if(playlistName)
            {
                // RTTR-playlists must not be deleted
                if(isReadonlyPlaylist(*playlistName))
                {
                    WINDOWMANAGER.show(
                      std::make_unique<iwMsgbox>(_("Error"), _("You are not allowed to delete the standard playlist!"),
                                                 this, MsgboxButton::Ok, MsgboxIcon::ExclamationRed));
                    return;
                }

                boost::system::error_code ec;
                boost::filesystem::remove(getFullPlaylistPath(*playlistName), ec);
                SETTINGS.sound.playlist = RTTRCONFIG.expandPath(s25::files::defaultPlaylist).string();
                updatePlaylistCombo(SETTINGS.sound.playlist);
            }
        }
        break;
        case ID_btAddTrack:
            WINDOWMANAGER.toggleWindow(std::make_unique<InputWindow>(*this, ID_wndAddTrack, _("Add track")));
            changed = true;
            break;
        case ID_btAddTrackDir:
            WINDOWMANAGER.toggleWindow(
              std::make_unique<InputWindow>(*this, ID_wndAddTrackDir, _("Add directory of tracks")));
            changed = true;
            break;
        case ID_btRemoveTrack:
        {
            const auto& selection = getCtrl<ctrlList>(ID_lstSongs)->getSelection();

            if(selection)
            {
                getCtrl<ctrlList>(ID_lstSongs)->remove(*selection);
                changed = true;
            }
        }
        break;
        case ID_btUp:
        {
            const auto& selection = getCtrl<ctrlList>(ID_lstSongs)->getSelection();

            if(selection && *selection > 0u)
                getCtrl<ctrlList>(ID_lstSongs)->swap(*selection - 1u, *selection);
        }
        break;
        case ID_btDown:
        {
            const auto& selection = getCtrl<ctrlList>(ID_lstSongs)->getSelection();

            if(selection && *selection < getCtrl<ctrlList>(ID_lstSongs)->getNumLines() - 1u)
                getCtrl<ctrlList>(ID_lstSongs)->swap(*selection + 1u, *selection);
        }
        break;
        case ID_btDecRepeat:
        {
            unsigned repeats = getRepeats();
            if(repeats > 0u)
            {
                --repeats;
                setRepeats(repeats);
                changed = true;
            }
        }
        break;
        case ID_btIncRepeat:
            setRepeats(getRepeats() + 1);
            changed = true;
            break;
        case ID_btRandom:
            setRandomPlayback(!getRandomPlayback());
            changed = true;
            break;
        case ID_btSave:
            if(saveCurrentPlaylist())
            {
                WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Ok"), _("The playlist was saved!"), nullptr,
                                                              MsgboxButton::Ok, MsgboxIcon::ExclamationGreen));
            } else
            {
                WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Error"), _("The specified file couldn't be saved!"),
                                                              nullptr, MsgboxButton::Ok, MsgboxIcon::ExclamationRed));
            }
            break;
    }
}

void iwMusicPlayer::msgInput(const unsigned win_id, const std::string& msg)
{
    switch(win_id)
    {
        case ID_wndAddTrack:
        {
            bool valid = false;
            if(boost::filesystem::exists(msg))
                valid = true;
            else
            {
                // Could be an original The settlers song ("sNN")?
                if(msg.length() == 3 && msg[0] == 's')
                {
                    if(s25util::fromStringClassicDef(msg.substr(1), 999u) <= 14u)
                        valid = true;
                }
            }

            if(valid)
            {
                getCtrl<ctrlList>(ID_lstSongs)->addItem(msg);
                changed = true;
            } else
                WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Error"), _("The specified file couldn't be opened!"),
                                                              this, MsgboxButton::Ok, MsgboxIcon::ExclamationRed));
        }
        break;
        case ID_wndAddPlaylist:
        {
            // Playlist name must start with a letter
            const auto isLetter = [](const char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
            const boost::filesystem::path fullPlaylistPath = getFullPlaylistPath(msg);
            if(!msg.empty() && isLetter(msg.front()) && Playlist().saveAs(fullPlaylistPath))
            {
                updatePlaylistCombo(fullPlaylistPath.string());
                changed = true;
            } else
            {
                WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Error"), _("The specified file couldn't be saved!"),
                                                              this, MsgboxButton::Ok, MsgboxIcon::ExclamationRed));
            }
        }
        break;
        case ID_wndAddTrackDir:
        {
            std::vector<boost::filesystem::path> oggFiles = listDir(msg, "ogg");

            for(const auto& oggFile : oggFiles)
                getCtrl<ctrlList>(ID_lstSongs)->addItem(oggFile.string());

            changed = true;
        }
        break;
    }
}

unsigned iwMusicPlayer::getRepeats() const
{
    return boost::lexical_cast<unsigned>(getCtrl<ctrlTextDeepening>(ID_txtRepeat)->getText());
}

void iwMusicPlayer::setRepeats(unsigned repeats)
{
    getCtrl<ctrlTextDeepening>(ID_txtRepeat)->setText(helpers::toString(repeats));
}

bool iwMusicPlayer::getRandomPlayback() const
{
    return getCtrl<ctrlImageButton>(ID_btRandom)->getImage() != LOADER.getTextureN("io", 107);
}

void iwMusicPlayer::setRandomPlayback(const bool random_playback)
{
    getCtrl<ctrlImageButton>(ID_btRandom)
      ->setImage(random_playback ? LOADER.getTextureN("io", 225) : LOADER.getTextureN("io", 107));
    getCtrl<ctrlImageButton>(ID_btRandom)
      ->setTooltip(random_playback ? _("Playback in this order") : _("Random playback"));
}

void iwMusicPlayer::updatePlaylistCombo(const std::string& highlight_entry)
{
    auto* cbPlaylist = getCtrl<ctrlComboBox>(ID_cbPlaylist);
    cbPlaylist->deleteAllItems();

    std::vector<boost::filesystem::path> playlists = listDir(RTTRCONFIG.expandPath(s25::folders::playlists), "pll");
    playlists.insert(playlists.begin(), RTTRCONFIG.expandPath(s25::files::defaultPlaylist));
    const auto currentPath = RTTRCONFIG.expandPath(highlight_entry);

    unsigned i = 0;
    for(const auto& playlistPath : playlists)
    {
        // Reduce to pure filename
        cbPlaylist->addItem(playlistPath.stem().string());
        if(playlistPath == currentPath)
            cbPlaylist->setSelection(i);
        ++i;
    }
    updateSaveChangeButtonsState();
}
