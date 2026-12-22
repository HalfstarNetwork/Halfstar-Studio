# Halfstar Studio plugins
#
# Every folder below Plugins/<Category>/<PluginName>/ is a plugin, described by
# <PluginName>.hsplugin (see Plugins/README.md). Plugins are built next to the
# application, in <bin>/Plugins/<Category>/<PluginName>/, with the same layout.
#
#   Instruments/, Effects/  native VST3 plugins (usable in any VST3 host too)
#   Tools/                  editor modules (composition tools, file formats)
#   Content/                sound libraries, preset banks and project templates

include_guard(GLOBAL)

# Where plugins are staged: next to the executable, per configuration
if(CMAKE_CONFIGURATION_TYPES)
    set(HALFSTAR_PLUGINS_STAGE "${CMAKE_BINARY_DIR}/bin/$<CONFIG>/Plugins")
else()
    set(HALFSTAR_PLUGINS_STAGE "${CMAKE_BINARY_DIR}/bin/Plugins")
endif()
set(HALFSTAR_PLUGIN_TARGETS "" CACHE INTERNAL "")

if(WIN32)
    set(_vst3_arch "x86_64-win")
elseif(APPLE)
    set(_vst3_arch "MacOS")
else()
    set(_vst3_arch "${CMAKE_SYSTEM_PROCESSOR}-linux")
endif()

# ---------------------------------------------------------------------------
# Halfstar Plugin Kit (header-only part)
# ---------------------------------------------------------------------------
add_library(halfstar_plugin_kit INTERFACE)
target_include_directories(halfstar_plugin_kit INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/SDK/Include)

# Copies a plugin's descriptor and Content/ folder to the stage
function(_halfstar_stage_plugin target category folder)
    set(_src ${CMAKE_CURRENT_SOURCE_DIR})
    set(_dst "${HALFSTAR_PLUGINS_STAGE}/${category}/${folder}")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_dst}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_src}/${folder}.hsplugin" "${_dst}/${folder}.hsplugin"
        VERBATIM)
    # an edited descriptor is staged again on the next build
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${_src}/${folder}.hsplugin")
    if(EXISTS ${_src}/Content)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${_src}/Content" "${_dst}/Content"
            VERBATIM)
    endif()
endfunction()

# halfstar_add_sound_library(<Folder> CATEGORY <Category> SOURCES <files>)
# A content plugin whose sounds are synthesized at build time. The sources implement
# halfstar::soundgen::sounds() with the voices of halfstar/soundgen/Voices.h.
set(HALFSTAR_SOUNDGEN_MAIN ${CMAKE_CURRENT_SOURCE_DIR}/SDK/SoundGen/SoundGen.cpp)
function(halfstar_add_sound_library folder)
    cmake_parse_arguments(A "" "CATEGORY" "SOURCES" ${ARGN})
    set(_tool "HsSoundGen_${folder}")
    add_executable(${_tool} ${HALFSTAR_SOUNDGEN_MAIN} ${A_SOURCES})
    target_link_libraries(${_tool} PRIVATE halfstar_plugin_kit)
    set_target_properties(${_tool} PROPERTIES CXX_STANDARD 20 AUTOMOC OFF FOLDER "Plugins/SDK"
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
    if(MSVC)
        target_compile_definitions(${_tool} PRIVATE _USE_MATH_DEFINES NOMINMAX _SILENCE_ALL_CXX20_DEPRECATION_WARNINGS _CRT_SECURE_NO_WARNINGS)
    endif()
    set(_gen ${CMAKE_CURRENT_BINARY_DIR}/Sounds)
    add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/sounds.stamp
        COMMAND $<TARGET_FILE:${_tool}> ${_gen}
        COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_CURRENT_BINARY_DIR}/sounds.stamp
        DEPENDS ${_tool}
        COMMENT "Rendering the ${folder} sound library"
        VERBATIM)
    set(target "HsContent_${folder}")
    add_custom_target(${target} ALL
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/sounds.stamp
        SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/${folder}.hsplugin)
    set_target_properties(${target} PROPERTIES FOLDER "Plugins/${A_CATEGORY}")
    _halfstar_stage_plugin(${target} ${A_CATEGORY} ${folder})
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${_gen}" "${HALFSTAR_PLUGINS_STAGE}/${A_CATEGORY}/${folder}/Content/Sounds"
        VERBATIM)
    set(HALFSTAR_PLUGIN_TARGETS ${HALFSTAR_PLUGIN_TARGETS} ${target} CACHE INTERNAL "")
endfunction()

# halfstar_add_module(<Folder> CATEGORY <Category> SOURCES ... [LIBRARIES ...])
# An editor module, compiled into the application and started when enabled
function(halfstar_add_module folder)
    cmake_parse_arguments(A "" "CATEGORY" "SOURCES;LIBRARIES;QML" ${ARGN})
    foreach(_q IN LISTS A_QML)      # drawn by the plugin: see PluginView in core/Extensions.h
        set_property(GLOBAL APPEND PROPERTY HALFSTAR_MODULE_QML ${CMAKE_CURRENT_SOURCE_DIR}/${_q})
    endforeach()
    set(_abs "")
    foreach(_s IN LISTS A_SOURCES)
        list(APPEND _abs ${CMAKE_CURRENT_SOURCE_DIR}/${_s})
    endforeach()
    set_property(GLOBAL APPEND PROPERTY HALFSTAR_MODULE_SOURCES ${_abs})
    set_property(GLOBAL APPEND PROPERTY HALFSTAR_MODULE_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/Source)
    if(A_LIBRARIES)
        set_property(GLOBAL APPEND PROPERTY HALFSTAR_MODULE_LIBRARIES ${A_LIBRARIES})
    endif()
    halfstar_add_content_plugin(${folder} CATEGORY ${A_CATEGORY})
endfunction()

# halfstar_add_content_plugin(<Folder> CATEGORY <Category>)
# A plugin made of files only (sounds, presets, templates)
function(halfstar_add_content_plugin folder)
    cmake_parse_arguments(A "" "CATEGORY" "" ${ARGN})
    set(target "HsContent_${folder}")
    add_custom_target(${target} ALL SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/${folder}.hsplugin)
    set_target_properties(${target} PROPERTIES FOLDER "Plugins/${A_CATEGORY}")
    _halfstar_stage_plugin(${target} ${A_CATEGORY} ${folder})
    set(HALFSTAR_PLUGIN_TARGETS ${HALFSTAR_PLUGIN_TARGETS} ${target} CACHE INTERNAL "")
endfunction()

# ---------------------------------------------------------------------------
# Native VST3 plugins
# ---------------------------------------------------------------------------
if(TARGET vst3host)
    set(_sdk ${VST3_SDK_ROOT}/public.sdk/source)
    # Plugin side of the VST3 SDK, built with the static C++ runtime so the
    # plugins load in any host without extra DLLs.
    add_library(halfstar_vst3_kit STATIC
        ${_sdk}/main/pluginfactory.cpp
        ${_sdk}/vst/vstsinglecomponenteffect.cpp  # also compiles vsteditcontroller.cpp
        ${_sdk}/vst/vstcomponentbase.cpp
        ${_sdk}/vst/vstparameters.cpp
        ${_sdk}/vst/vstbus.cpp
        ${_sdk}/vst/vstinitiids.cpp
        ${_sdk}/vst/utility/stringconvert.cpp
        ${_sdk}/common/commoniids.cpp
        ${_sdk}/common/pluginview.cpp
        ${_sdk}/common/commonstringconvert.cpp
        ${VST3_SDK_ROOT}/base/source/timer.cpp
        ${VST3_SDK_ROOT}/pluginterfaces/base/coreiids.cpp
        ${VST3_SDK_ROOT}/pluginterfaces/base/funknown.cpp
        ${VST3_SDK_ROOT}/pluginterfaces/base/ustring.cpp
        ${VST3_SDK_ROOT}/base/source/fobject.cpp
        ${VST3_SDK_ROOT}/base/source/fstring.cpp
        ${VST3_SDK_ROOT}/base/source/fdebug.cpp
        ${VST3_SDK_ROOT}/base/source/fstreamer.cpp
        ${VST3_SDK_ROOT}/base/source/fbuffer.cpp
        ${VST3_SDK_ROOT}/base/source/updatehandler.cpp
        ${VST3_SDK_ROOT}/base/source/baseiids.cpp
        ${VST3_SDK_ROOT}/base/thread/source/flock.cpp)
    target_include_directories(halfstar_vst3_kit PUBLIC ${VST3_SDK_ROOT})
    target_link_libraries(halfstar_vst3_kit PUBLIC halfstar_plugin_kit)
    target_compile_definitions(halfstar_vst3_kit PUBLIC
        $<IF:$<CONFIG:Debug>,DEVELOPMENT=1,RELEASE=1>
        HALFSTAR_PLUGIN_VERSION="${HALFSTAR_VERSION_STRING}")
    set_target_properties(halfstar_vst3_kit PROPERTIES
        CXX_STANDARD 17
        POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
        FOLDER "Plugins/SDK")
    if(MSVC)
        target_compile_options(halfstar_vst3_kit PRIVATE /w)
    else()
        target_compile_options(halfstar_vst3_kit PRIVATE -w)
    endif()
    if(UNIX AND NOT APPLE)
        target_link_libraries(halfstar_vst3_kit PUBLIC dl pthread)
    endif()

    set(HALFSTAR_KIT_WRAPPER ${CMAKE_CURRENT_SOURCE_DIR}/SDK/Source/Vst3Plugin.cpp)
    if(WIN32)
        set(_vst3_entry ${_sdk}/main/dllmain.cpp)
    elseif(APPLE)
        set(_vst3_entry ${_sdk}/main/macmain.cpp)
    else()
        set(_vst3_entry ${_sdk}/main/linuxmain.cpp)
    endif()

    # halfstar_add_vst3_plugin(<Folder> CATEGORY <Category> BUNDLE "<Bundle name>" SOURCES ...)
    function(halfstar_add_vst3_plugin folder)
        cmake_parse_arguments(A "" "CATEGORY;BUNDLE" "SOURCES" ${ARGN})
        set(target "HsVst3_${folder}")
        # The wrapper and the entry points are compiled into each module so their
        # exported symbols (GetPluginFactory, InitDll/ModuleEntry) are kept.
        add_library(${target} MODULE ${A_SOURCES} ${HALFSTAR_KIT_WRAPPER} ${_vst3_entry} ${_sdk}/main/moduleinit.cpp)
        target_link_libraries(${target} PRIVATE halfstar_vst3_kit)
        target_compile_definitions(${target} PRIVATE HALFSTAR_PLUGIN_VERSION="${HALFSTAR_VERSION_STRING}")
        target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
        set(_bin "${HALFSTAR_PLUGINS_STAGE}/${A_CATEGORY}/${folder}/Binaries/${A_BUNDLE}.vst3/Contents/${_vst3_arch}")
        set_target_properties(${target} PROPERTIES
            OUTPUT_NAME "${A_BUNDLE}"
            PREFIX ""
            CXX_STANDARD 20
            CXX_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN ON
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
            LIBRARY_OUTPUT_DIRECTORY "${_bin}"
            FOLDER "Plugins/${A_CATEGORY}")
        if(WIN32)
            set_target_properties(${target} PROPERTIES SUFFIX ".vst3")
            target_compile_definitions(${target} PRIVATE NOMINMAX _USE_MATH_DEFINES)
        endif()
        if(MSVC)
            target_compile_options(${target} PRIVATE /W3 /permissive-)
            # Release symbols stay in the build folder (crash analysis)
            target_link_options(${target} PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF>)
        elseif(UNIX AND NOT APPLE)
            target_link_options(${target} PRIVATE -Wl,--no-undefined)
        endif()
        _halfstar_stage_plugin(${target} ${A_CATEGORY} ${folder})
        set(HALFSTAR_PLUGIN_TARGETS ${HALFSTAR_PLUGIN_TARGETS} ${target} CACHE INTERNAL "")
    endfunction()

    # halfstar_bundle_resources(<Folder> CATEGORY <Category> BUNDLE "<Bundle name>")
    # Ships the plugin's Resources/ folder inside its VST3 bundle (see halfstar/kit/Resources.h)
    function(halfstar_bundle_resources folder)
        cmake_parse_arguments(A "" "CATEGORY;BUNDLE" "" ${ARGN})
        add_custom_command(TARGET HsVst3_${folder} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Resources"
                    "${HALFSTAR_PLUGINS_STAGE}/${A_CATEGORY}/${folder}/Binaries/${A_BUNDLE}.vst3/Contents/Resources"
            VERBATIM)
    endfunction()
endif()

# ---------------------------------------------------------------------------
# Plugins
# ---------------------------------------------------------------------------
file(GLOB _categories LIST_DIRECTORIES true CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*)
foreach(_cat IN LISTS _categories)
    get_filename_component(_catname ${_cat} NAME)
    if(NOT IS_DIRECTORY ${_cat} OR _catname STREQUAL "SDK")
        continue()
    endif()
    file(GLOB _plugins LIST_DIRECTORIES true CONFIGURE_DEPENDS ${_cat}/*)
    foreach(_plugin IN LISTS _plugins)
        if(EXISTS ${_plugin}/CMakeLists.txt)
            add_subdirectory(${_plugin})
        endif()
    endforeach()
endforeach()
