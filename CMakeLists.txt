cmake_minimum_required(VERSION 3.24)

project(HalfstarStudio VERSION 2026.0.3 DESCRIPTION "Music production workstation" LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ccache, when it is installed: files that did not change are not compiled again, even after a
# clean build (Visual Studio projects cannot use it, Ninja and Makefiles can)
if(NOT CMAKE_GENERATOR MATCHES "Visual Studio" AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(HALFSTAR_CCACHE ccache)
    if(HALFSTAR_CCACHE)
        message(STATUS "[Halfstar] Compiling with ccache")
        set(CMAKE_C_COMPILER_LAUNCHER ${HALFSTAR_CCACHE})
        set(CMAKE_CXX_COMPILER_LAUNCHER ${HALFSTAR_CCACHE})
    endif()
endif()

if(MSVC)
    add_compile_options(/utf-8)
    if(CMAKE_GENERATOR MATCHES "Visual Studio")
        add_compile_options(/MP)
    endif()
    # Release builds keep PDB symbols (readable crash stacks), without slowing the code down.
    # /Z7 leaves them in the object files until the link, so that these can be cached.
    add_compile_options($<$<CONFIG:Release>:/Z7>)
    add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
    # Dynamic CRT everywhere (Qt is built with /MD)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()

option(HALFSTAR_WITH_VST3 "Enable VST3 plugin hosting and the native VST3 plugins (required for the built-in instruments and effects)" ON)
option(HALFSTAR_WITH_VST2 "Enable VST2 plugin hosting, through a free description of the interface" ON)
option(HALFSTAR_WITH_MP3  "Enable MP3 export (LAME)" ON)
option(HALFSTAR_BUILD_TOOLS "Build the installer, launcher and packaging tool" ON)
# Version shown in the app and used by the updater (release builds pass the git tag)
# Versions follow the year: <year>.<major>.<patch> (2026.0.1 is the first beta)
if(NOT DEFINED HALFSTAR_VERSION_STRING)      # the release build gives it
    set(HALFSTAR_VERSION_STRING "${PROJECT_VERSION}")
endif()
set(HALFSTAR_CHANNEL "Beta" CACHE STRING "Release channel shown in the app (Beta, Stable…)")

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)

# 1) Qt: downloaded automatically on Windows (see cmake/FetchQt.cmake)
include(FetchQt)
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network Qml Quick QuickControls2)
set(CMAKE_AUTOMOC ON)

# 2) Every other library through FetchContent
include(Dependencies)

# Windows version resource (icon + version), shared by every executable
if(WIN32)
    string(REGEX MATCHALL "[0-9]+" _v "${HALFSTAR_VERSION_STRING}.0.0.0")
    list(SUBLIST _v 0 4 _v)
    string(JOIN "," HALFSTAR_VERSION_COMMAS ${_v})
    set(HALFSTAR_RESOURCES ${CMAKE_SOURCE_DIR}/resources)
    configure_file(${CMAKE_SOURCE_DIR}/resources/halfstar.rc.in ${CMAKE_BINARY_DIR}/halfstar.rc @ONLY)
    set(HALFSTAR_RC ${CMAKE_BINARY_DIR}/halfstar.rc)
endif()

add_subdirectory(Plugins)
add_subdirectory(src)
if(HALFSTAR_BUILD_TOOLS)
    add_subdirectory(tools)
endif()
