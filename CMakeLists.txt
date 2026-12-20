cmake_minimum_required(VERSION 3.24)

project(HalfstarStudio VERSION 0.1.0 DESCRIPTION "Station de production musicale" LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if(MSVC)
    add_compile_options(/utf-8 /MP)
    # Runtime dynamique partout (Qt est compilé avec /MD)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()

option(HALFSTAR_WITH_VST3 "Activer l'hébergement de plugins VST3" ON)
option(HALFSTAR_WITH_MP3  "Activer l'export MP3 (LAME)" ON)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)

# 1) Qt : téléchargé automatiquement sous Windows (voir cmake/FetchQt.cmake)
include(FetchQt)
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets)
set(CMAKE_AUTOMOC ON)

# 2) Toutes les autres bibliothèques via FetchContent
include(Dependencies)

add_subdirectory(src)
