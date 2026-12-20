set(HALFSTAR_SOURCES
    main.cpp
    core/Params.cpp
    core/Project.cpp
    core/App.cpp
    core/KitGenerator.cpp
    core/CrashHandler.cpp
    core/ProjectStore.cpp
    core/MusicTools.cpp
    core/MidiFile.cpp
    core/Presets.cpp
    core/PluginManager.cpp
    audio/Sample.cpp
    audio/Instruments.cpp
    audio/AudioEngine.cpp
    audio/MidiInput.cpp
    vst/PluginHost.cpp
    ui/Theme.cpp
    ui/Icons.cpp
    ui/MainWindow.cpp
    ui/TransportBar.cpp
    ui/BrowserPanel.cpp
    ui/SequencerPanel.cpp
    ui/PianoRollPanel.cpp
    ui/ArrangementPanel.cpp
    ui/MixerPanel.cpp
    ui/InspectorPanel.cpp
    ui/ExportDialog.cpp
    ui/SponsorDialog.cpp
    ui/CommandPalette.cpp
    ui/SettingsDialog.cpp
    ui/ProjectBrowser.cpp
    ui/SplashScreen.cpp
    ui/widgets/Knob.cpp
    ui/widgets/Meter.cpp
    ui/widgets/ParamPanel.cpp
    ui/widgets/PresetBar.cpp
    ui/widgets/WaveformView.cpp
)

if(WIN32)
    string(REGEX MATCHALL "[0-9]+" _v "${HALFSTAR_VERSION_STRING}.0.0.0")
    list(SUBLIST _v 0 4 _v)
    string(JOIN "," HALFSTAR_VERSION_COMMAS ${_v})
    set(HALFSTAR_RESOURCES ${CMAKE_SOURCE_DIR}/resources)
    configure_file(${CMAKE_SOURCE_DIR}/resources/halfstar.rc.in ${CMAKE_CURRENT_BINARY_DIR}/halfstar.rc @ONLY)
    list(APPEND HALFSTAR_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/halfstar.rc)
endif()

qt_add_executable(HalfstarStudio WIN32 ${HALFSTAR_SOURCES})
qt_add_resources(HalfstarStudio "resources"
    PREFIX "/"
    BASE ${CMAKE_SOURCE_DIR}/resources
    FILES
        ${CMAKE_SOURCE_DIR}/resources/icons/halfstar.png
        ${CMAKE_SOURCE_DIR}/resources/icons/logo-light.png
        ${CMAKE_SOURCE_DIR}/resources/icons/logo-dark.png
        ${CMAKE_SOURCE_DIR}/resources/icons/chevron-light.png
        ${CMAKE_SOURCE_DIR}/resources/icons/chevron-dark.png
        ${CMAKE_SOURCE_DIR}/resources/icons/check.png
)

set_target_properties(HalfstarStudio PROPERTIES
    OUTPUT_NAME "Halfstar Studio"
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

target_include_directories(HalfstarStudio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/Plugins)
target_link_libraries(HalfstarStudio PRIVATE halfstar_plugin_kit)
if(HALFSTAR_PLUGIN_TARGETS)
    add_dependencies(HalfstarStudio ${HALFSTAR_PLUGIN_TARGETS})
endif()
target_compile_definitions(HalfstarStudio PRIVATE
    HALFSTAR_VERSION="${HALFSTAR_VERSION_STRING}"
    HALFSTAR_CHANNEL="${HALFSTAR_CHANNEL}")

target_link_libraries(HalfstarStudio PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets
    qtadvanceddocking-qt6
    miniaudio_impl
    signalsmith-stretch
    rtmidi)

if(TARGET mp3lame)
    target_link_libraries(HalfstarStudio PRIVATE mp3lame)
    target_compile_definitions(HalfstarStudio PRIVATE HALFSTAR_HAS_MP3)
endif()
if(TARGET vst3host)
    target_link_libraries(HalfstarStudio PRIVATE vst3host)
    target_compile_definitions(HalfstarStudio PRIVATE HALFSTAR_HAS_VST3)
endif()

if(WIN32)
    target_link_libraries(HalfstarStudio PRIVATE dbghelp dwmapi)
endif()

if(MSVC)
    target_compile_options(HalfstarStudio PRIVATE /W3 /permissive-)
    target_compile_definitions(HalfstarStudio PRIVATE NOMINMAX _USE_MATH_DEFINES)
else()
    target_compile_options(HalfstarStudio PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# Copy the Qt DLLs next to the .exe (Windows) so it runs straight from Explorer
if(WIN32 AND DEFINED HALFSTAR_QT_BIN_DIR AND EXISTS "${HALFSTAR_QT_BIN_DIR}/windeployqt.exe")
    add_custom_command(TARGET HalfstarStudio POST_BUILD
        COMMAND "${HALFSTAR_QT_BIN_DIR}/windeployqt.exe" --no-translations --no-system-d3d-compiler
                --no-opengl-sw --no-compiler-runtime "$<TARGET_FILE:HalfstarStudio>"
        COMMENT "Deploying Qt libraries next to the executable")
endif()

install(TARGETS HalfstarStudio RUNTIME DESTINATION .)
