// Copyright (C) 2024 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofVintner.h"
#include "GamePlayer.h"
#include "gameData/BroodBuildingPlacement.h"
#include "Loader.h"
#include "SoundManager.h"
#include "WineLoader.h"
#include "buildings/nobUsual.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "world/GameWorld.h"

using namespace wineaddon;

nofVintner::nofVintner(const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : nofWorkman(Job::Vintner, pos, player, workplace)
{}

nofVintner::nofVintner(SerializedGameData& sgd, const unsigned obj_id) : nofWorkman(sgd, obj_id) {}

void nofVintner::DrawWorking(DrawPoint drawPt)
{
    drawPt += BroodBuildingOffset(workplace->GetNation(), workplace->GetBuildingType());
    constexpr helpers::EnumArray<DrawPoint, Nation> offsets = {{{13, -22}, {19, 6}, {-14, 16}, {4, -20}, {-19, 12},
   {},
   {},
   {-20, 8}}};

    unsigned now_id = GAMECLIENT.Interpolate(136, current_ev);

    if(now_id < 91)
    {
        LOADER.GetWorkImage(world->GetPlayer(player).nation, "wine_bobs", bobIndex[BobTypes::VINTNER_WORK_WINDOW] + (now_id) % 8)
          ->DrawFull(drawPt + offsets[workplace->GetNation()], COLOR_WHITE,
                     world->GetPlayer(workplace->GetPlayer()).color);

        // Play rowing boat sound
        if(now_id % 8 == 3)
        {
            world->GetSoundMgr().playNOSound(81, *this, now_id);
            was_sounding = true;
        }
    }

    last_id = now_id;
}

#ifdef _MSC_VER
#    pragma warning(push)
#    pragma warning(disable : 4646) // function declared with [[noreturn]] has non-void return type
#endif

unsigned short nofVintner::GetCarryID() const
{
    throw std::logic_error("Must not be called. Handled by custom DrawWalkingWithWare");
}

#ifdef _MSC_VER
#    pragma warning(pop)
#endif

void nofVintner::DrawWalkingWithWare(DrawPoint drawPt)
{
    DrawWalking(drawPt, "wine_bobs", bobIndex[BobTypes::VINTNER_CARRYING_WINE_IN_OUT]);
}

helpers::OptionalEnum<GoodType> nofVintner::ProduceWare()
{
    return GoodType::Wine;
}
