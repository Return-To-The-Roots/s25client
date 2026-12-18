// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GameManager.h"
#include "GlobalVars.h"
#include "Loader.h"
#include "PlatformFeatures.h"
#include "RTTR_Assert.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "WindowManager.h"
#include "desktops/dskLobby.h"
#include "desktops/dskMainMenu.h"
#include "desktops/dskSplash.h"
#include "driver/VideoInterface.h"
#include "drivers/AudioDriverWrapper.h"
#include "drivers/VideoDriverWrapper.h"
#include "files.h"
#include "network/GameClient.h"
#include "network/GameServer.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "liblobby/LobbyClient.h"
#include "libsiedler2/Archiv.h"
#include "s25util/Log.h"
#include "s25util/error.h"
#include <boost/pointer_cast.hpp>
#include <chrono>
#include <thread>

GameManager::GameManager(Log& log, Settings& settings, VideoDriverWrapper& videoDriver, AudioDriverWrapper& audioDriver,
                         WindowManager& windowManager)
    : log_(log), settings_(settings), videoDriver_(videoDriver), audioDriver_(audioDriver),
      windowManager_(windowManager)
{
    resetAverageGFPS();
}

/**
 *  Spiel starten
 */
bool GameManager::start()
{
    // Einstellungen laden
    settings_.load();

    /// Videotreiber laden
    if(!videoDriver_.loadDriver(settings_.driver.video))
    {
        s25util::error(_("Video driver couldn't be loaded!"));
        return false;
    }

    // Fenster erstellen
    const auto screenSize = (settings_.video.displayMode == DisplayMode::Fullscreen) ? settings_.video.fullscreenSize :
                                                                                       settings_.video.windowedSize;
    if(!videoDriver_.createScreen(screenSize, settings_.video.displayMode))
        return false;
    videoDriver_.setTargetFramerate(settings_.video.framerate);
    videoDriver_.setMouseWarping(settings_.global.smartCursor);
    videoDriver_.setGuiScalePercent(settings_.video.guiScale);

    /// Audiodriver laden
    if(!audioDriver_.loadDriver(settings_.driver.audio))
    {
        s25util::warning(_("Audio driver couldn't be loaded!"));
        // return false;
    }

    /// Lautstärken gleich mit setzen
    audioDriver_.setMasterEffectVolume(settings_.sound.effectsVolume); //-V807
    audioDriver_.setMusicVolume(settings_.sound.musicVolume);

    // Treibereinstellungen abspeichern
    settings_.save();

    log_.write(_("\nStarting the game\n"));
    return showSplashscreen();
}

/**
 *  Spiel beenden.
 */
void GameManager::stop()
{
    GAMECLIENT.stop();
    GAMESERVER.stop();
    LOBBYCLIENT.stop();
    // Global Einstellungen speichern
    settings_.save();

    // Fenster beenden
    videoDriver_.destroyScreen();
}

/**
 *  Hauptschleife.
 */
bool GameManager::run()
{
    // Nachrichtenschleife
    if(!videoDriver_.run())
        GLOBALVARS.notdone = false;

    LOBBYCLIENT.run();

    // Get this before the run so we know if we are currently skipping
    const unsigned targetSkipGF = GAMECLIENT.skiptogf;
    // With a dynamic display link, execute multiple due GFs per rendered frame so game speed stays independent of FPS
    constexpr unsigned maxCatchUpSteps = 5;
    unsigned simSteps = 0;
    do
    {
        GAMECLIENT.run();
        GAMESERVER.run();
        ++simSteps;
    } while(videoDriver_.hasDynamicFramerate() && simSteps < maxCatchUpSteps && !targetSkipGF
            && GAMECLIENT.hasPendingGameFrame());

    if(targetSkipGF)
    {
        // if we skip drawing write a comment every 5k gf
        unsigned currentTime = videoDriver_.getTickCount();
        const unsigned curGF = GAMECLIENT.getGFNumber();
        if(targetSkipGF > curGF)
        {
            if(curGF % 5000 == 0)
            {
                if(lastSkipReport)
                {
                    // Elapsed time in ms
                    const auto timeDiff = static_cast<double>(currentTime - lastSkipReport->time);
                    const unsigned numGFPassed = curGF - lastSkipReport->gf;
                    log_.write(_("jumping to gf %i, now at gf %i, time for last 5k gf: %.3f s, avg gf time %.3f ms \n"))
                      % targetSkipGF % curGF % (timeDiff / 1000) % (timeDiff / numGFPassed);
                } else
                    log_.write(_("jumping to gf %i, now at gf %i \n")) % targetSkipGF % curGF;
                lastSkipReport = SkipReport{currentTime, curGF};
            } else if(!lastSkipReport)
                lastSkipReport = SkipReport{currentTime, curGF};
        } else
        {
            // Jump just completed
            RTTR_Assert(!GAMECLIENT.skiptogf);
            if(lastSkipReport)
            {
                const auto timeDiff = static_cast<double>(currentTime - lastSkipReport->time);
                const unsigned numGFPassed = curGF - lastSkipReport->gf;
                log_.write(_("jump to gf %i complete, time for last %i gf: %.3f s, avg gf time %.3f ms \n"))
                  % targetSkipGF % numGFPassed % (timeDiff / 1000) % (timeDiff / numGFPassed);
                lastSkipReport.reset();
            } else
            {
                log_.write(_("jump to gf %1% complete\n")) % targetSkipGF;
            }
        }
    } else if(videoDriver_.isRenderingSuspended())
    {
        // Not allowed to draw (e.g. app in the background): Keep the game and network running without using all CPU
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    } else
    {
        videoDriver_.clearScreen();
        windowManager_.draw();
        videoDriver_.swapBuffers();
    }
    gfCounter_.update();

    // Fenstermanager aufräumen
    if(!GLOBALVARS.notdone)
        windowManager_.cleanUp();

    return GLOBALVARS.notdone;
}

bool GameManager::showSplashscreen()
{
    if(!platform::showsSplashScreen)
    {
        if(!dskSplash::loadGameFiles())
            return false;
        windowManager_.switchTo(std::make_unique<dskMainMenu>());
        return true;
    }

    libsiedler2::Archiv arSplash;
    if(!LOADER.load(arSplash, RTTRCONFIG.expandPath(s25::files::splash)))
        return false;
    auto image = boost::dynamic_pointer_cast<glArchivItem_Bitmap>(arSplash.release(0));
    if(!image)
    {
        s25util::error(_("Splash screen couldn't be loaded!"));
        return false;
    }
    windowManager_.switchTo(std::make_unique<dskSplash>(std::move(image)));
    return true;
}

/**
 *  zeigt das Hauptmenü.
 */
bool GameManager::showMenu()
{
    GAMECLIENT.stop();
    GAMESERVER.stop();

    if(LOBBYCLIENT.isLoggedIn())
        // Lobby zeigen
        windowManager_.switchTo(std::make_unique<dskLobby>());
    else
        // Hauptmenü zeigen
        windowManager_.switchTo(std::make_unique<dskMainMenu>());

    return true;
}

void GameManager::resetAverageGFPS()
{
    gfCounter_ = FrameCounter(FrameCounter::clock::duration::max()); // Never update
}

static GameManager* globalGameManager = nullptr;

GameManager& getGlobalGameManager()
{
    return *globalGameManager;
}
void setGlobalGameManager(GameManager* gameManager)
{
    globalGameManager = gameManager;
}
