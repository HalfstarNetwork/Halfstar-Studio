if(COMMAND halfstar_add_vst3_plugin)
    halfstar_add_vst3_plugin(HalfstarWave
        CATEGORY Instruments
        BUNDLE "Halfstar Wave"
        SOURCES Source/Wave.cpp Source/WaveTables.cpp)
endif()
