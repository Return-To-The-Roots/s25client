// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "nofShipWright.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "SerializedGameData.h"
#include "SoundManager.h"
#include "buildings/nobShipYard.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "random/Random.h"
#include "world/GameWorld.h"
#include "nodeObjs/noShipBuildingSite.h"
#include "gameTypes/Direction.h"
#include "gameData/JobConsts.h"
#include "s25util/colors.h"

nofShipWright::nofShipWright(const MapPoint pos, const unsigned char player, nobUsual* workplace)
    : nofWorkman(Job::Shipwright, pos, player, workplace), curShipBuildPos(MapPoint::Invalid())
{
    RTTR_Assert(!workplace || dynamic_cast<nobShipYard*>(workplace));
}

const unsigned SHIPWRIGHT_RADIUS = 8;
const unsigned SHIPWRIGHT_WALKING_DISTANCE = 15;
/// Arbeitszeit des Schiffsbauers beim Bauen von groĂźen Schiffen
const unsigned WORKING_TIME_SHIPS = 70;

namespace {
struct IsNotReserved
{
    const World& world;
    IsNotReserved(const World& world) : world(world) {}

    bool operator()(const MapPoint& pt) const { return !world.GetNode(pt).reserved; }
};
} // namespace

void nofShipWright::HandleDerivedEvent(const unsigned /*id*/)
{
    switch(state)
    {
        case State::Waiting1:
        {
            // Herausfinden, was der Schiffsbauer als nĂ¤chstes bauen soll
            if(static_cast<nobShipYard*>(workplace)->GetMode() == nobShipYard::Mode::Boats)
                // in Handwerksmanier Boote herstellen
                nofWorkman::HandleStateWaiting1();
            else
            {
                // Wege mĂĽssen immer von der Flagge aus berechnet werden
                MapPoint flagPos = world->GetNeighbour(pos, Direction::SouthEast);
                const std::vector<MapPoint> possiblePts =
                  world->GetMatchingPointsInRadius(flagPos, SHIPWRIGHT_RADIUS, IsNotReserved(*world));

                // VerfĂĽgbare Punkte, die geeignete PlĂ¤tze darstellen wĂĽrden
                std::vector<MapPoint> available_points;

                // Besitze ich noch ein Schiff, was gebaut werden muss?
                for(const auto& pt : possiblePts)
                {
                    noBase* obj = world->GetNode(pt).obj;

                    if(!obj)
                        continue;

                    // Our ship
                    if(obj->GetGOT() == GO_Type::Shipbuildingsite
                       && static_cast<noShipBuildingSite*>(obj)->GetPlayer() == player)
                    {
                        if(world->FindHumanPath(flagPos, pt, SHIPWRIGHT_WALKING_DISTANCE))
                            available_points.push_back(pt);
                    }
                }

                // Kein Schiff im Bau gefunden? Dann PlĂ¤tzchen fĂĽr ein neues Schiff suchen
                if(available_points.empty())
                {
                    for(const auto& pt : possiblePts)
                    {
                        // Dieser Punkt geeignet?
                        if(IsPointGood(pt) && world->FindHumanPath(flagPos, pt, SHIPWRIGHT_WALKING_DISTANCE))
                            available_points.push_back(pt);
                    }
                }

                // Punkte gefunden?
                if(!available_points.empty())
                {
                    // Einen Punkt zufĂ¤llig auswĂ¤hlen und dorthin laufen
                    curShipBuildPos = RANDOM_ELEMENT(available_points);
                    StartWalkingToShip();
                } else
                {
                    // Nichts zu arbeiten gefunden
                    workplace->StartNotWorking();
                    // Weiter warten, vielleicht gibts ja spĂ¤ter wieder mal was
                    current_ev = GetEvMgr().AddEvent(this, JOB_CONSTS[job_].wait1_length, 1);
                }
            }
        }
        break;
        case State::Work:
        {
            // Sind wir an unserem Arbeitsplatz (dem GebĂ¤ude), wenn wir die Arbeit beendet haben, bauen wir nur Boote,
            // ansonsten sind wir an unserem Schiff und bauen groĂźe Schiffe
            if(workplace->GetPos() == pos)
                // Boote bauen
                nofWorkman::HandleStateWork();
            else
            {
                // fertig mit Arbeiten --> dann mĂĽssen die "Folgen des Arbeitens" ausgefĂĽhrt werden
                WorkFinished();
                // Objekt wieder freigeben
                world->SetReserved(pos, false);
                // Wieder nach Hause gehen
                StartWalkingHome();

                // Evtl. Sounds lĂ¶schen
                if(was_sounding)
                {
                    world->GetSoundMgr().stopSounds(*this);
                    was_sounding = false;
                }
            }
        }
        break;
        case State::Waiting2:
        {
            // Hier ist die Sache klar, dieser State kann nur bei Handwerkern vorkommen
            nofWorkman::HandleStateWaiting2();
        }
        break;
        default: break;
    }
}

nofShipWright::nofShipWright(SerializedGameData& sgd, const unsigned obj_id)
    : nofWorkman(sgd, obj_id), curShipBuildPos(sgd.PopMapPoint())
{}

void nofShipWright::Serialize(SerializedGameData& sgd) const
{
    nofWorkman::Serialize(sgd);

    helpers::pushPoint(sgd, curShipBuildPos);
}

/// Startet das Laufen zu der Arbeitsstelle, dem Schiff
void nofShipWright::StartWalkingToShip()
{
    state = State::WalkToWorkpoint;
    // Wir arbeiten jetzt
    workplace->is_working = true;
    // Waren verbrauchen
    workplace->ConsumeWares();
    // Punkt fĂĽr uns reservieren
    world->SetReserved(curShipBuildPos, true);
    // Anfangen zu laufen (erstmal aus dem Haus raus!)
    StartWalking(Direction::SouthEast);

    workplace->StopNotWorking();
}

/// Ist ein bestimmter Punkt auf der Karte fĂĽr den Schiffsbau geeignet
/// poc: differene to original game: points at a sea which cant have a harbor are invalid (original as long as there is
/// 1 harborpoint at any sea on the map any sea is valid)
bool nofShipWright::IsPointGood(const MapPoint pt) const
{
    // Auf Wegen nicht bauen
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        if(world->GetPointRoad(pt, dir) != PointRoad::None)
            return false;
    }

    return (world->IsPlayerTerritory(pt) && world->IsCoastalPointToSeaWithHarbor(pt)
            && (world->GetNO(pt)->GetType() == NodalObjectType::Environment
                || world->GetNO(pt)->GetType() == NodalObjectType::Nothing));
}

void nofShipWright::WalkToWorkpoint()
{
    // Sind wir am Ziel angekommen?
    if(pos == curShipBuildPos)
    {
        // Anfangen zu arbeiten
        state = State::Work;
        current_ev = GetEvMgr().AddEvent(this, WORKING_TIME_SHIPS, 1);
        return;
    }
    const auto dir = world->FindHumanPath(pos, curShipBuildPos, 20);
    // Weg suchen und gucken ob der Punkt noch in Ordnung ist
    if(!dir || (!IsPointGood(curShipBuildPos) && world->GetGOT(curShipBuildPos) != GO_Type::Shipbuildingsite))
    {
        // Punkt freigeben
        world->SetReserved(curShipBuildPos, false);
        // Kein Weg fĂĽhrt mehr zum Ziel oder Punkt ist nich mehr in Ordnung --> wieder nach Hause gehen
        StartWalkingHome();
    } else
    {
        // All good, let's start walking there
        StartWalking(*dir);
    }
}

void nofShipWright::StartWalkingHome()
{
    state = State::WalkingHome;
    // Fahne vor dem GebĂ¤ude anpeilen
    curShipBuildPos = world->GetNeighbour(workplace->GetPos(), Direction::SouthEast);

    // Zu Laufen anfangen
    WalkHome();
}

void nofShipWright::WalkHome()
{
    // Sind wir zu Hause angekommen? (genauer an der Flagge !!)
    if(pos == curShipBuildPos)
    {
        // Weiteres ĂĽbernimmt nofBuildingWorker
        WorkingReady();
        return;
    }
    const auto dir = world->FindHumanPath(pos, curShipBuildPos, SHIPWRIGHT_WALKING_DISTANCE);
    // Weg suchen und ob wir ĂĽberhaupt noch nach Hause kommen
    if(dir)
    {
        // All good, let's start walking there
        StartWalking(*dir);
    } else
    {
        // Kein Weg fĂĽhrt mehr nach Hause--> Rumirren
        AbrogateWorkplace();
        StartWandering();
        Wander();
    }
}

void nofShipWright::WorkAborted()
{
    // Platz freigeben, falls man gerade arbeitet
    if((state == State::Work && workplace->GetPos() != pos)
       || state == State::WalkToWorkpoint) //&& static_cast<nobShipYard*>(workplace)->GetMode() == nobShipYard::SHIPS)
        world->SetReserved(curShipBuildPos, false);
}

/// Der Schiffsbauer hat einen Bauschritt bewĂ¤ltigt und geht wieder zurĂĽck zum Haus
void nofShipWright::WorkFinished()
{
    // Befindet sich an dieser Stelle schon ein Schiff oder mĂĽssen wir es erst noch hinsetzen?
    if(world->GetGOT(pos) != GO_Type::Shipbuildingsite)
    {
        // Ggf Zierobjekte lĂ¶schen
        auto* obj = world->GetSpecObj<noBase>(pos);
        if(obj)
        {
            if(obj->GetType() != NodalObjectType::Environment)
                // Mittlerweile wurde anderes Objekt hierhin gesetzt --> kĂ¶nnen kein Schiff mehr bauen
                return;

            world->DestroyNO(pos);
        }

        // Baustelle setzen
        world->SetNO(pos, new noShipBuildingSite(pos, player));
        // BauplĂ¤tze drumrum neu berechnen
        world->RecalcBQAroundPointBig(pos);
    }

    // Schiff weiterbauen
    world->GetSpecObj<noShipBuildingSite>(pos)->MakeBuildStep();
}

void nofShipWright::WalkedDerived()
{
    switch(state)
    {
        case State::WalkToWorkpoint: WalkToWorkpoint(); break;
        case State::WalkingHome: WalkHome(); break;
        default: break;
    }
}

const std::array<unsigned, 42> ANIMATION = {299, 300, 301, 302, 299, 300, 301, 302, 299, 300, 301, 302, 303, 303,
                                            304, 304, 305, 305, 306, 306, 307, 307, 299, 300, 301, 302, 299, 300,
                                            301, 302, 308, 309, 310, 311, 312, 313, 308, 309, 310, 311, 312, 313};

void nofShipWright::DrawWorking(DrawPoint drawPt)
{
    // Nicht mich zeichnen wenn ich im Haus arbeite
    if(this->pos == workplace->GetPos())
        return;

    switch(state)
    {
        default: break;
        case State::Work:
        {
            unsigned id = GAMECLIENT.Interpolate(42, current_ev);
            unsigned graphics_id = ANIMATION[id];
            LOADER.GetWorkImage(world->GetPlayer(player).nation, "rom_bobs", graphics_id)
              ->DrawFull(drawPt, COLOR_WHITE, world->GetPlayer(player).color);

            // Steh-Hammer-Sound
            if(graphics_id == 300)
            {
                world->GetSoundMgr().playNOSound(78, *this, id, 160 - rand() % 60);
                was_sounding = true;
            } else if(graphics_id == 303 || graphics_id == 307)
            {
                world->GetSoundMgr().playNOSound(72, *this, id - id % 2, 160 - rand() % 60);
                was_sounding = true;
            }
        }
        break;
    }
}

/// Zeichnen der Figur in sonstigen Arbeitslagen
void nofShipWright::DrawOtherStates(DrawPoint drawPt)
{
    switch(state)
    {
        case State::WalkToWorkpoint:
        {
            // Schiffsbauer mit Brett zeichnen
            DrawWalking(drawPt, (IsBroodNation(world->GetPlayer(player).nation) ? LOADER.GetBob(ResourceId("bro_jobs")) : LOADER.GetBob("jobs")), 92, false);
        }
        break;
        default: return;
    }
}
