// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// DriverWrapper for drivers linked into the executable (RTTR_STATIC_DRIVERS), e.g. on iOS
// where libraries cannot be loaded at runtime. See extras/staticDrivers.

#ifdef RTTR_STATIC_DRIVERS

#    include "DriverWrapper.h"
#    include "helpers/containerUtils.h"
#    include "s25util/Log.h"
#    include "s25util/error.h"

namespace {

const char* getName(drivers::DriverType type)
{
    return (type == drivers::DriverType::Audio) ? "audio" : "video";
}

std::string getInstanceFunctionSuffix(drivers::DriverType type)
{
    return (type == drivers::DriverType::Audio) ? "AudioInstance" : "VideoInstance";
}

const driver::StaticDriver* findDriver(drivers::DriverType type, const std::string& name)
{
    const auto& drivers = driver::getStaticDrivers();
    const auto it = helpers::findIf(drivers, [type, &name](const driver::StaticDriver& drv) {
        return drv.type == std::string(getName(type)) && (name.empty() || drv.getName() == name);
    });
    return (it == drivers.end()) ? nullptr : &*it;
}
} // namespace

namespace drivers {
DriverWrapper::DriverWrapper() = default;
DriverWrapper::~DriverWrapper() = default;

void DriverWrapper::unload()
{
    staticDriver = nullptr;
}

bool DriverWrapper::load(const DriverType dt, std::string& preference)
{
    unload();
    type = dt;

    staticDriver = findDriver(dt, preference);
    // Use first driver of this type
    if(!staticDriver)
        staticDriver = findDriver(dt, "");

    if(!staticDriver)
    {
        s25util::fatal_error("No statically linked driver found");
        return false;
    }
    // Store the name of the loaded driver, also when the preference was empty
    preference = staticDriver->getName();
    return true;
}

bool DriverWrapper::isLoaded() const
{
    return staticDriver != nullptr;
}

driver::StaticDriverFunction DriverWrapper::getStaticFunction(const std::string& name) const
{
    if(!staticDriver)
        return nullptr;
    const std::string suffix = getInstanceFunctionSuffix(type);
    if(name == "Create" + suffix)
        return staticDriver->createInstance;
    if(name == "Free" + suffix)
        return staticDriver->freeInstance;
    if(name == "GetDriverName")
        return reinterpret_cast<driver::StaticDriverFunction>(staticDriver->getName);
    return nullptr;
}

std::vector<DriverWrapper::DriverItem> DriverWrapper::loadDriverList(const DriverType dt)
{
    std::vector<DriverItem> driver_list;
    for(const driver::StaticDriver& drv : driver::getStaticDrivers())
    {
        if(drv.type == std::string(getName(dt)))
            driver_list.push_back(DriverItem(bfs::path(), drv.getName()));
    }
    LOG.write("%u statically linked %s drivers found!\n") % driver_list.size() % getName(dt);
    return driver_list;
}
} // namespace drivers

#endif // RTTR_STATIC_DRIVERS
