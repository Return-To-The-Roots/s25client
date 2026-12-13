// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofPigbreeder.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "SoundManager.h"
#include "buildings/nobUsual.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "ogl/glSmartBitmap.h"
#include "world/GameWorld.h"

nofPigbreeder::nofPigbreeder(const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : nofWorkman(Job::PigBreeder, pos, player, workplace)
{}

nofPigbreeder::nofPigbreeder(SerializedGameData& sgd, const unsigned obj_id) : nofWorkman(sgd, obj_id) {}

void nofPigbreeder::DrawWorking(DrawPoint drawPt)
{
    constexpr helpers::EnumArray<DrawPoint, Nation> offsets = {{{10, 2}, {10, 2}, {10, 2}, {10, 2}, {10, 2},
   {},
   {},
   {18, 5}}};
    constexpr helpers::EnumArray<DrawPoint, Nation> walkstart = {{{-6, -6}, {-6, -6}, {-6, -6}, {-6, -6}, {-6, -6},
   {},
   {},
   {-10, -10}}};

    unsigned max_id = 240;
    int now_id = GAMECLIENT.Interpolate(max_id, current_ev);
    const Nation wpNation = workplace->GetNation();
    unsigned plColor = world->GetPlayer(player).color;
    int walksteps = 16;

    if(wpNation == Nation::BroodSwarm)
    {
        const DrawPoint door(-10,-10), gate(-5,5), feeding(18,5);
        if(now_id < 16)
        {
            const auto pt = now_id < 8 ? door + (gate-door)*now_id/8 : gate + (feeding-gate)*(now_id-8)/8;
            LOADER.getBobSprite(wpNation, Job::PigBreeder, now_id < 8 ? Direction::SouthEast : Direction::East, now_id%8)
              .draw(drawPt+pt,COLOR_WHITE,plColor);
            return;
        }
        if(now_id >= 40 && now_id < 56)
        {
            const int t = now_id-40;
            const auto pt = t < 8 ? feeding+(gate-feeding)*t/8 : gate+(door-gate)*(t-8)/8;
            LOADER.getBobSprite(wpNation, Job::PigBreeder, t < 8 ? Direction::West : Direction::NorthWest,t%8)
              .draw(drawPt+pt,COLOR_WHITE,plColor);
            return;
        }
    }

    if(now_id < 16)
    {
        if(now_id < 8)
            LOADER.building_cache[wpNation][BuildingType::PigFarm].door.DrawFull(drawPt);
        // TODO: Use GlobalAnimation?
        DrawPoint walkPos =
          drawPt + walkstart[wpNation] + (offsets[wpNation] - walkstart[wpNation]) * now_id / walksteps;

        LOADER.getBobSprite(wpNation, Job::PigBreeder, Direction::SouthEast, now_id % 8)
          .draw(walkPos, COLOR_WHITE, plColor);
    } else if(now_id < 40)
    {
        LOADER.GetWorkImage(world->GetPlayer(player).nation, "rom_bobs", 148 + (now_id - 16) / 2)
          ->DrawFull(drawPt + offsets[wpNation], COLOR_WHITE, plColor);

        // Evtl Sound abspielen
        if((now_id - 16) == 10)
        {
            world->GetSoundMgr().playNOSound(65, *this, 0);
            was_sounding = true;
        }
    } else if(now_id < 56)
    {
        if(now_id > 46)
            LOADER.building_cache[wpNation][BuildingType::PigFarm].door.DrawFull(drawPt);
        // TODO: Use GlobalAnimation?
        // The Brood feeding station is at the pen, not at the door.
        // Start the return at that station so the worker does not teleport.
        const DrawPoint returnStart =
          IsBroodNation(wpNation) ? offsets[wpNation] : walkstart[wpNation];
        DrawPoint walkPos =
          drawPt + returnStart + (walkstart[wpNation] - offsets[wpNation]) * (now_id - 40) / walksteps;
        LOADER.getBobSprite(wpNation, Job::PigBreeder, Direction::NorthWest, (now_id - 40) % 8)
          .draw(walkPos, COLOR_WHITE, plColor);
    }
}

helpers::OptionalEnum<GoodType> nofPigbreeder::ProduceWare()
{
    return GoodType::Ham;
}

void nofPigbreeder::MakePigSounds()
{
    /// Ist es wieder Zeit fĂĽr einen Schweine-Sound?
    unsigned timeDiffSound = 600 + unsigned(rand() % 200) - workplace->GetProductivity() * 5u;
    if(GetEvMgr().GetCurrentGF() - last_id > timeDiffSound)
    {
        // "Oink"
        world->GetSoundMgr().playNOSound(86, *this, 1);
        last_id = GetEvMgr().GetCurrentGF();
    }
}
