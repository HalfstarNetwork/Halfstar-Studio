set(HALFSTAR_SOURCES
    main.cpp
    core/Params.cpp
    core/Project.cpp
    core/ProjectDoc.cpp
    core/Snapshot.cpp
    core/App.cpp
    core/CrashHandler.cpp
    core/ProjectStore.cpp
    core/ProjectFiles.cpp
    core/Presets.cpp
    core/SaveFile.cpp
    core/EffectGraph.cpp
    core/PluginManager.cpp
    core/PluginOptions.cpp
    net/SecretStore.cpp
    net/OAuthAccount.cpp
    net/HalfstarAccount.cpp
    net/Archive.cpp
    net/Registry.cpp
    core/NativePlugins.cpp
    tests/EditorSelfTest.cpp
    tests/BugSelfTest.cpp
    tests/DamageSelfTest.cpp
    tests/EngineSelfTest.cpp
    tests/TuningSelfTest.cpp
    tests/NoteEffectSelfTest.cpp
    tests/PluginSelfTest.cpp
    tests/OnlineSelfTest.cpp
    tests/SamplingSelfTest.cpp
    tests/SoundBankSelfTest.cpp
    tests/SplitSelfTest.cpp
    tests/BrowserSelfTest.cpp
    tests/ProjectFilesSelfTest.cpp
    tests/StressSelfTest.cpp
    tests/ScoreSelfTest.cpp
    tests/ExchangeSelfTest.cpp
    tests/LyricsSelfTest.cpp
    tests/ChordsSelfTest.cpp
    tests/SessionSelfTest.cpp
    tests/SongSelfTest.cpp
    tests/FeelSelfTest.cpp
    tests/TransitionSelfTest.cpp
    tests/VariationSelfTest.cpp
    tests/KeyChangeSelfTest.cpp
    tests/IdeaSelfTest.cpp
    tests/ChopSelfTest.cpp
    tests/ChoirSelfTest.cpp
    tests/EarSelfTest.cpp
    tests/MoveSelfTest.cpp
    core/Extensions.cpp
    core/Exchange.cpp
    core/Arranging.cpp
    core/Automation.cpp
    core/Chains.cpp
    core/Modulation.cpp
    core/MidiLinks.cpp
    core/Gestures.cpp
    core/Groups.cpp
    core/Layers.cpp
    core/Masking.cpp
    core/Finish.cpp
    core/RoughMix.cpp
    core/MixCheck.cpp
    core/PluginOutputs.cpp
    core/Mixes.cpp
    core/TrackFiles.cpp
    ui/ParamMenu.cpp
    quick/ControlController.cpp
    quick/LfoItem.cpp
    quick/TakesItem.cpp
    quick/PluginSettings.cpp
    tests/ModulationSelfTest.cpp
    core/ClipEditing.cpp
    core/AudioCuts.cpp
    core/Section.cpp
    core/SongPicture.cpp
    core/Pads.cpp
    core/OwnKits.cpp
    core/DrumTuning.cpp
    core/Keymap.cpp
    core/Sampling.cpp
    core/Bounce.cpp
    core/OwnInstruments.cpp
    core/Freeze.cpp
    core/Live.cpp
    core/NoteEdits.cpp
    core/Turns.cpp
    core/NoteEffects.cpp
    core/SoundIndex.cpp
    core/StepTools.cpp
    core/Tempo.cpp
    core/Tuning.cpp
    core/Warp.cpp
    core/Beats.cpp
    core/NoteRecorder.cpp
    core/Playing.cpp
    core/Takes.cpp
    core/SongTags.cpp
    audio/Sample.cpp
    audio/SampleAnalysis.cpp
    audio/SampleEdit.cpp
    audio/Instruments.cpp
    audio/DrumPads.cpp
    audio/VoiceTag.cpp
    audio/SoundBank.cpp
    audio/SoundBankInstrument.cpp
    audio/SoundFontFile.cpp
    audio/SfzFile.cpp
    audio/AudioEngine.cpp
    audio/AudioEngineLive.cpp
    audio/LiveInput.cpp
    audio/Voice.cpp
    audio/Loudness.cpp
    audio/EffectProbe.cpp
    audio/EffectProbe.h
    audio/Routing.cpp
    audio/Workers.cpp
    vst/PluginHost.cpp
    vst/PluginScanner.cpp
    vst/PluginGuard.cpp
    vst/Vst2Host.cpp
    vst/EditorWindow.cpp
    tests/Vst2SelfTest.cpp
    ui/Theme.cpp
    ui/Icons.cpp
    ui/AnalogIcons.cpp
    ui/Cursors.cpp
    ui/PluginIcons.cpp
    ui/PluginLook.cpp
    ui/TrackActions.cpp
    ui/BrowserPanel.cpp
    ui/SplashScreen.cpp
    ui/widgets/Meter.cpp
    quick/Studio.cpp
    quick/Hints.cpp
    core/ParamHelp.cpp
    quick/Items.cpp
    quick/Controllers.cpp
    quick/CrispItem.cpp
    quick/CanvasItem.cpp
    quick/ReferenceController.cpp
    quick/MixesController.cpp
    quick/SectionController.cpp
    quick/TrackReorder.cpp
    quick/SequencerView.cpp
    quick/StepGraph.cpp
    quick/SpectrumAnalyser.cpp
    quick/SpectrumItem.cpp
    quick/EffectGraphItem.cpp
    quick/Pointers.h
    quick/WaveShapeItem.cpp
    quick/SongPictureItem.cpp
    quick/SoundMapItem.cpp
    quick/ArrangementStyle.cpp
    quick/ArrangementView.cpp
    quick/ArrangementExtras.cpp
    quick/ArrangementLyrics.cpp
    quick/ClipController.cpp
    quick/NotesController.cpp
    quick/NoteEffectsController.cpp
    quick/PianoRollView.cpp
    quick/Instrument.cpp
    quick/WaveformItem.cpp
    quick/PluginEditorItem.cpp
    quick/SongPreview.cpp
    quick/GuideController.cpp
    quick/PadsController.cpp
    quick/Browser.cpp
    quick/PluginBrowser.cpp
    quick/Export.cpp
    quick/ProjectFilesController.cpp
    quick/Settings.cpp
    quick/ShortcutController.cpp
    quick/Plugins.cpp
    quick/ShareController.cpp
    quick/CommunityController.cpp
    quick/Looks.cpp
)

if(WIN32)
    list(APPEND HALFSTAR_SOURCES ${HALFSTAR_RC})
endif()

# Editor modules from Plugins/ (see halfstar_add_module)
get_property(_module_sources GLOBAL PROPERTY HALFSTAR_MODULE_SOURCES)
get_property(_module_includes GLOBAL PROPERTY HALFSTAR_MODULE_INCLUDES)
get_property(_module_libraries GLOBAL PROPERTY HALFSTAR_MODULE_LIBRARIES)

qt_add_executable(HalfstarStudio WIN32 ${HALFSTAR_SOURCES} ${_module_sources})
target_include_directories(HalfstarStudio PRIVATE ${_module_includes})
if(_module_libraries)
    target_link_libraries(HalfstarStudio PRIVATE ${_module_libraries})
endif()
qt_add_resources(HalfstarStudio "resources"
    PREFIX "/"
    BASE ${CMAKE_SOURCE_DIR}/resources
    FILES
        ${CMAKE_SOURCE_DIR}/resources/icons/halfstar.png
        ${CMAKE_SOURCE_DIR}/resources/icons/splash.png
        ${CMAKE_SOURCE_DIR}/resources/icons/chevron-light.png
        ${CMAKE_SOURCE_DIR}/resources/icons/chevron-dark.png
        ${CMAKE_SOURCE_DIR}/resources/icons/check.png
        ${CMAKE_SOURCE_DIR}/resources/icons/branch-closed-light.png
        ${CMAKE_SOURCE_DIR}/resources/icons/branch-closed-dark.png
        ${CMAKE_SOURCE_DIR}/resources/icons/updown-white.png
        ${CMAKE_SOURCE_DIR}/resources/fonts/Inter-Regular.ttf
        ${CMAKE_SOURCE_DIR}/resources/fonts/Inter-Medium.ttf
        ${CMAKE_SOURCE_DIR}/resources/fonts/Inter-SemiBold.ttf
        ${CMAKE_SOURCE_DIR}/resources/fonts/Inter-Bold.ttf
)

set_target_properties(HalfstarStudio PROPERTIES
    OUTPUT_NAME "Halfstar Studio"
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

target_include_directories(HalfstarStudio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/Plugins)
target_link_libraries(HalfstarStudio PRIVATE halfstar_plugin_kit QWindowKit::Quick)

# Qt Quick interface (qml/): module "Halfstar.Ui"
file(GLOB HALFSTAR_QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/qml/*.qml)
# QML of the plugins: in the same folder as ours once built. Not compiled ahead of time: Qt would put
# the compiled files under a "../" folder, which Ninja cannot create on Windows.
get_property(_module_qml GLOBAL PROPERTY HALFSTAR_MODULE_QML)
foreach(_file IN LISTS _module_qml)
    get_filename_component(_name ${_file} NAME)
    set_source_files_properties(${_file} PROPERTIES QT_RESOURCE_ALIAS qml/${_name} QT_QML_SKIP_CACHEGEN TRUE QT_QML_SKIP_QMLLINT TRUE)
endforeach()
qt_add_qml_module(HalfstarStudio
    URI Halfstar.Ui
    VERSION 1.0
    QML_FILES ${HALFSTAR_QML_FILES} ${_module_qml}
    NO_RESOURCE_TARGET_PATH)
if(HALFSTAR_PLUGIN_TARGETS)
    add_dependencies(HalfstarStudio ${HALFSTAR_PLUGIN_TARGETS})
endif()
target_compile_definitions(HalfstarStudio PRIVATE
    HALFSTAR_VERSION="${HALFSTAR_VERSION_STRING}"
    HALFSTAR_CHANNEL="${HALFSTAR_CHANNEL}")

# Identifiers of the online services this build is registered with (from the environment of the
# release build, or from secrets/google.json and secrets/soundcloud.json, that git leaves out).
# People then only sign in in their browser. Without them, these services cannot be used, unless
# someone enters identifiers of their own in the advanced options of the plugins.
foreach(_key SOUNDCLOUD_ID SOUNDCLOUD_SECRET GOOGLE_ID GOOGLE_SECRET)
    string(STRIP "$ENV{HALFSTAR_${_key}}" _value)
    string(REGEX REPLACE "_.*$" "" _service "${_key}")
    string(TOLOWER "${_service}" _service)
    set(_file "${CMAKE_SOURCE_DIR}/secrets/${_service}.json")
    if(_value STREQUAL "" AND EXISTS "${_file}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_file}")
        file(READ "${_file}" _value)
    endif()
    # The JSON file given by the service, pasted as a whole, works too
    string(REGEX REPLACE "^.*_" "" _field "${_key}")
    string(TOLOWER "client_${_field}" _field)
    if(_value MATCHES "\"${_field}\"[ \t\r\n]*:[ \t\r\n]*\"([^\"]+)\"")
        set(_value "${CMAKE_MATCH_1}")
    endif()
    if(_value STREQUAL "")
        continue()
    elseif(NOT _value MATCHES "^[A-Za-z0-9._~-]+$")
        # Never printed: it may be a secret
        message(WARNING "[Halfstar] HALFSTAR_${_key} is not an identifier: left out, users will enter their own.")
        continue()
    endif()
    target_compile_definitions(HalfstarStudio PRIVATE "HALFSTAR_${_key}=\"${_value}\"")
endforeach()

target_link_libraries(HalfstarStudio PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Network
    miniaudio_impl
    miniz
    signalsmith-stretch)

if(TARGET vst2_interface)
    target_link_libraries(HalfstarStudio PRIVATE vst2_interface ${CMAKE_DL_LIBS})
    target_compile_definitions(HalfstarStudio PRIVATE HALFSTAR_HAS_VST2)
    # A small shell of two plugins, for --selftest-vst2. Not shipped
    add_library(HsTestVst2 MODULE tests/plugin/TestVst2.cpp)
    target_link_libraries(HsTestVst2 PRIVATE vst2_interface ${CMAKE_DL_LIBS})
    set_target_properties(HsTestVst2 PROPERTIES PREFIX "" AUTOMOC OFF FOLDER "Tests" LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests/$<0:>")
    add_dependencies(HalfstarStudio HsTestVst2)
endif()

if(TARGET vst3host)
    target_link_libraries(HalfstarStudio PRIVATE vst3host)
    target_compile_definitions(HalfstarStudio PRIVATE HALFSTAR_HAS_VST3)
    # An instrument with two outputs, for --selftest-vst2 too. Not shipped
    set(_main ${VST3_SDK_ROOT}/public.sdk/source/main)
    if(WIN32)
        set(_entry ${_main}/dllmain.cpp)
        set(_place "")
    elseif(APPLE)
        set(_entry ${_main}/macmain.cpp)
        set(_place "/HsTestVst3.vst3/Contents/MacOS")
    else()
        set(_entry ${_main}/linuxmain.cpp)
        set(_place "/HsTestVst3.vst3/Contents/${CMAKE_SYSTEM_PROCESSOR}-linux")
    endif()
    add_library(HsTestVst3 MODULE tests/plugin/TestVst3.cpp ${_entry} ${_main}/moduleinit.cpp)
    target_link_libraries(HsTestVst3 PRIVATE halfstar_vst3_kit)
    set_target_properties(HsTestVst3 PROPERTIES PREFIX "" AUTOMOC OFF FOLDER "Tests"
        CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests${_place}$<0:>")
    if(WIN32)
        set_target_properties(HsTestVst3 PROPERTIES SUFFIX ".vst3")
        target_compile_definitions(HsTestVst3 PRIVATE NOMINMAX)
    endif()
    add_dependencies(HalfstarStudio HsTestVst3)
endif()

if(WIN32)
    target_link_libraries(HalfstarStudio PRIVATE dbghelp dwmapi crypt32)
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
                --no-opengl-sw --no-compiler-runtime --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml"
                "$<TARGET_FILE:HalfstarStudio>"
        COMMENT "Deploying Qt libraries next to the executable")
endif()

install(TARGETS HalfstarStudio RUNTIME DESTINATION .)
