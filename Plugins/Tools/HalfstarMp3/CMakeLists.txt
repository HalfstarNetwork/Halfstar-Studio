if(TARGET mp3lame)
    halfstar_add_module(HalfstarMp3
        CATEGORY Tools
        SOURCES Source/Mp3Module.cpp
        LIBRARIES mp3lame)
endif()
