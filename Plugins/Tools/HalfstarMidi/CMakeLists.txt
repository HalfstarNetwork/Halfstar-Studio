halfstar_add_module(HalfstarMidi
    CATEGORY Tools
    SOURCES Source/ClockFollower.cpp Source/MachineOut.cpp Source/MachinePlayer.cpp Source/MidiClock.cpp Source/MidiFile.cpp
            Source/MidiInput.cpp Source/MidiModule.cpp Source/MidiPort.cpp
    LIBRARIES rtmidi)
