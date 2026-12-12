# Copyright (C) 2005 - 2026 Settlers Freaks <sf-team at siedler25.org>
#
# SPDX-License-Identifier: GPL-2.0-or-later

# Registry of all drivers added with rttr_add_driver_library when RTTR_STATIC_DRIVERS is ON.
# Must be added after all driver directories.

get_property(staticDrivers GLOBAL PROPERTY RTTR_STATIC_DRIVERS_LIST)

set(RTTR_STATIC_DRIVER_DECLARATIONS "")
set(RTTR_STATIC_DRIVER_ENTRIES "")
set(driverTargets "")
foreach(entry IN LISTS staticDrivers)
    string(REPLACE ":" ";" entry "${entry}")
    list(GET entry 0 type)
    list(GET entry 1 name)
    if(type STREQUAL "video")
        set(typeName Video)
    else()
        set(typeName Audio)
    endif()
    string(APPEND RTTR_STATIC_DRIVER_DECLARATIONS
        "extern \"C\" GetDriverName_t ${name}_GetDriverName;\n"
        "extern \"C\" decltype(Create${typeName}Instance) ${name}_Create${typeName}Instance;\n"
        "extern \"C\" decltype(Free${typeName}Instance) ${name}_Free${typeName}Instance;\n"
    )
    string(APPEND RTTR_STATIC_DRIVER_ENTRIES
        "      {\"${type}\", &${name}_GetDriverName, "
        "reinterpret_cast<StaticDriverFunction>(&${name}_Create${typeName}Instance), "
        "reinterpret_cast<StaticDriverFunction>(&${name}_Free${typeName}Instance)},\n"
    )
    list(APPEND driverTargets ${name})
    message(STATUS "Linking ${type} driver ${name} statically")
endforeach()

configure_file(StaticDrivers.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/StaticDrivers.cpp @ONLY)
add_library(rttrStaticDrivers STATIC ${CMAKE_CURRENT_BINARY_DIR}/StaticDrivers.cpp)
target_link_libraries(rttrStaticDrivers PUBLIC driver s25Common PRIVATE ${driverTargets})
