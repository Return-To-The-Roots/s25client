// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

///////////////////////////////////////////////////////////////////////////////

#include "Loader.h"
#include "ChurchLoader.h"
#include "LeatherLoader.h"
#include "ListDir.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "Timer.h"
#include "WineLoader.h"
#include "addons/const_addons.h"
#include "commonDefines.h"
#include "convertSounds.h"
#include "files.h"
#include "helpers/EnumRange.h"
#include "helpers/Range.h"
#include "helpers/containerUtils.h"
#include "ogl/MusicItem.h"
#include "ogl/SoundEffectItem.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "ogl/glArchivItem_Bitmap_RLE.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "ogl/glArchivItem_Bob.h"
#include "ogl/glArchivItem_Sound_Wave.h"
#include "ogl/glFont.h"
#include "ogl/glSmartBitmap.h"
#include "ogl/glTexturePacker.h"
#include "resources/ArchiveLoader.h"
#include "resources/ArchiveLocator.h"
#include "resources/ResolvedFile.h"
#include "gameTypes/Direction.h"
#include "gameTypes/DirectionToImgDir.h"
#include "gameData/JobConsts.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/NationConsts.h"
#include "libsiedler2/ArchivItem_Font.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/ArchivItem_PaletteAnimation.h"
#include "libsiedler2/ArchivItem_Text.h"
#include "libsiedler2/ErrorCodes.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "libsiedler2/PixelBufferPaletted.h"
#include "libsiedler2/libsiedler2.h"
#include "s25util/Log.h"
#include "s25util/StringConversion.h"
#include "s25util/System.h"
#include "s25util/strAlgos.h"
#include <boost/filesystem.hpp>
#include <boost/pointer_cast.hpp>
#include <boost/range/adaptor/map.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>

struct Loader::FileEntry
{
    libsiedler2::Archiv archive;
    /// List of files used to build this archive
    ResolvedFile resolvedFile;
};

template<typename T>
static T convertChecked(libsiedler2::ArchivItem* item)
{
    T res = dynamic_cast<T>(item);
    RTTR_Assert(!item || res);
    return res;
}

Loader::Loader(Log& logger, const RttrConfig& config)
    : logger_(logger), config_(config), archiveLocator_(std::make_unique<ArchiveLocator>(logger)),
      archiveLoader_(std::make_unique<ArchiveLoader>(logger)), isWinterGFX_(false), nation_gfx(), nationIcons_(),
      map_gfx(nullptr), stp(nullptr)
{}

Loader::~Loader() = default;

void Loader::initResourceFolders(const std::vector<Nation>& usedNations, const std::vector<AddonId>& enabledAddons)
{
    addDefaultResourceFolders(config_, *archiveLocator_, usedNations, enabledAddons);
}

glArchivItem_Bitmap* Loader::getImageN(const ResourceId& file, unsigned nr)
{
    return convertChecked<glArchivItem_Bitmap*>(files_[file].archive[nr]);
}

ITexture* Loader::getTextureN(const ResourceId& file, unsigned nr)
{
    return convertChecked<ITexture*>(files_[file].archive[nr]);
}

glArchivItem_Bitmap* Loader::getImage(const ResourceId& file, const std::string& name)
{
    return convertChecked<glArchivItem_Bitmap*>(files_[file].archive.find(name));
}

glArchivItem_Bitmap_Player* Loader::getPlayerImage(const ResourceId& file, unsigned nr)
{
    return convertChecked<glArchivItem_Bitmap_Player*>(files_[file].archive[nr]);
}

glFont* Loader::getFont(FontSize size)
{
    return fonts.empty() ? nullptr : &fonts[static_cast<unsigned>(size)];
}

libsiedler2::ArchivItem_Palette* Loader::getPaletteN(const ResourceId& file, unsigned nr)
{
    return dynamic_cast<libsiedler2::ArchivItem_Palette*>(files_[file].archive[nr]);
}

SoundEffectItem* Loader::getSoundN(const ResourceId& file, unsigned nr)
{
    return dynamic_cast<SoundEffectItem*>(files_[file].archive[nr]);
}

std::string Loader::getTextN(const ResourceId& file, unsigned nr)
{
    auto* archive = dynamic_cast<libsiedler2::ArchivItem_Text*>(files_[file].archive[nr]);
    return archive ? archive->getText() : "text missing";
}

libsiedler2::Archiv& Loader::getArchive(const ResourceId& file)
{
    RTTR_Assert(helpers::contains(files_, file));
    return files_[file].archive;
}

glArchivItem_Bob* Loader::getBob(const ResourceId& file)
{
    return dynamic_cast<glArchivItem_Bob*>(files_[file].archive.get(0));
}

glArchivItem_BitmapBase* Loader::getNationImageN(Nation nation, unsigned nr)
{
    return dynamic_cast<glArchivItem_BitmapBase*>(nation_gfx[nation]->get(nr));
}

glArchivItem_Bitmap* Loader::getNationImage(Nation nation, unsigned nr)
{
    return checkedCast<glArchivItem_Bitmap*>(getNationImageN(nation, nr));
}

glArchivItem_Bitmap* Loader::getNationIcon(Nation nation, BuildingType bld)
{
    if(bld == BuildingType::Charburner)
        return LOADER.getImageN("charburner", rttr::enumCast(nation) * 8 + 8);
    else if(bld == BuildingType::Church)
        return churchaddon::getIconBitmap(nation);
    else
        return convertChecked<glArchivItem_Bitmap*>(nationIcons_[nation]->get(rttr::enumCast(bld)));
}

ITexture* Loader::getBuildingTex(Nation nation, BuildingType bld)
{
    if(bld == BuildingType::Charburner)
    {
        unsigned id = rttr::enumCast(nation) * 8;
        return getImageN("charburner", id + (isWinterGFX_ ? 6 : 1));
    } else if(bld == BuildingType::Church)
        return getImageN("church", churchaddon::getNationSpriteId(nation, churchaddon::NationSprite::Building));
    else
        return checkedCast<ITexture*>(getNationImage(nation, 250 + rttr::enumCast(bld) * 5));
    return nullptr;
}

glArchivItem_Bitmap_Player* Loader::getNationPlayerImage(Nation nation, unsigned nr)
{
    return checkedCast<glArchivItem_Bitmap_Player*>(getNationImageN(nation, nr));
}

glArchivItem_Bitmap* Loader::getMapImage(unsigned nr)
{
    return convertChecked<glArchivItem_Bitmap*>(map_gfx->get(nr));
}

ITexture* Loader::getMapTexture(unsigned nr)
{
    return convertChecked<ITexture*>(map_gfx->get(nr));
}

ITexture* Loader::getWareTex(GoodType ware)
{
    if(wineaddon::isWineAddonGoodType(ware))
        return wineaddon::getWareTex(ware);
    else if(leatheraddon::isLeatherAddonGoodType(ware))
        return leatheraddon::getWareTex(ware);
    else
        return getMapTexture(WARES_TEX_MAP_OFFSET + rttr::enumCast(ware));
}

ITexture* Loader::getWareStackTex(GoodType ware)
{
    if(wineaddon::isWineAddonGoodType(ware))
        return wineaddon::getWareStackTex(ware);
    else if(leatheraddon::isLeatherAddonGoodType(ware))
        return leatheraddon::getWareStackTex(ware);
    else
        return getMapTexture(WARE_STACK_TEX_MAP_OFFSET + rttr::enumCast(ware));
}

ITexture* Loader::getWareDonkeyTex(GoodType ware)
{
    if(wineaddon::isWineAddonGoodType(ware))
        return wineaddon::getWareDonkeyTex(ware);
    if(leatheraddon::isLeatherAddonGoodType(ware))
        return leatheraddon::getWareDonkeyTex(ware);
    else
        return getMapTexture(WARES_DONKEY_TEX_MAP_OFFSET + rttr::enumCast(ware));
}

ITexture* Loader::getJobTex(Job job)
{
    if(wineaddon::isWineAddonJobType(job))
        return wineaddon::getJobTex(job);
    else if(leatheraddon::isLeatherAddonJobType(job))
        return leatheraddon::getJobTex(job);
    else
        return (job == Job::CharBurner) ? getTextureN("io_new", 5) : getMapTexture(2300 + rttr::enumCast(job));
}

glArchivItem_Bitmap_Player* Loader::getMapPlayerImage(unsigned nr)
{
    return convertChecked<glArchivItem_Bitmap_Player*>(map_gfx->get(nr));
}

/**
 *  Load general files required also outside of games
 *
 *  @return @p true on success, @p false on error.
 */
bool Loader::loadFilesAtStart()
{
    namespace res = s25::resources;
    // Palettes
    if(!loadFiles({res::pal5, res::pal6, res::pal7, res::paletti0, res::paletti1, res::paletti8})
       || !load(ResourceId("colors")))
        return false;

    if(!loadFonts())
        return false;

    std::vector<std::string> files = {res::resource,
                                      res::io,                       // Menu graphics
                                      res::setup013, res::setup015}; // Backgrounds for options and free play

    const std::array<bfs::path, 2> loadScreenFolders{config_.expandPath(s25::folders::loadScreens),
                                                     config_.expandPath(s25::folders::loadScreensMissions)};
    for(const std::string& loadScreenId : LOAD_SCREENS)
    {
        const std::string filename = s25util::toUpper(loadScreenId) + ".LBM";
        if(exists(loadScreenFolders[0] / filename))
            files.push_back((loadScreenFolders[0] / filename).string());
        else
            files.push_back((loadScreenFolders[1] / filename).string());
    }

    if(!loadFiles(files))
        return false;

    if(!loadSounds())
        return false;

    return loadResources({"io_new", "client", "languages", "logo", "menu", "rttr"});
}

bool Loader::loadSounds()
{
    if(!load(config_.expandPath(s25::files::soundOrig)))
        return false;
    const Timer timer(true);
    logger_.write(_("Starting sound conversion: "));
    try
    {
        convertSounds(getArchive("sound"), config_.expandPath(s25::files::soundScript));
    } catch(const std::runtime_error& e)
    {
        logger_.write(_("failed: %1%\n")) % e.what();
        return false;
    }
    using namespace std::chrono;
    logger_.write(_("done in %ums\n")) % duration_cast<milliseconds>(timer.getElapsed()).count();

    const bfs::path oggPath = config_.expandPath(s25::folders::sng);
    std::vector<bfs::path> oggFiles = listDir(oggPath, "ogg");

    sng_lst.reserve(oggFiles.size());
    for(const auto& oggFile : oggFiles)
    {
        try
        {
            libsiedler2::Archiv sng = archiveLoader_->loadFileOrDir(oggFile);
            auto music = boost::dynamic_pointer_cast<MusicItem>(sng.release(0));
            if(music)
                sng_lst.emplace_back(std::move(music));
            else
                logger_.write(_("WARNING: Found invalid music item for %1%\n")) % oggFile;
        } catch(const LoadError&)
        {
            return false;
        }
    }

    if(sng_lst.empty())
    {
        logger_.write(_("WARNING: Did not find the music files.\n\tYou have to run the updater once or copy the .ogg "
                        "files manually to %1% or you won't be able to hear the music.\n"))
          % oggPath;
    }

    return true;
}

bool Loader::loadFonts()
{
    if(!load(ResourceId("fonts"), getPaletteN("pal5")))
        return false;
    fonts.clear();
    const auto& loadedFonts = getArchive("fonts");
    for(const auto i : helpers::enumRange<FontSize>())
    {
        const auto* curFont = dynamic_cast<const libsiedler2::ArchivItem_Font*>(loadedFonts[rttr::enumCast(i)]);
        if(!curFont)
        {
            logger_.write(_("Unable to load font at index %1%\n")) % rttr::enumCast(i);
            return false;
        }
        fonts.emplace_back(*curFont);
    }
    return true;
}

void Loader::loadDummyGUIFiles()
{
    // Palettes
    {
        auto palette = std::make_unique<libsiedler2::ArchivItem_Palette>();
        for(const auto i : helpers::range(256))
            palette->set(i, libsiedler2::ColorRGB(42, 137, i));
        files_["pal5"].archive.pushC(*palette);
        // Player color palette
        for(const auto i : helpers::range(128, 128 + libsiedler2::ArchivItem_Bitmap_Player::numPlayerClrs))
            palette->set(i, libsiedler2::ColorRGB(i, i, i));
        files_["colors"].archive.push(std::move(palette));
    }
    // GUI elements
    libsiedler2::Archiv& resource = files_["resource"].archive;
    resource.alloc(57);
    for(const auto id : helpers::range(4u, 36u))
    {
        auto bmp = std::make_unique<glArchivItem_Bitmap_RLE>();
        libsiedler2::PixelBufferBGRA buffer(1, 1);
        bmp->create(buffer);
        resource.set(id, std::move(bmp));
    }
    for(const auto id : helpers::range(36u, 57u))
    {
        auto bmp = std::make_unique<glArchivItem_Bitmap_Raw>();
        libsiedler2::PixelBufferBGRA buffer(1, 1);
        bmp->create(buffer);
        resource.set(id, std::move(bmp));
    }
    libsiedler2::Archiv& io = files_["io"].archive;
    for([[maybe_unused]] const auto id : helpers::range(264u))
    {
        auto bmp = std::make_unique<glArchivItem_Bitmap_Raw>();
        libsiedler2::PixelBufferBGRA buffer(1, 1);
        bmp->create(buffer);
        io.push(std::move(bmp));
    }
    libsiedler2::Archiv& io_new = files_["io_new"].archive;
    for([[maybe_unused]] const auto id : helpers::range(21u))
    {
        auto bmp = std::make_unique<glArchivItem_Bitmap_Raw>();
        libsiedler2::PixelBufferBGRA buffer(1, 1);
        bmp->create(buffer);
        io_new.push(std::move(bmp));
    }
    // Fonts
    auto* palette = getPaletteN("colors");
    libsiedler2::PixelBufferBGRA buffer(15, 16);
    for(const auto i : helpers::enumRange<FontSize>())
    {
        auto font = std::make_unique<libsiedler2::ArchivItem_Font>();
        const auto offset = rttr::enumCast(i) * (helpers::MaxEnumValue_v<FontSize> + 1);
        const unsigned dx = 9 + offset;
        const unsigned dy = 10 + offset;
        font->setDx(dx);
        font->setDy(dy);
        font->alloc(255);
        for(const auto id : helpers::range(0x20u, 255u))
        {
            auto bmp = std::make_unique<glArchivItem_Bitmap_Player>();
            bmp->create(dx, dy, buffer, palette, 0);
            font->set(id, std::move(bmp));
        }
        fonts.emplace_back(*font);
    }
}

void Loader::loadDummyMapFiles()
{
    libsiedler2::Archiv& map = files_["map_0_z"].archive;
    if(!map.empty())
        return;
    const auto pushRange = [&map](unsigned from, unsigned to) {
        map.allocInc(to - map.size() + 1);
        libsiedler2::PixelBufferBGRA buffer(1, 1);
        for(const auto i : helpers::range(from, to + 1))
        {
            auto bmp = std::make_unique<glArchivItem_Bitmap_Raw>();
            bmp->create(buffer);
            map.set(i, std::move(bmp));
        };
    };
    map_gfx = &map;

    // Some ID ranges as found in map_0_z.lst
    pushRange(20, 23);
    pushRange(40, 46);
    pushRange(50, 55);
    pushRange(59, 67);
    pushRange(200, 282);
    pushRange(290, 334);
    pushRange(350, 432);
    pushRange(440, 484);
    pushRange(500, 527);
    pushRange(560, 561);
    pushRange(900, 947); // Figure shadows

    for(const auto j : helpers::range(0, 6))
    {
        libsiedler2::Archiv& bobs = files_[ResourceId("mis" + std::to_string(j) + "bobs")].archive;
        libsiedler2::PixelBufferBGRA buffer(1, 1);
        for([[maybe_unused]] const auto i : helpers::range(0, 11))
        {
            auto bmp = std::make_unique<glArchivItem_Bitmap_Raw>();
            bmp->create(buffer);
            bobs.push(std::move(bmp));
        }
    }
}

void Loader::loadDummySoundFiles()
{
    libsiedler2::Archiv& archive = files_["sound"].archive;
    archive.alloc(116);
    for(const auto id : helpers::range<unsigned>(51u, archive.size()))
    {
        auto snd = std::make_unique<glArchivItem_Sound_Wave>();
        archive.set(id, std::move(snd));
    }
    libsiedler2::Archiv& churchSnd = files_["church_sound"].archive;
    churchSnd.alloc(1);
    churchSnd.set(0, std::make_unique<glArchivItem_Sound_Wave>());
}

namespace {
struct NationResourcesSource
{
    bfs::path buildingsFilePath, iconsFilePath;
};

NationResourcesSource getNationResourcesSource(const Nation nation, bool isWinter, const RttrConfig& config)
{
    const auto shortName = std::string(NationNames[nation], 0, 3);
    auto buildingsFilename = shortName + "_Z.LST";
    auto iconsFilename = shortName + "_ICON.LST";
    if(isWinter)
        buildingsFilename.insert(buildingsFilename.begin(), 'W');
    bfs::path nationFolder;
    // The original ("native") nations use uppercase file names while we use lowercase names for the new ones
    // Especially relevant for case sensitive file systems
    if(rttr::enumCast(nation) < NUM_NATIVE_NATIONS)
    {
        nationFolder = config.expandPath(s25::folders::mbob);
        buildingsFilename = s25util::toUpper(buildingsFilename);
        iconsFilename = s25util::toUpper(iconsFilename);
    } else
    {
        nationFolder = config.expandPath(s25::folders::assetsNations) / NationNames[nation];
        buildingsFilename = s25util::toLower(buildingsFilename);
        iconsFilename = s25util::toLower(iconsFilename);
    }
    NationResourcesSource result;
    result.buildingsFilePath = nationFolder / buildingsFilename;
    result.iconsFilePath = nationFolder / iconsFilename;
    return result;
}
} // namespace

/**
 *  Load files required during a game
 *
 *  @param[in] mapGfxPath Path to map gfx files
 *  @param[in] isWinterGFX True iff winter nation files should be loaded
 *  @param[in] nations True entry for each nation to load
 *
 *  @return @p true on success
 */
bool Loader::loadFilesAtGame(const std::string& mapGfxPath, bool isWinterGFX, const std::vector<Nation>& nations,
                             const std::vector<AddonId>& enabledAddons)
{
    initResourceFolders(nations, enabledAddons);

    namespace res = s25::resources;
    std::vector<std::string> files = {res::romBobs,  res::carrier,  res::jobs,     res::boat,
                                      res::bootZ,    res::mis0bobs, res::mis1bobs, res::mis2bobs,
                                      res::mis3bobs, res::mis4bobs, res::mis5bobs};

    const libsiedler2::ArchivItem_Palette* pal5 = getPaletteN("pal5");

    if(!loadFiles(files) || !load(ResourceId("map_new"), pal5))
        return false;

    // Load nation building and icon graphics
    nation_gfx = nationIcons_ = {};
    for(Nation nation : nations)
    {
        const auto resourceSource = getNationResourcesSource(nation, isWinterGFX, config_);
        if(!load(resourceSource.buildingsFilePath, pal5) || !load(resourceSource.iconsFilePath, pal5))
            return false;
        nation_gfx[nation] = &files_[ResourceId::make(resourceSource.buildingsFilePath)].archive;
        nationIcons_[nation] = &files_[ResourceId::make(resourceSource.iconsFilePath)].archive;
    }

    // TODO: Move to addon folder and make it overwrite existing file
    if(!loadResources({"charburner", "charburner_bobs"}))
        return false;

    if(!loadResources({"wine_bobs"}))
        return false;

    if(!loadResources({"leather_bobs"}))
        return false;

    if(!loadResources({"church", "church_sound"}))
        return false;

    const bfs::path mapGFXFile = config_.expandPath(mapGfxPath);
    if(!load(mapGFXFile, pal5))
        return false;
    map_gfx = &getArchive(ResourceId::make(mapGFXFile));

    isWinterGFX_ = isWinterGFX;

    return true;
}

bool Loader::loadFiles(const std::vector<std::string>& files)
{
    const libsiedler2::ArchivItem_Palette* pal5 = getPaletteN("pal5");
    // load the files
    for(const std::string& curFile : files)
    {
        const bfs::path filePath = config_.expandPath(curFile);
        if(!load(filePath, pal5))
        {
            logger_.write(_("Failed to load %s\n")) % filePath;
            return false;
        }
    }

    return true;
}

bool Loader::loadResources(const std::vector<ResourceId>& resources)
{
    const libsiedler2::ArchivItem_Palette* pal5 = getPaletteN("pal5");
    for(const ResourceId& curResource : resources)
    {
        if(!load(curResource, pal5))
        {
            logger_.write(_("Failed to load %s\n")) % curResource;
            return false;
        }
    }

    return true;
}

void Loader::fillCaches()
{
    stp = std::make_unique<glTexturePacker>();

    // Animals
    for(const auto species : helpers::EnumRange<Species>{})
    {
        for(const auto dir : helpers::EnumRange<Direction>{})
        {
            for(const auto aniStep : helpers::range(ANIMALCONSTS[species].animation_steps))
            {
                glSmartBitmap& bmp = getAnimalSprite(Species(species), dir, aniStep);

                bmp.reset();

                bmp.add(getMapImage(ANIMALCONSTS[species].walking_id
                                    + ANIMALCONSTS[species].animation_steps * rttr::enumCast(dir + 3u) + aniStep));

                if(ANIMALCONSTS[species].shadow_id)
                {
                    if(species == Species::Duck)
                        // Ente Sonderfall, da gibts nur einen Schatten für jede Richtung!
                        bmp.addShadow(getMapImage(ANIMALCONSTS[species].shadow_id));
                    else
                        // ansonsten immer pro Richtung einen Schatten
                        bmp.addShadow(getMapImage(ANIMALCONSTS[species].shadow_id + rttr::enumCast(dir + 3u)));
                }

                stp->add(bmp);
            }
        }

        glSmartBitmap& bmp = getDeadAnimalSprite(species);

        bmp.reset();

        if(ANIMALCONSTS[species].dead_id)
        {
            bmp.add(getMapImage(ANIMALCONSTS[species].dead_id));

            if(ANIMALCONSTS[species].shadow_dead_id)
            {
                bmp.addShadow(getMapImage(ANIMALCONSTS[species].shadow_dead_id));
            }

            stp->add(bmp);
        }
    }

    glArchivItem_Bob* bobJobs = getBob("jobs");
    if(!bobJobs)
        throw std::runtime_error("jobs not found");

    for(const auto nation : helpers::enumRange<Nation>())
    {
        if(!nation_gfx[nation])
            continue;
        // BUILDINGS
        for(const auto type : helpers::enumRange<BuildingType>())
        {
            BuildingSprites& sprites = building_cache[nation][type];

            sprites.building.reset();
            sprites.skeleton.reset();
            sprites.door.reset();

            if(type == BuildingType::Charburner)
            {
                unsigned id = rttr::enumCast(nation) * 8;

                sprites.building.add(getImageN("charburner", id + (isWinterGFX_ ? 6 : 1)));
                sprites.building.addShadow(getImageN("charburner", id + 2));

                sprites.skeleton.add(getImageN("charburner", id + 3));
                sprites.skeleton.addShadow(getImageN("charburner", id + 4));

                sprites.door.add(getImageN("charburner", id + (isWinterGFX_ ? 7 : 5)));
            } else if(type == BuildingType::Church)
            {
                sprites.building.add(
                  getImageN("church", churchaddon::getNationSpriteId(nation, churchaddon::NationSprite::Building)));
                sprites.building.addShadow(getImageN(
                  "church", churchaddon::getNationSpriteId(nation, churchaddon::NationSprite::BuildingShadow)));

                sprites.skeleton.add(
                  getImageN("church", churchaddon::getNationSpriteId(nation, churchaddon::NationSprite::Skeleton)));
                sprites.skeleton.addShadow(getImageN(
                  "church", churchaddon::getNationSpriteId(nation, churchaddon::NationSprite::SkeletonShadow)));

                sprites.door.add(
                  getImageN("church", churchaddon::getNationSpriteId(nation, churchaddon::NationSprite::Door)));
            } else
            {
                sprites.building.add(getNationImage(nation, 250 + 5 * rttr::enumCast(type)));
                sprites.building.addShadow(getNationImage(nation, 250 + 5 * rttr::enumCast(type) + 1));
                if(type == BuildingType::Headquarters)
                {
                    // HQ has no skeleton, but we have a tent that can act as an HQ
                    sprites.skeleton.add(getImageN("mis0bobs", 6));
                    sprites.skeleton.addShadow(getImageN("mis0bobs", 7));
                } else
                {
                    sprites.skeleton.add(getNationImage(nation, 250 + 5 * rttr::enumCast(type) + 2));
                    sprites.skeleton.addShadow(getNationImage(nation, 250 + 5 * rttr::enumCast(type) + 3));
                }
                sprites.door.add(getNationImage(nation, 250 + 5 * rttr::enumCast(type) + 4));
            }

            stp->add(sprites.building);
            stp->add(sprites.skeleton);
            stp->add(sprites.door);
        }

        // FLAGS
        for(const auto type : helpers::enumRange<FlagType>())
        {
            for(const auto aniStep : helpers::range(8))
            {
                // Flaggentyp berücksichtigen
                int nr = aniStep + 100 + 20 * rttr::enumCast(type);

                glSmartBitmap& bmp = flag_cache[nation][type][aniStep];

                bmp.reset();

                bmp.add(getNationPlayerImage(nation, nr));
                bmp.addShadow(getNationImage(nation, nr + 10));

                stp->add(bmp);
            }
        }

        // Bobs from jobs.bob.
        for(const auto job : helpers::enumRange<Job>())
        {
            for(Direction dir : helpers::EnumRange<Direction>{})
            {
                for(const auto aniStep : helpers::range(8u))
                {
                    glSmartBitmap& bmp = bob_jobs_cache[nation][job][dir][aniStep];
                    bmp.reset();

                    const auto& spriteData = JOB_SPRITE_CONSTS[Job(job)];
                    const libsiedler2::ImgDir imgDir = toImgDir(dir);

                    bmp.add(
                      dynamic_cast<glArchivItem_Bitmap_Player*>(bobJobs->getBody(spriteData.isFat(), imgDir, aniStep)));
                    auto overlay =
                      bobJobs->getOverlay(spriteData.getBobId(Nation(nation)), spriteData.isFat(), imgDir, aniStep);
                    bmp.add(dynamic_cast<glArchivItem_Bitmap_Player*>(overlay.first), overlay.second);
                    bmp.addShadow(getMapImage(900 + static_cast<unsigned>(imgDir) * 8 + aniStep));

                    stp->add(bmp);
                }
            }
        }
        // Fat carrier
        for(Direction dir : helpers::EnumRange<Direction>{})
        {
            for(const auto aniStep : helpers::range(8u))
            {
                glSmartBitmap& bmp = fat_carrier_cache[nation][dir][aniStep];
                bmp.reset();

                const libsiedler2::ImgDir imgDir = toImgDir(dir);

                bmp.add(dynamic_cast<glArchivItem_Bitmap_Player*>(bobJobs->getBody(true, imgDir, aniStep)));
                auto overlay = bobJobs->getOverlay(0, true, imgDir, aniStep);
                bmp.add(dynamic_cast<glArchivItem_Bitmap_Player*>(overlay.first), overlay.second);
                bmp.addShadow(getMapImage(900 + static_cast<unsigned>(imgDir) * 8 + aniStep));

                stp->add(bmp);
            }
        }

        {
            glSmartBitmap& bmp = boundary_stone_cache[nation];
            bmp.reset();

            bmp.add(getNationPlayerImage(nation, 0));
            bmp.addShadow(getNationImage(nation, 1));

            stp->add(bmp);
        }

        libsiedler2::Archiv& romBobs = getArchive("rom_bobs");
        const auto getAlternative = [&romBobs](unsigned id, unsigned altId) {
            auto* bmp = convertChecked<glArchivItem_Bitmap_Player*>(romBobs[id]);
            return bmp ? bmp : convertChecked<glArchivItem_Bitmap_Player*>(romBobs[altId]);
        };
        // Special handling for non-native nations: Use roman animations if own are missing
        const Nation fallbackNation = rttr::enumCast(nation) < NUM_NATIVE_NATIONS ? nation : Nation::Romans;
        const auto& natFightAnimIds = FIGHT_ANIMATIONS[nation];
        const auto& altNatFightAnimIds = FIGHT_ANIMATIONS[fallbackNation];
        const auto& natHitIds = HIT_SOLDIERS[nation];
        const auto& altNatHitIds = HIT_SOLDIERS[fallbackNation];
        for(const auto rank : helpers::range(NUM_SOLDIER_RANKS))
        {
            for(const auto dir : helpers::range(2))
            {
                FightSprites& sprites = fight_cache[nation][rank][dir];
                const auto& fightAnimIds = natFightAnimIds[rank][dir];
                const auto& altFightAnimIds = altNatFightAnimIds[rank][dir];
                for(const auto aniStep : helpers::range(8u))
                {
                    glSmartBitmap& bmp = sprites.attacking[aniStep];
                    bmp.reset();
                    bmp.add(getAlternative(fightAnimIds.attacking[aniStep], altFightAnimIds.attacking[aniStep]));
                    stp->add(bmp);
                }

                for(const auto i : helpers::range(sprites.defending.size()))
                {
                    for(const auto aniStep : helpers::range(8u))
                    {
                        glSmartBitmap& bmp = sprites.defending[i][aniStep];
                        bmp.reset();
                        bmp.add(
                          getAlternative(fightAnimIds.defending[i][aniStep], altFightAnimIds.defending[i][aniStep]));
                        stp->add(bmp);
                    }
                }
                glSmartBitmap& bmp = sprites.hit;
                bmp.reset();
                // Hit sprites for left/right are consecutive
                bmp.add(getAlternative(natHitIds[rank] + dir, altNatHitIds[rank] + dir));
                stp->add(bmp);
            }
        }
    }

    // BUILDING FLAG ANIMATION (for military buildings)
    /*
        for(const auto aniStep: helpers::range(8))
        {
            glSmartBitmap &bmp = building_flag_cache[aniStep];

            bmp.reset();

            bmp.add(static_cast<glArchivItem_Bitmap_Player *>(getMapTexture(3162+aniStep)));

            int a, b, c, d;
            static_cast<glArchivItem_Bitmap_Player *>(getMapTexture(3162+aniStep))->getVisibleArea(a, b, c, d);
            fprintf(stderr, "%i,%i (%ix%i)\n", a, b, c, d);


            stp->add(bmp);
        }
    */
    // Trees
    for(const auto type : helpers::range(9))
    {
        for(const auto aniStep : helpers::range(15))
        {
            glSmartBitmap& bmp = tree_cache[type][aniStep];

            bmp.reset();

            bmp.add(getMapImage(200 + type * 15 + aniStep));
            bmp.addShadow(getMapImage(350 + type * 15 + aniStep));

            stp->add(bmp);
        }
    }

    // Granite
    for(const auto type : helpers::enumRange<GraniteType>())
    {
        for(const auto size : helpers::range(6))
        {
            glSmartBitmap& bmp = granite_cache[type][size];

            bmp.reset();

            bmp.add(getMapImage(516 + rttr::enumCast(type) * 6 + size));
            bmp.addShadow(getMapImage(616 + rttr::enumCast(type) * 6 + size));

            stp->add(bmp);
        }
    }

    // Grainfields
    for(const auto type : helpers::range(2))
    {
        for(const auto size : helpers::range(4))
        {
            glSmartBitmap& bmp = grainfield_cache[type][size];

            bmp.reset();

            bmp.add(getMapImage(532 + type * 5 + size));
            bmp.addShadow(getMapImage(632 + type * 5 + size));

            stp->add(bmp);
        }
    }

    // Donkeys
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        for(const auto aniStep : helpers::range(8u))
        {
            glSmartBitmap& bmp = getDonkeySprite(dir, aniStep);

            bmp.reset();

            bmp.add(getMapImage(2000 + rttr::enumCast(dir + 3u) * 8 + aniStep));
            bmp.addShadow(getMapImage(2048 + rttr::enumCast(dir) % 3));

            stp->add(bmp);
        }
    }

    // Boats
    for(const auto dir : helpers::EnumRange<Direction>{})
    {
        for(const auto aniStep : helpers::range(8u))
        {
            glSmartBitmap& bmp = getBoatCarrierSprite(dir, aniStep);

            bmp.reset();

            bmp.add(getPlayerImage("boat", rttr::enumCast(dir + 3u) * 8 + aniStep));
            bmp.addShadow(getMapImage(2048 + rttr::enumCast(dir) % 3));

            stp->add(bmp);
        }
    }

    wineaddon::fillCache(*stp);

    // carrier_cache[ware][direction][animation_step][fat]
    glArchivItem_Bob* bobCarrier = getBob("carrier");
    if(!bobCarrier)
        throw std::runtime_error("carrier not found");

    libsiedler2::Archiv& wine_bob_carrier = getArchive("wine_bobs");
    libsiedler2::Archiv& leather_bob_carrier = getArchive("leather_bobs");

    for(bool fat : {true, false})
    {
        for(const auto ware : helpers::EnumRange<GoodType>{})
        {
            for(Direction dir : helpers::EnumRange<Direction>{})
            {
                for(const auto aniStep : helpers::range(8u))
                {
                    glSmartBitmap& bmp = getCarrierSprite(ware, fat, dir, aniStep);
                    bmp.reset();

                    // Japanese shield is missing
                    const unsigned id =
                      rttr::enumCast((ware == GoodType::ShieldJapanese) ? GoodType::ShieldRomans : ware);

                    const libsiedler2::ImgDir imgDir = toImgDir(dir);

                    if(ware == GoodType::Grapes)
                    {
                        const unsigned bodyIdx = static_cast<unsigned>(imgDir) * 8 + aniStep;
                        bmp.add(dynamic_cast<glArchivItem_Bitmap_Player*>(wine_bob_carrier.get(
                          wineaddon::bobIndex[fat ? wineaddon::BobTypes::FAT_CARRIER_CARRYING_GRAPES :
                                                    wineaddon::BobTypes::THIN_CARRIER_CARRYING_GRAPES]
                          + bodyIdx)));
                    } else if(ware == GoodType::Wine)
                    {
                        bmp.add(dynamic_cast<glArchivItem_Bitmap_Player*>(bobCarrier->getBody(fat, imgDir, aniStep)));
                        bmp.add(dynamic_cast<glArchivItem_Bitmap_Player*>(wine_bob_carrier.get(
                          wineaddon::bobIndex[fat ? wineaddon::BobTypes::FAT_CARRIER_CARRYING_WINE :
                                                    wineaddon::BobTypes::THIN_CARRIER_CARRYING_WINE]
                          + static_cast<unsigned>(imgDir))));
                    } else if(leatheraddon::isLeatherAddonGoodType(ware))
                    {
                        const auto carrierEnum = leatheraddon::wareToCarrierBobIndex(ware, fat);
                        const unsigned bodyIdx = static_cast<unsigned>(imgDir) * 8 + aniStep;
                        bmp.add(dynamic_cast<glArchivItem_Bitmap_Player*>(
                          leather_bob_carrier.get(leatheraddon::bobIndex[carrierEnum] + bodyIdx)));
                    } else
                    {
                        bmp.add(dynamic_cast<glArchivItem_Bitmap_Player*>(bobCarrier->getBody(fat, imgDir, aniStep)));
                        auto overlay = bobCarrier->getOverlay(id, fat, imgDir, aniStep);
                        bmp.add(dynamic_cast<glArchivItem_Bitmap_Player*>(overlay.first), overlay.second);
                    }
                    bmp.addShadow(getMapImage(900 + static_cast<unsigned>(imgDir) * 8 + aniStep));

                    stp->add(bmp);
                }
            }
        }
    }

    // gateway animation :)
    {
        const unsigned char startIndex = 248;
        const unsigned char colorCount = 4;

        libsiedler2::ArchivItem_Palette* palette = getPaletteN("pal5");
        auto* image = getMapImage(561);
        auto* shadow = getMapImage(661);

        if((image) && (shadow) && (palette))
        {
            unsigned short width = image->getWidth();
            unsigned short height = image->getHeight();

            std::vector<unsigned char> buffer(width * height, 254);

            image->print(&buffer.front(), width, height, libsiedler2::TextureFormat::Paletted, palette, 0, 0, 0, 0,
                         width, height);

            for(const auto i : helpers::range(colorCount))
            {
                glSmartBitmap& bmp = gateway_cache[i + 1];

                bmp.reset();

                for(const auto x : helpers::range(width))
                {
                    for(const auto y : helpers::range(height))
                    {
                        if(buffer[y * width + x] >= startIndex && buffer[y * width + x] < startIndex + colorCount)
                        {
                            if(++buffer[y * width + x] >= startIndex + colorCount)
                                buffer[y * width + x] = startIndex;
                        }
                    }
                }

                auto bitmap = std::make_unique<glArchivItem_Bitmap_Raw>();
                bitmap->create(width, height, &buffer.front(), width, height, libsiedler2::TextureFormat::Paletted,
                               palette);
                bitmap->setNx(image->getNx());
                bitmap->setNy(image->getNy());

                bmp.add(std::move(bitmap));
                bmp.addShadow(shadow);

                stp->add(bmp);
            }
        } else
        {
            for(const auto i : helpers::range(colorCount))
            {
                glSmartBitmap& bmp = gateway_cache[i + 1];

                bmp.reset();
            }
        }
    }

    if(SETTINGS.video.sharedTextures)
    {
        // generate mega texture
        stp->pack();
    } else
        stp.reset();
}

/**
 *  Extrahiert eine Textur aus den Daten.
 */
std::unique_ptr<glArchivItem_Bitmap> Loader::extractTexture(const glArchivItem_Bitmap& srcImg, const Rect& rect)
{
    Extent texSize = rect.getSize();
    if(texSize.x == 0 && rect.right < srcImg.getWidth())
        texSize.x = srcImg.getWidth() - rect.right;
    if(texSize.y == 0 && rect.bottom < srcImg.getHeight())
        texSize.y = srcImg.getHeight() - rect.bottom;
    libsiedler2::PixelBufferPaletted buffer(texSize.x, texSize.y);

    if(int ec = srcImg.print(buffer, nullptr, 0, 0, rect.left, rect.top))
        throw std::runtime_error(std::string("Error loading texture: ") + libsiedler2::getErrorString(ec));

    std::unique_ptr<glArchivItem_Bitmap> bitmap = std::make_unique<glArchivItem_Bitmap_Raw>();
    if(int ec = bitmap->create(buffer, srcImg.getPalette()))
    {
        throw std::runtime_error(std::string("Error loading texture: ") + libsiedler2::getErrorString(ec));
    }
    return bitmap;
}

/**
 *  Extrahiert mehrere (animierte) Texturen aus den Daten.
 */
std::unique_ptr<libsiedler2::Archiv> Loader::extractAnimatedTexture(const glArchivItem_Bitmap& srcImg, const Rect& rect,
                                                                    uint8_t startIndex, uint8_t colorCount)
{
    Extent texSize = rect.getSize();
    if(texSize.x == 0 && rect.right < srcImg.getWidth())
        texSize.x = srcImg.getWidth() - rect.right;
    if(texSize.y == 0 && rect.bottom < srcImg.getHeight())
        texSize.y = srcImg.getHeight() - rect.bottom;
    libsiedler2::PixelBufferPaletted buffer(texSize.x, texSize.y);

    srcImg.print(buffer, nullptr, 0, 0, rect.left, rect.top);

    auto destination = std::make_unique<libsiedler2::Archiv>();
    libsiedler2::ArchivItem_PaletteAnimation anim;
    anim.isActive = true;
    anim.moveUp = false;
    anim.firstClr = startIndex;
    anim.lastClr = startIndex + colorCount - 1u;
    const libsiedler2::ArchivItem_Palette* curPal = nullptr;
    for(const auto i : helpers::range(colorCount))
    {
        auto newPal = (i == 0) ? clone(srcImg.getPalette()) : anim.apply(*curPal);
        auto bitmap = std::make_unique<glArchivItem_Bitmap_Raw>();
        bitmap->setPalette(std::move(newPal));
        if(int ec = bitmap->create(buffer))
            throw std::runtime_error("Error extracting animated texture: " + libsiedler2::getErrorString(ec));
        curPal = bitmap->getPalette();
        destination->push(std::move(bitmap));
    }
    return destination;
}

bool Loader::load(libsiedler2::Archiv& archive, const bfs::path& path, const libsiedler2::ArchivItem_Palette* palette)
{
    try
    {
        archive = archiveLoader_->load(archiveLocator_->resolve(path), palette);
        return true;
    } catch(const LoadError&)
    {
        return false;
    }
}

bool Loader::load(libsiedler2::Archiv& archive, const ResourceId& resId, const libsiedler2::ArchivItem_Palette* palette)
{
    const ResolvedFile resolvedFile = archiveLocator_->resolve(resId);
    if(!resolvedFile)
    {
        logger_.write(_("Failed to resolve resource %1%\n")) % resId;
        return false;
    }
    try
    {
        archive = archiveLoader_->load(resolvedFile, palette);
        return true;
    } catch(const LoadError&)
    {
        return false;
    }
}

template<typename T>
bool Loader::loadImpl(const T& resIdOrPath, const libsiedler2::ArchivItem_Palette* palette)
{
    const auto resolvedFile = archiveLocator_->resolve(resIdOrPath);
    if(!resolvedFile)
    {
        logger_.write(_("Failed to resolve resource %1%\n")) % resIdOrPath;
        return false;
    }
    FileEntry& entry = files_[ResourceId::make(resIdOrPath)];
    // Do we really need to reload or can we reused the loaded version?
    if(entry.resolvedFile != resolvedFile)
    {
        try
        {
            entry.archive = archiveLoader_->load(resolvedFile, palette);
        } catch(const LoadError&)
        {
            return false;
        }
        // Update how we loaded this
        entry.resolvedFile = resolvedFile;
    }
    RTTR_Assert(!entry.archive.empty());
    return true;
}

bool Loader::load(const bfs::path& path, const libsiedler2::ArchivItem_Palette* palette)
{
    return loadImpl(path, palette);
}

bool Loader::load(const ResourceId& resId, const libsiedler2::ArchivItem_Palette* palette)
{
    return loadImpl(resId, palette);
}

void addDefaultResourceFolders(const RttrConfig& config, ArchiveLocator& locator,
                               const std::vector<Nation>& usedNations, const std::vector<AddonId>& enabledAddons)
{
    locator.clear();
    locator.addAssetFolder(config.expandPath(s25::folders::assetsBase));
    for(Nation nation : usedNations)
    {
        const auto overrideFolder = config.expandPath(s25::folders::assetsNations) / NationNames[nation];
        if(bfs::exists(overrideFolder))
            locator.addOverrideFolder(overrideFolder);
    }
    locator.addOverrideFolder(config.expandPath(s25::folders::assetsOverrides));
    for(AddonId addonId : enabledAddons)
    {
        const auto overrideFolder = config.expandPath(s25::folders::assetsAddons)
                                    / s25util::toStringClassic(static_cast<uint32_t>(addonId), true);
        if(bfs::exists(overrideFolder))
            locator.addOverrideFolder(overrideFolder);
    }
    const bfs::path userOverrides = config.expandPath(s25::folders::assetsUserOverrides);
    if(exists(userOverrides))
        locator.addOverrideFolder(userOverrides);
}

Loader& getGlobalLoader()
{
    static Loader loader{LOG, RTTRCONFIG};
    return loader;
}
