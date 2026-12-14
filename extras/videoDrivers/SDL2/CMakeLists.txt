# Copyright (C) 2005 - 2024 Settlers Freaks <sf-team at siedler25.org>
#
# SPDX-License-Identifier: GPL-2.0-or-later

set(SDL2_BUILDING_LIBRARY ON)
find_package(SDL2 2.0.5)

if(SDL2_FOUND)
    rttr_add_driver_library(videoSDL2 video VideoSDL2.cpp VideoSDL2.h icon.h icon.cpp)
    if(RTTR_TOUCH_UI)
        target_sources(videoSDL2 PRIVATE TouchPinch.cpp TouchPinch.h)
        target_compile_definitions(videoSDL2 PRIVATE RTTR_TOUCH_UI)
    endif()
    if(IOS)
        # Background execution needs UIKit and AVFoundation (Objective-C++)
        enable_language(OBJCXX)
        target_sources(videoSDL2 PRIVATE iosBackground.h iosBackground.mm iosDisplayLoop.h iosDisplayLoop.mm
                                         iosMetalPresenter.h iosMetalPresenter.mm iosScreen.h iosScreen.mm)
        set_source_files_properties(iosBackground.mm iosDisplayLoop.mm iosMetalPresenter.mm iosScreen.mm
                                    PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    endif()

    if(RTTR_OPENGL STREQUAL "GL4ES")
        if(NOT TARGET GL)
            message(STATUS "Fetching gl4es from repository...")
            include(FetchContent)
            FetchContent_Declare(
              gl4es
              GIT_REPOSITORY https://github.com/ptitSeb/gl4es
              GIT_TAG master
            )
            FetchContent_MakeAvailable(gl4es)
            target_include_directories(videoSDL2 PRIVATE
              ${gl4es_SOURCE_DIR}/include
            )
        endif()
        # gl4es generates "GL" library
        target_link_libraries(videoSDL2 PRIVATE videodrv s25util::common glad Boost::nowide SDL2::SDL2 GL)
    else()
        target_link_libraries(videoSDL2 PRIVATE videodrv s25util::common glad Boost::nowide SDL2::SDL2)
    endif()
    enable_warnings(videoSDL2)

    if(WIN32)
        include(GatherDll)
        gather_dll_by_name(SDL2 SDL2.dll)
    endif()

    rttr_install_driver_library(videoSDL2 video)
    add_dependencies(drivers videoSDL2)
endif()
