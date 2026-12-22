#pragma once
// A key that goes down or up, on its way to an instrument

namespace halfstar {

struct NoteEvent {
    int offset = 0;     // position inside the block (samples)
    bool on = true;
    int key = 60;
    float velocity = 0.8f;
    bool slide = false;
    int voiceTag = 0;   // identifies the note (to match on/off)
    bool live = false;  // played by hand, not read in a clip
};

} // namespace halfstar
