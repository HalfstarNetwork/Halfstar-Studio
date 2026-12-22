# Third-party libraries, all downloaded automatically by CMake.
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

# ---------------------------------------------------------------------------
# QWindowKit: frameless main window with native resizing, snapping (Snap
# Layouts on Windows 11), shadows and rounded corners — Apache 2.0
# ---------------------------------------------------------------------------
set(QWINDOWKIT_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(QWINDOWKIT_BUILD_WIDGETS OFF CACHE BOOL "" FORCE)
set(QWINDOWKIT_BUILD_QUICK ON CACHE BOOL "" FORCE)
set(QWINDOWKIT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QWINDOWKIT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(QWINDOWKIT_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(qwindowkit
    GIT_REPOSITORY https://github.com/stdware/qwindowkit.git
    GIT_TAG        1.5.0
    GIT_SHALLOW    ON
    GIT_SUBMODULES_RECURSE ON
    PATCH_COMMAND  ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_LIST_DIR}/patches/qwindowkit-wayland.cmake)
FetchContent_MakeAvailable(qwindowkit)

# ---------------------------------------------------------------------------
# miniaudio: audio I/O (WASAPI on Windows) + WAV/MP3/FLAC decoding
# ---------------------------------------------------------------------------
FetchContent_Declare(miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG        0.11.26
    GIT_SHALLOW    ON
    SOURCE_SUBDIR  _no_cmake)
FetchContent_MakeAvailable(miniaudio)
add_library(miniaudio_impl STATIC ${CMAKE_SOURCE_DIR}/src/audio/miniaudio_impl.c)
target_include_directories(miniaudio_impl PUBLIC ${miniaudio_SOURCE_DIR})
target_compile_definitions(miniaudio_impl PUBLIC MA_NO_ENGINE MA_NO_NODE_GRAPH MA_NO_GENERATION)
if(UNIX AND NOT APPLE)
    target_link_libraries(miniaudio_impl PUBLIC dl pthread m)
endif()

# ---------------------------------------------------------------------------
# miniz: zip archives (community packs, project backups)
# ---------------------------------------------------------------------------
FetchContent_Declare(miniz
    GIT_REPOSITORY https://github.com/richgel999/miniz.git
    GIT_TAG        3.0.2
    GIT_SHALLOW    ON
    SOURCE_SUBDIR  _no_cmake)
FetchContent_MakeAvailable(miniz)
if(NOT TARGET miniz)
    file(WRITE ${CMAKE_BINARY_DIR}/miniz/miniz_export.h "#define MINIZ_EXPORT\n")
    add_library(miniz STATIC ${miniz_SOURCE_DIR}/miniz.c ${miniz_SOURCE_DIR}/miniz_zip.c ${miniz_SOURCE_DIR}/miniz_tinfl.c ${miniz_SOURCE_DIR}/miniz_tdef.c)
    target_include_directories(miniz PUBLIC ${miniz_SOURCE_DIR} ${CMAKE_BINARY_DIR}/miniz)
    set_target_properties(miniz PROPERTIES AUTOMOC OFF)
endif()

# ---------------------------------------------------------------------------
# RtMidi: MIDI keyboards and controllers (WinMM on Windows, ALSA on Linux)
# ---------------------------------------------------------------------------
set(_hs_shared ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(RTMIDI_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(RTMIDI_API_JACK OFF CACHE BOOL "" FORCE)
FetchContent_Declare(rtmidi
    GIT_REPOSITORY https://github.com/thestk/rtmidi.git
    GIT_TAG        6.0.0
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(rtmidi)
set(BUILD_SHARED_LIBS ${_hs_shared} CACHE BOOL "" FORCE)
if(MSVC)
    target_compile_options(rtmidi PRIVATE /w)
endif()

# ---------------------------------------------------------------------------
# Signalsmith Stretch: high-quality time-stretch / pitch-shift (loops at project tempo)
# ---------------------------------------------------------------------------
FetchContent_Declare(signalsmith_stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG        1.4.0
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(signalsmith_stretch)

# ---------------------------------------------------------------------------
# LAME: MP3 encoder
# ---------------------------------------------------------------------------
if(HALFSTAR_WITH_MP3)
    FetchContent_Declare(lame
        GIT_REPOSITORY https://github.com/rbrito/lame.git
        GIT_TAG        af984672a95bb0eedc9f3193604e269c97cca162
        SOURCE_SUBDIR  _no_cmake)
    FetchContent_MakeAvailable(lame)
    file(GLOB _lame_src ${lame_SOURCE_DIR}/libmp3lame/*.c)
    # Shared library (DLL) to comply with LAME's LGPL (user-replaceable)
    add_library(mp3lame SHARED ${_lame_src})
    set_target_properties(mp3lame PROPERTIES
        WINDOWS_EXPORT_ALL_SYMBOLS ON
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    target_include_directories(mp3lame
        PUBLIC  ${lame_SOURCE_DIR}/include
        PRIVATE ${lame_SOURCE_DIR}/libmp3lame ${CMAKE_SOURCE_DIR}/cmake/lame)
    target_compile_definitions(mp3lame PRIVATE HAVE_CONFIG_H _CRT_SECURE_NO_WARNINGS)
    if(MSVC)
        target_compile_options(mp3lame PRIVATE /w)
    else()
        target_compile_options(mp3lame PRIVATE -w)
    endif()
endif()

# ---------------------------------------------------------------------------
# VST2 interface, described independently of Steinberg's SDK (BSD-3-Clause): VST2 plugin hosting
# ---------------------------------------------------------------------------
if(HALFSTAR_WITH_VST2)
    FetchContent_Declare(vst2sdk
        GIT_REPOSITORY https://github.com/Xaymar/vst2sdk.git
        GIT_TAG        339d4f31590bf77c0d0d248e09a380ac6285e069
        SOURCE_SUBDIR  _no_cmake)
    FetchContent_MakeAvailable(vst2sdk)
    add_library(vst2_interface INTERFACE)
    target_include_directories(vst2_interface SYSTEM INTERFACE ${vst2sdk_SOURCE_DIR}/include)
endif()

# ---------------------------------------------------------------------------
# VST3 SDK (MIT licensed since 3.8): VST3 plugin hosting
# ---------------------------------------------------------------------------
if(HALFSTAR_WITH_VST3)
    FetchContent_Declare(vst3sdk
        GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
        GIT_TAG        v3.8.0_build_66
        GIT_SHALLOW    ON
        GIT_SUBMODULES base pluginterfaces public.sdk
        SOURCE_SUBDIR  _no_cmake)
    FetchContent_MakeAvailable(vst3sdk)
    set(VST3_SDK_ROOT ${vst3sdk_SOURCE_DIR})
    set(_sdk ${VST3_SDK_ROOT}/public.sdk/source)
    set(_vst3_host_src
        ${_sdk}/vst/hosting/module.cpp
        ${_sdk}/vst/hosting/hostclasses.cpp
        ${_sdk}/vst/hosting/pluginterfacesupport.cpp
        ${_sdk}/vst/hosting/plugprovider.cpp
        ${_sdk}/vst/hosting/processdata.cpp
        ${_sdk}/vst/hosting/parameterchanges.cpp
        ${_sdk}/vst/hosting/eventlist.cpp
        ${_sdk}/vst/hosting/connectionproxy.cpp
        ${_sdk}/vst/utility/stringconvert.cpp
        ${_sdk}/vst/vstinitiids.cpp
        ${_sdk}/common/memorystream.cpp
        ${_sdk}/common/commonstringconvert.cpp
        ${_sdk}/common/commoniids.cpp
        ${VST3_SDK_ROOT}/pluginterfaces/base/coreiids.cpp
        ${VST3_SDK_ROOT}/pluginterfaces/base/funknown.cpp
        ${VST3_SDK_ROOT}/pluginterfaces/base/ustring.cpp
        ${VST3_SDK_ROOT}/base/source/fobject.cpp
        ${VST3_SDK_ROOT}/base/source/fstring.cpp
        ${VST3_SDK_ROOT}/base/source/fdebug.cpp
        ${VST3_SDK_ROOT}/base/source/updatehandler.cpp
        ${VST3_SDK_ROOT}/base/source/baseiids.cpp
        ${VST3_SDK_ROOT}/base/thread/source/flock.cpp)
    if(WIN32)
        list(APPEND _vst3_host_src ${_sdk}/vst/hosting/module_win32.cpp ${_sdk}/common/threadchecker_win32.cpp)
    elseif(APPLE)
        list(APPEND _vst3_host_src ${_sdk}/vst/hosting/module_mac.mm ${_sdk}/common/threadchecker_mac.mm)
    else()
        list(APPEND _vst3_host_src ${_sdk}/vst/hosting/module_linux.cpp ${_sdk}/common/threadchecker_linux.cpp)
    endif()
    add_library(vst3host STATIC ${_vst3_host_src})
    # The SDK hosting code relies on C++17 std::filesystem::path::u8string() returning std::string
    set_target_properties(vst3host PROPERTIES CXX_STANDARD 17)
    target_include_directories(vst3host PUBLIC ${VST3_SDK_ROOT})
    target_compile_definitions(vst3host PUBLIC $<IF:$<CONFIG:Debug>,DEVELOPMENT=1,RELEASE=1>)
    if(MSVC)
        target_compile_options(vst3host PRIVATE /w)
    else()
        target_compile_options(vst3host PRIVATE -w)
    endif()
    if(WIN32)
        target_link_libraries(vst3host PUBLIC ole32 shell32)
    elseif(UNIX AND NOT APPLE)
        target_link_libraries(vst3host PUBLIC dl stdc++fs)
    endif()
endif()
