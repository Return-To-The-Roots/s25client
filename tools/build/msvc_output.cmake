# Included after project() so the normalized prefix overrides compiler detection.
if(MSVC)
    find_program(RTTR_MSVC_PYTHON NAMES python REQUIRED)
    set(CMAKE_C_COMPILER_LAUNCHER "${RTTR_MSVC_PYTHON};${CMAKE_CURRENT_LIST_DIR}/msvc_output.py" CACHE STRING "Normalize localized MSVC output" FORCE)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${RTTR_MSVC_PYTHON};${CMAKE_CURRENT_LIST_DIR}/msvc_output.py" CACHE STRING "Normalize localized MSVC output" FORCE)
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "Note: including file: ")
    set(CMAKE_C_CL_SHOWINCLUDES_PREFIX "Note: including file: ")
    set(CMAKE_CXX_CL_SHOWINCLUDES_PREFIX "Note: including file: ")
endif()
