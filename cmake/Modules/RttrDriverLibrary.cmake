# Copyright (C) 2005 - 2026 Settlers Freaks <sf-team at siedler25.org>
#
# SPDX-License-Identifier: GPL-2.0-or-later

# Add a driver library of the given type ("video" or "audio")
# By default this is a shared library loaded at runtime by the DriverWrapper.
# With RTTR_STATIC_DRIVERS it is a static library registered in rttrStaticDrivers (see extras/staticDrivers)
# for platforms which cannot load libraries at runtime (e.g. iOS).
function(rttr_add_driver_library name type)
    if(NOT type MATCHES "^(video|audio)$")
        message(FATAL_ERROR "Invalid driver type '${type}' for ${name}")
    endif()
    if(RTTR_STATIC_DRIVERS)
        add_library(${name} STATIC ${ARGN})
        # All drivers define the same C functions. Prefix them with the target name to avoid clashes.
        if(type STREQUAL "video")
            set(typeName Video)
        else()
            set(typeName Audio)
        endif()
        target_compile_definitions(${name} PRIVATE
            GetDriverName=${name}_GetDriverName
            Create${typeName}Instance=${name}_Create${typeName}Instance
            Free${typeName}Instance=${name}_Free${typeName}Instance
        )
        set_property(GLOBAL APPEND PROPERTY RTTR_STATIC_DRIVERS_LIST "${type}:${name}")
    else()
        add_library(${name} SHARED ${RTTR_DRIVER_INTERFACE} ${ARGN})
    endif()
endfunction()

# Install a driver library added by rttr_add_driver_library. Static drivers are part of the executable.
function(rttr_install_driver_library name type)
    if(NOT RTTR_STATIC_DRIVERS)
        install(TARGETS ${name}
          RUNTIME DESTINATION ${RTTR_DRIVERDIR}/${type}
          LIBRARY DESTINATION ${RTTR_DRIVERDIR}/${type}
        )
    endif()
endfunction()
