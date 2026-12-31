cmake_minimum_required(VERSION 3.16)

# Use the library from this repository
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../..")

# Firmware version from git (tools/version.py): v1.0.0 on the tag, v1.0.0+12 twelve commits later.
# Computed when CMake configures: "idf.py reconfigure" refreshes it locally. The CI gives it with
# -DRF32_VERSION=... (git is not usable in its build container).
if(NOT RF32_VERSION)
    if(NOT PYTHON)
        find_program(PYTHON NAMES python python3)
    endif()
    execute_process(COMMAND ${PYTHON} "${CMAKE_CURRENT_LIST_DIR}/../../tools/version.py"
                    OUTPUT_VARIABLE RF32_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()
set(PROJECT_VER "${RF32_VERSION}")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(rf32-esp32)
