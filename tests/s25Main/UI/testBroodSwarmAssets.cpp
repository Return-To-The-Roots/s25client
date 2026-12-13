// Copyright (C) 2026 Settlers Freaks
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Loader.h"
#include "figures/BroodCatapultAnimation.h"
#include "figures/BroodMillAnimation.h"
#include "gameData/PortraitConsts.h"
#include "WorkerWorkRanges.h"
#include "Settings.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/BuildingProperties.h"
#include "addons/const_addons.h"
#include "helpers/EnumRange.h"
#include "ogl/glArchivItem_Bob.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "rttr/test/ConfigOverride.hpp"
#include "uiHelper/uiHelpers.hpp"
#include <boost/filesystem.hpp>
#include <boost/test/unit_test.hpp>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <array>
#include "libsiedler2/PixelBufferBGRA.h"

// Opt-in because original Settlers II graphics cannot be included in the test repository.
BOOST_AUTO_TEST_CASE(BroodSwarmRuntimeAssets)
{
    const char* rootValue = std::getenv("RTTR_BROOD_TEST_ROOT");
    if(!rootValue)
    {
        BOOST_TEST_MESSAGE("Skipped real asset test: set RTTR_BROOD_TEST_ROOT to a staged installation.");
        return;
    }
    const boost::filesystem::path root(rootValue);
    const std::vector<Nation> nations(PLAYABLE_NATIONS.begin(), PLAYABLE_NATIONS.end());
    rttr::test::ConfigOverride gamePath("GAME", root);
    rttr::test::ConfigOverride rttrPath("RTTR", root / "RTTR");
    uiHelper::initGUITests();
    // Real GUI archives must not leak into later mock-renderer window tests.
    // Their fixtures intentionally retain the global loader between cases.
    struct RestoreGuiArchives
    {
        std::array<ResourceId, 3> ids{ResourceId("resource"), ResourceId("io"), ResourceId("io_new")};
        std::array<libsiedler2::Archiv, 3> archives;
        RestoreGuiArchives()
        {
            for(unsigned i = 0; i < ids.size(); ++i) archives[i] = LOADER.GetArchive(ids[i]);
        }
        ~RestoreGuiArchives()
        {
            for(unsigned i = 0; i < ids.size(); ++i) LOADER.GetArchive(ids[i]) = std::move(archives[i]);
        }
    } restoreGui;
    struct RestoreTextureSetting
    {
        bool old = SETTINGS.video.sharedTextures;
        ~RestoreTextureSetting() { SETTINGS.video.sharedTextures = old; }
    } restore;
    SETTINGS.video.sharedTextures = false;
    LOADER.initResourceFolders();
    std::cerr << "Brood resources: loading startup files\n" << std::flush;
    BOOST_REQUIRE(LOADER.LoadFilesAtStart());
    std::cerr << "Brood resources: startup loaded\n" << std::flush;
    BOOST_REQUIRE_EQUAL(Portraits.size(), 16u);
    for(unsigned i = 13; i < Portraits.size(); ++i)
    {
        const auto& portrait = Portraits[i];
        auto* bmp = LOADER.GetImageN(portrait.resourceId, portrait.resourceIndex);
        BOOST_REQUIRE(bmp);
        BOOST_TEST(bmp->getWidth() == 34u);
        BOOST_TEST(bmp->getHeight() == 47u);
    }
    std::array<std::array<std::string, 6>, 2> catapultWithoutAddon;
    for(const bool addons : {false, true})
    for(const bool winter : {false, true})
    {
        BOOST_TEST_CONTEXT("winter=" << winter << " addons=" << addons)
        {
            std::cerr << "Brood resources: winter=" << winter << " addons=" << addons << '\n' << std::flush;
            BOOST_REQUIRE(LOADER.LoadFilesAtGame(winter ? "<RTTR_GAME>/DATA/MAP_2_Z.LST" :
                                                         "<RTTR_GAME>/DATA/MAP_0_Z.LST",
                                                winter, nations,
                                                addons ? std::vector<AddonId>{AddonId::WINE, AddonId::LEATHER, AddonId::CHARBURNER, AddonId::CATAPULT_GRAPHICS} : std::vector<AddonId>{}));
            // The optional nation-specific catapult layer must not restore the inherited
            // Roman facade beneath the Brood mechanism. Check pixels AND registration.
            for(unsigned part = 0; part < 6; ++part)
            {
                auto* image = part == 5 ? LOADER.GetNationIcon(Nation::BroodSwarm, BuildingType::Catapult)
                                       : LOADER.GetNationImage(Nation::BroodSwarm, 330 + part);
                BOOST_REQUIRE(image);
                glSmartBitmap sprite;
                sprite.add(image);
                const auto size = sprite.GetSize();
                libsiedler2::PixelBufferBGRA pixels(size.x * 2, size.y);
                sprite.drawTo(pixels);
                std::string fingerprint = std::to_string(image->getNx()) + "," + std::to_string(image->getNy())
                    + "," + std::to_string(size.x) + "," + std::to_string(size.y) + ":";
                for(unsigned y = 0; y < size.y; ++y)
                    for(unsigned x = 0; x < size.x * 2; ++x)
                    {
                        const auto pixel = pixels.get(x, y);
                        fingerprint += char(pixel.getRed());
                        fingerprint += char(pixel.getGreen());
                        fingerprint += char(pixel.getBlue());
                        fingerprint += char(pixel.getAlpha());
                    }
                if(addons)
                    BOOST_TEST(fingerprint == catapultWithoutAddon[winter][part]);
                else
                    catapultWithoutAddon[winter][part] = std::move(fingerprint);
            }
            for(unsigned frame = 0; frame < broodMill::frames; ++frame)
            {
                auto* rotor = LOADER.GetNationImage(Nation::BroodSwarm, broodMill::firstImage + frame*2);
                BOOST_REQUIRE(rotor);
                BOOST_TEST(rotor->getWidth() == 56u);
                BOOST_TEST(rotor->getHeight() == 56u);
                BOOST_TEST(rotor->getNx() == 50);
                BOOST_TEST(rotor->getNy() == 60);
                BOOST_REQUIRE(LOADER.GetNationImage(Nation::BroodSwarm, broodMill::firstImage + frame*2 + 1));
            }
            // Every path is loaded through the same private resource route as gameplay.
            // Optional output includes actual map projectile registration and addon facade.
            const char* motionDump = std::getenv("RTTR_BROOD_MOTION_DUMP");
            // The stock stone is a player/pseudo bitmap, not a normal map bitmap.
            auto* projectileImage = LOADER.GetMapPlayerImage(3100);
            BOOST_REQUIRE(projectileImage);
            glSmartBitmap projectileCheck;
            projectileCheck.add(projectileImage);
            BOOST_REQUIRE(projectileCheck.GetSize().x > 0u);
            BOOST_REQUIRE(projectileCheck.GetSize().y > 0u);
            std::ofstream motionOrigins;
            std::string motionDir;
            if(motionDump && addons)
            {
                motionDir = std::string(motionDump) + (winter ? "/winter" : "/summer");
                boost::filesystem::create_directories(motionDir);
                motionOrigins.open(motionDir + "/origins.txt");
                const auto stoneSize = projectileCheck.GetSize();
                const auto stoneOrigin = projectileCheck.GetOrigin();
                std::ofstream(motionDir + "/projectile-origin.txt") << stoneOrigin.x << ' ' << stoneOrigin.y;
                libsiedler2::PixelBufferBGRA stonePixels(stoneSize.x * 2, stoneSize.y);
                projectileCheck.drawTo(stonePixels);
                std::ofstream stoneOut(motionDir + "/projectile.pam", std::ios::binary);
                stoneOut << "P7\nWIDTH " << stoneSize.x << "\nHEIGHT " << stoneSize.y << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
                for(unsigned y = 0; y < stoneSize.y; ++y) for(unsigned x = 0; x < stoneSize.x; ++x)
                {
                    auto c = stonePixels.get(x,y);
                    const auto playerColor = stonePixels.get(x + stoneSize.x,y);
                    if(playerColor.getAlpha()) c = playerColor;
                    const char rgba[] = {char(c.getRed()),char(c.getGreen()),char(c.getBlue()),char(c.getAlpha())};
                    stoneOut.write(rgba,4);
                }
            }
            for(int wheel = -3; wheel <= 2; ++wheel)
                for(unsigned phase = 0; phase < 2; ++phase)
                    for(unsigned sample = 0; sample < broodCatapult::samples; ++sample)
                    {
                        const unsigned id = broodCatapult::image(wheel, phase != 0, sample);
                        auto* mechanism = LOADER.GetWorkImage(Nation::BroodSwarm, "rom_bobs", id);
                        BOOST_REQUIRE(mechanism);
                        BOOST_TEST(mechanism->getWidth() == 64u);
                        BOOST_TEST(mechanism->getHeight() == 40u);
                        BOOST_TEST(mechanism->getNx() == 40);
                        BOOST_TEST(mechanism->getNy() == 35);
                        if(!motionOrigins.is_open())
                            continue;
                        glSmartBitmap sprite;
                        sprite.addShadow(LOADER.GetNationImage(Nation::BroodSwarm, 331));
                        sprite.add(LOADER.GetNationImage(Nation::BroodSwarm, 330));
                        mechanism->setNx(38); mechanism->setNy(56);
                        sprite.add(mechanism);
                        auto* stone = projectileImage;
                        const auto stoneX = stone->getNx(), stoneY = stone->getNy();
                        if(phase == 0)
                        {
                            const auto anchor = broodCatapult::cup[wheel + 3][sample];
                            stone->setNx(stoneX - anchor.x); stone->setNy(stoneY - anchor.y);
                            sprite.add(stone);
                        }
                        const auto size = sprite.GetSize();
                        const auto origin = sprite.GetOrigin();
                        libsiedler2::PixelBufferBGRA pixels(size.x * 2, size.y);
                        sprite.drawTo(pixels);
                        motionOrigins << id << ' ' << origin.x << ' ' << origin.y << '\n';
                        std::ofstream out(motionDir + "/" + std::to_string(id) + ".pam", std::ios::binary);
                        out << "P7\nWIDTH " << size.x << "\nHEIGHT " << size.y << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
                        for(unsigned y = 0; y < size.y; ++y) for(unsigned x = 0; x < size.x; ++x)
                        {
                            auto c = pixels.get(x,y);
                            const auto playerColor = pixels.get(x + size.x,y);
                            if(playerColor.getAlpha()) c = playerColor;
                            const char rgba[] = {char(c.getRed()),char(c.getGreen()),char(c.getBlue()),char(c.getAlpha())};
                            out.write(rgba,4);
                        }
                        mechanism->setNx(40); mechanism->setNy(35);
                        stone->setNx(stoneX); stone->setNy(stoneY);
                    }
            auto* romans = LOADER.GetBob("jobs");
            if(const char* dump = std::getenv("RTTR_BROOD_DUMP"))
            if(!winter && !addons)
            {
                LOADER.fillCaches();
                boost::filesystem::create_directories(dump);
                std::ofstream meta(std::string(dump) + "/origins.txt");
                const auto dumpSprite = [&](const glSmartBitmap& sprite, const std::string& name) {
                    const auto size = sprite.GetSize();
                    const auto origin = sprite.GetOrigin();
                    meta << name << ' ' << origin.x << ' ' << origin.y << '\n';
                    libsiedler2::PixelBufferBGRA pixels(size.x * 2, size.y);
                    sprite.drawTo(pixels);
                    std::ofstream out(std::string(dump) + "/" + name + ".pam", std::ios::binary);
                    out << "P7\nWIDTH " << size.x << "\nHEIGHT " << size.y << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
                    for(unsigned y=0; y<size.y; ++y) for(unsigned x=0; x<size.x; ++x) {
                        auto clr=pixels.get(x,y);const auto player=pixels.get(x+size.x,y);
                        if(player.getAlpha()) clr=player;
                        const char rgba[]={char(clr.getRed()),char(clr.getGreen()),char(clr.getBlue()),char(clr.getAlpha())};out.write(rgba,4);
                    }
                };
                for(unsigned id=1775;id<=1847;++id) {
                    if(id == 1799) continue;
                    auto* image=LOADER.GetWorkImage(Nation::BroodSwarm,"rom_bobs",id);
                    BOOST_REQUIRE(image);
                    BOOST_TEST(image != LOADER.GetPlayerImage("rom_bobs",id));
                    // The horizontal recoil frame is 17px tall; the raised arm is 32px.
                    BOOST_TEST(image->getHeight() >= 16u);
                    glSmartBitmap sprite;
                    sprite.add(LOADER.GetNationImage(Nation::BroodSwarm,330));
                    const auto nx=image->getNx(), ny=image->getNy();
                    image->setNx(nx-2);image->setNy(ny+21);
                    sprite.add(image);
                    dumpSprite(sprite,"catapult-"+std::to_string(id));
                    image->setNx(nx);image->setNy(ny);
                }
                glSmartBitmap projectile;projectile.add(projectileImage);dumpSprite(projectile,"catapult-stone");
                for(unsigned fat = 0; fat < 2; ++fat)
                for(unsigned dir = 0; dir < 6; ++dir)
                for(unsigned frame = 0; frame < 8; ++frame)
                {
                    const auto direction = static_cast<Direction>(dir);
                    const auto& sprite = LOADER.getBobSprite(Nation::BroodSwarm, fat ? Job::Brewer : Job::Helper, direction, frame);
                    const auto size = sprite.GetSize();
                    const auto org = sprite.GetOrigin();
                    libsiedler2::PixelBufferBGRA pixels(size.x * 2, size.y);
                    sprite.drawTo(pixels);
                    const std::string name = std::to_string(fat) + "-" + std::to_string(dir) + "-" + std::to_string(frame);
                    meta << name << ' ' << org.x << ' ' << org.y << '\n';
                    std::ofstream out(std::string(dump) + "/" + name + ".pam", std::ios::binary);
                    out << "P7\nWIDTH " << size.x << "\nHEIGHT " << size.y << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
                    for(unsigned y = 0; y < size.y; ++y)
                    for(unsigned x = 0; x < size.x; ++x)
                    {
                        auto clr = pixels.get(pixels.calcIdx(x, y));
                        const auto player = pixels.get(pixels.calcIdx(x + size.x, y));
                        if(player.getAlpha()) clr = player;
                        const char rgba[] = {char(clr.getRed()), char(clr.getGreen()), char(clr.getBlue()), char(clr.getAlpha())};
                        out.write(rgba, 4);
                    }
                }
                for(unsigned dir = 0; dir < 6; ++dir)
                    for(unsigned frame = 0; frame < 8; ++frame)
                        dumpSprite(LOADER.getBobSprite(Nation::BroodSwarm, Job::Shipwright, static_cast<Direction>(dir), frame),
                                   "shipwright-"+std::to_string(dir)+"-"+std::to_string(frame));
            
                for(const auto job : {Job::PigBreeder, Job::DonkeyBreeder, Job::Private, Job::Helper})
                    for(unsigned dir = 0; dir < 6; ++dir)
                        for(unsigned frame = 0; frame < 8; ++frame)
                            dumpSprite(LOADER.getBobSprite(Nation::BroodSwarm, job, static_cast<Direction>(dir), frame),
                              "job-"+std::to_string(static_cast<unsigned>(job))+"-"+std::to_string(dir)+"-"+std::to_string(frame));
                for(const auto good : {GoodType::WaterEmpty, GoodType::Water})
                    for(unsigned dir = 0; dir < 6; ++dir)
                        for(unsigned frame = 0; frame < 8; ++frame)
                            dumpSprite(LOADER.getCarrierSprite(Nation::BroodSwarm, good, false, static_cast<Direction>(dir), frame),
                              "good-"+std::to_string(static_cast<unsigned>(good))+"-"+std::to_string(dir)+"-"+std::to_string(frame));
}
            auto* brood = LOADER.GetBob("bro_jobs");
            BOOST_REQUIRE(romans);
            BOOST_REQUIRE(brood);
            BOOST_TEST(romans != brood);
            BOOST_TEST(romans->getBody(false, libsiedler2::ImgDir::SW, 0)
                       != brood->getBody(false, libsiedler2::ImgDir::SW, 0));
            BOOST_TEST(LOADER.GetBob("carrier") != LOADER.GetBob("bro_carrier"));
            // Read the reviewed key/index contract to detect lost packed mappings,
            // including a silent fallback to base JOBS mappings.
            if(const char* manifest = std::getenv("RTTR_BROOD_WORKER_MAPPING"))
            {
                std::ifstream expected(manifest);
                BOOST_REQUIRE(expected.good());
                unsigned key, index, count = 0;
                int dy;
                while(expected >> key >> index >> dy)
                {
                    const unsigned bobId = key / 96, phase = (key % 96) / 12;
                    const bool fat = (key % 12) / 6 != 0;
                    const auto direction = static_cast<libsiedler2::ImgDir>(key % 6);
                    const auto overlay = brood->getOverlay(bobId, fat, direction, phase);
                    BOOST_TEST_CONTEXT("worker mapping key=" << key)
                    {
                        BOOST_REQUIRE(overlay.first);
                        BOOST_TEST(static_cast<libsiedler2::ArchivItem*>(overlay.first) == brood->get(index));
                        BOOST_TEST(overlay.second == dy);
                    }
                    ++count;
                }
                BOOST_TEST(expected.eof());
                BOOST_TEST(count > 0u);
            }
            if(const char* manifest = std::getenv("RTTR_BROOD_WORKER_FRAMES"))
            {
                std::ifstream expected(manifest);
                BOOST_REQUIRE(expected.good());
                std::string archive;
                unsigned index, width, height, count = 0;
                int nx, ny;
                while(expected >> archive >> index >> width >> height >> nx >> ny)
                {
                    BOOST_TEST_CONTEXT("worker frame=" << archive << ':' << index)
                    {
                        auto* sprite = LOADER.GetPlayerImage(ResourceId::make(archive), index);
                        BOOST_REQUIRE(sprite);
                        BOOST_TEST(sprite->getWidth() == width);
                        BOOST_TEST(sprite->getHeight() == height);
                        BOOST_TEST(sprite->getNx() == nx);
                        BOOST_TEST(sprite->getNy() == ny);
                        const ResourceId original = archive == "bro_work" ? ResourceId("rom_bobs")
                            : archive == "bro_wine" ? ResourceId("wine_bobs")
                            : archive == "bro_leather" ? ResourceId("leather_bobs") : ResourceId("charburner_bobs");
                        BOOST_TEST(LOADER.GetWorkImage(Nation::BroodSwarm, original, index) == sprite);
                    }
                    ++count;
                }
                BOOST_TEST(expected.eof());
                BOOST_TEST(count > 0u);
            }
            // Revision 14: packed sprite pixels are insufficient if their BOB mapping is lost.
            auto* broodCarrier = LOADER.GetBob("bro_carrier");
            for(unsigned ware = 0; ware < 34; ++ware)
                for(unsigned fat = 0; fat < 2; ++fat)
                    for(unsigned dir = 0; dir < 6; ++dir)
                        for(unsigned phase = 0; phase < 8; ++phase)
                        {
                            const unsigned key = ware * 96 + phase * 12 + fat * 6 + dir;
                            const unsigned index = (ware == 23 ? 10000 : 14000) + key;
                            const auto overlay = broodCarrier->getOverlay(ware, fat != 0, static_cast<libsiedler2::ImgDir>(dir), phase);
                            BOOST_REQUIRE(overlay.first);
                            BOOST_TEST(static_cast<libsiedler2::ArchivItem*>(overlay.first) == broodCarrier->get(index));
                            if(ware != 23) BOOST_TEST(overlay.second == 0);
                        }

            for(unsigned id = 0; id < 36; ++id)
            {
                BOOST_REQUIRE(LOADER.GetImageN("bro_boot", id));
                BOOST_TEST(LOADER.GetImageN("bro_boot", id) != LOADER.GetImageN("boot_z", id));
            }
            // Approved C registration must survive active nation/addon loading.
            if(!winter)
            {
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 365)->getNx() == 48);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 365)->getNy() == 41);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 366)->getNx() == 77);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 366)->getNy() == 11);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 367)->getNx() == 48);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 367)->getNy() == 27);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 368)->getNx() == 70);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 368)->getNy() == 6);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 369)->getNx() == 48);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 369)->getNy() == 41);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 430)->getNx() == 46);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 430)->getNy() == 34);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 431)->getNx() == 71);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 431)->getNy() == 8);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 432)->getNx() == 46);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 432)->getNy() == 19);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 433)->getNx() == 63);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 433)->getNy() == 3);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 434)->getNx() == 46);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 434)->getNy() == 34);
            }
            if(winter)
            {
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 365)->getNx() == 48);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 365)->getNy() == 41);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 366)->getNx() == 77);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 366)->getNy() == 11);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 367)->getNx() == 48);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 367)->getNy() == 27);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 368)->getNx() == 70);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 368)->getNy() == 6);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 369)->getNx() == 48);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 369)->getNy() == 41);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 430)->getNx() == 46);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 430)->getNy() == 35);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 431)->getNx() == 71);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 431)->getNy() == 9);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 432)->getNx() == 46);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 432)->getNy() == 19);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 433)->getNx() == 63);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 433)->getNy() == 3);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 434)->getNx() == 46);
                BOOST_TEST(LOADER.GetNationImage(Nation::BroodSwarm, 434)->getNy() == 35);
            }
            // Naval revision 24: cargo slots must not contain construction hulls/shadows,
            // and the loader must preserve the narrow authored water-contact masks.
            for(unsigned dir = 0; dir < 6; ++dir)
            {
                auto* cargo = LOADER.GetImageN("bro_boot", 30 + dir);
                BOOST_REQUIRE(cargo);
                BOOST_TEST(cargo->getWidth() <= 13u);
                BOOST_TEST(cargo->getHeight() <= 8u);
                BOOST_TEST(cargo->getWidth() >= 10u);
                for(unsigned start : {0u, 12u})
                {
                    auto* hull = LOADER.GetImageN("bro_boot", start + 2 * dir);
                    auto* contact = LOADER.GetImageN("bro_boot", start + 2 * dir + 1);
                    BOOST_REQUIRE(hull); BOOST_REQUIRE(contact);
                    BOOST_TEST(contact->getWidth() == hull->getWidth());
                    BOOST_TEST(contact->getHeight() == hull->getHeight() + 2u);
                    BOOST_TEST(contact->getNx() == hull->getNx());
                    BOOST_TEST(contact->getNy() == hull->getNy());
                }
            }
            for(unsigned phase = 0; phase < 8; ++phase)
            {
                auto* beacon = LOADER.GetNationImage(Nation::BroodSwarm, 500 + 5 * phase);
                BOOST_REQUIRE(beacon);
                BOOST_TEST(beacon->getWidth() == 10u);
                BOOST_TEST(beacon->getHeight() == 16u);
                BOOST_TEST(beacon->getNx() == 15);
                BOOST_TEST(beacon->getNy() == 65);
            }
            for(unsigned id = 40; id < 46; ++id)
                BOOST_REQUIRE(LOADER.GetPlayerImage("bro_boot", id));
            for(const auto& range : WORKER_WORK_RANGES)
                for(unsigned id = range.first; id <= range.last; ++id)
                {
                    BOOST_TEST_CONTEXT("work resource=" << range.resource << " frame=" << id)
                    {
                        const auto resource = ResourceId::make(std::string(range.resource));
                        auto* custom = LOADER.GetWorkImage(Nation::BroodSwarm, resource, id);
                        BOOST_REQUIRE(custom);
                        BOOST_TEST(custom->getWidth() > 0u);
                        BOOST_TEST(custom->getHeight() > 0u);
                        BOOST_TEST(custom->HasProjectedWorkShadow());
                        BOOST_TEST(custom != LOADER.GetWorkImage(Nation::Romans, resource, id));
                    }
                }
            for(unsigned frame = 0; frame < NUM_SOLDIER_RANKS * 48; ++frame)
            {
                auto* sprite = LOADER.GetPlayerImage("bro_private", frame);
                BOOST_REQUIRE(sprite);
                BOOST_TEST(sprite->getWidth() > 0u);
                BOOST_TEST(sprite->getHeight() > 0u);
            }
            BOOST_REQUIRE(LOADER.GetNationImage(Nation::BroodSwarm, 250));
            BOOST_TEST(LOADER.GetNationImage(Nation::Romans, 250)
                       != LOADER.GetNationImage(Nation::BroodSwarm, 250));
            // Brood recoil must use its own consecutive frames, never Roman fallback.
            for(unsigned id = 1806; id <= 1841; ++id)
            {
                auto* image = LOADER.GetWorkImage(Nation::BroodSwarm, "rom_bobs", id);
                BOOST_REQUIRE(image);
                BOOST_TEST(image != LOADER.GetPlayerImage("rom_bobs", id));
                BOOST_TEST(image->getWidth() > 0u);
            }
            auto& combat = LOADER.GetArchive("rom_bobs");
            // Every rank has its own hit pose in both orientations; no Roman fallback.
            for(unsigned rank = 0; rank < NUM_SOLDIER_RANKS; ++rank)
                for(unsigned side = 0; side < 2; ++side)
                    BOOST_REQUIRE(combat.get(HIT_SOLDIERS[Nation::BroodSwarm][rank] + side));
            for(unsigned rank = 0; rank < NUM_SOLDIER_RANKS; ++rank)
                for(unsigned side = 0; side < 2; ++side)
                    for(unsigned frame = 0; frame < 8; ++frame)
                    {
                        const auto romanId = FIGHT_ANIMATIONS[Nation::Romans][rank][side].attacking[frame];
                        const auto broodId = FIGHT_ANIMATIONS[Nation::BroodSwarm][rank][side].attacking[frame];
                        BOOST_REQUIRE(combat.get(romanId));
                        BOOST_REQUIRE(combat.get(broodId));
                        BOOST_TEST(combat.get(romanId) != combat.get(broodId));
                    }
            LOADER.fillCaches();
            // The Brood well reuses its door layer as the foreground rim.
            // It must survive loading/cache assembly or the lowered bucket is
            // drawn over the front wall instead of disappearing inside the well.
            const auto& wellRim = LOADER.building_cache[Nation::BroodSwarm][BuildingType::Well].door;
            BOOST_TEST(!wellRim.empty());
            BOOST_TEST(wellRim.GetSize().x > 0u);
            BOOST_TEST(wellRim.GetSize().y > 0u);
            for(const auto nation : nations)
            {
                for(const auto dir : helpers::enumRange<Direction>())
                    for(unsigned frame = 0; frame < 8; ++frame)
                    {
                        for(const auto soldier : SOLDIER_JOBS)
                            BOOST_TEST(!LOADER.getBobSprite(nation, soldier, dir, frame).empty());
                        BOOST_TEST(!LOADER.getBobSprite(nation, Job::Helper, dir, frame).empty());
                        for(const auto ware : helpers::enumRange<GoodType>())
                            for(const bool fat : {false, true})
                                BOOST_TEST(!LOADER.getCarrierSprite(nation, ware, fat, dir, frame).empty());
                        BOOST_TEST(!LOADER.getBoatCarrierSprite(nation, dir, frame).empty());
                    }
                for(const auto building : helpers::enumRange<BuildingType>())
                    if(BuildingProperties::IsValid(building)
                       && (addons || (building != BuildingType::Skinner && building != BuildingType::Vineyard
                                     && building != BuildingType::Winery && building != BuildingType::Temple
                                     && building != BuildingType::Tannery && building != BuildingType::LeatherWorks)))
                        BOOST_TEST(!LOADER.building_cache[nation][building].building.empty());
                BOOST_TEST(!LOADER.fight_cache[nation][0][0].attacking[0].empty());
            }
            BOOST_TEST(&LOADER.getCarrierSprite(Nation::Romans, GoodType::Boards, false, Direction::West, 0)
                       != &LOADER.getCarrierSprite(Nation::BroodSwarm, GoodType::Boards, false, Direction::West, 0));
        }
    }
}


BOOST_AUTO_TEST_CASE(BroodMillContinuousCycle)
{
    BOOST_TEST(broodMill::frame(0) == 0u);
    BOOST_TEST(broodMill::frame(4*256) == 0u);
    BOOST_TEST(broodMill::frame(116*256) == 0u);
    BOOST_TEST(broodMill::frame(120*256) == 0u);
    unsigned previous = 0, traveled = 0;
    for(unsigned time = 0; time <= 120*256; ++time)
    {
        const unsigned current = broodMill::frame(time);
        const unsigned delta = (current + broodMill::frames - previous) % broodMill::frames;
        BOOST_REQUIRE(delta <= 1u); // No reverse steps or jumps, including wrap and stopped boundaries.
        traveled += delta;
        previous = current;
    }
    BOOST_TEST(traveled == 4u * broodMill::frames);
}
