# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      CMakeLists.txt
#       Purpose :   ESP-IDF project : the application (main component) and the library
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

cmake_minimum_required(VERSION 3.16)

list(APPEND EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../library)            # PlatformIO has put the
                                                                                    # application there.

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
#
#       A fixed version, so ESP-IDF doesn't run "git describe" (which fails in a repository
#       with no commits yet). The git commit is in commit.h, made by the library.
#
set(PROJECT_VER "1")

if (DEFINED ENV{APPNAME})
    project($ENV{APPNAME})
else()
    project(application)
endif()
