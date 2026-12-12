// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DriverWrapper.h"
#include "ListDir.h"
#include "RttrConfig.h"
#include "driver/DriverInterfaceVersion.h"
#include "driver/Interface.h"
#include "files.h"
#include "helpers/LSANUtils.h"
#include "helpers/containerUtils.h"
#include "mygettext/mygettext.h"
#include "s25util/Log.h"
#include "s25util/error.h"
#include <array>

#ifndef RTTR_STATIC_DRIVERS // See DriverWrapperStatic.cpp

namespace dll = boost::dll;

namespace {

std::string getName(drivers::DriverType type)
{
    return (type == drivers::DriverType::Audio) ? "audio" : "video";
}
auto tryLoadLibrary(const bfs::path& filepath)
{
    boost::system::error_code ec;
    rttr::ScopedLeakDisabler _;
    return dll::shared_library(filepath, ec, dll::load_mode::rtld_lazy);
}
} // namespace

namespace drivers {
DriverWrapper::DriverWrapper() = default;
DriverWrapper::~DriverWrapper() = default;

void DriverWrapper::unload()
{
    dll.unload();
}

bool DriverWrapper::load(const DriverType dt, std::string& preference)
{
    // ggf. aufräumen vorher
    unload();

    /// Verfügbare Treiber auflisten
    std::vector<DriverItem> drivers = loadDriverList(dt);

    LOG.write("%u %s drivers found!\n") % drivers.size() % getName(dt);

    // Welche gefunden?
    if(drivers.empty())
        return false;

    /// Suche, ob der Treiber dabei ist, den wir wünschen
    const auto it = helpers::findIf(drivers, [preference](const auto& it) { return it.getName() == preference; });
    if(it != drivers.end())
    {
        // Dann den gleich nehmen
        dll = tryLoadLibrary(it->getFile());
    }

    // ersten Treiber laden
    if(!dll)
    {
        dll = tryLoadLibrary(drivers.front().getFile());
        // Standardwert zuweisen
        preference = drivers.front().getName();
    }

    if(!dll)
    {
        s25util::fatal_error("Could not load driver library");
        return false;
    }

    return true;
}

bool DriverWrapper::isLoaded() const
{
    return dll.is_loaded();
}

bool DriverWrapper::checkLibrary(const bfs::path& path, DriverType dt, std::string& nameOrError)
{
    auto dll = tryLoadLibrary(path);

    if(!dll)
    {
        nameOrError = _("Failed to load library. Check dependencies!");
        return false;
    }

    auto GetDriverAPIVersion = dll.get<GetDriverAPIVersion_t>("GetDriverAPIVersion");
    if(!GetDriverAPIVersion)
    {
        nameOrError = _("Not a RTTR driver library!");
        return false;
    }
    if(GetDriverAPIVersion() != DRIVERAPIVERSION)
    {
        nameOrError = _("Invalid API version!");
        return false;
    }

    auto GetDriverName = dll.get<GetDriverName_t>("GetDriverName");
    std::string createName, freeName;
    if(dt == DriverType::Video)
    {
        createName = "CreateVideoInstance";
        freeName = "FreeVideoInstance";
    } else
    {
        createName = "CreateAudioInstance";
        freeName = "FreeAudioInstance";
    }

    if(!GetDriverName || !dll.has(createName) || !dll.has(freeName))
    {
        nameOrError = _("Missing required API function");
        return false;
    }

    nameOrError = GetDriverName();
    return true;
}

std::vector<DriverWrapper::DriverItem> DriverWrapper::loadDriverList(const DriverType dt)
{
    std::vector<DriverItem> driverList;

    const auto driverDir = RTTRCONFIG.expandPath(s25::folders::driver) / getName(dt);
    std::string extension =
#    ifdef _WIN32
      "dll";
#    else
#        ifdef __APPLE__
      "dylib";
#        else
      "so";
#        endif // !__APPLE__
#    endif     // !_WIN32

    LOG.write(_("Searching for drivers in %s\n")) % driverDir;
    const std::vector<boost::filesystem::path> driverFiles = listDir(driverDir, extension, false);

    for(const auto& path : driverFiles)
    {
#    ifdef _WIN32
        // check filename for "rls_*" / "dbg_*", to allow not specialized drivers (for cygwin builds)
        const std::string filename = path.filename().string();
        const std::array<std::string, 2> blacklistedPrefixes =
#        ifdef _DEBUG
          {"rls_", "Release_"};
#        else
          {"dbg_", "Debug_"};
#        endif
        const bool isBlacklisted = helpers::containsIf(blacklistedPrefixes, [&filename](const std::string& prefix) {
            return filename.substr(0, prefix.length()) == prefix;
        });
        if(isBlacklisted)
            continue;
#    endif
        std::string nameOrError;
        if(!checkLibrary(path, dt, nameOrError))
            LOG.write(_("Skipping %s: %s\n")) % path % nameOrError;
        else
            driverList.push_back(DriverItem(path, nameOrError));
    }
    return driverList;
}
} // namespace drivers

#endif // !RTTR_STATIC_DRIVERS
