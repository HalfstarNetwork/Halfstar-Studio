if(COMMAND halfstar_add_vst3_plugin)
    halfstar_add_vst3_plugin(HalfstarSpace
        CATEGORY Effects
        BUNDLE "Halfstar Space"
        SOURCES Source/Space.cpp)
    target_include_directories(HsVst3_HalfstarSpace PRIVATE ${CMAKE_SOURCE_DIR}/Plugins/SDK/ThirdParty/airwindows)
    if(NOT MSVC)
        target_compile_options(HsVst3_HalfstarSpace PRIVATE -w)
    else()
        target_compile_options(HsVst3_HalfstarSpace PRIVATE /w)
    endif()
endif()
