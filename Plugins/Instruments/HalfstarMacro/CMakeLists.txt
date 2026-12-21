if(COMMAND halfstar_add_vst3_plugin)
    halfstar_add_vst3_plugin(HalfstarMacro
        CATEGORY Instruments
        BUNDLE "Halfstar Macro"
        SOURCES Source/Macro.cpp)
    file(GLOB_RECURSE _engines CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/Plugins/SDK/ThirdParty/mutable/*.cc)
    target_sources(HsVst3_HalfstarMacro PRIVATE ${_engines})
    target_include_directories(HsVst3_HalfstarMacro PRIVATE ${CMAKE_SOURCE_DIR}/Plugins/SDK/ThirdParty/mutable)
    target_compile_definitions(HsVst3_HalfstarMacro PRIVATE TEST)
    if(MSVC)
        target_compile_options(HsVst3_HalfstarMacro PRIVATE /w /FI${CMAKE_SOURCE_DIR}/Plugins/SDK/ThirdParty/mutable/msvc_compat.h)
    else()
        target_compile_options(HsVst3_HalfstarMacro PRIVATE -w)
    endif()
endif()
