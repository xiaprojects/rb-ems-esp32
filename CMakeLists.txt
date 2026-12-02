# This file is part of RB. AGPL-3.0, (C) XIAPROJECTS SRL. See LICENSE.
cmake_minimum_required(VERSION 3.16)

# REQ-GEN-103: firmware version from version.txt, build id from git
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/version.txt" EMS_VERSION_STR LIMIT_COUNT 1)
set(PROJECT_VER "${EMS_VERSION_STR}")
execute_process(COMMAND git rev-parse --short=7 HEAD
                WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
                OUTPUT_VARIABLE EMS_GIT_HASH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT EMS_GIT_HASH)
    set(EMS_GIT_HASH "nogit")
endif()
add_compile_definitions(EMS_FW_VERSION="${EMS_VERSION_STR}" EMS_FW_BUILD="${EMS_GIT_HASH}")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(rb-ems-esp32)
