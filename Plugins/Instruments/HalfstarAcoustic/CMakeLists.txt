if(COMMAND halfstar_add_vst3_plugin)
    halfstar_add_vst3_plugin(HalfstarAcoustic
        CATEGORY Instruments
        BUNDLE "Halfstar Acoustic"
        SOURCES Source/Acoustic.cpp Source/stb_vorbis_impl.c)
    # stb_vorbis (public domain) comes with miniaudio
    target_include_directories(HsVst3_HalfstarAcoustic PRIVATE ${miniaudio_SOURCE_DIR}/extras)
    # The recordings go inside the VST3 bundle, so it works on its own in any host
    halfstar_bundle_resources(HalfstarAcoustic BUNDLE "Halfstar Acoustic" CATEGORY Instruments)
endif()
