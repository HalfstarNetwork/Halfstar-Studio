# Installer, launcher (auto-updater) and packaging tool.
find_package(Qt6 REQUIRED COMPONENTS Network)

# miniz is compiled straight from its sources (its own CMake would generate the
# export header; we provide an empty one instead).
set(HS_MINIZ_SOURCES
    ${miniz_SOURCE_DIR}/miniz.c ${miniz_SOURCE_DIR}/miniz_tdef.c
    ${miniz_SOURCE_DIR}/miniz_tinfl.c ${miniz_SOURCE_DIR}/miniz_zip.c)
file(WRITE ${CMAKE_BINARY_DIR}/miniz_export/miniz_export.h "#pragma once\n#define MINIZ_EXPORT\n")
set(HS_MINIZ_INCLUDES ${miniz_SOURCE_DIR} ${CMAKE_BINARY_DIR}/miniz_export)
add_library(hs_miniz STATIC ${HS_MINIZ_SOURCES})
target_include_directories(hs_miniz PUBLIC ${HS_MINIZ_INCLUDES})
if(MSVC)
    target_compile_options(hs_miniz PRIVATE /w)
else()
    target_compile_options(hs_miniz PRIVATE -w)
endif()

add_library(hs_install STATIC common/Zip.cpp common/WinInstall.cpp)
target_link_libraries(hs_install PUBLIC Qt6::Core hs_miniz)
if(WIN32)
    target_link_libraries(hs_install PUBLIC ole32 shell32 uuid)
endif()

set(_tool_resources ${CMAKE_SOURCE_DIR}/resources/icons/halfstar.png ${CMAKE_SOURCE_DIR}/resources/icons/logo-light.png)

# --- Launcher / updater -----------------------------------------------------
qt_add_executable(HalfstarLauncher WIN32 launcher/main.cpp $<$<BOOL:${WIN32}>:${CMAKE_SOURCE_DIR}/resources/halfstar.rc>)
qt_add_resources(HalfstarLauncher "launcher_res" PREFIX "/" BASE ${CMAKE_SOURCE_DIR}/resources FILES ${_tool_resources})
target_link_libraries(HalfstarLauncher PRIVATE Qt6::Widgets Qt6::Network hs_install)
set_target_properties(HalfstarLauncher PROPERTIES
    OUTPUT_NAME "$<IF:$<BOOL:${WIN32}>,Halfstar Studio,halfstar-launcher>"
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/launcher)

# --- Setup UI -----------------------------------------------------------------
qt_add_executable(HalfstarSetup WIN32 setup/main.cpp $<$<BOOL:${WIN32}>:${CMAKE_SOURCE_DIR}/resources/halfstar.rc>)
qt_add_resources(HalfstarSetup "setup_res" PREFIX "/" BASE ${CMAKE_SOURCE_DIR}/resources FILES ${_tool_resources})
target_link_libraries(HalfstarSetup PRIVATE Qt6::Widgets hs_install)
set_target_properties(HalfstarSetup PROPERTIES
    OUTPUT_NAME "Halfstar Setup"
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/setup)

if(WIN32 AND DEFINED HALFSTAR_QT_BIN_DIR AND EXISTS "${HALFSTAR_QT_BIN_DIR}/windeployqt.exe")
    foreach(_t HalfstarLauncher HalfstarSetup)
        add_custom_command(TARGET ${_t} POST_BUILD
            COMMAND "${HALFSTAR_QT_BIN_DIR}/windeployqt.exe" --no-translations --no-system-d3d-compiler
                    --no-opengl-sw --no-compiler-runtime "$<TARGET_FILE:${_t}>")
    endforeach()
endif()

# --- Packaging tool (host) ----------------------------------------------------
add_executable(halfstar-pack bootstrap/pack.cpp)
target_link_libraries(halfstar-pack PRIVATE hs_miniz)
set_target_properties(halfstar-pack PROPERTIES CXX_STANDARD 17 RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

# --- Single-file installer stub (Windows, static CRT, no dependencies) ---------
if(WIN32)
    add_executable(HalfstarSetupStub WIN32 bootstrap/bootstrap.c ${HS_MINIZ_SOURCES} ${CMAKE_SOURCE_DIR}/resources/halfstar.rc)
    target_include_directories(HalfstarSetupStub PRIVATE ${HS_MINIZ_INCLUDES})
    target_link_libraries(HalfstarSetupStub PRIVATE shell32 user32)
    set_target_properties(HalfstarSetupStub PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
    if(MSVC)
        target_compile_options(HalfstarSetupStub PRIVATE /w)
        target_link_options(HalfstarSetupStub PRIVATE /ENTRY:wWinMainCRTStartup)
    endif()
endif()
