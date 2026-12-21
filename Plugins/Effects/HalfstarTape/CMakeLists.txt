if(COMMAND halfstar_add_vst3_plugin)
    halfstar_add_vst3_plugin(HalfstarTape
        CATEGORY Effects
        BUNDLE "Halfstar Tape"
        SOURCES Source/Tape.cpp)
    target_include_directories(HsVst3_HalfstarTape PRIVATE ${CMAKE_SOURCE_DIR}/Plugins/SDK/ThirdParty/airwindows)
    if(NOT MSVC)
        target_compile_options(HsVst3_HalfstarTape PRIVATE -w)
    else()
        target_compile_options(HsVst3_HalfstarTape PRIVATE /w)
    endif()
endif()
