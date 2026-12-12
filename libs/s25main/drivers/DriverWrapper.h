// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef RTTR_STATIC_DRIVERS
#    include "driver/StaticDriver.h"
#else
#    include <boost/dll/shared_library.hpp>
#endif
#include <boost/filesystem/path.hpp>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace bfs = boost::filesystem;

namespace drivers {

enum class DriverType
{
    Video,
    Audio
};

class DriverWrapper
{
public:
    class DriverItem
    {
    public:
        DriverItem(bfs::path file, std::string name) : file(std::move(file)), name(std::move(name)) {}
        const bfs::path& getFile() const { return file; }
        const std::string& getName() const { return name; }

    private:
        bfs::path file;
        std::string name;
    };

    DriverWrapper();
    ~DriverWrapper();
    /// Läd einen Treiber in die Treiber DLL, versucht, "preference" zu nehmen
    bool load(DriverType dt, std::string& preference);
    /// Gibt eine Treiber-Handle wieder frei
    void unload();
    bool isLoaded() const;
    template<typename T>
    T* getFunction(const std::string& name)
    {
#ifdef RTTR_STATIC_DRIVERS
        return reinterpret_cast<T*>(getStaticFunction(name));
#else
        return dll.get<T>(name);
#endif
    }

    /// Läd eine Liste von verfügbaren Treibern
    static std::vector<DriverItem> loadDriverList(DriverType dt);

private:
#ifdef RTTR_STATIC_DRIVERS
    DriverType type = DriverType::Video;
    const driver::StaticDriver* staticDriver = nullptr;
    driver::StaticDriverFunction getStaticFunction(const std::string& name) const;
#else
    boost::dll::shared_library dll;
    /// Checks if the library is valid. Puts either the name or the error message into nameOrError
    static bool checkLibrary(const bfs::path& path, DriverType dt, std::string& nameOrError);
#endif
};
} // namespace drivers
