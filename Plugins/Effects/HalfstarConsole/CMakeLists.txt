if(COMMAND halfstar_add_vst3_plugin)
    halfstar_add_vst3_plugin(HalfstarConsole
        CATEGORY Effects
        BUNDLE "Halfstar Console"
        SOURCES Source/Console.cpp)
    target_include_directories(HsVst3_HalfstarConsole PRIVATE ${CMAKE_SOURCE_DIR}/Plugins/SDK/ThirdParty/airwindows)
    if(NOT MSVC)
        target_compile_options(HsVst3_HalfstarConsole PRIVATE -w)
    else()
        target_compile_options(HsVst3_HalfstarConsole PRIVATE /w)
    endif()
endif()
