cmake_minimum_required(VERSION 3.24)

project(HalfstarStudio VERSION 2026.0.2 DESCRIPTION "Music production workstation" LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if(MSVC)
    add_compile_options(/utf-8 /MP)
    # Release builds keep PDB symbols (readable crash stacks), without slowing the code down
    add_compile_options($<$<CONFIG:Release>:/Zi>)
    add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
    # Dynamic CRT everywhere (Qt is built with /MD)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()

option(HALFSTAR_WITH_VST3 "Enable VST3 plugin hosting and the native VST3 plugins (required for the built-in instruments and effects)" ON)
option(HALFSTAR_WITH_MP3  "Enable MP3 export (LAME)" ON)
option(HALFSTAR_BUILD_TOOLS "Build the installer, launcher and packaging tool" ON)
# Version shown in the app and used by the updater (release builds pass the git tag)
# Versions follow the year: <year>.<major>.<patch> (2026.0.1 is the first beta)
set(HALFSTAR_VERSION_STRING "${PROJECT_VERSION}" CACHE STRING "Application version")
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
